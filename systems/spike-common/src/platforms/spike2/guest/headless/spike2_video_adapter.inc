/* The SPIKE 2 program links the GLib and GStreamer 0.10 interfaces, but
 * Kiki owns the pipeline. Expose the guest ABI here and send media directly
 * to the existing host decoder. Only buffers and messages have fields read
 * by the game. The other handles are opaque. */
#include "platforms/spike2/guest/headless/spike2_media_protocol.h"

struct media_object {
	const unsigned *type;
	unsigned refs;
	struct media_object *parent, *next, *children, *bus;
	char *name, *location;
	int source, sink;
	void (*handoff)(void *, void *, void *, void *);
	void (*need_data)(void *, unsigned, void *);
	void *user;
	void (*notify)(void *, void *);
};
static const unsigned object_type = 1, element_type = 2, bin_type = 3, pipeline_type = 4;

struct media_caps {
	unsigned refs, width, height;
};

struct mini_object {
	const unsigned *type;
	unsigned refs, flags, reserved;
};
struct media_buffer {
	struct mini_object base;
	uint8_t *data;
	uint32_t size;
	uint64_t timestamp, duration;
	struct media_caps *caps;
	uint64_t offset, offset_end;
	void *allocation;
	void (*release)(void *);
	uint32_t reserved[6];
};
struct media_message {
	struct mini_object base;
	void *lock, *condition;
	unsigned kind;
	uint64_t timestamp;
	struct media_object *source;
	int previous, current;
	const char *failure;
	struct media_message *next;
};
struct media_seek {
	struct mini_object base;
	double rate;
	int format, begin_type, end_type;
	int64_t begin;
};
static const unsigned buffer_type = 5, message_type = 6, seek_type = 7;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(offsetof(struct media_buffer, data) == 16 &&
	offsetof(struct media_buffer, timestamp) == 24 &&
	offsetof(struct media_buffer, allocation) == 64 &&
	offsetof(struct media_buffer, release) == 68, "GstBuffer ARM layout");
_Static_assert(offsetof(struct media_message, kind) == 24 &&
	offsetof(struct media_message, source) == 40, "GstMessage ARM layout");
#endif

extern void *calloc(size_t count, size_t bytes);
extern int vdprintf(int fd, const char *format, va_list args);
static void direct_destroy(struct media_object *object);

static struct media_object *media_object_new(const unsigned *type, const char *name)
{
	struct media_object *object = calloc(1, sizeof(*object));
	if (object) {
		object->refs = 1;
		object->type = type;
		object->name = strdup(name ? name : "");
	}
	return object;
}

static struct media_object *media_ref(struct media_object *object)
{
	if (object) __atomic_add_fetch(&object->refs, 1, __ATOMIC_RELAXED);
	return object;
}

void gst_object_unref(struct media_object *object);
static int remove_watch(unsigned id, struct media_object *bus);

static void media_dispose(struct media_object *object)
{
	while (object->children) {
		struct media_object *child = object->children;
		object->children = child->next;
		child->parent = NULL;
		gst_object_unref(child);
	}
	if (object->bus) gst_object_unref(object->bus);
	if (object->type == &object_type) remove_watch(0, object);
	if (object->notify) object->notify(object->user, NULL);
	free(object->name);
	free(object->location);
	free(object);
}

void gst_object_unref(struct media_object *object)
{
	if (object && !__atomic_sub_fetch(&object->refs, 1, __ATOMIC_ACQ_REL)) {
		if (object->type == &pipeline_type) direct_destroy(object);
		else media_dispose(object);
	}
}

void *gst_mini_object_ref(struct mini_object *object)
{
	if (object) __atomic_add_fetch(&object->refs, 1, __ATOMIC_RELAXED);
	return object;
}

void gst_caps_unref(struct media_caps *caps)
{
	if (caps && !__atomic_sub_fetch(&caps->refs, 1, __ATOMIC_ACQ_REL)) free(caps);
}

static struct media_caps *media_caps_ref(struct media_caps *caps)
{
	if (caps) __atomic_add_fetch(&caps->refs, 1, __ATOMIC_RELAXED);
	return caps;
}

void gst_mini_object_unref(void *value)
{
	struct mini_object *object = value;
	if (!object || __atomic_sub_fetch(&object->refs, 1, __ATOMIC_ACQ_REL)) return;
	if (object->type == &buffer_type) {
		struct media_buffer *buffer = value;
		if (buffer->allocation) {
			if (buffer->release) buffer->release(buffer->allocation);
			else free(buffer->allocation);
		}
		gst_caps_unref(buffer->caps);
	} else if (object->type == &message_type) {
		gst_object_unref(((struct media_message *)value)->source);
	}
	free(object);
}

struct media_buffer *gst_buffer_new(void)
{
	struct media_buffer *buffer = calloc(1, sizeof(*buffer));
	if (buffer) {
		buffer->base.type = &buffer_type;
		buffer->base.refs = 1;
		buffer->timestamp = buffer->duration = UINT64_MAX;
		buffer->offset = buffer->offset_end = UINT64_MAX;
	}
	return buffer;
}

void *gst_caps_get_structure(struct media_caps *caps, unsigned index)
{
	return index ? NULL : caps;
}

int gst_structure_get_int(struct media_caps *caps, const char *field, int *value)
{
	if (!caps || !value) return 0;
	if (text_equal(field, "width")) *value = caps->width;
	else if (text_equal(field, "height")) *value = caps->height;
	else return 0;
	return 1;
}

unsigned gst_object_get_type(void) { return object_type; }
unsigned gst_bin_get_type(void) { return bin_type; }
unsigned gst_pipeline_get_type(void) { return pipeline_type; }
unsigned gst_element_get_type(void) { return element_type; }
void *g_type_check_instance_cast(void *object, unsigned type) { (void)type; return object; }
void g_free(void *memory) { free(memory); }
void g_error_free(void *error) { free(error); }

void g_print(const char *format, ...)
{
	va_list args;
	va_start(args, format);
	vdprintf(1, format, args);
	va_end(args);
}
void g_printerr(const char *format, ...)
{
	va_list args;
	va_start(args, format);
	vdprintf(2, format, args);
	va_end(args);
}

void *g_thread_new(const char *name, void *(*start)(void *), void *data)
{
	(void)name;
	pthread_t id;
	return pthread_create(&id, NULL, start, data) ? NULL : (void *)id;
}
void g_thread_exit(void *result) { pthread_exit(result); }
void *g_thread_join(void *thread)
{
	void *result = NULL;
	if (thread) pthread_join((pthread_t)thread, &result);
	return result;
}

int gst_init_check(int *argc, char ***argv, void **error)
{
	(void)argc; (void)argv;
	if (error) *error = NULL;
	return 1;
}

void _gst_debug_bin_to_dot_file(void *bin, int details, const char *file)
{
	(void)bin; (void)details; (void)file;
}

char *gst_object_get_name(struct media_object *object)
{
	return object && object->name ? strdup(object->name) : NULL;
}

struct media_object *gst_element_factory_make(const char *factory, const char *name)
{
	struct media_object *object = media_object_new(&element_type, name ? name : factory);
	if (object) {
		if (text_equal(factory, "filesrc")) object->source = 1;
		if (text_equal(factory, "appsrc")) object->source = 2;
		object->sink = text_equal(factory, "fakesink");
	}
	return object;
}

/* A pipeline owns its elements. The decoder consumes the whole clip, so
 * intermediate demux/queue elements only need names and pad handles. */
void gst_bin_add_many(struct media_object *bin, ...)
{
	va_list args;
	va_start(args, bin);
	for (struct media_object *item; (item = va_arg(args, struct media_object *));) {
		if (item->parent || item == bin) continue;
		item->parent = bin;
		item->next = bin->children;
		bin->children = item;
	}
	va_end(args);
}

void *gst_bin_get_by_name(struct media_object *bin, const char *name)
{
	for (struct media_object *item = bin->children; item; item = item->next)
		if (text_equal(item->name, name)) return media_ref(item);
	return NULL;
}
int gst_element_link_many(void *first, ...) { return first != NULL; }
void *gst_element_get_static_pad(struct media_object *item, const char *name)
{
	(void)name;
	return media_ref(item);
}
void *gst_element_get_pad(struct media_object *item, const char *name)
{
	return gst_element_get_static_pad(item, name);
}
int gst_pad_link(void *source, void *sink) { return source && sink ? 0 : -1; }

void g_object_set(struct media_object *object, const char *property, ...)
{
	va_list args;
	va_start(args, property);
	/* Only the file source needs properties. Stop at an unknown type so
	 * we never guess how many words to consume from a variadic call. */
	while (object && object->source == 1 && property) {
		if (text_equal(property, "location") || text_equal(property, "name")) {
			const char *value = va_arg(args, const char *);
			char **slot = text_equal(property, "location") ? &object->location : &object->name;
			char *copy = value ? strdup(value) : NULL;
			free(*slot);
			*slot = copy;
		} else if (text_equal(property, "blocksize") || text_equal(property, "mmap-size") ||
		           text_equal(property, "num-buffers") || text_equal(property, "typefind") ||
		           text_equal(property, "do-timestamp") || text_equal(property, "use-mmap") ||
		           text_equal(property, "touch") || text_equal(property, "is-live") ||
		           text_equal(property, "sync") || text_equal(property, "silent"))
			(void)va_arg(args, int);
		else break;
		property = va_arg(args, const char *);
	}
	va_end(args);
}

unsigned long g_signal_connect_data(struct media_object *item, const char *signal,
	void *callback, void *user, void (*notify)(void *, void *), int flags)
{
	(void)flags;
	if (!item) return 0;
	if (text_equal(signal, "handoff")) item->handoff = callback;
	else if (text_equal(signal, "need-data")) item->need_data = callback;
	else return 0;
	item->user = user;
	item->notify = notify;
	return 1;
}

/* GLib dispatches bus watches and idle callbacks on the main-loop thread.
 * A decoder worker never calls the game's bus handler or joins itself. */
struct media_watch {
	struct media_watch *next;
	unsigned id;
	int running, removed;
	struct media_object *bus;
	int (*event)(void *, void *, void *);
	int (*idle)(void *);
	void *user;
	struct media_message *first, *last;
};
struct media_loop { unsigned refs; int quit; };
static pthread_mutex_t loop_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t loop_ready = PTHREAD_COND_INITIALIZER;
static struct media_watch *watches;
static unsigned next_watch;

static void dispose_watch(struct media_watch *watch)
{
	while (watch->first) {
		struct media_message *message = watch->first;
		watch->first = message->next;
		gst_mini_object_unref(message);
	}
	free(watch);
}

static int remove_watch(unsigned id, struct media_object *bus)
{
	pthread_mutex_lock(&loop_lock);
	struct media_watch **link = &watches;
	while (*link && (bus ? (*link)->bus != bus : (*link)->id != id))
		link = &(*link)->next;
	struct media_watch *watch = *link;
	if (watch) {
		*link = watch->next;
		watch->removed = 1;
	}
	int found = watch != NULL;
	int dispose = found && !watch->running;
	pthread_mutex_unlock(&loop_lock);
	if (dispose) dispose_watch(watch);
	return found;
}

int g_source_remove(unsigned id) { return remove_watch(id, NULL); }

static unsigned register_watch(struct media_object *bus,
	int (*event)(void *, void *, void *), int (*idle)(void *), void *user)
{
	struct media_watch *watch = calloc(1, sizeof(*watch));
	if (!watch) return 0;
	watch->bus = bus;
	watch->event = event;
	watch->idle = idle;
	watch->user = user;
	pthread_mutex_lock(&loop_lock);
	for (struct media_watch *w = watches; bus && w; w = w->next) {
		if (w->bus == bus) {
			pthread_mutex_unlock(&loop_lock);
			free(watch);
			return 0;
		}
	}
	unsigned id = watch->id = ++next_watch;
	watch->next = watches;
	watches = watch;
	if (idle) pthread_cond_signal(&loop_ready);
	pthread_mutex_unlock(&loop_lock);
	return id;
}

unsigned g_idle_add(int (*idle)(void *), void *user)
{
	return register_watch(NULL, NULL, idle, user);
}
void *gst_pipeline_get_bus(struct media_object *pipeline)
{
	return media_ref(pipeline->bus);
}
unsigned gst_bus_add_watch(struct media_object *bus,
	int (*event)(void *, void *, void *), void *user)
{
	if (!bus || !event) return 0;
	return register_watch(bus, event, NULL, user);
}

static void post_message(struct media_object *pipeline, unsigned kind,
	int previous, int current, const char *failure)
{
	pthread_mutex_lock(&loop_lock);
	struct media_watch *watch = watches;
	while (watch && watch->bus != pipeline->bus) watch = watch->next;
	struct media_message *msg = watch ? calloc(1, sizeof(*msg)) : NULL;
	if (msg) {
		/* A queued message owns its source. Never resurrect a pipeline
		 * being destroyed or run final unref under the pipeline mutex. */
		unsigned refs = __atomic_load_n(&pipeline->refs, __ATOMIC_RELAXED);
		while (refs && !__atomic_compare_exchange_n(&pipeline->refs, &refs, refs + 1,
			0, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
		if (refs) {
			msg->base.type = &message_type;
			msg->base.refs = 1;
			msg->kind = kind;
			msg->timestamp = UINT64_MAX;
			msg->source = pipeline;
			msg->previous = previous;
			msg->current = current;
			msg->failure = failure;
			if (watch->last) watch->last->next = msg;
			else watch->first = msg;
			watch->last = msg;
			pthread_cond_signal(&loop_ready);
		} else free(msg);
	}
	pthread_mutex_unlock(&loop_lock);
}

void gst_message_parse_state_changed(struct media_message *msg,
	int *previous, int *current, int *pending)
{
	if (previous) *previous = msg->previous;
	if (current) *current = msg->current;
	if (pending) *pending = 0;
}

struct media_error { unsigned domain; int code; char *message; };
void gst_message_parse_error(struct media_message *msg, struct media_error **error, char **debug)
{
	if (error) {
		*error = malloc(sizeof(**error));
		if (*error) **error = (struct media_error){1, 1, (char *)msg->failure};
	}
	if (debug) *debug = NULL;
}

void *g_main_loop_new(void *context, int running)
{
	(void)context; (void)running;
	struct media_loop *loop = calloc(1, sizeof(*loop));
	if (loop) loop->refs = 1;
	return loop;
}

void g_main_loop_unref(struct media_loop *loop)
{
	if (!__atomic_sub_fetch(&loop->refs, 1, __ATOMIC_ACQ_REL)) free(loop);
}

void g_main_loop_run(struct media_loop *loop)
{
	__atomic_add_fetch(&loop->refs, 1, __ATOMIC_RELAXED);
	pthread_mutex_lock(&loop_lock);
	while (!loop->quit) {
		struct media_watch *watch = watches;
		while (watch && (watch->running || (!watch->first && !watch->idle)))
			watch = watch->next;
		if (!watch) {
			pthread_cond_wait(&loop_ready, &loop_lock);
			continue;
		}
		watch->running = 1;
		struct media_message *message = watch->first;
		if (message && !(watch->first = message->next)) watch->last = NULL;
		pthread_mutex_unlock(&loop_lock);
		int keep = message ? watch->event(watch->bus, message, watch->user)
			: watch->idle(watch->user);
		gst_mini_object_unref(message);
		if (!keep) g_source_remove(watch->id);
		pthread_mutex_lock(&loop_lock);
		watch->running = 0;
		if (watch->removed) {
			pthread_mutex_unlock(&loop_lock);
			dispose_watch(watch);
			pthread_mutex_lock(&loop_lock);
		}
	}
	pthread_mutex_unlock(&loop_lock);
	g_main_loop_unref(loop);
}

void g_main_loop_quit(struct media_loop *loop)
{
	pthread_mutex_lock(&loop_lock);
	loop->quit = 1;
	pthread_cond_broadcast(&loop_ready);
	pthread_mutex_unlock(&loop_lock);
}

void gst_deinit(void)
{
	for (;;) {
		pthread_mutex_lock(&loop_lock);
		unsigned id = watches ? watches->id : 0;
		pthread_mutex_unlock(&loop_lock);
		if (!id) break;
		g_source_remove(id);
	}
}
