#include "platforms/spike2/guest/headless/spike2_media_protocol.h"

/* Keep real library objects for the game's ABI, but never start their streaming
 * tasks. A single delivery thread asks the host for one decoded frame at a time. */
struct direct_media {
	struct direct_media *next;
	void *pipeline, *source, *sink, *pad, *caps;
	void *mutex, *condition;
	unsigned long thread;
	int state, quit, opened, eof, failed, memory_source, seek_pending;
	int accepting_input, callback_active, control_active;
	unsigned users;
	int destroy_pending;
	unsigned long control_thread;
	int clock_paused;
	uint64_t pause_started_ns, paused_ns;
	unsigned long callback_thread;
	const uint8_t *input;
	void *input_buffer;
	uint32_t input_bytes;
	int64_t duration, position, seek_position;
	uint16_t width, height;
	/* One atomic snapshot: zero is unavailable, otherwise duration + 1.
	 * Queries cannot pair a new readiness flag with an old/torn duration. */
	uint64_t published_duration __attribute__((aligned(8)));
	double rate;
	struct kiki_video_decoder proxy;
};
static struct direct_media *direct_pipelines;
struct direct_element { struct direct_element *next; void *object; int kind; };
static struct direct_element *direct_elements;
/* Protect registry links only. Media I/O, callbacks and thread joins run
 * outside this lock; the caller retains the GStreamer object it operates on. */
static int direct_registry_busy;
static void direct_registry_lock(void)
{
	while (__sync_lock_test_and_set(&direct_registry_busy, 1)) video_sleep_ms(1);
}
static void direct_registry_unlock(void)
{
	__sync_lock_release(&direct_registry_busy);
}
static void *(*dm_mutex_new)(void);
static void (*dm_mutex_lock)(void *);
static void (*dm_mutex_unlock)(void *);
static void (*dm_mutex_free)(void *);
static void *(*dm_cond_new)(void);
static void (*dm_cond_wait)(void *, void *);
static int (*dm_cond_timed_wait)(void *, void *, void *);
static void (*dm_cond_signal)(void *);
static void (*dm_cond_broadcast)(void *);
static void (*dm_cond_free)(void *);
static void (*dm_emit)(void *, const char *, ...);
static void (*dm_get)(void *, const char *, ...);
static int (*dm_join)(unsigned long, void **);
static int (*dm_detach)(unsigned long);
static unsigned long (*dm_self)(void);

/* The runtime supplies this selection when constructing the guest process.
 * Resolve it once, rather than searching its environment on every query. */
static int direct_selection;
static int direct_enabled(void)
{
	int selection = __atomic_load_n(&direct_selection, __ATOMIC_RELAXED);
	if (selection) return selection == 1;
	const char *choice = getenv("KIKI_SPIKE2_VIDEO");
	selection = !choice || !text_equal(choice, "gstreamer") ? 1 : 2;
	__atomic_store_n(&direct_selection, selection, __ATOMIC_RELAXED);
	return selection == 1;
}

static int direct_query_duration(struct direct_media *p, int64_t *value)
{
	uint64_t snapshot = __atomic_load_n(&p->published_duration, __ATOMIC_ACQUIRE);
	*value = snapshot ? (int64_t)(snapshot - 1) : 0;
	return snapshot != 0;
}

static int direct_symbols(void)
{
	static int ready;
	direct_registry_lock();
	if (ready) { direct_registry_unlock(); return 1; }
#define DM_RESOLVE(name, symbol) *(void **)(&name) = dlsym((void *)(intptr_t)-1, symbol)
	DM_RESOLVE(dm_mutex_new, "g_mutex_new");
	DM_RESOLVE(dm_mutex_lock, "g_mutex_lock");
	DM_RESOLVE(dm_mutex_unlock, "g_mutex_unlock");
	DM_RESOLVE(dm_mutex_free, "g_mutex_free");
	DM_RESOLVE(dm_cond_new, "g_cond_new");
	DM_RESOLVE(dm_cond_wait, "g_cond_wait");
	DM_RESOLVE(dm_cond_timed_wait, "g_cond_timed_wait");
	DM_RESOLVE(dm_cond_signal, "g_cond_signal");
	DM_RESOLVE(dm_cond_broadcast, "g_cond_broadcast");
	DM_RESOLVE(dm_cond_free, "g_cond_free");
	DM_RESOLVE(dm_emit, "g_signal_emit_by_name");
	DM_RESOLVE(dm_get, "g_object_get");
	DM_RESOLVE(dm_join, "pthread_join");
	DM_RESOLVE(dm_detach, "pthread_detach");
	DM_RESOLVE(dm_self, "pthread_self");
#undef DM_RESOLVE
	ready = dm_mutex_new && dm_mutex_lock && dm_mutex_unlock && dm_mutex_free &&
		dm_cond_new && dm_cond_wait && dm_cond_timed_wait && dm_cond_signal &&
		dm_cond_broadcast && dm_cond_free && dm_emit && dm_get && dm_join && dm_detach && dm_self &&
		kiki_pthread_create && kiki_g_object_weak_ref && kiki_gst_object_unref &&
		kiki_gst_object_has_ancestor && kiki_gst_element_get_static_pad &&
		kiki_gst_caps_from_string && kiki_gst_caps_unref && kiki_gst_mini_object_unref;
	direct_registry_unlock();
	return ready;
}

/* State/seek callers wait for an already committed callback. Callbacks may
 * themselves query, pause or seek, so do not wait on their own delivery. */
static void direct_wait_callback(struct direct_media *p)
{
	while (p->callback_active && p->callback_thread != dm_self())
		dm_cond_wait(p->condition, p->mutex);
}

static void direct_callback_done(struct direct_media *p)
{
	dm_mutex_lock(p->mutex);
	p->callback_active = 0;
	dm_cond_broadcast(p->condition);
	dm_mutex_unlock(p->mutex);
}

static struct direct_media *direct_find(void *object)
{
	struct direct_media *found = (void *)0;
	direct_registry_lock();
	for (struct direct_media *p = direct_pipelines; p; p = p->next) {
		if (p->pipeline == object || p->source == object || p->pad == object ||
		    (kiki_gst_object_has_ancestor && kiki_gst_object_has_ancestor(object, p->pipeline))) {
			found = p; break;
		}
	}
	direct_registry_unlock();
	return found;
}

static int direct_command(struct direct_media *p, unsigned op, int64_t value,
	void *response, uint32_t response_bytes)
{
	kiki_media_request_t request = {(uint32_t)(uintptr_t)p, 0, value};
	return exchange_video_message(op, &request, sizeof(request), response, response_bytes);
}

static int direct_info(struct direct_media *p, unsigned op, int64_t value)
{
	kiki_media_info_t info;
	if (direct_command(p, op, value, &info, sizeof(info)) || info.status) return -1;
	if (op == KIKI_MEDIA_OPEN || op == KIKI_MEDIA_OPEN_FD) {
		dm_mutex_lock(p->mutex);
		p->duration = info.duration_ns;
		p->width = info.width;
		p->height = info.height;
		dm_mutex_unlock(p->mutex);
	}
	return 0;
}

/* A worker and each state/seek operation retain the adapter independently of
 * the pipeline. A handoff may release the pipeline's final reference while
 * its callback or the PLAYING transition is still on the stack. */
static void direct_unlock_release(struct direct_media *p)
{
	int dispose = --p->users == 0 && p->destroy_pending;
	dm_mutex_unlock(p->mutex);
	if (!dispose) return;
	if (p->opened) direct_info(p, KIKI_MEDIA_CLOSE, 0);
	if (p->input_buffer) kiki_gst_mini_object_unref(p->input_buffer);
	if (p->pad) kiki_gst_object_unref(p->pad);
	if (p->caps) kiki_gst_caps_unref(p->caps);
	dm_cond_free(p->condition); dm_mutex_free(p->mutex); free(p);
}

static void direct_release(struct direct_media *p)
{
	dm_mutex_lock(p->mutex);
	direct_unlock_release(p);
}

static int direct_append(struct direct_media *p, const uint8_t *bytes, uint32_t count,
	uint32_t offset)
{
	kiki_media_request_t request = {(uint32_t)(uintptr_t)p, 0, offset};
	kiki_media_info_t info;
	return transfer_video_message(KIKI_MEDIA_APPEND, &request, sizeof(request),
		bytes, count, &info, sizeof(info)) || info.status ? -1 : 0;
}

static int direct_open(struct direct_media *p)
{
	if (!p->memory_source) {
		char *path = (void *)0;
		if (direct_adapter.owns && direct_adapter.owns(p->source))
			path = direct_adapter.location(p->source);
		else
			dm_get(p->source, "location", &path, (void *)0);
		/* O_LARGEFILE is needed on the ARM32 guest for large concert clips. */
		int fd = path ? open(path, 0100000) : -1;
		free(path);
		if (fd < 0) return -1;
		int result = direct_info(p, KIKI_MEDIA_OPEN_FD, fd);
		close(fd);
		if (result) direct_info(p, KIKI_MEDIA_CLOSE, 0);
		return result;
	}
	int result = -1;
	dm_mutex_lock(p->mutex); p->accepting_input = 1; dm_mutex_unlock(p->mutex);
	dm_emit(p->source, "need-data", 65536u);
	/* The application supplies a complete GstBuffer. Retain its ownership
	 * until the bounded transfer finishes instead of duplicating it. */
	for (unsigned i = 0; i < 5000; ++i) {
		dm_mutex_lock(p->mutex);
		int ready = p->input_buffer != (void *)0 || p->destroy_pending;
		dm_mutex_unlock(p->mutex);
		if (ready) break;
		video_sleep_ms(1);
	}
	dm_mutex_lock(p->mutex);
	p->accepting_input = 0;
	uint32_t length = p->input_bytes;
	dm_mutex_unlock(p->mutex);
	if (!length || direct_info(p, KIKI_MEDIA_BEGIN, length)) goto done;
	for (uint32_t offset = 0; offset < length;) {
		uint32_t count = length - offset;
		if (count > 65536) count = 65536;
		if (direct_append(p, p->input + offset, count, offset)) goto done;
		offset += count;
	}
	result = direct_info(p, KIKI_MEDIA_OPEN, 0);
done:
	if (p->input_buffer) kiki_gst_mini_object_unref(p->input_buffer);
	p->input_buffer = (void *)0; p->input = (void *)0; p->input_bytes = 0;
	if (result) direct_info(p, KIKI_MEDIA_CLOSE, 0);
	return result;
}

/* Called with the mutex held. Publish a terminal result even during paused
 * preroll. The bus callback may synchronously release the pipeline. */
static void direct_finish_locked(struct direct_media *p, const char *failure)
{
	p->eof = 1;
	if (failure) {
		p->failed = 1;
		__atomic_store_n(&p->published_duration, 0, __ATOMIC_RELEASE);
	}
	p->callback_active = 1;
	p->callback_thread = dm_self();
	dm_mutex_unlock(p->mutex);

	void *(*bus_get)(void *) = dlsym((void *)(intptr_t)-1, "gst_pipeline_get_bus");
	void *(*eos_new)(void *) = dlsym((void *)(intptr_t)-1, "gst_message_new_eos");
	int (*post)(void *, void *) = dlsym((void *)(intptr_t)-1, "gst_bus_post");
	void *bus = bus_get && post ? bus_get(p->pipeline) : NULL;
	if (bus) {
		void *message = NULL;
		if (failure) {
			unsigned (*domain)(void) = dlsym((void *)(intptr_t)-1, "gst_stream_error_quark");
			void *(*make)(unsigned, int, const char *) = dlsym((void *)(intptr_t)-1, "g_error_new_literal");
			void (*release)(void *) = dlsym((void *)(intptr_t)-1, "g_error_free");
			void *(*error_new)(void *, void *, const char *) = dlsym((void *)(intptr_t)-1, "gst_message_new_error");
			if (domain && make && release && error_new) {
				void *error = make(domain(), 1 /* GST_STREAM_ERROR_FAILED */, failure);
				message = error_new(p->pipeline, error, NULL);
				release(error);
			}
		}
		if (!message && eos_new) message = eos_new(p->pipeline);
		if (message) post(bus, message);
		kiki_gst_object_unref(bus);
	}
	direct_callback_done(p);
}

static uint64_t direct_now_ns(void)
{
	struct kiki_timespec now;
	clock_gettime(1, &now);
	return (uint64_t)now.seconds * 1000000000u + now.nanoseconds;
}

/* Called with the state mutex held. Condition waits release it so a pause,
 * seek or stop interrupts even a long presentation delay. */
static int direct_wait_time(struct direct_media *p, int64_t pts, int64_t resume_pts,
	uint64_t *origin, uint64_t *accounted_pause, int64_t *base_pts, int *rebase, double rate)
{
	while (!p->quit && !p->seek_pending) {
		if (p->state != 4) {
			dm_cond_wait(p->condition, p->mutex);
			continue;
		}
		uint64_t ns = direct_now_ns();
		if (*rebase || pts < *base_pts) {
			*origin = ns; *base_pts = resume_pts; *rebase = 0;
		} else {
			/* State changes record every pause, including a complete
			 * pause/resume while decode or a callback is in flight. */
			*origin += p->paused_ns - *accounted_pause;
		}
		*accounted_pause = p->paused_ns;
		double delay = (double)(pts - *base_pts) / rate - (double)(ns - *origin);
		if (delay <= 0) return 1;
		/* Bound conversion and each requested wait. Presentation deadlines
		 * use the monotonic clock. */
		uint64_t wait = delay > 100000000.0 ? 100000000u : (uint64_t)delay;
		struct kiki_timespec wall;
		clock_gettime(0, &wall);
		uint64_t deadline = (uint64_t)wall.seconds * 1000000000u + wall.nanoseconds + wait;
		long timeval[2] = {(long)(deadline / 1000000000u),
			(long)((deadline % 1000000000u) / 1000)};
		dm_cond_timed_wait(p->condition, p->mutex, timeval);
	}
	return 0;
}

static void *direct_worker(void *argument)
{
	struct direct_media *p = argument;
	dm_mutex_lock(p->mutex); ++p->users; dm_mutex_unlock(p->mutex);
	uint64_t origin = 0, accounted_pause = 0;
	int64_t base_pts = 0;
	int rebase = 1;
	/* Prepare exactly one frame while paused. direct_wait_time keeps it
	 * until play, or discards it on an actual seek or stop. */
	int preroll = 1;
	for (;;) {
		dm_mutex_lock(p->mutex);
		while (!p->quit && !p->seek_pending &&
		       (p->eof || (p->state != 4 && !(preroll && p->state == 3))))
			dm_cond_wait(p->condition, p->mutex);
		if (p->quit) { dm_mutex_unlock(p->mutex); break; }
		if (p->seek_pending) {
			int64_t position = p->seek_position;
			p->seek_pending = 0;
			dm_mutex_unlock(p->mutex);
			int failed = direct_info(p, KIKI_MEDIA_SEEK, position);
			dm_mutex_lock(p->mutex);
			if (p->quit || p->seek_pending) {
				dm_mutex_unlock(p->mutex);
				continue;
			}
			if (failed) {
				direct_finish_locked(p, "Video seek failed");
				break;
			}
			p->eof = 0;
			p->position = position;
			rebase = 1;
			dm_mutex_unlock(p->mutex);
			continue;
		}
		preroll = 0;
		double rate = p->rate;
		dm_mutex_unlock(p->mutex);
		kiki_video_acquire_response_t frame;
		int rc = direct_command(p, KIKI_MEDIA_NEXT, 0, &frame, sizeof(frame));
		if (rc || frame.status != KIKI_VIDEO_FRAME_RESPONSE_READY) {
			dm_mutex_lock(p->mutex);
			if (p->quit || p->seek_pending) {
				dm_mutex_unlock(p->mutex);
				continue;
			}
			if (rc || frame.status != KIKI_VIDEO_FRAME_RESPONSE_EOF) {
				video_trace("direct-decode-failed", (uintptr_t)p->pipeline, rc,
					rc ? 0 : frame.status);
				direct_finish_locked(p, "Video decode failed");
				break;
			}
			/* Only normal EOF waits for the last presentation interval. */
			int64_t end = p->duration > p->position ? p->duration : p->position;
			if (direct_wait_time(p, end, p->position,
				&origin, &accounted_pause, &base_pts, &rebase, rate))
				direct_finish_locked(p, NULL);
			else dm_mutex_unlock(p->mutex);
			continue;
		}
		dm_mutex_lock(p->mutex);
		/* Retain the pending frame and its remaining delay across pause. */
		int deliver = direct_wait_time(p, frame.pts, frame.pts,
			&origin, &accounted_pause, &base_pts, &rebase, rate);
		if (deliver) {
			p->position = frame.pts;
			p->callback_active = 1; p->callback_thread = dm_self();
		}
		else rebase = 1;
		dm_mutex_unlock(p->mutex);
		if (deliver) {
			live_sentinel_note(frame.sentinel, 1, &p->proxy);
			void *buffer = decoder_make_proxy(&p->proxy, &frame);
			if (buffer) {
				dm_emit(p->sink, "handoff", buffer, p->pad);
				kiki_gst_mini_object_unref(buffer);
			} else release_video_sentinel(frame.sentinel);
			direct_callback_done(p);
		} else release_video_sentinel(frame.sentinel);
	}
	direct_release(p);
	return (void *)0;
}

static int direct_seek(struct direct_media *p, double rate, int format,
	int start_type, int64_t start, int stop_type)
{
	/* GStreamer 0.10 SET is 2. NONE leaves start unused (often -1). */
	if (format != 3 || !(rate > 0.0 && rate <= __DBL_MAX__) ||
	    (start_type != 0 && start_type != 2) || stop_type != 0 ||
	    (start_type == 2 && start < 0)) return 0;
	dm_mutex_lock(p->mutex);
	++p->users;
	direct_wait_callback(p);
	if (p->destroy_pending || p->failed) {
		direct_unlock_release(p);
		return 0;
	}
	p->rate = rate;
	p->seek_position = start_type == 2 ? start : p->position;
	p->seek_pending = 1;
	dm_cond_broadcast(p->condition);
	direct_unlock_release(p);
	return 1;
}

static int direct_transition(struct direct_media *p, int state)
{
	if (state < 1 || state > 4) return 0;
	dm_mutex_lock(p->mutex);
	direct_wait_callback(p);
	if ((p->destroy_pending || p->failed) && state > 2) {
		dm_mutex_unlock(p->mutex);
		return 0;
	}
	int opened = p->opened;
	int unchanged = !p->destroy_pending && state == p->state && (state <= 2 || opened);
	int self_stop = state <= 2 && p->thread && p->thread == dm_self();
	dm_mutex_unlock(p->mutex);
	if (self_stop) return 0; /* A streaming callback cannot join its own thread. */
	if (unchanged) return 1;
	video_trace("direct-state", (uintptr_t)p->pipeline, state, opened);
	if (state <= 2) {
		dm_mutex_lock(p->mutex); direct_wait_callback(p);
		p->quit = 1; p->state = state;
		unsigned long worker = p->thread;
		dm_cond_broadcast(p->condition); dm_mutex_unlock(p->mutex);
		if (worker) dm_join(worker, (void *)0);
		direct_info(p, KIKI_MEDIA_CLOSE, 0);
		dm_mutex_lock(p->mutex);
		p->thread = 0;
		p->quit = p->destroy_pending;
		p->opened = p->eof = p->failed = p->seek_pending = 0;
		p->clock_paused = 0; p->pause_started_ns = p->paused_ns = 0;
		void *input = p->input_buffer;
		p->input_buffer = (void *)0; p->input = (void *)0; p->input_bytes = 0;
		p->position = p->duration = 0;
		__atomic_store_n(&p->published_duration, 0, __ATOMIC_RELEASE);
		dm_mutex_unlock(p->mutex);
		if (input) kiki_gst_mini_object_unref(input);
		return 1;
	}
	if (!opened) {
		direct_registry_lock();
		for (struct direct_element *entry = direct_elements; entry; entry = entry->next) {
			void *e = entry->object;
			if (e && kiki_gst_object_has_ancestor(e, p->pipeline)) {
				if (entry->kind == 3) p->sink = e;
				else { p->source = e; p->memory_source = entry->kind == 2; }
			}
		}
		direct_registry_unlock();
		if (!p->source || !p->sink || direct_open(p)) {
			video_trace("direct-open-failed", (uintptr_t)p->source, (uintptr_t)p->sink, 0);
			return 0;
		}
		dm_mutex_lock(p->mutex);
		int destroyed = p->destroy_pending;
		dm_mutex_unlock(p->mutex);
		if (destroyed) {
			direct_info(p, KIKI_MEDIA_CLOSE, 0);
			return 0;
		}
		/* OPEN already supplies format metadata. Only the delivery worker
		 * decodes frames, starting at the current stream position. */
		char caps[128];
		int (*format)(char *, size_t, const char *, ...) = dlsym((void *)(intptr_t)-1, "snprintf");
		if (!format || !p->width || !p->height) {
			direct_info(p, KIKI_MEDIA_CLOSE, 0);
			return 0;
		}
		format(caps, sizeof(caps), "video/x-raw-yuv,format=(fourcc)I420,width=(int)%u,height=(int)%u",
			(unsigned)p->width, (unsigned)p->height);
		if (p->caps) kiki_gst_caps_unref(p->caps);
		p->caps = kiki_gst_caps_from_string(caps);
		p->proxy.caps = p->caps;
		if (!p->pad) p->pad = kiki_gst_element_get_static_pad(p->sink, "sink");
		if (!p->caps || !p->pad) {
			direct_info(p, KIKI_MEDIA_CLOSE, 0);
			return 0;
		}
		/* Publish readiness only after successful creation. The worker's
		 * first mutex acquisition observes the handle and opened together,
		 * while state still holds the prior NULL/READY value. */
		unsigned long worker = 0;
		dm_mutex_lock(p->mutex);
		int failed = kiki_pthread_create(&worker, (void *)0, direct_worker, p);
		if (!failed) {
			p->thread = worker; p->opened = 1;
			__atomic_store_n(&p->published_duration, (uint64_t)p->duration + 1,
				__ATOMIC_RELEASE);
		}
		else { p->thread = 0; p->duration = 0; }
		dm_mutex_unlock(p->mutex);
		if (failed) {
			direct_info(p, KIKI_MEDIA_CLOSE, 0);
			return 0;
		}
	}
	dm_mutex_lock(p->mutex); direct_wait_callback(p);
	if (p->destroy_pending) { dm_mutex_unlock(p->mutex); return 0; }
	if (p->state == 4 && state == 3) {
		p->pause_started_ns = direct_now_ns();
		p->clock_paused = 1;
	} else if (state == 4 && p->clock_paused) {
		p->paused_ns += direct_now_ns() - p->pause_started_ns;
		p->clock_paused = 0;
	}
	p->state = state;
	dm_cond_broadcast(p->condition); dm_mutex_unlock(p->mutex);
	return 1;
}

/* Match the library's state-transition serialization without holding the
 * delivery mutex across file I/O or a worker join. A callback must not wait
 * behind a transition which is itself waiting for that callback to finish. */
static int direct_state(struct direct_media *p, int state)
{
	if (state < 1 || state > 4) return 0;
	dm_mutex_lock(p->mutex);
	++p->users;
	while (p->control_active) {
		unsigned long self = dm_self();
		if (p->control_thread == self ||
		    (p->callback_active && p->callback_thread == self)) {
			direct_unlock_release(p);
			return 0;
		}
		dm_cond_wait(p->condition, p->mutex);
	}
	/* Games repeatedly set parked pipelines to READY on each display tick.
	 * A settled, unchanged state needs neither a transition nor a wakeup.
	 * Check after waiting for an active transition so concurrent callers
	 * still observe its completed state and readiness. */
	if ((p->destroy_pending || p->failed) && state > 2) {
		direct_unlock_release(p);
		return 0;
	}
	if (!p->destroy_pending && state == p->state && (state <= 2 || p->opened)) {
		direct_unlock_release(p);
		return 1;
	}
	p->control_active = 1; p->control_thread = dm_self();
	dm_mutex_unlock(p->mutex);
	int result = direct_transition(p, state);
	dm_mutex_lock(p->mutex);
	p->control_active = 0;
	dm_cond_broadcast(p->condition);
	direct_unlock_release(p);
	return result;
}

static void direct_destroy(void *data, void *object)
{
	struct direct_media *p = data;
	(void)object;
	direct_registry_lock();
	struct direct_media **link = &direct_pipelines;
	while (*link && *link != p) link = &(*link)->next;
	if (*link) *link = p->next;
	direct_registry_unlock();
	dm_mutex_lock(p->mutex);
	++p->users; /* Keep weak notification alive through a synchronous join. */
	p->destroy_pending = p->quit = 1;
	__atomic_store_n(&p->published_duration, 0, __ATOMIC_RELEASE);
	unsigned long worker = p->thread;
	int self = worker && worker == dm_self();
	/* No later state caller may join this detached worker. Its own retain
	 * keeps the adapter alive until callback return and loop termination. */
	if (self) p->thread = 0;
	dm_cond_broadcast(p->condition);
	dm_mutex_unlock(p->mutex);
	if (self) dm_detach(worker);
	else direct_state(p, 1);
	direct_release(p);
}

__attribute__((visibility("default")))
void *gst_pipeline_new(const char *name)
{
	void *(*real)(const char *) = dlsym((void *)(intptr_t)-1, "gst_pipeline_new");
	void *object = real ? real(name) : (void *)0;
	if (!object || !direct_enabled()) return object;
	resolve_video_symbols();
	if (!direct_symbols()) {
		if (kiki_gst_object_unref) kiki_gst_object_unref(object);
		return (void *)0;
	}
	struct direct_media *p = malloc(sizeof(*p));
	if (!p) { kiki_gst_object_unref(object); return (void *)0; }
	memset(p, 0, sizeof(*p));
	p->pipeline = object; p->state = 1; p->rate = 1.0;
	p->mutex = dm_mutex_new(); p->condition = dm_cond_new();
	if (!p->mutex || !p->condition) {
		if (p->mutex) dm_mutex_free(p->mutex);
		if (p->condition) dm_cond_free(p->condition);
		kiki_gst_object_unref(object); free(p);
		return (void *)0;
	}
	direct_registry_lock();
	p->next = direct_pipelines; direct_pipelines = p;
	direct_registry_unlock();
	kiki_g_object_weak_ref(object, direct_destroy, p);
	return object;
}

static void direct_element_gone(void *data, void *object)
{
	(void)data;
	direct_registry_lock();
	struct direct_element **link = &direct_elements;
	while (*link && (*link)->object != object) link = &(*link)->next;
	if (*link) { struct direct_element *entry = *link; *link = entry->next; free(entry); }
	direct_registry_unlock();
}

static void direct_track(void *object, const char *factory)
{
	int kind = text_equal(factory, "filesrc") ? 1 : text_equal(factory, "appsrc") ? 2 :
		text_equal(factory, "fakesink") ? 3 : 0;
	if (!object || !kind) return;
	struct direct_element *entry = malloc(sizeof(*entry));
	if (!entry) return;
	entry->object = object; entry->kind = kind;
	direct_registry_lock();
	entry->next = direct_elements; direct_elements = entry;
	direct_registry_unlock();
	kiki_g_object_weak_ref(object, direct_element_gone, (void *)0);
}

__attribute__((visibility("default")))
void *gst_pad_get_negotiated_caps(void *pad)
{
	struct direct_media *p = direct_enabled() ? direct_find(pad) : (void *)0;
	if (p && p->caps) {
		void *(*ref)(void *) = dlsym((void *)(intptr_t)-1, "gst_caps_ref");
		return ref ? ref(p->caps) : (void *)0;
	}
	resolve_video_symbols();
	return kiki_gst_pad_get_negotiated_caps ? kiki_gst_pad_get_negotiated_caps(pad) : (void *)0;
}

__attribute__((visibility("default")))
int gst_app_src_push_buffer(void *source, void *buffer)
{
	struct direct_media *p = direct_enabled() ? direct_find(source) : (void *)0;
	if (p) {
		uint32_t size = KIKI_GST_BUFFER_SIZE(buffer);
		dm_mutex_lock(p->mutex);
		if (!p->accepting_input || p->input) {
			dm_mutex_unlock(p->mutex);
			kiki_gst_mini_object_unref(buffer);
			return -1;
		}
		p->input_bytes = size;
		p->input = KIKI_GST_BUFFER_DATA(buffer);
		p->input_buffer = buffer;
		dm_mutex_unlock(p->mutex);
		return 0; /* Ownership transferred; direct_open releases it. */
	}
	resolve_video_symbols();
	return kiki_gst_app_src_push_buffer ? kiki_gst_app_src_push_buffer(source, buffer) : -1;
}
