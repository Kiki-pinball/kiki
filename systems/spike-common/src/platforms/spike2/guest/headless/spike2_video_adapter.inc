/* Optional direct-playback adapter. The ROM links to GStreamer 0.10 and
 * expects GstElement identities, bin ownership, GObject signals and a sink
 * pad. Keep those core ABI objects, but no plugin, streaming task or data
 * link is needed: spike2_direct_media owns transport and frame delivery.
 *
 * KIKI_SPIKE2_VIDEO_ADAPTER=0 selects the original direct factories. This
 * include can also be omitted when rebuilding the ARM guest library. */
typedef unsigned long adapter_type_t;
struct adapter_type_query {
	adapter_type_t type;
	const char *name;
	unsigned class_size, instance_size;
};

static struct {
	adapter_type_t type;
	void *(*create)(adapter_type_t, const char *, ...);
	int (*is_a)(void *, adapter_type_t);
	void *(*pad_new)(const char *, int);
	void (*set_data)(void *, const char *, void *, void (*)(void *));
	void *(*dup_data)(void *, const char *, void *(*)(void *, void *), void *);
} endpoint;

static int adapter_register(void)
{
	if (text_equal(getenv("KIKI_SPIKE2_VIDEO_ADAPTER"), "0")) return 0;
	adapter_type_t (*element_type)(void);
	void (*query)(adapter_type_t, struct adapter_type_query *);
	adapter_type_t (*derive)(adapter_type_t, const char *, unsigned, void *,
		unsigned, void *, unsigned);
	unsigned (*signal_new)(const char *, adapter_type_t, int, unsigned,
		void *, void *, void *, adapter_type_t, unsigned, ...);
	void *marshal;
#define ADAPTER_RESOLVE(field, name) do { \
	*(void **)(&(field)) = dlsym((void *)(intptr_t)-1, name); \
	if (!(field)) return 0; \
} while (0)
	ADAPTER_RESOLVE(element_type, "gst_element_get_type");
	ADAPTER_RESOLVE(query, "g_type_query");
	ADAPTER_RESOLVE(derive, "g_type_register_static_simple");
	ADAPTER_RESOLVE(signal_new, "g_signal_new");
	ADAPTER_RESOLVE(marshal, "g_cclosure_marshal_generic");
	ADAPTER_RESOLVE(endpoint.create, "g_object_new");
	ADAPTER_RESOLVE(endpoint.is_a, "g_type_check_instance_is_a");
	ADAPTER_RESOLVE(endpoint.pad_new, "gst_pad_new");
	ADAPTER_RESOLVE(endpoint.set_data, "g_object_set_data_full");
	ADAPTER_RESOLVE(endpoint.dup_data, "g_object_dup_data");
#undef ADAPTER_RESOLVE
	if (!kiki_gst_element_add_pad || !kiki_gst_object_unref) return 0;

	/* Ask the loaded core for its actual class and instance sizes. */
	struct adapter_type_query base = {0};
	query(element_type(), &base);
	if (!base.type || !base.instance_size || !base.class_size) return 0;
	adapter_type_t type = derive(base.type, "KikiVideoEndpoint",
		base.class_size, NULL, base.instance_size, NULL, 0);
	if (!type) return 0;

	/* GLib fundamental GTypes and G_SIGNAL_RUN_LAST on the ARMHF ABI. */
	enum { RUN_LAST = 2, NONE = 1 << 2, BOOL_TYPE = 5 << 2,
		UINT_TYPE = 7 << 2, UINT64_TYPE = 11 << 2, POINTER_TYPE = 17 << 2 };
#define ADAPTER_SIGNAL(name, result, ...) \
	signal_new(name, type, RUN_LAST, 0, NULL, NULL, marshal, result, __VA_ARGS__)
	if (!ADAPTER_SIGNAL("handoff", NONE, 2, POINTER_TYPE, POINTER_TYPE) ||
	    !ADAPTER_SIGNAL("need-data", NONE, 1, UINT_TYPE) ||
	    !ADAPTER_SIGNAL("enough-data", NONE, 0) ||
	    !ADAPTER_SIGNAL("seek-data", BOOL_TYPE, 1, UINT64_TYPE))
		return 0;
#undef ADAPTER_SIGNAL
	__atomic_store_n(&endpoint.type, type, __ATOMIC_RELEASE);
	return 1;
}

static int adapter_ready(void)
{
	static int status;
	int expected = 0;
	if (__atomic_compare_exchange_n(&status, &expected, 1, 0,
	        __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
		int ready = adapter_register();
		__atomic_store_n(&status, ready ? 2 : -1, __ATOMIC_RELEASE);
		video_trace("direct-adapter", ready, 0, 0);
		return ready;
	}
	while (expected == 1) {
		video_sleep_ms(1);
		expected = __atomic_load_n(&status, __ATOMIC_ACQUIRE);
	}
	return expected == 2;
}

static int adapter_owns(void *object)
{
	adapter_type_t type = __atomic_load_n(&endpoint.type, __ATOMIC_ACQUIRE);
	return type && object && endpoint.is_a(object, type);
}

static GstElement *adapter_make(const char *factory, const char *name)
{
	int sink = text_equal(factory, "fakesink");
	int queue = text_equal(factory, "queue");
	if (!sink && !queue && !text_equal(factory, "filesrc") &&
	    !text_equal(factory, "appsrc") && !text_equal(factory, "qtdemux") &&
	    !text_equal(factory, "vpudec") && !text_equal(factory, "identity"))
		return NULL;
	if (!adapter_ready()) return NULL;
	void *object = endpoint.create(endpoint.type, "name", name, NULL);
	if (!object) return NULL;
	if (sink || queue) {
		void *pad = endpoint.pad_new("sink", 2 /* GST_PAD_SINK */);
		if (!pad || !kiki_gst_element_add_pad(object, pad)) {
			if (pad) kiki_gst_object_unref(pad);
			kiki_gst_object_unref(object);
			return NULL;
		}
	}
	return object;
}

static void *adapter_copy_path(void *data, void *unused)
{
	(void)unused;
	const char *path = data;
	if (!path) return NULL;
	size_t bytes = 1;
	while (path[bytes - 1]) ++bytes;
	char *copy = malloc(bytes);
	if (copy) memcpy(copy, path, bytes);
	return copy;
}

static void adapter_set(void *object, const char *property, va_list args)
{
	/* Walk the typed GstFileSrc / GstBaseSrc properties in a single
	 * g_object_set call. Never guess the width of an unknown argument. */
	while (property) {
		if (text_equal(property, "location")) {
			char *path = va_arg(args, char *);
			endpoint.set_data(object, "kiki-location", adapter_copy_path(path, NULL), free);
		} else if (text_equal(property, "name")) {
			(void)va_arg(args, char *);
		} else if (text_equal(property, "parent")) {
			(void)va_arg(args, void *);
		} else if (text_equal(property, "blocksize") || text_equal(property, "mmap-size")) {
			(void)va_arg(args, unsigned long);
		} else if (text_equal(property, "num-buffers") || text_equal(property, "typefind") ||
		           text_equal(property, "do-timestamp") || text_equal(property, "use-mmap") ||
		           text_equal(property, "touch") || text_equal(property, "is-live") ||
		           text_equal(property, "sync") || text_equal(property, "silent")) {
			(void)va_arg(args, int);
		} else {
			video_trace("direct-unknown-property", (uintptr_t)object, (uintptr_t)property, 0);
			return;
		}
		property = va_arg(args, const char *);
	}
}

static char *adapter_location(void *object)
{
	return endpoint.dup_data(object, "kiki-location", adapter_copy_path, NULL);
}

static const struct video_adapter direct_adapter = {
	adapter_make, adapter_owns, adapter_set, adapter_location
};

/* The ROM links the endpoints before opening a clip. The host consumes
 * the source directly. Leave unrelated elements on the native path. */
__attribute__((visibility("default")))
int gst_element_link(void *from, void *to)
{
	if (adapter_owns(from) && adapter_owns(to)) return 1;
	int (*link)(void *, void *) = dlsym((void *)(intptr_t)-1, "gst_element_link");
	return link ? link(from, to) : 0;
}

__attribute__((visibility("default")))
int gst_element_link_many(void *first, void *second, ...)
{
	va_list args;
	va_start(args, second);
	int ok = 1;
	while (second) {
		if (!gst_element_link(first, second)) { ok = 0; break; }
		first = second;
		second = va_arg(args, void *);
	}
	va_end(args);
	return ok;
}

__attribute__((visibility("default")))
int gst_app_src_end_of_stream(void *source)
{
	/* The complete input buffer was transferred by push_buffer. The
	 * delivery worker posts EOS only after the last frame is presented. */
	if (adapter_owns(source)) return 0;
	resolve_video_symbols();
	return kiki_gst_app_src_end_of_stream ? kiki_gst_app_src_end_of_stream(source) : -1;
}
