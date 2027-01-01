#include "platforms/spike2/guest/headless/spike2_media_protocol.h"

/* One worker requests decoded frames from the host. The game controls
 * presentation time, frame lifetime, pause, seek and clip changes. */
struct direct_media {
	struct media_object pipeline;
	uint32_t cookie;
	struct media_object *source, *sink;
	struct media_caps *caps;
	pthread_mutex_t mutex;
	pthread_cond_t condition;
	pthread_t thread;
	int state, quit, opened, eof, failed, memory_source, seek_pending;
	int accepting_input, callback_active, control_active;
	unsigned users;
	int destroy_pending;
	pthread_t control_thread;
	int clock_paused;
	uint64_t pause_started_ns, paused_ns;
	pthread_t callback_thread;
	struct media_buffer *input_buffer;
	int64_t duration, position, seek_position;
	uint16_t width, height;
	uint64_t published_duration __attribute__((aligned(8)));
	double rate;
	uint64_t last_pts, frame_duration;
};

static struct direct_media *direct_find(struct media_object *object)
{
	if (object && object->parent) object = object->parent;
	return object && object->type == &pipeline_type ? (struct direct_media *)object : NULL;
}

static void release_video_sentinel(void *value)
{
	kiki_video_release_payload_t request = { (uint32_t)(uintptr_t)value };
	exchange_video_message(KIKI_VIDEO_OP_RELEASE_FRAME, &request, sizeof(request), NULL, 0);
}

static void deliver_frame(struct direct_media *p, const kiki_video_acquire_response_t *frame)
{
	struct media_buffer *buffer = gst_buffer_new();
	if (!buffer) {
		release_video_sentinel((void *)(uintptr_t)frame->sentinel);
		return;
	}
	uint64_t pts = frame->pts >= 0 ? (uint64_t)frame->pts : UINT64_MAX;
	if (pts != UINT64_MAX) {
		if (p->last_pts < pts && pts - p->last_pts < UINT64_C(1000000000))
			p->frame_duration = pts - p->last_pts;
		p->last_pts = pts;
	}
	buffer->allocation = buffer->data = (uint8_t *)(uintptr_t)frame->sentinel;
	buffer->size = frame->width * frame->height * 3u / 2u;
	buffer->timestamp = pts;
	buffer->duration = p->frame_duration ? p->frame_duration : UINT64_C(33366667);
	buffer->release = release_video_sentinel;
	buffer->caps = media_caps_ref(p->caps);
	if (p->sink->handoff) p->sink->handoff(p->sink, buffer, p->sink, p->sink->user);
	gst_mini_object_unref(buffer);
}

/* State/seek callers wait for an already committed callback. Callbacks may
 * themselves query, pause or seek, so do not wait on their own delivery. */
static void direct_wait_callback(struct direct_media *p)
{
	while (p->callback_active && p->callback_thread != pthread_self())
		pthread_cond_wait(&p->condition, &p->mutex);
}

static void direct_callback_done(struct direct_media *p)
{
	pthread_mutex_lock(&p->mutex);
	p->callback_active = 0;
	pthread_cond_broadcast(&p->condition);
	pthread_mutex_unlock(&p->mutex);
}

static int direct_command(struct direct_media *p, unsigned op, int64_t value,
	void *response, uint32_t response_bytes)
{
	kiki_media_request_t request = {p->cookie, 0, value};
	return exchange_video_message(op, &request, sizeof(request), response, response_bytes);
}

static int direct_info(struct direct_media *p, unsigned op, int64_t value)
{
	kiki_media_info_t info;
	if (direct_command(p, op, value, &info, sizeof(info)) || info.status) return -1;
	if (op == KIKI_MEDIA_OPEN || op == KIKI_MEDIA_OPEN_FD) {
		pthread_mutex_lock(&p->mutex);
		p->duration = info.duration_ns;
		p->width = info.width;
		p->height = info.height;
		pthread_mutex_unlock(&p->mutex);
	}
	return 0;
}

/* A worker and each state/seek operation retain the adapter independently of
 * the pipeline. A handoff may release the pipeline's final reference while
 * its callback or the PLAYING transition is still on the stack. */
static void direct_unlock_release(struct direct_media *p)
{
	int dispose = --p->users == 0 && p->destroy_pending;
	pthread_mutex_unlock(&p->mutex);
	if (!dispose) return;
	if (p->opened) direct_info(p, KIKI_MEDIA_CLOSE, 0);
	gst_mini_object_unref(p->input_buffer);
	gst_caps_unref(p->caps);
	pthread_cond_destroy(&p->condition);
	pthread_mutex_destroy(&p->mutex);
	media_dispose(&p->pipeline);
}

static void direct_release(struct direct_media *p)
{
	pthread_mutex_lock(&p->mutex);
	direct_unlock_release(p);
}

static int direct_append(struct direct_media *p, const uint8_t *bytes, uint32_t count,
	uint32_t offset)
{
	kiki_media_request_t request = {p->cookie, 0, offset};
	kiki_media_info_t info;
	return transfer_video_message(KIKI_MEDIA_APPEND, &request, sizeof(request),
		bytes, count, &info, sizeof(info)) || info.status ? -1 : 0;
}

static int direct_open(struct direct_media *p)
{
	if (!p->memory_source) {
		const char *path = p->source->location;
		/* O_LARGEFILE is needed on the ARM32 guest for large concert clips. */
		int fd = path ? open(path, 0100000) : -1;
		if (fd < 0) return -1;
		int result = direct_info(p, KIKI_MEDIA_OPEN_FD, fd);
		close(fd);
		if (result) direct_info(p, KIKI_MEDIA_CLOSE, 0);
		return result;
	}
	int result = -1;
	pthread_mutex_lock(&p->mutex); p->accepting_input = 1; pthread_mutex_unlock(&p->mutex);
	if (p->source->need_data)
		p->source->need_data(p->source, 65536u, p->source->user);
	/* A memory source supplies one complete buffer, synchronously or on
	 * its loader thread. Hold the reference through the bounded transfer. */
	struct timespec until;
	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_sec += 5;
	pthread_mutex_lock(&p->mutex);
	while (!p->input_buffer && !p->destroy_pending)
		if (pthread_cond_timedwait(&p->condition, &p->mutex, &until)) break;
	p->accepting_input = 0;
	uint32_t length = p->input_buffer ? p->input_buffer->size : 0;
	pthread_mutex_unlock(&p->mutex);
	if (!length || direct_info(p, KIKI_MEDIA_BEGIN, length)) goto done;
	for (uint32_t offset = 0; offset < length;) {
		uint32_t count = length - offset;
		if (count > 65536) count = 65536;
		if (direct_append(p, p->input_buffer->data + offset, count, offset)) goto done;
		offset += count;
	}
	result = direct_info(p, KIKI_MEDIA_OPEN, 0);
done:
	if (p->input_buffer) gst_mini_object_unref(p->input_buffer);
	p->input_buffer = NULL;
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
	post_message(&p->pipeline, failure ? 2 : 1, 0, 0, failure);
	pthread_mutex_unlock(&p->mutex);
}

static uint64_t direct_now_ns(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint64_t)now.tv_sec * 1000000000u + now.tv_nsec;
}

/* Called with the state mutex held. Condition waits release it so a pause,
 * seek or stop interrupts even a long presentation delay. */
static int direct_wait_time(struct direct_media *p, int64_t pts, int64_t resume_pts,
	uint64_t *origin, uint64_t *accounted_pause, int64_t *base_pts, int *rebase, double rate)
{
	while (!p->quit && !p->seek_pending) {
		if (p->state != 4) {
			pthread_cond_wait(&p->condition, &p->mutex);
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
		struct timespec wall;
		clock_gettime(CLOCK_REALTIME, &wall);
		uint64_t deadline = (uint64_t)wall.tv_sec * 1000000000u + wall.tv_nsec + wait;
		struct timespec until = {(long)(deadline / 1000000000u),
			(long)(deadline % 1000000000u)};
		pthread_cond_timedwait(&p->condition, &p->mutex, &until);
	}
	return 0;
}

static void *direct_worker(void *argument)
{
	struct direct_media *p = argument;
	pthread_mutex_lock(&p->mutex); ++p->users; pthread_mutex_unlock(&p->mutex);
	uint64_t origin = 0, accounted_pause = 0;
	int64_t base_pts = 0;
	int rebase = 1;
	/* Prepare exactly one frame while paused. direct_wait_time keeps it
	 * until play, or discards it on an actual seek or stop. */
	int preroll = 1;
	for (;;) {
		pthread_mutex_lock(&p->mutex);
		while (!p->quit && !p->seek_pending &&
		       (p->eof || (p->state != 4 && !(preroll && p->state == 3))))
			pthread_cond_wait(&p->condition, &p->mutex);
		if (p->quit) { pthread_mutex_unlock(&p->mutex); break; }
		if (p->seek_pending) {
			int64_t position = p->seek_position;
			p->seek_pending = 0;
			pthread_mutex_unlock(&p->mutex);
			int failed = direct_info(p, KIKI_MEDIA_SEEK, position);
			pthread_mutex_lock(&p->mutex);
			if (p->quit || p->seek_pending) {
				pthread_mutex_unlock(&p->mutex);
				continue;
			}
			if (failed) {
				direct_finish_locked(p, "Video seek failed");
				break;
			}
			p->eof = 0;
			p->position = position;
			rebase = 1;
			pthread_mutex_unlock(&p->mutex);
			continue;
		}
		preroll = 0;
		double rate = p->rate;
		pthread_mutex_unlock(&p->mutex);
		kiki_video_acquire_response_t frame;
		int rc = direct_command(p, KIKI_MEDIA_NEXT, 0, &frame, sizeof(frame));
		if (rc || frame.status != KIKI_VIDEO_FRAME_RESPONSE_READY) {
			pthread_mutex_lock(&p->mutex);
			if (p->quit || p->seek_pending) {
				pthread_mutex_unlock(&p->mutex);
				continue;
			}
			if (rc || frame.status != KIKI_VIDEO_FRAME_RESPONSE_EOF) {
				video_trace("direct-decode-failed", (uintptr_t)&p->pipeline, rc,
					rc ? 0 : frame.status);
				direct_finish_locked(p, "Video decode failed");
				break;
			}
			/* Only normal EOF waits for the last presentation interval. */
			int64_t end = p->duration > p->position ? p->duration : p->position;
			if (direct_wait_time(p, end, p->position,
				&origin, &accounted_pause, &base_pts, &rebase, rate))
				direct_finish_locked(p, NULL);
			else pthread_mutex_unlock(&p->mutex);
			continue;
		}
		pthread_mutex_lock(&p->mutex);
		/* Retain the pending frame and its remaining delay across pause. */
		int deliver = direct_wait_time(p, frame.pts, frame.pts,
			&origin, &accounted_pause, &base_pts, &rebase, rate);
		if (deliver) {
			p->position = frame.pts;
			p->callback_active = 1; p->callback_thread = pthread_self();
		}
		else rebase = 1;
		pthread_mutex_unlock(&p->mutex);
		if (deliver) {
			deliver_frame(p, &frame);
			direct_callback_done(p);
		} else release_video_sentinel((void *)(uintptr_t)frame.sentinel);
	}
	direct_release(p);
	return NULL;
}

static int direct_seek(struct direct_media *p, double rate, int format,
	int start_type, int64_t start, int stop_type)
{
	/* GStreamer 0.10 SET is 2. NONE leaves start unused (often -1). */
	if (format != 3 || !(rate > 0.0 && rate <= __DBL_MAX__) ||
	    (start_type != 0 && start_type != 2) || stop_type != 0 ||
	    (start_type == 2 && start < 0)) return 0;
	pthread_mutex_lock(&p->mutex);
	++p->users;
	direct_wait_callback(p);
	if (p->destroy_pending || p->failed) {
		direct_unlock_release(p);
		return 0;
	}
	p->rate = rate;
	p->seek_position = start_type == 2 ? start : p->position;
	p->seek_pending = 1;
	pthread_cond_broadcast(&p->condition);
	direct_unlock_release(p);
	return 1;
}

static int direct_transition(struct direct_media *p, int state)
{
	if (state < 1 || state > 4) return 0;
	pthread_mutex_lock(&p->mutex);
	direct_wait_callback(p);
	if ((p->destroy_pending || p->failed) && state > 2) {
		pthread_mutex_unlock(&p->mutex);
		return 0;
	}
	int opened = p->opened;
	int unchanged = !p->destroy_pending && state == p->state && (state <= 2 || opened);
	int self_stop = state <= 2 && p->thread && p->thread == pthread_self();
	pthread_mutex_unlock(&p->mutex);
	if (self_stop) return 0; /* A streaming callback cannot join its own thread. */
	if (unchanged) return 1;
	video_trace("direct-state", (uintptr_t)&p->pipeline, state, opened);
	if (state <= 2) {
		pthread_mutex_lock(&p->mutex); direct_wait_callback(p);
		p->quit = 1; p->state = state;
		pthread_t worker = p->thread;
		pthread_cond_broadcast(&p->condition); pthread_mutex_unlock(&p->mutex);
		if (worker) pthread_join(worker, NULL);
		if (opened) direct_info(p, KIKI_MEDIA_CLOSE, 0);
		pthread_mutex_lock(&p->mutex);
		p->thread = 0;
		p->quit = p->destroy_pending;
		p->opened = p->eof = p->failed = p->seek_pending = 0;
		p->clock_paused = 0; p->pause_started_ns = p->paused_ns = 0;
		void *input = p->input_buffer;
		p->input_buffer = NULL;
		p->position = p->duration = 0;
		__atomic_store_n(&p->published_duration, 0, __ATOMIC_RELEASE);
		pthread_mutex_unlock(&p->mutex);
		if (input) gst_mini_object_unref(input);
		return 1;
	}
	if (!opened) {
		for (struct media_object *e = p->pipeline.children; e; e = e->next) {
			if (e->sink) p->sink = e;
			if (e->source) { p->source = e; p->memory_source = e->source == 2; }
		}
		if (!p->source || !p->sink || direct_open(p)) {
			video_trace("direct-open-failed", (uintptr_t)p->source, (uintptr_t)p->sink, 0);
			return 0;
		}
		pthread_mutex_lock(&p->mutex);
		int destroyed = p->destroy_pending;
		pthread_mutex_unlock(&p->mutex);
		if (destroyed) {
			direct_info(p, KIKI_MEDIA_CLOSE, 0);
			return 0;
		}
		/* OPEN already supplies format metadata. Only the delivery worker
		 * decodes frames, starting at the current stream position. */
		struct media_caps *caps = malloc(sizeof(*caps));
		if (!caps || !p->width || !p->height) {
			free(caps);
			direct_info(p, KIKI_MEDIA_CLOSE, 0);
			return 0;
		}
		*caps = (struct media_caps){1, p->width, p->height};
		pthread_mutex_lock(&p->mutex);
		gst_caps_unref(p->caps);
		p->caps = caps;
		p->last_pts = UINT64_MAX;
		p->frame_duration = 0;
		/* Publish readiness only after successful creation. The worker's
		 * first mutex acquisition observes the handle and opened together,
		 * while state still holds the prior NULL/READY value. */
		pthread_t worker = 0;
		int failed = pthread_create(&worker, NULL, direct_worker, p);
		if (!failed) {
			p->thread = worker; p->opened = 1;
			__atomic_store_n(&p->published_duration, (uint64_t)p->duration + 1,
				__ATOMIC_RELEASE);
		}
		else { p->thread = 0; p->duration = 0; }
		pthread_mutex_unlock(&p->mutex);
		if (failed) {
			direct_info(p, KIKI_MEDIA_CLOSE, 0);
			return 0;
		}
	}
	pthread_mutex_lock(&p->mutex); direct_wait_callback(p);
	if (p->destroy_pending) { pthread_mutex_unlock(&p->mutex); return 0; }
	if (p->state == 4 && state == 3) {
		p->pause_started_ns = direct_now_ns();
		p->clock_paused = 1;
	} else if (state == 4 && p->clock_paused) {
		p->paused_ns += direct_now_ns() - p->pause_started_ns;
		p->clock_paused = 0;
	}
	p->state = state;
	pthread_cond_broadcast(&p->condition); pthread_mutex_unlock(&p->mutex);
	return 1;
}

/* Match the library's state-transition serialization without holding the
 * delivery mutex across file I/O or a worker join. A callback must not wait
 * behind a transition which is itself waiting for that callback to finish. */
static int direct_state(struct direct_media *p, int state)
{
	if (state < 1 || state > 4) return 0;
	pthread_mutex_lock(&p->mutex);
	++p->users;
	while (p->control_active) {
		pthread_t self = pthread_self();
		if (p->control_thread == self ||
		    (p->callback_active && p->callback_thread == self)) {
			direct_unlock_release(p);
			return 0;
		}
		pthread_cond_wait(&p->condition, &p->mutex);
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
	int previous = p->state;
	p->control_active = 1; p->control_thread = pthread_self();
	pthread_mutex_unlock(&p->mutex);
	int result = direct_transition(p, state);
	pthread_mutex_lock(&p->mutex);
	if (result && previous != state && !p->destroy_pending)
		post_message(&p->pipeline, 0x40, previous, state, NULL);
	p->control_active = 0;
	pthread_cond_broadcast(&p->condition);
	direct_unlock_release(p);
	return result;
}

static void direct_destroy(struct media_object *object)
{
	struct direct_media *p = (struct direct_media *)object;
	pthread_mutex_lock(&p->mutex);
	++p->users; /* Keep the pipeline alive through a synchronous join. */
	p->destroy_pending = p->quit = 1;
	__atomic_store_n(&p->published_duration, 0, __ATOMIC_RELEASE);
	pthread_t worker = p->thread;
	int self = worker && worker == pthread_self();
	/* No later state caller may join this detached worker. Its own retain
	 * keeps the adapter alive until callback return and loop termination. */
	if (self) p->thread = 0;
	pthread_cond_broadcast(&p->condition);
	pthread_mutex_unlock(&p->mutex);
	if (self) pthread_detach(worker);
	else direct_state(p, 1);
	direct_release(p);
}

struct media_object *gst_pipeline_new(const char *name)
{
	/* The protocol uses a nonzero 32-bit stream ID, independent of the
	 * allocator's address width and reuse of a previous pipeline. */
	static uint32_t next_cookie;
	struct direct_media *p = calloc(1, sizeof(*p));
	if (!p) return NULL;
	do p->cookie = __atomic_add_fetch(&next_cookie, 1, __ATOMIC_RELAXED);
	while (!p->cookie);
	p->pipeline.type = &pipeline_type;
	p->pipeline.refs = 1;
	p->pipeline.name = strdup(name ? name : "pipeline");
	p->pipeline.bus = media_object_new(&object_type, "bus");
	if (!p->pipeline.bus) { media_dispose(&p->pipeline); return NULL; }
	p->state = 1;
	p->rate = 1.0;
	pthread_mutex_init(&p->mutex, NULL);
	pthread_cond_init(&p->condition, NULL);
	return &p->pipeline;
}

struct media_caps *gst_pad_get_negotiated_caps(struct media_object *pad)
{
	struct direct_media *p = direct_find(pad);
	if (!p) return NULL;
	pthread_mutex_lock(&p->mutex);
	struct media_caps *caps = media_caps_ref(p->caps);
	pthread_mutex_unlock(&p->mutex);
	return caps;
}

int gst_app_src_push_buffer(struct media_object *source, struct media_buffer *buffer)
{
	struct direct_media *p = direct_find(source);
	if (p) {
		pthread_mutex_lock(&p->mutex);
		if (p->accepting_input && !p->input_buffer) {
			p->input_buffer = buffer;
			pthread_cond_signal(&p->condition);
			pthread_mutex_unlock(&p->mutex);
			return 0; /* Ownership transferred to direct_open. */
		}
		pthread_mutex_unlock(&p->mutex);
	}
	gst_mini_object_unref(buffer);
	return -1;
}

int gst_app_src_end_of_stream(struct media_object *source)
{
	return direct_find(source) ? 0 : -1;
}

int gst_element_set_state(struct media_object *element, int state)
{
	struct direct_media *p = direct_find(element);
	return p ? direct_state(p, state) : 0;
}

int gst_element_get_state(struct media_object *element, int *state, int *pending, uint64_t timeout)
{
	(void)timeout;
	struct direct_media *p = direct_find(element);
	if (!p) return 0;
	pthread_mutex_lock(&p->mutex);
	if (state) *state = p->state;
	if (pending) *pending = 0;
	int success = !p->failed;
	pthread_mutex_unlock(&p->mutex);
	return success;
}

int gst_element_query_duration(struct media_object *element, int *format, int64_t *value)
{
	struct direct_media *p = direct_find(element);
	if (!p || !format || *format != 3 || !value) return 0;
	uint64_t snapshot = __atomic_load_n(&p->published_duration, __ATOMIC_ACQUIRE);
	*value = snapshot ? (int64_t)(snapshot - 1) : 0;
	return snapshot != 0;
}

int gst_element_query_position(struct media_object *element, int *format, int64_t *value)
{
	struct direct_media *p = direct_find(element);
	if (!p || !format || *format != 3 || !value) return 0;
	pthread_mutex_lock(&p->mutex);
	*value = p->position;
	int opened = p->opened && !p->failed;
	pthread_mutex_unlock(&p->mutex);
	return opened;
}

int gst_element_seek(struct media_object *element, double rate, int format, int flags,
	int start_type, int64_t start, int stop_type, int64_t stop)
{
	(void)flags; (void)stop;
	struct direct_media *p = direct_find(element);
	if (unit_rate_enabled() && rate > 0.0) rate = 1.0;
	return p && direct_seek(p, rate, format, start_type, start, stop_type);
}

struct media_seek *gst_event_new_seek(double rate, int format, int flags,
	int start_type, int64_t start, int stop_type, int64_t stop)
{
	(void)flags; (void)stop;
	struct media_seek *event = calloc(1, sizeof(*event));
	if (event) {
		event->base.type = &seek_type;
		event->base.refs = 1;
		event->rate = rate;
		event->format = format;
		event->begin_type = start_type;
		event->begin = start;
		event->end_type = stop_type;
	}
	return event;
}

int gst_element_send_event(struct media_object *element, struct media_seek *event)
{
	int result = event && event->base.type == &seek_type &&
		gst_element_seek(element, event->rate, event->format, 0,
			event->begin_type, event->begin, event->end_type, 0);
	gst_mini_object_unref(event);
	return result;
}
