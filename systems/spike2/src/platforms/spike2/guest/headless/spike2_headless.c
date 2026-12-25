#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>

#include "video/kiki_video_protocol.h"
#include "platforms/spike2/guest/headless/spike2_video_buffer_flags.h"

/*
 * Spike 2's executable imports these Vivante fbdev helpers directly.  A
 * headless runtime still has to satisfy their ABI before the game can reach
 * hardware discovery.  The handles are deliberately opaque tagged values:
 * the game only passes them back through its EGL setup, and no host display is
 * created or accessed.
 */
#define KIKI_FBDEV_DISPLAY_TAG UINT32_C(0xfb000000)
#define KIKI_FBDEV_WINDOW_TAG UINT32_C(0x00010000)
/* The panel geometry reported to the guest. This is NOT the size the runtime
 * presents (spike2_gl_guest.c's KIKI_LCD_WIDTH/HEIGHT); it is the surface the
 * guest lays its own UI out in, which the GL bridge then stretches to the
 * presented LCD through the full-surface viewport substitution below.
 *
 * Radium picks its layout from a fixed four-entry panel table — index 0
 * 1920x1080, 1 1360x768, 2 1024x600, 3 800x480 — through a per-build selector
 * function. Every Spike 2 image checked returns the constant 1 (1360x768)
 * unconditionally: Deadpool LE 1.16.0 (selector 0x52b6a0), Godzilla LE 1.14.0
 * (0x5b7bc0), Munsters Pro 1.28.0 (0x4694b0) and King Kong LE 0.97.0
 * (0x68d840) are all `mov r0,#1; bx lr`.
 *
 * Radium builds its projection from the geometry reported here while its
 * widgets stay in that layout space, so the two have to agree: report anything
 * else and the UI is drawn at layout size inside a larger projection, i.e.
 * letterboxed into a corner. A title whose selector returns another index is
 * declared per profile (machine_primary_display_t): the runtime passes its
 * panel as KIKI_SPIKE2_PRIMARY_DISPLAY=<width>x<height> and display index 0
 * reports that instead, see kiki_spike2_primary_display below. James Bond
 * 007 60th Anniversary LE 1.11.0 is the first, with the table's 800x480
 * entry for its 7" playfield LCD. */
#define KIKI_FBDEV_PANEL_WIDTH 1360
#define KIKI_FBDEV_PANEL_HEIGHT 768
#define KIKI_EGL_DISPLAY ((void *)(uintptr_t)UINT32_C(0x65676c44))
#define KIKI_EGL_CONFIG ((void *)(uintptr_t)UINT32_C(0x65676c43))
#define KIKI_EGL_CONTEXT ((void *)(uintptr_t)UINT32_C(0x65676c58))
/* Surface handles carry the fbdev display index in their low byte so a swap
 * can tell the primary LCD window from a secondary one (see eglSwapBuffers). */
#define KIKI_EGL_SURFACE_BASE UINT32_C(0x65676c00)
#define KIKI_EGL_SUCCESS UINT32_C(0x3000)

typedef void (*kiki_proc_t)(void);
typedef struct GstElement GstElement;
typedef GstElement *(*kiki_gst_factory_make_t)(
	const char *factory_name, const char *element_name);

struct kiki_timespec {
	long seconds;
	long nanoseconds;
};

extern void *dlsym(void *handle, const char *name);
extern void *dlopen(const char *path, int flags);
extern int open(const char *path, int flags, ...);
extern int close(int descriptor);
extern int ioctl(int descriptor, unsigned long request, ...);
extern int fsync(int descriptor);
extern long write(int descriptor, const void *buffer, unsigned long length);
extern long read(int descriptor, void *buffer, unsigned long length);
extern int unlink(const char *path);
extern void *malloc(size_t bytes);
extern void free(void *memory);
extern void *memcpy(void *destination, const void *source, size_t bytes);
extern int memcmp(const void *left, const void *right, size_t bytes);
extern void *memset(void *destination, int value, size_t bytes);
extern int clock_gettime(int clock, struct kiki_timespec *value);
extern int nanosleep(
	const struct kiki_timespec *duration, struct kiki_timespec *remaining);
extern void kiki_gl_guest_present(void);
extern void kiki_gl_guest_present_secondary(int width, int height);
extern void kiki_gl_guest_bind_window(unsigned window);
extern char *getenv(const char *name);
extern int pthread_key_create(unsigned *key, void (*destructor)(void *))
	__attribute__((weak));
extern int pthread_setspecific(unsigned key, const void *value)
	__attribute__((weak));
extern void *pthread_getspecific(unsigned key) __attribute__((weak));

static int text_equal(const char *left, const char *right)
{
	if (!left || !right)
		return 0;
	while (*left && *left == *right) {
		left++;
		right++;
	}
	return *left == *right;
}

/* Pipeline trace on the game's stderr, enabled by KIKI_GST_TRACE in the
 * guest environment (the runtime sets it with KIKI_VIDEO_TIMING=1). One line
 * per state change, seek, event, frame push and query, in the form
 * "[gst-trace] <ms> <what> <a> <b> <c>". */
static int kiki_gst_trace_state = -1;
/* Retain lifecycle and failure evidence by default. Routine successful
 * queries and frame pushes require KIKI_GST_TRACE=1; =0 disables tracing. */
static int gst_trace_enabled(void)
{
	if (kiki_gst_trace_state < 0) {
		const char *value = getenv("KIKI_GST_TRACE");
		kiki_gst_trace_state = value && value[0] == '0' && value[1] == '\0'
			? 0 : value && value[0] == '1' && value[1] == '\0' ? 2 : 1;
	}
	return kiki_gst_trace_state;
}
static int gst_verbose_trace_enabled(void)
{
	return gst_trace_enabled() == 2;
}
/* KIKI_VIDEO_UNIT_RATE=1 is a diagnostic override that plays every clip at
 * rate 1.0. Default: honour the game's requested playback rate. */
static int kiki_unit_rate_state = -1;
static int unit_rate_enabled(void)
{
	if (kiki_unit_rate_state < 0) {
		const char *value = getenv("KIKI_VIDEO_UNIT_RATE");
		kiki_unit_rate_state = value && value[0] == '1' && value[1] == '\0';
	}
	return kiki_unit_rate_state;
}
static void trace_text(char *buffer, uint32_t capacity, uint32_t *length,
	const char *text)
{
	while (*text && *length + 1u < capacity)
		buffer[(*length)++] = *text++;
	buffer[*length] = '\0';
}
static void trace_num(char *buffer, uint32_t capacity, uint32_t *length,
	uint64_t value)
{
	char digits[24];
	uint32_t count = 0;
	do {
		digits[count++] = (char)('0' + value % 10u);
		value /= 10u;
	} while (value && count < sizeof(digits));
	while (count && *length + 1u < capacity)
		buffer[(*length)++] = digits[--count];
	buffer[*length] = '\0';
}
static void video_trace(const char *what, uint64_t a, uint64_t b, uint64_t c)
{
	if (!gst_trace_enabled())
		return;
	struct kiki_timespec now = { 0, 0 };
	(void)clock_gettime(1, &now);
	char line[160];
	uint32_t length = 0;
	line[0] = '\0';
	trace_text(line, sizeof(line), &length, "[gst-trace] ");
	trace_num(line, sizeof(line), &length,
		(uint64_t)now.seconds * 1000u + (uint64_t)now.nanoseconds / 1000000u);
	trace_text(line, sizeof(line), &length, " ");
	trace_text(line, sizeof(line), &length, what);
	trace_text(line, sizeof(line), &length, " ");
	trace_num(line, sizeof(line), &length, a);
	trace_text(line, sizeof(line), &length, " ");
	trace_num(line, sizeof(line), &length, b);
	trace_text(line, sizeof(line), &length, " ");
	trace_num(line, sizeof(line), &length, c);
	trace_text(line, sizeof(line), &length, "\n");
	(void)write(2, line, length);
}

/* Spike 2 checks the game/connectivity microSD through access(2) and then
 * launches hdparm to obtain its sector count. The in-process kernel has no
 * child-process model, so libc system() cannot run that helper. Synthesize the
 * one verified read-only query in the preloaded guest shim and leave every
 * other command on libc's existing failure path.
 *
 * The 62,533,296-sector geometry is the 32 GB-class card response used by the
 * retired reference emulator. It clears the shared >28,999,999-sector gate
 * without exposing a host device or accepting a guest-controlled redirect. */
static int write_spike2_microsd_geometry(void)
{
	static const char output[] =
		"/dev/mmcblk2:\n geometry = 30515/64/32, "
		"sectors = 62533296, start = 0\n";
	enum {
		KIKI_O_WRONLY = 1,
		KIKI_O_CREAT = 0100,
		KIKI_O_TRUNC = 01000,
	};
	int descriptor = open(
		"/tmp/xs", KIKI_O_WRONLY | KIKI_O_CREAT | KIKI_O_TRUNC, 0644);
	if (descriptor < 0)
		return -1;
	unsigned long total = 0;
	while (total < sizeof(output) - 1u) {
		long written = write(
			descriptor, output + total,
			(unsigned long)(sizeof(output) - 1u) - total);
		if (written <= 0)
			break;
			total += (unsigned long)written;
	}
	int flush_result = fsync(descriptor);
	int close_result = close(descriptor);
	return total == sizeof(output) - 1u && flush_result == 0 &&
	       close_result == 0 ? 0 : -1;
}

__attribute__((visibility("default")))
int system(const char *command)
{
	if (text_equal(
		    command,
		    "/sbin/hdparm -g /dev/mmcblk2 > /tmp/xs"))
		return write_spike2_microsd_geometry();
	if (text_equal(command, "/bin/rm /tmp/xs"))
		return unlink("/tmp/xs");
	int (*real_system)(const char *command) =
		(int (*)(const char *))dlsym((void *)(intptr_t)-1, "system");
	return real_system ? real_system(command) : -1;
}

/* GStreamer 0.10's 32-bit GstMiniObject occupies the first 16 bytes. */
#define KIKI_GST_MINI_OBJECT_FLAGS_OFFSET 0x08u
#define KIKI_GST_BUFFER_DATA(buffer) \
	(*(uint8_t **)((uint8_t *)(buffer) + 0x10u))
#define KIKI_GST_BUFFER_SIZE(buffer) \
	(*(uint32_t *)((uint8_t *)(buffer) + 0x14u))
#define KIKI_GST_BUFFER_TIMESTAMP(buffer) \
	(*(uint64_t *)((uint8_t *)(buffer) + 0x18u))
#define KIKI_GST_BUFFER_DURATION(buffer) \
	(*(uint64_t *)((uint8_t *)(buffer) + 0x20u))
#define KIKI_GST_BUFFER_MALLOC_DATA(buffer) \
	(*(uint8_t **)((uint8_t *)(buffer) + 0x40u))
#define KIKI_GST_BUFFER_FREE_FUNC(buffer) \
	(*(void (**)(void *))((uint8_t *)(buffer) + 0x44u))
/* GstEvent: GstMiniObject (16 bytes) then GstEventType at +0x10. */
#define KIKI_GST_EVENT_TYPE(event) \
	(*(uint32_t *)((uint8_t *)(event) + 0x10u))
#define KIKI_GST_EVENT_FLUSH_START UINT32_C(19)
#define KIKI_GST_EVENT_FLUSH_STOP UINT32_C(39)
#define KIKI_GST_EVENT_EOS UINT32_C(86)
/* GstQuery: GstMiniObject (16 bytes) then GstQueryType at +0x10. */
#define KIKI_GST_QUERY_TYPE(query) \
	(*(uint32_t *)((uint8_t *)(query) + 0x10u))
#define KIKI_GST_QUERY_POSITION UINT32_C(1)
#define KIKI_GST_QUERY_DURATION UINT32_C(2)
#define KIKI_GST_QUERY_SEEKING UINT32_C(6)
#define KIKI_GST_QUERY_CONVERT UINT32_C(8)
#define KIKI_GST_QUERY_FORMATS UINT32_C(9)
/* GstState and the seek constants the substitute forwards. */
#define KIKI_GST_STATE_NULL 1
#define KIKI_GST_STATE_READY 2
#define KIKI_GST_STATE_PAUSED 3
#define KIKI_GST_FORMAT_TIME 3
#define KIKI_GST_SEEK_FLAG_FLUSH 1
/* GStreamer 0.10 GstSeekType: NONE 0, CUR 1, SET 2, END 3. The game's own
 * position seeks carry start_type 2. The 1.0 numbering (SET 1) made every
 * forwarded seek relative to the demuxer's current position, so a clip the
 * game keeps in step with its song (Metallica concert footage) ran away
 * keyframe by keyframe and never rendered a frame inside its segment. */
#define KIKI_GST_SEEK_TYPE_NONE 0
#define KIKI_GST_SEEK_TYPE_SET 2
#define KIKI_GST_APP_STREAM_TYPE_SEEKABLE 1
#define KIKI_GST_CLOCK_TIME_NONE UINT64_MAX
#define KIKI_VIDEO_PAD_CAPACITY 16u
/* This route only bridges the packet probe to the later texture-map callback;
 * stream affinity becomes the durable key after that callback. Keep enough
 * outstanding packets for several seconds of multi-stream queueing. */
#define KIKI_VIDEO_TOKEN_ROUTE_CAPACITY 256u
#define KIKI_VPUDEC_SUBSTITUTE_CAPACITY 16u
/* Decoded frames the host may hold ahead of the game. The packet probe
 * holds the demuxer's thread while the host reports this many decoded frames
 * of the stream waiting in its store, or this many of its packets still
 * queued for the decoder (ACQUIRE responses carry both counts; the packet
 * producer refreshes them with PEEK while it is held back). Counting packets
 * without a frame back instead — the first design — deadlocked Batman 66's
 * backbox clip: Media Foundation keeps 19 of its packets before the first
 * frame, so no frame came out and no packet went in, and the game's dispatch
 * watchdog ended the process. The store counts are also what keeps several
 * parked pipelines (Batman's TV pool) from crowding a playing stream's frames
 * out of the shared host store. */
#define KIKI_VIDEO_STORE_AHEAD_MAX 8u
#define KIKI_VIDEO_QUEUE_AHEAD_MAX 16u
/* Frames the game side holds at once, per substitute: appsrc's queue, the
 * sink's current frame and the frame the game keeps mapped. The host sentinel
 * table has 64 entries, so this also keeps every live proxy resolvable with
 * up to eight substitutes alive (Batman 66 parks a pool of four prerolled
 * backbox pipelines beside the playing one; a cap shared across substitutes
 * let the parked ones pin every slot and froze the playing clip). This also
 * bounds the compatibility worker's speculative proxy queue. */
#define KIKI_VIDEO_LIVE_SENTINEL_MAX 6u
#define KIKI_VIDEO_LIVE_SENTINEL_CAPACITY 64u
/* appsrc's own byte limit only raises enough-data; it never blocks. */
#define KIKI_VIDEO_PROXY_QUEUE_FRAMES 4u
#define KIKI_VIDEO_DEFAULT_FRAME_NS UINT64_C(33366667)

typedef void *(*kiki_gst_get_pad_t)(void *element, const char *name);
typedef unsigned long (*kiki_gst_add_probe_t)(
	void *pad, void *callback, void *user);
typedef void (*kiki_gst_unref_t)(void *object);
typedef void *(*kiki_gst_get_caps_t)(void *object);
typedef void *(*kiki_gst_caps_structure_t)(void *caps, unsigned index);
typedef const void *(*kiki_gst_structure_value_t)(
	void *structure, const char *name);
typedef void *(*kiki_gst_value_mini_object_t)(const void *value);
typedef void (*kiki_g_object_set_valist_t)(
	void *object, const char *first_property_name, va_list arguments);
typedef void (*kiki_g_object_weak_notify_t)(void *data, void *object);
typedef void (*kiki_g_object_weak_ref_t)(
	void *object, kiki_g_object_weak_notify_t notify, void *data);
typedef void *(*kiki_gst_plugin_load_file_t)(
	const char *filename, void **error);
typedef void *(*kiki_gst_bin_new_t)(const char *name);
typedef int (*kiki_gst_bin_add_t)(void *bin, void *element);
typedef void *(*kiki_gst_ghost_pad_new_t)(const char *name, void *target);
typedef int (*kiki_gst_element_add_pad_t)(void *element, void *pad);
typedef void *(*kiki_gst_buffer_new_t)(void);
typedef int (*kiki_gst_app_src_push_buffer_t)(void *appsrc, void *buffer);
typedef int (*kiki_gst_app_src_end_of_stream_t)(void *appsrc);
typedef void *(*kiki_gst_caps_from_string_t)(const char *text);
typedef void (*kiki_gst_buffer_set_caps_t)(void *buffer, void *caps);
typedef int (*kiki_gst_pad_query_t)(void *pad, void *query);
typedef void (*kiki_gst_pad_set_query_function_t)(void *pad, void *function);
typedef int (*kiki_gst_element_seek_t)(
	void *element, double rate, int format, int flags,
	int start_type, int64_t start, int stop_type, int64_t stop);
typedef int (*kiki_gst_object_has_ancestor_t)(void *object, void *ancestor);
typedef unsigned long (*kiki_g_signal_connect_data_t)(
	void *instance, const char *detailed_signal, void *handler,
	void *data, void *destroy, int flags);
typedef int (*kiki_gst_element_set_state_t)(void *element, int state);
typedef int (*kiki_pthread_create_t)(
	unsigned long *thread, const void *attributes,
	void *(*start)(void *), void *argument);
typedef int (*kiki_pthread_detach_t)(unsigned long thread);

struct kiki_video_pad {
	void *pad;
	uint8_t *extradata;
	uint32_t extradata_bytes;
};

struct kiki_video_token_route {
	uint32_t token;
	uint32_t stream_cookie;
};

/* One hardware-decoder substitute: the game's vpudec element replaced by a
 * bin that forwards encoded packets to the host decoder and pushes one proxy
 * buffer per decoded frame, in presentation order, at the frame's timestamp.
 * The game's own fakesink paces those proxies exactly as it paced the real
 * decoder's frames; the host clock plays no part in choosing a frame. */
struct kiki_video_decoder {
	void *bin;
	void *identity;
	void *appsrc;
	void *identity_sink_pad;
	void *appsrc_src_pad;
	void *source_ghost_pad;
	int chained;
	uint8_t *pending_config;
	uint32_t pending_config_bytes;
	uint32_t stream_cookie;
	volatile int running;
	volatile int flushing;
	volatile int pending_reset;
	volatile int stopped;
	volatile int eos_pending;
	volatile int eos_sent;
	volatile int delivery_flushing;
	volatile uint32_t packets_sent;
	volatile uint32_t frames_acquired;
	/* Host-reported backlog of this stream (see KIKI_VIDEO_STORE_AHEAD_MAX). */
	volatile uint32_t store_pending;
	volatile uint32_t queue_pending;
	uint32_t caps_width;
	uint32_t caps_height;
	void *caps;
	uint64_t last_pts;
	uint64_t frame_duration;
	int have_last_pts;
	volatile int references;
};

static kiki_gst_factory_make_t kiki_real_gst_factory_make;
static kiki_gst_get_pad_t kiki_gst_element_get_static_pad;
static kiki_gst_add_probe_t kiki_gst_pad_add_buffer_probe;
static kiki_gst_add_probe_t kiki_gst_pad_add_event_probe;
static kiki_gst_unref_t kiki_gst_object_unref;
static kiki_gst_get_caps_t kiki_gst_pad_get_negotiated_caps;
static kiki_gst_get_caps_t kiki_gst_buffer_get_caps;
static kiki_gst_caps_structure_t kiki_gst_caps_get_structure;
static kiki_gst_structure_value_t kiki_gst_structure_get_value;
static kiki_gst_value_mini_object_t kiki_gst_value_get_mini_object;
static kiki_gst_unref_t kiki_gst_caps_unref;
static kiki_g_object_set_valist_t kiki_g_object_set_valist;
static kiki_g_object_weak_ref_t kiki_g_object_weak_ref;
static kiki_gst_plugin_load_file_t kiki_gst_plugin_load_file;
static kiki_gst_bin_new_t kiki_gst_bin_new;
static kiki_gst_bin_add_t kiki_gst_bin_add;
static kiki_gst_ghost_pad_new_t kiki_gst_ghost_pad_new;
static kiki_gst_element_add_pad_t kiki_gst_element_add_pad;
static kiki_gst_buffer_new_t kiki_gst_buffer_new;
static kiki_gst_unref_t kiki_gst_mini_object_unref;
static kiki_gst_app_src_push_buffer_t kiki_gst_app_src_push_buffer;
static kiki_gst_app_src_end_of_stream_t kiki_gst_app_src_end_of_stream;
static kiki_gst_caps_from_string_t kiki_gst_caps_from_string;
static kiki_gst_buffer_set_caps_t kiki_gst_buffer_set_caps;
static kiki_gst_pad_query_t kiki_gst_pad_query;
static kiki_gst_pad_query_t kiki_gst_pad_peer_query;
static kiki_gst_pad_set_query_function_t kiki_gst_pad_set_query_function;
static kiki_gst_element_seek_t kiki_real_gst_element_seek;
static kiki_gst_object_has_ancestor_t kiki_gst_object_has_ancestor;
static kiki_g_signal_connect_data_t kiki_g_signal_connect_data;
static kiki_gst_element_set_state_t kiki_real_gst_element_set_state;
static kiki_pthread_create_t kiki_pthread_create;
static kiki_pthread_detach_t kiki_pthread_detach;
static volatile int kiki_video_symbols_lock;
static volatile int kiki_video_symbols_resolved;
static volatile int kiki_video_plugins_lock;
static volatile int kiki_video_plugins_loaded;
static struct kiki_video_pad kiki_video_pads[KIKI_VIDEO_PAD_CAPACITY];
static uint32_t kiki_video_pad_next;
static struct kiki_video_token_route
	kiki_video_token_routes[KIKI_VIDEO_TOKEN_ROUTE_CAPACITY];
static uint32_t kiki_video_token_route_next;
static void *kiki_vpudec_substitutes[KIKI_VPUDEC_SUBSTITUTE_CAPACITY];
static struct kiki_video_decoder
	*kiki_video_decoders[KIKI_VPUDEC_SUBSTITUTE_CAPACITY];
static uint32_t kiki_vpudec_substitute_next;
static uint32_t kiki_video_live_sentinels[KIKI_VIDEO_LIVE_SENTINEL_CAPACITY];
static const void *kiki_video_live_owners[KIKI_VIDEO_LIVE_SENTINEL_CAPACITY];
static volatile uint32_t kiki_video_live_sentinel_count;
static volatile int kiki_video_pad_lock;
static void decoder_release(struct kiki_video_decoder *decoder);

static void video_lock(void)
{
	while (__sync_lock_test_and_set(&kiki_video_pad_lock, 1)) { }
}

static void video_unlock(void)
{
	__sync_lock_release(&kiki_video_pad_lock);
}

static void video_sleep_ms(unsigned milliseconds)
{
	struct kiki_timespec duration = {
		(long)(milliseconds / 1000u),
		(long)(milliseconds % 1000u) * 1000000L,
	};
	(void)nanosleep(&duration, (struct kiki_timespec *)0);
}

static void remember_video_token(uint32_t token, uint32_t stream_cookie)
{
	if (!token || !stream_cookie)
		return;
	video_lock();
	kiki_video_token_routes[kiki_video_token_route_next] =
		(struct kiki_video_token_route){ token, stream_cookie };
	kiki_video_token_route_next =
		(kiki_video_token_route_next + 1u) % KIKI_VIDEO_TOKEN_ROUTE_CAPACITY;
	video_unlock();
}

__attribute__((visibility("default")))
uint32_t kiki_video_stream_cookie_for_token(uint32_t token)
{
	uint32_t stream_cookie = 0;
	if (!token)
		return 0;
	video_lock();
	for (uint32_t offset = 0; offset < KIKI_VIDEO_TOKEN_ROUTE_CAPACITY;
	     offset++) {
		uint32_t index =
			(kiki_video_token_route_next + KIKI_VIDEO_TOKEN_ROUTE_CAPACITY -
			 1u - offset) % KIKI_VIDEO_TOKEN_ROUTE_CAPACITY;
		if (kiki_video_token_routes[index].token == token) {
			stream_cookie =
				kiki_video_token_routes[index].stream_cookie;
			break;
		}
	}
	video_unlock();
	return stream_cookie;
}

/* Sentinels the host issued for proxy frames the game still holds. The GL
 * shim asks before mapping a texture so a sentinel resolves to its exact
 * frame and never to a stream's newest frame. */
static void live_sentinel_note(uint32_t sentinel, int live, const void *owner)
{
	video_lock();
	for (uint32_t index = 0; index < KIKI_VIDEO_LIVE_SENTINEL_CAPACITY;
	     index++) {
		if (kiki_video_live_sentinels[index] == sentinel) {
			if (!live) {
				kiki_video_live_sentinels[index] = 0;
				kiki_video_live_owners[index] = (const void *)0;
				if (kiki_video_live_sentinel_count)
					kiki_video_live_sentinel_count--;
			}
			video_unlock();
			return;
		}
	}
	if (live) {
		for (uint32_t index = 0;
		     index < KIKI_VIDEO_LIVE_SENTINEL_CAPACITY; index++) {
			if (!kiki_video_live_sentinels[index]) {
				kiki_video_live_sentinels[index] = sentinel;
				kiki_video_live_owners[index] = owner;
				kiki_video_live_sentinel_count++;
				break;
			}
		}
	}
	video_unlock();
}

/* Live proxies of one substitute. */
static uint32_t live_sentinels_of(const void *owner)
{
	uint32_t count = 0;
	video_lock();
	for (uint32_t index = 0; index < KIKI_VIDEO_LIVE_SENTINEL_CAPACITY;
	     index++)
		if (kiki_video_live_sentinels[index] &&
		    kiki_video_live_owners[index] == owner)
			count++;
	video_unlock();
	return count;
}

__attribute__((visibility("default")))
uint32_t kiki_video_token_is_frame_sentinel(uint32_t token)
{
	uint32_t live = 0;
	if (!token)
		return 0;
	video_lock();
	for (uint32_t index = 0; index < KIKI_VIDEO_LIVE_SENTINEL_CAPACITY;
	     index++) {
		if (kiki_video_live_sentinels[index] == token) {
			live = 1;
			break;
		}
	}
	video_unlock();
	return live;
}

static int video_buffer_is_discontinuous(const void *buffer)
{
	uint32_t flags = 0;
	if (buffer)
		memcpy(&flags, (const uint8_t *)buffer +
			KIKI_GST_MINI_OBJECT_FLAGS_OFFSET, sizeof(flags));
	return kiki_spike2_video_buffer_is_discontinuous(flags);
}

static int vpudec_substitute_property(const char *property_name)
{
	return text_equal(property_name, "output-format") ||
		text_equal(property_name, "frame-plus");
}

static int vpudec_substitute_is_tracked(void *object)
{
	int tracked = 0;
	video_lock();
	for (uint32_t index = 0; index < KIKI_VPUDEC_SUBSTITUTE_CAPACITY;
	     index++) {
		if (kiki_vpudec_substitutes[index] == object) {
			tracked = 1;
			break;
		}
	}
	video_unlock();
	return tracked;
}

static void vpudec_substitute_finalized(void *data, void *object)
{
	struct kiki_video_decoder *decoder = data;
	video_lock();
	for (uint32_t index = 0; index < KIKI_VPUDEC_SUBSTITUTE_CAPACITY;
	     index++) {
		if (kiki_vpudec_substitutes[index] == object) {
			kiki_vpudec_substitutes[index] = (void *)0;
			if (kiki_video_decoders[index]) {
				kiki_video_decoders[index]->running = 0;
				kiki_video_decoders[index]->stopped = 1;
				kiki_video_decoders[index] =
					(struct kiki_video_decoder *)0;
			}
		}
	}
	video_unlock();
	if (decoder) {
		decoder->running = 0;
		decoder->stopped = 1;
		decoder_release(decoder);
	}
}

static void track_vpudec_substitute(
	void *object, struct kiki_video_decoder *decoder)
{
	if (!object || !kiki_g_object_weak_ref)
		return;
	video_lock();
	for (uint32_t index = 0; index < KIKI_VPUDEC_SUBSTITUTE_CAPACITY;
	     index++) {
		if (!kiki_vpudec_substitutes[index] ||
		    kiki_vpudec_substitutes[index] == object) {
			kiki_vpudec_substitutes[index] = object;
			kiki_video_decoders[index] = decoder;
			video_unlock();
			kiki_g_object_weak_ref(
				object, vpudec_substitute_finalized, decoder);
			return;
		}
	}
	uint32_t slot = kiki_vpudec_substitute_next++ %
		KIKI_VPUDEC_SUBSTITUTE_CAPACITY;
	if (kiki_video_decoders[slot]) {
		kiki_video_decoders[slot]->running = 0;
		kiki_video_decoders[slot]->stopped = 1;
	}
	kiki_vpudec_substitutes[slot] = object;
	kiki_video_decoders[slot] = decoder;
	video_unlock();
	kiki_g_object_weak_ref(object, vpudec_substitute_finalized, decoder);
}

static void resolve_video_symbols(void)
{
	if (__atomic_load_n(
	        &kiki_video_symbols_resolved, __ATOMIC_ACQUIRE))
		return;
	while (__sync_lock_test_and_set(&kiki_video_symbols_lock, 1)) { }
	if (kiki_video_symbols_resolved) {
		__sync_lock_release(&kiki_video_symbols_lock);
		return;
	}
	void *next = (void *)(intptr_t)-1;
#define KIKI_RESOLVE(variable, type, name) \
	do { \
		if (!(variable)) \
			(variable) = (type)dlsym(next, name); \
	} while (0)
	KIKI_RESOLVE(kiki_real_gst_factory_make, kiki_gst_factory_make_t,
		"gst_element_factory_make");
	KIKI_RESOLVE(kiki_gst_element_get_static_pad, kiki_gst_get_pad_t,
		"gst_element_get_static_pad");
	KIKI_RESOLVE(kiki_gst_pad_add_buffer_probe, kiki_gst_add_probe_t,
		"gst_pad_add_buffer_probe");
	KIKI_RESOLVE(kiki_gst_pad_add_event_probe, kiki_gst_add_probe_t,
		"gst_pad_add_event_probe");
	KIKI_RESOLVE(kiki_gst_object_unref, kiki_gst_unref_t,
		"gst_object_unref");
	KIKI_RESOLVE(kiki_gst_pad_get_negotiated_caps, kiki_gst_get_caps_t,
		"gst_pad_get_negotiated_caps");
	KIKI_RESOLVE(kiki_gst_buffer_get_caps, kiki_gst_get_caps_t,
		"gst_buffer_get_caps");
	KIKI_RESOLVE(kiki_gst_caps_get_structure, kiki_gst_caps_structure_t,
		"gst_caps_get_structure");
	KIKI_RESOLVE(kiki_gst_structure_get_value, kiki_gst_structure_value_t,
		"gst_structure_get_value");
	KIKI_RESOLVE(kiki_gst_value_get_mini_object,
		kiki_gst_value_mini_object_t, "gst_value_get_mini_object");
	KIKI_RESOLVE(kiki_gst_caps_unref, kiki_gst_unref_t, "gst_caps_unref");
	KIKI_RESOLVE(kiki_g_object_set_valist, kiki_g_object_set_valist_t,
		"g_object_set_valist");
	KIKI_RESOLVE(kiki_g_object_weak_ref, kiki_g_object_weak_ref_t,
		"g_object_weak_ref");
	KIKI_RESOLVE(kiki_gst_plugin_load_file, kiki_gst_plugin_load_file_t,
		"gst_plugin_load_file");
	KIKI_RESOLVE(kiki_gst_bin_new, kiki_gst_bin_new_t, "gst_bin_new");
	KIKI_RESOLVE(kiki_gst_bin_add, kiki_gst_bin_add_t, "gst_bin_add");
	KIKI_RESOLVE(kiki_gst_ghost_pad_new, kiki_gst_ghost_pad_new_t,
		"gst_ghost_pad_new");
	KIKI_RESOLVE(kiki_gst_element_add_pad, kiki_gst_element_add_pad_t,
		"gst_element_add_pad");
	KIKI_RESOLVE(kiki_gst_buffer_new, kiki_gst_buffer_new_t,
		"gst_buffer_new");
	KIKI_RESOLVE(kiki_gst_mini_object_unref, kiki_gst_unref_t,
		"gst_mini_object_unref");
	KIKI_RESOLVE(kiki_gst_app_src_push_buffer,
		kiki_gst_app_src_push_buffer_t, "gst_app_src_push_buffer");
	KIKI_RESOLVE(kiki_gst_app_src_end_of_stream,
		kiki_gst_app_src_end_of_stream_t, "gst_app_src_end_of_stream");
	KIKI_RESOLVE(kiki_gst_caps_from_string, kiki_gst_caps_from_string_t,
		"gst_caps_from_string");
	KIKI_RESOLVE(kiki_gst_buffer_set_caps, kiki_gst_buffer_set_caps_t,
		"gst_buffer_set_caps");
	KIKI_RESOLVE(kiki_gst_pad_query, kiki_gst_pad_query_t, "gst_pad_query");
	KIKI_RESOLVE(kiki_gst_pad_peer_query, kiki_gst_pad_query_t,
		"gst_pad_peer_query");
	KIKI_RESOLVE(kiki_gst_pad_set_query_function,
		kiki_gst_pad_set_query_function_t, "gst_pad_set_query_function");
	KIKI_RESOLVE(kiki_real_gst_element_seek, kiki_gst_element_seek_t,
		"gst_element_seek");
	KIKI_RESOLVE(kiki_gst_object_has_ancestor,
		kiki_gst_object_has_ancestor_t, "gst_object_has_ancestor");
	KIKI_RESOLVE(kiki_g_signal_connect_data, kiki_g_signal_connect_data_t,
		"g_signal_connect_data");
	KIKI_RESOLVE(kiki_real_gst_element_set_state,
		kiki_gst_element_set_state_t, "gst_element_set_state");
	KIKI_RESOLVE(kiki_pthread_create, kiki_pthread_create_t,
		"pthread_create");
	KIKI_RESOLVE(kiki_pthread_detach, kiki_pthread_detach_t,
		"pthread_detach");
	/* The game links libgstapp directly; a process that only reaches it
	 * through the app plugin (RTLD_LOCAL) needs the library opened by name. */
	if (!kiki_gst_app_src_push_buffer || !kiki_gst_app_src_end_of_stream) {
		void *gstapp = dlopen("libgstapp-0.10.so.0", 0x102 /* RTLD_NOW|RTLD_GLOBAL */);
		if (gstapp) {
			if (!kiki_gst_app_src_push_buffer)
				kiki_gst_app_src_push_buffer =
					(kiki_gst_app_src_push_buffer_t)dlsym(
						gstapp, "gst_app_src_push_buffer");
			if (!kiki_gst_app_src_end_of_stream)
				kiki_gst_app_src_end_of_stream =
					(kiki_gst_app_src_end_of_stream_t)dlsym(
						gstapp, "gst_app_src_end_of_stream");
		}
	}
#undef KIKI_RESOLVE
	__atomic_store_n(
		&kiki_video_symbols_resolved, 1, __ATOMIC_RELEASE);
	__sync_lock_release(&kiki_video_symbols_lock);
}

static const char *const kiki_video_plugin_paths[] = {
	"/usr/lib/gstreamer-0.10/libgstcoreelements.so",
	"/usr/lib/gstreamer-0.10/libgstisomp4.so",
	"/usr/lib/gstreamer-0.10/libgstapp.so",
	"/usr/lib/arm-linux-gnueabihf/gstreamer-0.10/libgstcoreelements.so",
	"/usr/lib/arm-linux-gnueabihf/gstreamer-0.10/libgstisomp4.so",
	"/usr/lib/arm-linux-gnueabihf/gstreamer-0.10/libgstapp.so",
};

/*
 * Once vpudec is substituted the pipeline needs exactly three plugins: isomp4
 * for qtdemux, coreelements for queue/identity/fakesink, and app for the
 * substitute's appsrc. GST_PLUGIN_PATH stays pinned to a directory holding
 * only those, because the guest kernel has no fork, so GST_REGISTRY_FORK=no
 * makes any wider scan run every plugin_init inside the game process. A
 * factory SD card carries no such directory, so load the three by name from
 * the paths a card does have; a missing file simply returns NULL.
 */
static void load_video_plugins(void)
{
	if (__atomic_load_n(&kiki_video_plugins_loaded, __ATOMIC_ACQUIRE))
		return;
	while (__sync_lock_test_and_set(&kiki_video_plugins_lock, 1)) { }
	if (!kiki_video_plugins_loaded) {
		if (kiki_gst_plugin_load_file)
			for (size_t index = 0;
			     index < sizeof(kiki_video_plugin_paths) /
				     sizeof(kiki_video_plugin_paths[0]);
			     index++)
				(void)kiki_gst_plugin_load_file(
					kiki_video_plugin_paths[index],
					(void **)0);
		__atomic_store_n(
			&kiki_video_plugins_loaded, 1, __ATOMIC_RELEASE);
	}
	__sync_lock_release(&kiki_video_plugins_lock);
}

/* The adapter affects only object construction and plugin properties.
 * Omitting its include restores the plugin-backed direct path. */
struct video_adapter {
	GstElement *(*make)(const char *factory, const char *name);
	int (*owns)(void *object);
	void (*set)(void *object, const char *property, va_list args);
	char *(*location)(void *object);
};
#if __has_include("platforms/spike2/guest/headless/spike2_video_adapter.inc")
#include "platforms/spike2/guest/headless/spike2_video_adapter.inc"
#else
static const struct video_adapter direct_adapter = {0};
#endif

/*
 * The game configures the hardware decoder immediately after constructing it.
 * Its replacement is a bin, so only the two VPU-only properties are
 * meaningless.  Track the exact substituted object and swallow those calls;
 * every property write to every other object still follows GObject's real
 * varargs implementation unchanged.
 */
__attribute__((visibility("default")))
void g_object_set(void *object, const char *first_property_name, ...)
{
	resolve_video_symbols();
	if (vpudec_substitute_property(first_property_name) &&
	    vpudec_substitute_is_tracked(object))
		return;
	va_list arguments;
	va_start(arguments, first_property_name);
	if (direct_adapter.owns && direct_adapter.owns(object))
		direct_adapter.set(object, first_property_name, arguments);
	else if (kiki_g_object_set_valist)
		kiki_g_object_set_valist(object, first_property_name, arguments);
	va_end(arguments);
}

#include "platforms/spike2/guest/headless/spike2_video_transport.inc"

static int send_video_reset(uint32_t stream_cookie)
{
	kiki_video_reset_payload_t request = { stream_cookie };
	return exchange_video_message(
		KIKI_VIDEO_OP_RESET, &request, sizeof(request), (void *)0, 0);
}

static void send_video_drain(uint32_t stream_cookie)
{
	kiki_video_packet_payload_t packet = {
		stream_cookie, 0, 0, KIKI_VIDEO_PACKET_FLAG_NULL, 0,
	};
	for (int attempts = 0; attempts < 200; attempts++) {
		if (send_video_message(
		        KIKI_VIDEO_OP_PACKET, &packet, sizeof(packet),
		        (void *)0, 0) == 0)
			return;
		video_sleep_ms(1);
	}
}

static void release_video_sentinel(uint32_t sentinel)
{
	kiki_video_release_payload_t request = { sentinel };
	live_sentinel_note(sentinel, 0, (const void *)0);
	(void)exchange_video_message(
		KIKI_VIDEO_OP_RELEASE_FRAME, &request, sizeof(request),
		(void *)0, 0);
}

/* GstBuffer free_func: the game dropped its last reference to a proxy frame. */
static void proxy_frame_released(void *malloc_data)
{
	uint32_t sentinel = (uint32_t)(uintptr_t)malloc_data;
	if (sentinel)
		release_video_sentinel(sentinel);
}

/* Borrow codec_data while its caps reference is held. Most packets repeat
 * exactly the same configuration; copying it before comparing allocates on
 * every packet even though only configuration changes need owned storage. */
#ifdef KIKI_VIDEO_TEST_COUNTERS
static unsigned video_config_inspections;
__attribute__((visibility("default")))
unsigned kiki_video_test_config_inspections(void)
{
	return __atomic_load_n(&video_config_inspections, __ATOMIC_RELAXED);
}
#endif

static uint8_t *video_caps_extradata(void *caps, uint32_t *byte_count)
{
#ifdef KIKI_VIDEO_TEST_COUNTERS
	__atomic_add_fetch(&video_config_inspections, 1u, __ATOMIC_RELAXED);
#endif
	*byte_count = 0;
	if (!caps || !kiki_gst_caps_get_structure || !kiki_gst_structure_get_value ||
	    !kiki_gst_value_get_mini_object)
		return (uint8_t *)0;
	uint8_t *data = (uint8_t *)0;
	void *structure = kiki_gst_caps_get_structure(caps, 0);
	const void *value = structure
		? kiki_gst_structure_get_value(structure, "codec_data") : (void *)0;
	void *codec_buffer = value
		? kiki_gst_value_get_mini_object(value) : (void *)0;
	if (codec_buffer) {
		uint8_t *source = KIKI_GST_BUFFER_DATA(codec_buffer);
		uint32_t bytes = KIKI_GST_BUFFER_SIZE(codec_buffer);
		if (source && bytes && bytes <= KIKI_VIDEO_MAX_EXTRADATA_BYTES) {
			data = source;
			*byte_count = bytes;
		}
	}
	return data;
}

static uint8_t *video_extradata(void *pad, void *buffer, uint32_t *byte_count,
	void **caps_owner)
{
	void *caps = kiki_gst_pad_get_negotiated_caps && pad
		? kiki_gst_pad_get_negotiated_caps(pad) : (void *)0;
	if (!caps && kiki_gst_buffer_get_caps && buffer)
		caps = kiki_gst_buffer_get_caps(buffer);
	*caps_owner = caps;
	return video_caps_extradata(caps, byte_count);
}

static struct kiki_video_pad *video_pad_locked(void *pad)
{
	for (uint32_t index = 0; index < KIKI_VIDEO_PAD_CAPACITY; index++)
		if (kiki_video_pads[index].pad == pad)
			return &kiki_video_pads[index];
	for (uint32_t index = 0; index < KIKI_VIDEO_PAD_CAPACITY; index++)
		if (!kiki_video_pads[index].pad) {
			kiki_video_pads[index].pad = pad;
			return &kiki_video_pads[index];
		}
	struct kiki_video_pad *slot =
		&kiki_video_pads[kiki_video_pad_next++ % KIKI_VIDEO_PAD_CAPACITY];
	free(slot->extradata);
	*slot = (struct kiki_video_pad){ .pad = pad };
	return slot;
}

static struct kiki_video_decoder *decoder_for_pad(void *pad)
{
	struct kiki_video_decoder *found = (struct kiki_video_decoder *)0;
	video_lock();
	for (uint32_t index = 0; index < KIKI_VPUDEC_SUBSTITUTE_CAPACITY;
	     index++) {
		struct kiki_video_decoder *decoder = kiki_video_decoders[index];
		if (decoder && decoder->identity_sink_pad == pad) {
			found = decoder;
			break;
		}
	}
	video_unlock();
	return found;
}

/* Encoded packets reach this probe on the queue's streaming thread, before
 * the inner packet sink. The host decodes ahead; the probe only holds the
 * stream back while too many packets have no decoded frame yet. */
static int video_process_buffer(
	struct kiki_video_decoder *decoder, void *pad, void *buffer,
	kiki_video_acquire_response_t *response)
{
	if (!pad || !buffer)
		return 1;
	resolve_video_symbols();
	uint32_t extradata_bytes = 0;
	void *caps_owner = (void *)0;
	/* Direct pads configure at negotiation, not once per encoded packet. */
	uint8_t *extradata = decoder && decoder->chained ? (uint8_t *)0 :
		video_extradata(pad, buffer, &extradata_bytes, &caps_owner);
	uint8_t *data = KIKI_GST_BUFFER_DATA(buffer);
	uint32_t encoded_bytes = KIKI_GST_BUFFER_SIZE(buffer);
	uint64_t timestamp = KIKI_GST_BUFFER_TIMESTAMP(buffer);
	uint32_t stream_cookie = (uint32_t)(uintptr_t)pad;
	int configure = 0;
	int reset = video_buffer_is_discontinuous(buffer);
	uint8_t *configuration_copy = (uint8_t *)0;
	uint32_t configuration_bytes = 0;
	struct kiki_video_pad *state = (void *)0;
	if (extradata && extradata_bytes) {
		video_lock();
		state = video_pad_locked(pad);
		if (state->extradata_bytes != extradata_bytes || !state->extradata ||
		    memcmp(state->extradata, extradata, extradata_bytes) != 0) {
			configuration_copy = (uint8_t *)malloc(extradata_bytes);
			uint8_t *retained = (uint8_t *)malloc(extradata_bytes);
			if (configuration_copy && retained) {
				memcpy(configuration_copy, extradata, extradata_bytes);
				memcpy(retained, extradata, extradata_bytes);
				free(state->extradata);
				state->extradata = retained;
				state->extradata_bytes = extradata_bytes;
				configure = 1;
				configuration_bytes = extradata_bytes;
			} else {
				free(configuration_copy);
				free(retained);
				configuration_copy = (void *)0;
			}
		}
		video_unlock();
	}
	/* Encoded H.264 buffers arrive in decode order, so B-frame presentation
	 * timestamps legitimately move backwards within a continuous stream.
	 * GstBuffer's DISCONT flag is the pipeline's authoritative boundary;
	 * inferring one from PTS order repeatedly flushed the decoder after an
	 * opening IDR and froze the remainder of the clip. */
	if (caps_owner && kiki_gst_caps_unref)
		kiki_gst_caps_unref(caps_owner);
	if (decoder && !decoder->running) {
		/* The game is taking the pipeline to READY: whatever the demuxer
		 * still pushes belongs to the clip being torn down. The host must
		 * not decode it into frames the next clip could inherit. */
		free(configuration_copy);
		return 0;
	}
	if (decoder && (reset || decoder->pending_reset)) {
		/* A new clip or a rewind on this stream: the first packet after
		 * a state change or a flush, DISCONT or not. The host reset is
		 * synchronous, so delivery cannot acquire a stale frame after
		 * this point; it drops whatever it acquired before it. */
		reset = 1;
		video_trace("discont", (uint64_t)(uintptr_t)decoder->bin, timestamp / 1000000u, 0);
		decoder->pending_reset = 1;
		int reset_result = send_video_reset(stream_cookie);
		if (reset_result != 0 && response) {
			free(configuration_copy);
			return -1;
		}
		decoder->packets_sent = 0;
		decoder->frames_acquired = 0;
		decoder->store_pending = 0;
		decoder->queue_pending = 0;
		decoder->eos_pending = 0;
		decoder->eos_sent = 0;
		decoder->have_last_pts = 0;
		decoder->frame_duration = 0;
		decoder->pending_reset = 0;
		reset = 0;
	}
	if (decoder && !decoder->packets_sent) {
		/* A one-frame clip never supplies a second PTS from which to infer
		 * duration. Preserve the demuxer's sample duration for preroll and
		 * EOS pacing instead of assuming a 60 Hz source. */
		uint64_t duration = KIKI_GST_BUFFER_DURATION(buffer);
		if (duration && duration != KIKI_GST_CLOCK_TIME_NONE)
			decoder->frame_duration = duration;
	}
	if (decoder && decoder->chained && decoder->pending_config) {
		kiki_video_config_payload_t config = {
			stream_cookie, decoder->pending_config_bytes,
		};
		/* First-packet reset must precede new configuration: otherwise
		 * native backends may initialize and immediately rebuild a decoder. */
		if (send_video_message(KIKI_VIDEO_OP_CONFIG, &config, sizeof(config),
		    decoder->pending_config, decoder->pending_config_bytes) != 0)
			return -1;
		free(decoder->pending_config);
		decoder->pending_config = (void *)0;
		decoder->pending_config_bytes = 0;
	}
	if (configure) {
		kiki_video_config_payload_t config = {
			stream_cookie, configuration_bytes,
		};
		int sent = send_video_message(
			KIKI_VIDEO_OP_CONFIG, &config, sizeof(config),
			configuration_copy, configuration_bytes);
		if (sent != 0) {
			/* Queue backpressure is transient. Forget the cached config so
			 * the next buffer retries it before another packet is useful. */
			video_lock();
			state = video_pad_locked(pad);
			if (state->extradata_bytes == configuration_bytes &&
			    state->extradata && configuration_copy &&
			    memcmp(state->extradata, configuration_copy,
			           configuration_bytes) == 0) {
				free(state->extradata);
				state->extradata = (uint8_t *)0;
				state->extradata_bytes = 0;
			}
			video_unlock();
		}
	}
	if (reset && !(data && encoded_bytes &&
	    encoded_bytes <= KIKI_VIDEO_MAX_PACKET_BYTES)) {
		send_video_reset(stream_cookie);
	}
	if (data && encoded_bytes && encoded_bytes <= KIKI_VIDEO_MAX_PACKET_BYTES) {
		kiki_video_packet_payload_t packet = {
			stream_cookie,
			(uint32_t)(uintptr_t)data,
			timestamp,
			reset ? KIKI_VIDEO_PACKET_FLAG_DISCONTINUITY :
				KIKI_VIDEO_PACKET_FLAG_NONE,
			encoded_bytes,
		};
		if (response) {
			/* An accepted packet must never be replayed after a partial
			 * response. A transport error fails this pipeline instead. */
			int sent = transfer_video_message(
				KIKI_VIDEO_OP_PACKET_ACQUIRE, &packet, sizeof(packet),
				data, encoded_bytes, response, sizeof(*response));
			if (sent == 0)
				decoder->packets_sent++;
			free(configuration_copy);
			return sent;
		}
		/* Hold the streaming thread while the host is far enough ahead; the
		 * queue upstream absorbs the demuxer exactly as a real decoder's
		 * buffer pool would. */
		if (decoder && !decoder->chained) {
			int held_back = 0;
			for (;;) {
				if (!decoder->running || decoder->flushing ||
				    decoder->delivery_flushing) {
					free(configuration_copy);
					return 0;
				}
				/* Demand-driven delivery does not run while the sink is
				 * paused. The packet producer therefore owns backlog
				 * refresh, including when no output is being requested.
				 * This counts actual queued work, never codec latency. */
				if (held_back || decoder->packets_sent % 8u == 0u) {
					kiki_video_acquire_payload_t peek = {
						stream_cookie, KIKI_VIDEO_ACQUIRE_TOKEN_PEEK,
					};
					kiki_video_acquire_response_t backlog;
					memset(&backlog, 0, sizeof(backlog));
					if (exchange_video_message(KIKI_VIDEO_OP_ACQUIRE_FRAME,
					    &peek, sizeof(peek), &backlog, sizeof(backlog)) == 0) {
						decoder->store_pending = backlog.pending_frames;
						decoder->queue_pending = backlog.queued_packets;
					}
				}
				if (decoder->store_pending < KIKI_VIDEO_STORE_AHEAD_MAX &&
				    decoder->queue_pending < KIKI_VIDEO_QUEUE_AHEAD_MAX)
					break;
				/* A full frame queue already covers several display
				 * intervals. Refresh once per nominal 60 Hz interval;
				 * a full encoded queue may still need its first output. */
				unsigned delay = decoder->store_pending >= KIKI_VIDEO_STORE_AHEAD_MAX
					? 16u : 1u;
				video_sleep_ms(delay);
				held_back = 1;
			}
		}
		/* Queue backpressure is transient, but a discarded packet is gone
		 * for good — and a discarded opening IDR freezes the clip behind
		 * the decoder's keyframe gate. Hold the streaming thread and retry;
		 * give up after ~200 ms so a stuck host cannot stall the pipeline. */
		int attempts = 400;
		int sent = -1;
		while (attempts-- > 0) {
			if (decoder && (!decoder->running || decoder->flushing ||
			    decoder->delivery_flushing))
				break;
			sent = send_video_message(
				KIKI_VIDEO_OP_PACKET, &packet, sizeof(packet),
				data, encoded_bytes);
			if (sent == 0)
				break;
			if (attempts > 0) {
				struct kiki_timespec duration = { 0, 500000L };
				(void)nanosleep(
					&duration, (struct kiki_timespec *)0);
			}
		}
		if (sent == 0) {
			/* Proxy frames carry exact host sentinels. Only the packet-only
			 * fallback maps encoded-buffer pointers through legacy routes. */
			if (!decoder)
				remember_video_token(packet.token, stream_cookie);
			if (decoder)
				decoder->packets_sent++;
		}
	}
	free(configuration_copy);
	/* Drop the packet here: the identity's source pad is unlinked. */
	return decoder ? 0 : 1;
}

static int video_buffer_probe(void *pad, void *buffer, void *user)
{
	(void)user;
	if (!pad || !buffer)
		return 1;
	return video_process_buffer(decoder_for_pad(pad), pad, buffer, (void *)0);
}

/* A flushing seek interrupts appsrc's create/need-data call before waiting
 * for its streaming lock. Observe that downstream flush as well as the
 * demuxer's flush, which may arrive later through seek-data. */
static int video_source_event_probe(void *pad, void *event, void *user)
{
	(void)pad;
	if (!event)
		return 1;
	uint32_t type = KIKI_GST_EVENT_TYPE(event);
	struct kiki_video_decoder *decoder = user;
	if (decoder) {
		if (type == KIKI_GST_EVENT_FLUSH_START)
			decoder->delivery_flushing = 1;
		else if (type == KIKI_GST_EVENT_FLUSH_STOP)
			decoder->delivery_flushing = 0;
	}
	if (!gst_trace_enabled())
		return 1;
	if (type == 102) {
		typedef void (*parse_segment_t)(void *, int *, double *, double *,
			int *, int64_t *, int64_t *, int64_t *);
		parse_segment_t parse = (parse_segment_t)dlsym(
			(void *)(intptr_t)-1, "gst_event_parse_new_segment_full");
		int update = 0, format = 0;
		double rate = 0.0, applied = 0.0;
		int64_t start = 0, stop = 0, position = 0;
		if (parse) {
			parse(event, &update, &rate, &applied, &format, &start, &stop,
				&position);
			video_trace("src-segment",
				(uint64_t)(unsigned)update |
					((uint64_t)(unsigned)(int)(rate * 1000.0) << 8) |
					((uint64_t)(unsigned)(int)(applied * 1000.0) << 24) |
					((uint64_t)(unsigned)format << 40),
				(uint64_t)(start >= 0 ? start / 1000000 : 0),
				(uint64_t)(stop >= 0 ? stop / 1000000 : 0xfffffful));
		}
	} else {
		video_trace("src-event", type, 0, 0);
	}
	return 1;
}

static int video_event_probe(void *pad, void *event, void *user)
{
	(void)user;
	if (!pad || !event)
		return 1;
	struct kiki_video_decoder *decoder = decoder_for_pad(pad);
	if (!decoder)
		return 1;
	uint32_t type = KIKI_GST_EVENT_TYPE(event);
	video_trace("event", (uint64_t)(uintptr_t)decoder->bin, type, 0);
	if (type == KIKI_GST_EVENT_EOS) {
		decoder->eos_pending = 1;
		send_video_drain(decoder->stream_cookie);
	} else if (type == KIKI_GST_EVENT_FLUSH_START) {
		/* The demuxer restarts from a keyframe and marks its first buffer
		 * DISCONT; until that packet arrives no frame may be delivered,
		 * and the host's undelivered frames belong to the old position. */
		decoder->flushing = 1;
		decoder->pending_reset = 1;
		(void)send_video_reset(decoder->stream_cookie);
	} else if (type == KIKI_GST_EVENT_FLUSH_STOP) {
		decoder->eos_pending = 0;
		decoder->eos_sent = 0;
		decoder->flushing = 0;
	}
	return 1;
}

static void append_text(char *buffer, uint32_t capacity, uint32_t *length,
	const char *text)
{
	while (*text && *length + 1u < capacity)
		buffer[(*length)++] = *text++;
	buffer[*length] = '\0';
}

static void append_unsigned(char *buffer, uint32_t capacity, uint32_t *length,
	uint32_t value)
{
	char digits[12];
	uint32_t count = 0;
	do {
		digits[count++] = (char)('0' + value % 10u);
		value /= 10u;
	} while (value && count < sizeof(digits));
	while (count && *length + 1u < capacity)
		buffer[(*length)++] = digits[--count];
	buffer[*length] = '\0';
}

static void decoder_set_caps(
	struct kiki_video_decoder *decoder, uint32_t width, uint32_t height)
{
	if (!kiki_gst_caps_from_string || !width || !height)
		return;
	if (decoder->caps_width == width && decoder->caps_height == height)
		return;
	char text[128];
	uint32_t length = 0;
	text[0] = '\0';
	append_text(text, sizeof(text), &length,
		"video/x-raw-yuv, format=(fourcc)I420, width=(int)");
	append_unsigned(text, sizeof(text), &length, width);
	append_text(text, sizeof(text), &length, ", height=(int)");
	append_unsigned(text, sizeof(text), &length, height);
	void *caps = kiki_gst_caps_from_string(text);
	if (!caps)
		return;
	/* appsrc copies these onto every proxy it hands out, except the one it
	 * is already waiting for when they arrive; that proxy carries them
	 * itself (decoder_make_proxy), so the game's sink pad is negotiated by
	 * the preroll frame and InitializePipeline reads width and height. */
	if (!decoder->chained)
		g_object_set(decoder->appsrc, "caps", caps, (void *)0);
	if (decoder->caps && kiki_gst_caps_unref)
		kiki_gst_caps_unref(decoder->caps);
	decoder->caps = caps;
	decoder->caps_width = width;
	decoder->caps_height = height;
}

/* One proxy GstBuffer per decoded frame. Its data pointer is the host
 * sentinel, which the GL shim resolves to the exact frame when the game maps
 * it with glTexDirectVIVMap. The buffer's free function releases the frame. */
static void *decoder_make_proxy(
	struct kiki_video_decoder *decoder,
	const kiki_video_acquire_response_t *frame)
{
	void *buffer = kiki_gst_buffer_new ? kiki_gst_buffer_new() : (void *)0;
	if (!buffer)
		return (void *)0;
	uint64_t pts = frame->pts >= 0 ? (uint64_t)frame->pts
		: KIKI_GST_CLOCK_TIME_NONE;
	if (pts != KIKI_GST_CLOCK_TIME_NONE) {
		if (decoder->have_last_pts && pts > decoder->last_pts &&
		    pts - decoder->last_pts < UINT64_C(1000000000))
			decoder->frame_duration = pts - decoder->last_pts;
		decoder->last_pts = pts;
		decoder->have_last_pts = 1;
	}
	KIKI_GST_BUFFER_DATA(buffer) = (uint8_t *)(uintptr_t)frame->sentinel;
	KIKI_GST_BUFFER_SIZE(buffer) = frame->width * frame->height * 3u / 2u;
	KIKI_GST_BUFFER_TIMESTAMP(buffer) = pts;
	KIKI_GST_BUFFER_DURATION(buffer) = decoder->frame_duration
		? decoder->frame_duration : KIKI_VIDEO_DEFAULT_FRAME_NS;
	KIKI_GST_BUFFER_MALLOC_DATA(buffer) =
		(uint8_t *)(uintptr_t)frame->sentinel;
	KIKI_GST_BUFFER_FREE_FUNC(buffer) = proxy_frame_released;
	if (decoder->caps && kiki_gst_buffer_set_caps)
		kiki_gst_buffer_set_caps(buffer, decoder->caps);
	return buffer;
}

/* The compatibility worker acquires and queues decoded-frame proxies.
 * appsrc and the game's sink provide downstream clock pacing and preroll. */
static void decoder_need_data(void *appsrc, unsigned length, void *argument)
{
	(void)appsrc;
	(void)length;
	struct kiki_video_decoder *decoder = argument;
	for (;;) {
		if (decoder->stopped || !decoder->running || decoder->flushing ||
		    decoder->delivery_flushing ||
		    decoder->eos_sent)
			return;
		if (decoder->pending_reset) {
			video_sleep_ms(4);
			continue;
		}
		if (live_sentinels_of(decoder) >= KIKI_VIDEO_LIVE_SENTINEL_MAX ||
		    kiki_video_live_sentinel_count + 1u >= KIKI_VIDEO_LIVE_SENTINEL_CAPACITY) {
			video_sleep_ms(2);
			continue;
		}
		kiki_video_acquire_payload_t request = {
			decoder->stream_cookie, 0,
		};
		kiki_video_acquire_response_t frame;
		memset(&frame, 0, sizeof(frame));
		if (exchange_video_message(
		        KIKI_VIDEO_OP_ACQUIRE_FRAME, &request, sizeof(request),
		        &frame, sizeof(frame)) != 0) {
			video_sleep_ms(10);
			continue;
		}
		decoder->store_pending = frame.pending_frames;
		decoder->queue_pending = frame.queued_packets;
		if (frame.status == KIKI_VIDEO_FRAME_RESPONSE_READY) {
			live_sentinel_note(frame.sentinel, 1, decoder);
			if (decoder->flushing || decoder->delivery_flushing || decoder->pending_reset ||
			    !decoder->running) {
				release_video_sentinel(frame.sentinel);
				continue;
			}
			decoder->frames_acquired++;
			decoder_set_caps(decoder, frame.width, frame.height);
			void *buffer = decoder_make_proxy(decoder, &frame);
			if (!buffer) {
				release_video_sentinel(frame.sentinel);
				continue;
			}
			/* A seek or a state change since the acquire makes this frame
			 * stale: appsrc flushes its queue inside the seek, so a push
			 * after that point would survive it. The unref frees the proxy
			 * and releases the sentinel. The push itself never blocks
			 * (block=0); the live-sentinel gate above bounds the queue. */
			if (decoder->flushing || decoder->delivery_flushing || decoder->pending_reset ||
			    !decoder->running || !kiki_gst_app_src_push_buffer) {
				if (kiki_gst_mini_object_unref)
					kiki_gst_mini_object_unref(buffer);
				continue;
			}
			/* appsrc takes the reference; a flushing push still frees
			 * the buffer, which releases the sentinel. */
			if (gst_verbose_trace_enabled())
				video_trace("push", (uint64_t)(uintptr_t)decoder->bin, (uint64_t)(frame.pts >= 0 ? frame.pts / 1000000 : 0), frame.sentinel);
			(void)kiki_gst_app_src_push_buffer(decoder->appsrc, buffer);
			return;
		}
		if (frame.status == KIKI_VIDEO_FRAME_RESPONSE_EOF) {
			if (decoder->eos_pending && !decoder->eos_sent) {
				decoder->eos_sent = 1;
				video_trace("push-eos", (uint64_t)(uintptr_t)decoder->bin, decoder->frames_acquired, 0);
				if (kiki_gst_app_src_end_of_stream)
					(void)kiki_gst_app_src_end_of_stream(
						decoder->appsrc);
				return;
			} else {
				video_sleep_ms(4);
			}
			continue;
		}
		if (frame.status == KIKI_VIDEO_FRAME_RESPONSE_ERROR) {
			video_sleep_ms(10);
			continue;
		}
		video_sleep_ms(2);
	}

}

/* The bin weak reference owns one reference. Compatibility delivery has a
 * second reference for its worker, which may outlive bin teardown. */
static void decoder_release(struct kiki_video_decoder *decoder)
{
	if (__sync_sub_and_fetch(&decoder->references, 1) != 0)
		return;
	if (decoder->caps && kiki_gst_caps_unref)
		kiki_gst_caps_unref(decoder->caps);
	free(decoder->pending_config);
	/* Proxies the game still holds stay live until it frees them, but the
	 * address is about to be reused: disown their entries first. */
	video_lock();
	for (uint32_t index = 0; index < KIKI_VIDEO_LIVE_SENTINEL_CAPACITY;
	     index++)
		if (kiki_video_live_owners[index] == decoder)
			kiki_video_live_owners[index] = (const void *)0;
	video_unlock();
	free(decoder);
}

/* Compatibility mode retains buffered proxy delivery on a separate producer
 * thread. Both modes use the game's demuxer and the same host decoder. */
static void *decoder_buffered_worker(void *argument)
{
	struct kiki_video_decoder *decoder = argument;
	while (!decoder->stopped) {
		if (!decoder->running || decoder->flushing ||
		    decoder->delivery_flushing || decoder->eos_sent)
			video_sleep_ms(4);
		else
			decoder_need_data(decoder->appsrc, 0, decoder);
	}
	decoder_release(decoder);
	return (void *)0;
}

/* Queries arriving at the bin's source pad from the game's sink. Duration,
 * seekability and format conversion describe the clip, which only the
 * demuxer knows: they go upstream through the packet path. Everything else
 * is appsrc's to answer (position in particular stays with the sink). */
static int decoder_source_query(void *pad, void *query)
{
	struct kiki_video_decoder *decoder = (struct kiki_video_decoder *)0;
	video_lock();
	for (uint32_t index = 0; index < KIKI_VPUDEC_SUBSTITUTE_CAPACITY;
	     index++) {
		struct kiki_video_decoder *candidate = kiki_video_decoders[index];
		if (candidate && candidate->source_ghost_pad == pad) {
			decoder = candidate;
			break;
		}
	}
	video_unlock();
	if (!decoder || !query)
		return 0;
	uint32_t type = KIKI_GST_QUERY_TYPE(query);
	if (gst_verbose_trace_enabled())
		video_trace("src-query", (uint64_t)(uintptr_t)decoder->bin, type, 0);
	if (type == KIKI_GST_QUERY_DURATION || type == KIKI_GST_QUERY_SEEKING ||
	    type == KIKI_GST_QUERY_CONVERT || type == KIKI_GST_QUERY_FORMATS)
		return kiki_gst_pad_peer_query && decoder->identity_sink_pad
			? kiki_gst_pad_peer_query(decoder->identity_sink_pad, query)
			: 0;
	return kiki_gst_pad_query && decoder->appsrc_src_pad
		? kiki_gst_pad_query(decoder->appsrc_src_pad, query) : 0;
}

/* appsrc "seek-data": the game rewound the pipeline. Forward the seek to the
 * packet side so the demuxer restarts the clip; its first buffer carries
 * DISCONT, and the probe resets the host decoder from there. */
static int decoder_seek_data(void *appsrc, uint64_t offset, void *user)
{
	(void)appsrc;
	struct kiki_video_decoder *decoder = (struct kiki_video_decoder *)user;
	if (!decoder || !kiki_real_gst_element_seek)
		return 0;
	/* basesrc performs an initial seek while the pad activates, before any
	 * packet of this clip exists: nothing upstream can rewind yet (the
	 * packet side may not even be PAUSED), and the demuxer starts from the
	 * beginning anyway. Forwarding here fails the activation and with it
	 * the game's set_state(PAUSED). */
	video_trace("seek-data", (uint64_t)(uintptr_t)decoder->bin, offset / 1000000u, (uint64_t)(decoder->pending_reset | (decoder->running << 1)));
	if (decoder->pending_reset || !decoder->running)
		return 1;
	decoder->eos_pending = 0;
	decoder->eos_sent = 0;
	return kiki_real_gst_element_seek(
		decoder->identity, 1.0, KIKI_GST_FORMAT_TIME,
		KIKI_GST_SEEK_FLAG_FLUSH, KIKI_GST_SEEK_TYPE_SET, (int64_t)offset,
		KIKI_GST_SEEK_TYPE_NONE, (int64_t)-1) ? 1 : 0;
}

#include "platforms/spike2/guest/headless/spike2_video_chain.inc"

static struct kiki_video_decoder *create_decoder_substitute(
	const char *element_name)
{
	const char *delivery = getenv("KIKI_SPIKE2_VIDEO");
	if (!delivery || !text_equal(delivery, "gstreamer"))
		return create_chained_decoder(element_name);
	if (!kiki_real_gst_factory_make || !kiki_gst_bin_new ||
	    !kiki_gst_bin_add || !kiki_gst_ghost_pad_new || !kiki_gst_element_add_pad ||
	    !kiki_gst_element_get_static_pad || !kiki_gst_pad_add_buffer_probe ||
	    !kiki_gst_pad_add_event_probe || !kiki_g_signal_connect_data ||
	    !kiki_g_object_weak_ref)
		return (struct kiki_video_decoder *)0;
	struct kiki_video_decoder *decoder =
		(struct kiki_video_decoder *)malloc(sizeof(*decoder));
	if (!decoder)
		return (struct kiki_video_decoder *)0;
	memset(decoder, 0, sizeof(*decoder));
	decoder->references = 1;
	decoder->bin = kiki_gst_bin_new(element_name);
	decoder->identity = kiki_real_gst_factory_make("identity", (char *)0);
	decoder->appsrc = kiki_real_gst_factory_make("appsrc", (char *)0);
	if (!decoder->bin || !decoder->identity || !decoder->appsrc) {
		if (decoder->identity && kiki_gst_object_unref)
			kiki_gst_object_unref(decoder->identity);
		if (decoder->appsrc && kiki_gst_object_unref)
			kiki_gst_object_unref(decoder->appsrc);
		if (decoder->bin && kiki_gst_object_unref)
			kiki_gst_object_unref(decoder->bin);
		free(decoder);
		return (struct kiki_video_decoder *)0;
	}
	/* The packet path ends at the identity: its source pad stays unlinked
	 * and the probe drops every buffer before it, so the bin holds no sink
	 * element. A sink there would answer the pipeline's position query
	 * with the end of the clip as soon as the demuxer had pushed it (and
	 * with its EOS), and the game polls gst_element_query_position to
	 * decide when a clip has finished. Only the game's own sink answers
	 * now. Packets still reach the host as the demuxer produces them,
	 * including while the pipeline prerolls, so the first decoded frame
	 * exists before the game waits for its sink to preroll. Upstream
	 * events (the forwarded seek) leave through the identity's sink pad. */
	g_object_set(decoder->appsrc, "format", KIKI_GST_FORMAT_TIME, (void *)0);
	g_object_set(decoder->appsrc, "is-live", 0, (void *)0);
	g_object_set(decoder->appsrc, "do-timestamp", 0, (void *)0);
	g_object_set(decoder->appsrc, "block", 0, (void *)0);
	g_object_set(decoder->appsrc, "stream-type",
		KIKI_GST_APP_STREAM_TYPE_SEEKABLE, (void *)0);
	g_object_set(decoder->appsrc, "max-bytes",
		(uint64_t)KIKI_VIDEO_PROXY_QUEUE_FRAMES * UINT64_C(3110400),
		(void *)0);
	(void)kiki_gst_bin_add(decoder->bin, decoder->identity);
	(void)kiki_gst_bin_add(decoder->bin, decoder->appsrc);
	void *identity_sink =
		kiki_gst_element_get_static_pad(decoder->identity, "sink");
	void *appsrc_src = kiki_gst_element_get_static_pad(decoder->appsrc, "src");
	if (identity_sink) {
		void *ghost = kiki_gst_ghost_pad_new("sink", identity_sink);
		if (ghost)
			(void)kiki_gst_element_add_pad(decoder->bin, ghost);
		decoder->identity_sink_pad = identity_sink;
		decoder->stream_cookie = (uint32_t)(uintptr_t)identity_sink;
	}
	if (appsrc_src) {
		void *ghost = kiki_gst_ghost_pad_new("src", appsrc_src);
		if (ghost) {
			decoder->source_ghost_pad = ghost;
			if (kiki_gst_pad_set_query_function)
				kiki_gst_pad_set_query_function(
					ghost, (void *)decoder_source_query);
			(void)kiki_gst_element_add_pad(decoder->bin, ghost);
		}
		/* The pad pointer is kept for direct queries; the element owns it. */
		decoder->appsrc_src_pad = appsrc_src;
		(void)kiki_gst_pad_add_event_probe(
			appsrc_src, (void *)video_source_event_probe, decoder);
		if (kiki_gst_object_unref)
			kiki_gst_object_unref(appsrc_src);
	}
	(void)kiki_g_signal_connect_data(
		decoder->appsrc, "seek-data", (void *)decoder_seek_data, decoder,
		(void *)0, 0);
	decoder->running = 1;
	decoder->pending_reset = 1;
	track_vpudec_substitute(decoder->bin, decoder);
	if (identity_sink) {
		(void)kiki_gst_pad_add_buffer_probe(
			identity_sink, (void *)video_buffer_probe, (void *)0);
		(void)kiki_gst_pad_add_event_probe(
			identity_sink, (void *)video_event_probe, (void *)0);
		send_video_reset(decoder->stream_cookie);
		/* The pad pointer stays the stream identity; the probe matches it
		 * without a reference of its own. */
		if (kiki_gst_object_unref)
			kiki_gst_object_unref(identity_sink);
	}
	__sync_add_and_fetch(&decoder->references, 1);
	unsigned long thread = 0;
	if (!kiki_pthread_create ||
	    kiki_pthread_create(&thread, (void *)0, decoder_buffered_worker, decoder)) {
		decoder_release(decoder);
		kiki_gst_object_unref(decoder->bin);
		return (void *)0;
	}
	if (kiki_pthread_detach)
		(void)kiki_pthread_detach(thread);
	return decoder;
}


#include "platforms/spike2/guest/headless/spike2_direct_media.inc"

/* Traced pass-throughs of the game's pipeline calls (KIKI_GST_TRACE). */
typedef int (*kiki_gst_send_event_t)(void *element, void *event);
typedef int (*kiki_gst_query_t)(void *element, int *format, int64_t *value);
typedef int (*kiki_gst_get_state_t)(
	void *element, int *state, int *pending, uint64_t timeout);
static kiki_gst_send_event_t kiki_real_gst_element_send_event;
static kiki_gst_query_t kiki_real_query_duration;
static kiki_gst_query_t kiki_real_query_position;
static kiki_gst_get_state_t kiki_real_gst_element_get_state;
__attribute__((visibility("default")))
int gst_element_seek(void *element, double rate, int format, int flags,
	int start_type, int64_t start, int stop_type, int64_t stop)
{
	struct direct_media *direct = direct_enabled() ? direct_find(element) : (void *)0;
	if (direct)
		return direct_seek(direct, rate, format, start_type, start, stop_type);
	resolve_video_symbols();
	video_trace("game-seek", (uint64_t)(uintptr_t)element,
		(uint64_t)(start >= 0 ? start / 1000000 : 0),
		(uint64_t)(unsigned)flags | ((uint64_t)(unsigned)(rate * 100.0) << 16) |
			((uint64_t)(unsigned)start_type << 32) |
			((uint64_t)(unsigned)stop_type << 36));
	if (!kiki_real_gst_element_seek)
		return 0;
	if (unit_rate_enabled() && rate > 0.0)
		rate = 1.0;
	int result = kiki_real_gst_element_seek(
		element, rate, format, flags, start_type, start, stop_type, stop);
	video_trace("game-seek-result", (uint64_t)(uintptr_t)element, (uint64_t)result, 0);
	return result;
}
__attribute__((visibility("default")))
int gst_element_send_event(void *element, void *event)
{
	if (direct_enabled() && direct_find(element) && event) {
		int result = 0;
		if (KIKI_GST_EVENT_TYPE(event) == 257) {
			void (*parse)(void *, double *, int *, int *, int *, int64_t *, int *, int64_t *) =
				dlsym((void *)(intptr_t)-1, "gst_event_parse_seek");
			if (!parse) {
				kiki_gst_mini_object_unref(event);
				return 0;
			}
			double rate; int format, flags, begin_type, end_type; int64_t begin, end;
			parse(event, &rate, &format, &flags, &begin_type, &begin, &end_type, &end);
			result = gst_element_seek(element, rate, format, flags, begin_type, begin, end_type, end);
		}
		kiki_gst_mini_object_unref(event);
		return result;
	}
	if (!kiki_real_gst_element_send_event)
		kiki_real_gst_element_send_event = (kiki_gst_send_event_t)dlsym(
			(void *)(intptr_t)-1, "gst_element_send_event");
	video_trace("game-send-event", (uint64_t)(uintptr_t)element,
		event ? KIKI_GST_EVENT_TYPE(event) : 0, 0);
	if (event && KIKI_GST_EVENT_TYPE(event) == 257 &&
	    (gst_trace_enabled() || unit_rate_enabled())) {
		typedef void (*parse_seek_t)(void *, double *, int *, int *, int *,
			int64_t *, int *, int64_t *);
		typedef void *(*new_seek_t)(double, int, int, int, int64_t, int,
			int64_t);
		parse_seek_t parse = (parse_seek_t)dlsym(
			(void *)(intptr_t)-1, "gst_event_parse_seek");
		double rate = 0.0;
		int format = 0, flags = 0, start_type = 0, stop_type = 0;
		int64_t start = 0, stop = 0;
		if (parse) {
			parse(event, &rate, &format, &flags, &start_type, &start,
				&stop_type, &stop);
			video_trace("game-seek-event",
				(uint64_t)(unsigned)flags |
					((uint64_t)(unsigned)(int)(rate * 1000.0) << 16) |
					((uint64_t)(unsigned)start_type << 40) |
					((uint64_t)(unsigned)stop_type << 44) |
					((uint64_t)(unsigned)format << 48),
				(uint64_t)(start >= 0 ? start / 1000000 : 0),
				(uint64_t)(stop >= 0 ? stop / 1000000 : 0xfffffful));
			if (unit_rate_enabled() && rate > 0.0 && rate != 1.0) {
				new_seek_t make = (new_seek_t)dlsym(
					(void *)(intptr_t)-1, "gst_event_new_seek");
				void *replacement = make ? make(1.0, format, flags,
					start_type, start, stop_type, stop) : (void *)0;
				if (replacement) {
					resolve_video_symbols();
					if (kiki_gst_mini_object_unref)
						kiki_gst_mini_object_unref(event);
					event = replacement;
					video_trace("unit-rate", 1, 0, 0);
				}
			}
		}
	}
	if (!kiki_real_gst_element_send_event)
		return 0;
	int result = kiki_real_gst_element_send_event(element, event);
	video_trace("game-send-event-result", (uint64_t)(uintptr_t)element, (uint64_t)result, 0);
	return result;
}
__attribute__((visibility("default")))
int gst_element_query_duration(void *element, int *format, int64_t *value)
{
	struct direct_media *p = direct_enabled() ? direct_find(element) : (void *)0;
	if (p) {
		if (!format || *format != 3 || !value) return 0;
		return direct_query_duration(p, value);
	}
	if (!kiki_real_query_duration)
		kiki_real_query_duration = (kiki_gst_query_t)dlsym(
			(void *)(intptr_t)-1, "gst_element_query_duration");
	int result = kiki_real_query_duration
		? kiki_real_query_duration(element, format, value) : 0;
	if (!result || gst_verbose_trace_enabled())
		video_trace("game-query-duration", (uint64_t)(uintptr_t)element, (uint64_t)result,
			value && result ? (uint64_t)(*value / 1000000) : 0);
	return result;
}
__attribute__((visibility("default")))
int gst_element_query_position(void *element, int *format, int64_t *value)
{
	struct direct_media *p = direct_enabled() ? direct_find(element) : (void *)0;
	if (p) {
		if (!format || *format != 3 || !value) return 0;
		dm_mutex_lock(p->mutex);
		*value = p->position;
		int opened = p->opened && !p->failed;
		dm_mutex_unlock(p->mutex);
		return opened;
	}
	if (!kiki_real_query_position)
		kiki_real_query_position = (kiki_gst_query_t)dlsym(
			(void *)(intptr_t)-1, "gst_element_query_position");
	int result = kiki_real_query_position
		? kiki_real_query_position(element, format, value) : 0;
	if (!result || gst_verbose_trace_enabled())
		video_trace("game-query-position", (uint64_t)(uintptr_t)element, (uint64_t)result,
			value && result ? (uint64_t)(*value / 1000000) : 0);
	return result;
}
__attribute__((visibility("default")))
int gst_element_get_state(void *element, int *state, int *pending, uint64_t timeout)
{
	struct direct_media *p = direct_enabled() ? direct_find(element) : (void *)0;
	if (p) {
		dm_mutex_lock(p->mutex);
		if (state) *state = p->state;
		if (pending) *pending = 0;
		int success = !p->failed;
		dm_mutex_unlock(p->mutex);
		return success;
	}
	if (!kiki_real_gst_element_get_state)
		kiki_real_gst_element_get_state = (kiki_gst_get_state_t)dlsym(
			(void *)(intptr_t)-1, "gst_element_get_state");
	if (gst_verbose_trace_enabled())
		video_trace("game-get-state-enter", (uint64_t)(uintptr_t)element, timeout, 0);
	int result = kiki_real_gst_element_get_state
		? kiki_real_gst_element_get_state(element, state, pending, timeout) : 0;
	if (!result || gst_verbose_trace_enabled())
		video_trace("game-get-state", (uint64_t)(uintptr_t)element, (uint64_t)result,
			state ? (uint64_t)*state : 0);
	return result;
}

/* Keep the real 0.10 demux/timing pipeline; replace only the hardware VPU. */
__attribute__((visibility("default")))
GstElement *gst_element_factory_make(
	const char *factory_name, const char *element_name)
{
	resolve_video_symbols();
	if (direct_enabled() && direct_adapter.make) {
		GstElement *object = direct_adapter.make(factory_name, element_name);
		if (object) {
			direct_track(object, factory_name);
			return object;
		}
	}
	load_video_plugins();
	if (!kiki_real_gst_factory_make)
		return (GstElement *)0;
	if (direct_enabled()) {
		GstElement *object = kiki_real_gst_factory_make(
			text_equal(factory_name, "vpudec") ? "identity" : factory_name, element_name);
		if (text_equal(factory_name, "vpudec")) track_vpudec_substitute(object, (void *)0);
		direct_track(object, factory_name);
		return object;
	}
	if (text_equal(factory_name, "vpudec")) {
		struct kiki_video_decoder *decoder =
			create_decoder_substitute(element_name);
		if (decoder)
			return (GstElement *)decoder->bin;
		/* Fall back to the packet-only substitute if the bin cannot be
		 * built; the host then serves its newest frame per stream. */
		GstElement *element = kiki_real_gst_factory_make(
			"identity", element_name);
		if (element && kiki_gst_element_get_static_pad &&
		    kiki_gst_pad_add_buffer_probe) {
			void *sink = kiki_gst_element_get_static_pad(element, "sink");
			if (sink) {
				(void)kiki_gst_pad_add_buffer_probe(
					sink, (void *)video_buffer_probe, (void *)0);
				send_video_reset((uint32_t)(uintptr_t)sink);
				if (kiki_gst_object_unref)
					kiki_gst_object_unref(sink);
			}
		}
		track_vpudec_substitute(element, (struct kiki_video_decoder *)0);
		return element;
	}
	return kiki_real_gst_factory_make(factory_name, element_name);
}

/* State changes of a pipeline that holds a substitute: leaving PAUSED closes
 * the host stream so the next clip starts clean; reaching PAUSED restarts the
 * frame delivery. GStreamer's own child state changes also pass through here and are
 * ignored unless the element is the substitute's ancestor or the substitute. */
__attribute__((visibility("default")))
int gst_element_set_state(void *element, int state)
{
	struct direct_media *p = direct_enabled() ? direct_find(element) : (void *)0;
	if (p) return direct_state(p, state);
	resolve_video_symbols();
	if (!kiki_real_gst_element_set_state)
		return 0;
	struct kiki_video_decoder *affected[KIKI_VPUDEC_SUBSTITUTE_CAPACITY];
	uint32_t affected_count = 0;
	if (element && kiki_gst_object_has_ancestor &&
	    (state == KIKI_GST_STATE_NULL || state == KIKI_GST_STATE_READY ||
	     state >= KIKI_GST_STATE_PAUSED)) {
		video_lock();
		for (uint32_t index = 0; index < KIKI_VPUDEC_SUBSTITUTE_CAPACITY;
		     index++) {
			struct kiki_video_decoder *decoder =
				kiki_video_decoders[index];
			/* A parked decoder has no host work to cancel. Games may
			 * request READY on their inactive video pool every display
			 * tick; avoid walking each object's ancestry for those
			 * requests. The real state change still runs below. */
			if (decoder && !decoder->running &&
			    state <= KIKI_GST_STATE_READY)
				continue;
			if (decoder && decoder->bin &&
			    (decoder->bin == element ||
			     kiki_gst_object_has_ancestor(decoder->bin, element)))
				affected[affected_count++] = decoder;
		}
		video_unlock();
	}
	if (affected_count)
		video_trace("set-state", (uint64_t)(uintptr_t)element, (uint64_t)state, affected[0]->running);
	if (state == KIKI_GST_STATE_NULL || state == KIKI_GST_STATE_READY) {
		for (uint32_t index = 0; index < affected_count; index++) {
			struct kiki_video_decoder *decoder = affected[index];
			if (decoder->running) {
				decoder->running = 0;
				decoder->pending_reset = 1;
				decoder->eos_pending = 0;
				decoder->eos_sent = 0;
				decoder->have_last_pts = 0;
				decoder->packets_sent = 0;
				decoder->frames_acquired = 0;
				decoder->store_pending = 0;
				decoder->queue_pending = 0;
				(void)send_video_reset(decoder->stream_cookie);
			}
		}
	} else if (state >= KIKI_GST_STATE_PAUSED) {
		/* Before the real change: the demuxer starts pushing the new clip
		 * inside it, and those packets must count. The epoch stays closed
		 * until the clip's first (DISCONT) packet resets the host. */
		for (uint32_t index = 0; index < affected_count; index++) {
			struct kiki_video_decoder *decoder = affected[index];
			if (!decoder->running) {
				decoder->delivery_flushing = 0;
				decoder->packets_sent = 0;
				decoder->frames_acquired = 0;
				decoder->store_pending = 0;
				decoder->queue_pending = 0;
				decoder->eos_pending = 0;
				decoder->eos_sent = 0;
				decoder->have_last_pts = 0;
				decoder->pending_reset = 1;
				decoder->running = 1;
			}
		}
	}
	int result = kiki_real_gst_element_set_state(element, state);
	if (affected_count)
		video_trace("set-state-return", (uint64_t)(uintptr_t)element,
			(uint64_t)state, (uint64_t)result);
	return result;
}

/*
 * Coherent null ALSA devices.  Returning a fake PCM from snd_pcm_open requires
 * every imported operation that can consume it to stay in this shim; allowing
 * a fake handle into libasound would be unsafe.  The primary stream is paced so
 * an audio producer cannot monopolize the cooperative guest scheduler.
 *
 * Spike 2 boards carry a second SGTL5000 ("sgtl5000center", ALSA ctl
 * "cabinet") that drives the cabinet speaker. A stream opened on it goes to
 * /dev/kiki-audio-cabinet, paced the same way, and the host mixes it in. When
 * the runtime has no such device the stream is dropped unpaced, as before.
 */
struct kiki_pcm_handle {
	uint32_t tag;
	uint32_t primary;
	uint32_t cabinet;
	uint32_t open;
	int device_fd;
	uint32_t deadline_valid;
	uint32_t fractional_nanoseconds;
	struct kiki_timespec deadline;
};

#define KIKI_PCM_HANDLE_COUNT 4u
static struct kiki_pcm_handle kiki_pcm_handles[KIKI_PCM_HANDLE_COUNT];
static struct kiki_pcm_handle *kiki_primary_pcm;
static int time_before(
	const struct kiki_timespec *left, const struct kiki_timespec *right)
{
	return left->seconds < right->seconds ||
	       (left->seconds == right->seconds &&
	        left->nanoseconds < right->nanoseconds);
}

static void add_nanoseconds(
	struct kiki_timespec *value, uint32_t nanoseconds)
{
	value->nanoseconds += (long)nanoseconds;
	while (value->nanoseconds >= 1000000000L) {
		value->nanoseconds -= 1000000000L;
		value->seconds++;
	}
}

static int valid_pcm_handle(const struct kiki_pcm_handle *handle)
{
	for (uint32_t index = 0; index < KIKI_PCM_HANDLE_COUNT; index++)
		if (handle == &kiki_pcm_handles[index])
			return handle->open &&
			       handle->tag == UINT32_C(0x50434d30) + index;
	return 0;
}

static void pace_pcm(
	struct kiki_pcm_handle *pcm, unsigned long frames)
{
	struct kiki_timespec now;
	if (!pcm || !frames || clock_gettime(1, &now) != 0)
		return;
	struct kiki_timespec late_limit = pcm->deadline;
	add_nanoseconds(&late_limit, UINT32_C(250000000));
	if (!pcm->deadline_valid || time_before(&late_limit, &now)) {
		pcm->deadline = now;
		pcm->deadline_valid = 1;
		pcm->fractional_nanoseconds = 0;
	}

	/* 1e9 / 44100 = 22675 + 32500 / 44100. Keeping the remainder
	 * makes the accumulated deadline exact without pulling 64-bit division
	 * helpers into this freestanding ARMHF shim. */
	uint32_t remainder = pcm->fractional_nanoseconds +
		(uint32_t)frames * UINT32_C(32500);
	uint32_t nanoseconds = (uint32_t)frames * UINT32_C(22675) +
		remainder / UINT32_C(44100);
	pcm->fractional_nanoseconds = remainder % UINT32_C(44100);
	add_nanoseconds(&pcm->deadline, nanoseconds);

	if (time_before(&now, &pcm->deadline)) {
		struct kiki_timespec duration = pcm->deadline;
		duration.seconds -= now.seconds;
		duration.nanoseconds -= now.nanoseconds;
		if (duration.nanoseconds < 0) {
			duration.nanoseconds += 1000000000L;
			duration.seconds--;
		}
		(void)nanosleep(&duration, (struct kiki_timespec *)0);
	}
}

static int pcm_name_has(const char *name, const char *word)
{
	for (; *name; name++) {
		uint32_t index = 0;
		while (word[index] && name[index] == word[index])
			index++;
		if (!word[index])
			return 1;
	}
	return 0;
}

static int pcm_name_starts(const char *name, const char *prefix)
{
	while (*prefix && *name == *prefix) {
		name++;
		prefix++;
	}
	return !*prefix && (!*name || *name == ',');
}

/* The cabinet card as the game's asound.conf and raw ALSA spell it. */
static int cabinet_pcm_name(const char *name)
{
	return name && (pcm_name_has(name, "center") ||
		pcm_name_has(name, "cabinet") ||
		pcm_name_starts(name, "hw:1") ||
		pcm_name_starts(name, "plughw:1"));
}

__attribute__((visibility("default")))
int snd_pcm_open(void **pcm, const char *name, int stream, int mode)
{
	(void)stream;
	(void)mode;
	if (!pcm)
		return -22;
	struct kiki_pcm_handle *handle = (struct kiki_pcm_handle *)0;
	for (uint32_t index = 0; index < KIKI_PCM_HANDLE_COUNT; index++) {
		if (!kiki_pcm_handles[index].open) {
			handle = &kiki_pcm_handles[index];
			handle->tag = UINT32_C(0x50434d30) + index;
			break;
		}
	}
	if (!handle)
		return -24;
	handle->open = 1;
	handle->cabinet = (uint32_t)cabinet_pcm_name(name);
	handle->primary = !handle->cabinet &&
		kiki_primary_pcm == (struct kiki_pcm_handle *)0;
	if (handle->primary)
		kiki_primary_pcm = handle;
	handle->device_fd = -1;
	handle->deadline_valid = 0;
	handle->fractional_nanoseconds = 0;
	*pcm = handle;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_close(void *pcm)
{
	struct kiki_pcm_handle *handle = (struct kiki_pcm_handle *)pcm;
	if (!valid_pcm_handle(handle))
		return -22;
	if (handle->device_fd >= 0)
		(void)close(handle->device_fd);
	handle->device_fd = -1;
	handle->deadline_valid = 0;
	if (kiki_primary_pcm == handle)
		kiki_primary_pcm = (struct kiki_pcm_handle *)0;
	handle->primary = 0;
	handle->cabinet = 0;
	handle->open = 0;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_prepare(void *pcm)
{
	struct kiki_pcm_handle *handle = (struct kiki_pcm_handle *)pcm;
	if (!valid_pcm_handle(handle))
		return -22;
	if (handle->primary || handle->cabinet) {
		handle->deadline_valid = 0;
		handle->fractional_nanoseconds = 0;
	}
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_drain(void *pcm)
{
	(void)pcm;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_nonblock(void *pcm, int nonblock)
{
	(void)pcm;
	(void)nonblock;
	return 0;
}

__attribute__((visibility("default")))
long snd_pcm_avail(void *pcm)
{
	(void)pcm;
	return 4096;
}

__attribute__((visibility("default")))
long snd_pcm_writei(void *pcm, const void *buffer, unsigned long frames)
{
	struct kiki_pcm_handle *handle = (struct kiki_pcm_handle *)pcm;
	if (!valid_pcm_handle(handle))
		return -22;
	if (handle->primary && frames) {
		if (handle->device_fd < 0)
			handle->device_fd = open("/dev/kiki-audio", 1);
		if (handle->device_fd >= 0 && buffer)
			(void)write(handle->device_fd, buffer, frames * 4u);
		pace_pcm(handle, frames);
	} else if (handle->cabinet && frames) {
		/* -2: this runtime has no cabinet device; do not retry every write. */
		if (handle->device_fd == -1) {
			handle->device_fd = open("/dev/kiki-audio-cabinet", 1);
			if (handle->device_fd < 0)
				handle->device_fd = -2;
		}
		if (handle->device_fd >= 0) {
			if (buffer)
				(void)write(handle->device_fd, buffer, frames * 4u);
			pace_pcm(handle, frames);
		}
	}
	return (long)frames;
}

__attribute__((visibility("default")))
size_t snd_pcm_hw_params_sizeof(void)
{
	return 1024;
}

#define KIKI_ALSA_PARAMS_NOOP(name) \
	__attribute__((visibility("default"))) \
	int name(void *pcm, void *params) \
	{ \
		(void)pcm; \
		(void)params; \
		return 0; \
	}

KIKI_ALSA_PARAMS_NOOP(snd_pcm_hw_params)
KIKI_ALSA_PARAMS_NOOP(snd_pcm_hw_params_any)
KIKI_ALSA_PARAMS_NOOP(snd_pcm_hw_params_current)

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_access(void *pcm, void *params, int access)
{
	(void)pcm; (void)params; (void)access; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_format(void *pcm, void *params, int format)
{
	(void)pcm; (void)params; (void)format; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_channels(
	void *pcm, void *params, unsigned channels)
{
	(void)pcm; (void)params; (void)channels; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_rate(
	void *pcm, void *params, unsigned rate, int direction)
{
	(void)pcm; (void)params; (void)rate; (void)direction; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_rate_near(
	void *pcm, void *params, unsigned *rate, int *direction)
{
	(void)pcm; (void)params;
	if (rate) *rate = 44100;
	if (direction) *direction = 0;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_buffer_size(
	void *pcm, void *params, unsigned long frames)
{
	(void)pcm; (void)params; (void)frames; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_period_size(
	void *pcm, void *params, unsigned long frames, int direction)
{
	(void)pcm; (void)params; (void)frames; (void)direction; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_channels(const void *params, unsigned *channels)
{
	(void)params;
	if (channels) *channels = 2;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_rate(
	const void *params, unsigned *rate, int *direction)
{
	(void)params;
	if (rate) *rate = 44100;
	if (direction) *direction = 0;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_format(const void *params, int *format)
{
	(void)params;
	if (format) *format = 2;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_period_size(
	const void *params, unsigned long *frames, int *direction)
{
	(void)params;
	if (frames) *frames = 1764;
	if (direction) *direction = 0;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_buffer_size(
	const void *params, unsigned long *frames)
{
	(void)params;
	if (frames) *frames = 3528;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_period_time(
	const void *params, unsigned *microseconds, int *direction)
{
	(void)params;
	if (microseconds) *microseconds = 40000;
	if (direction) *direction = 0;
	return 0;
}

#undef KIKI_ALSA_PARAMS_NOOP

#include "platforms/spike/guest/alsa_mixer.inc"

/* The runtime announces a profile-declared secondary display as
 * KIKI_SPIKE2_SECONDARY_DISPLAY=<fbdev index>x<width>x<height>; without it
 * every window but the LCD is a phantom whose swaps are dropped. */
static int kiki_secondary_parsed;
static int kiki_secondary_index = -1;
static int kiki_secondary_width;
static int kiki_secondary_height;

static int parse_decimal(const char **cursor)
{
	int value = 0;
	int digits = 0;
	while (**cursor >= '0' && **cursor <= '9') {
		value = value * 10 + (**cursor - '0');
		(*cursor)++;
		digits++;
	}
	return digits ? value : -1;
}

/* The runtime announces a profile-declared primary panel as
 * KIKI_SPIKE2_PRIMARY_DISPLAY=<width>x<height> when a title's only screen is
 * not the standard backbox LCD; display index 0 then reports that size and
 * the GL bridge lays out and presents at it, 1:1. */
static int kiki_primary_parsed;
static int kiki_primary_width;
static int kiki_primary_height;

static void resolve_primary_display(void)
{
	if (kiki_primary_parsed)
		return;
	kiki_primary_parsed = 1;
	const char *value = getenv("KIKI_SPIKE2_PRIMARY_DISPLAY");
	if (!value)
		return;
	int width = parse_decimal(&value);
	if (width <= 0 || *value++ != 'x')
		return;
	int height = parse_decimal(&value);
	if (height <= 0 || *value != '\0')
		return;
	kiki_primary_width = width;
	kiki_primary_height = height;
}

/* Shared with spike2_gl_guest.c, which sizes its layout and its presents from
 * the same answer. Returns 1 and the panel size when a primary panel is
 * declared, 0 when the standard backbox LCD applies. */
int kiki_spike2_primary_display(int *width, int *height)
{
	resolve_primary_display();
	if (kiki_primary_width <= 0 || kiki_primary_height <= 0)
		return 0;
	if (width)
		*width = kiki_primary_width;
	if (height)
		*height = kiki_primary_height;
	return 1;
}

static void resolve_secondary_display(void)
{
	if (kiki_secondary_parsed)
		return;
	kiki_secondary_parsed = 1;
	const char *value = getenv("KIKI_SPIKE2_SECONDARY_DISPLAY");
	if (!value)
		return;
	int index = parse_decimal(&value);
	if (index <= 0 || *value++ != 'x')
		return;
	int width = parse_decimal(&value);
	if (width <= 0 || *value++ != 'x')
		return;
	int height = parse_decimal(&value);
	if (height <= 0 || *value != '\0')
		return;
	kiki_secondary_index = index;
	kiki_secondary_width = width;
	kiki_secondary_height = height;
}

static int fbdev_index(const void *handle)
{
	return (int)((uintptr_t)handle & 0xffu);
}

__attribute__((visibility("default")))
void *fbGetDisplayByIndex(int index)
{
	return (void *)(uintptr_t)(KIKI_FBDEV_DISPLAY_TAG | ((uint32_t)index & 0xffu));
}

/* Radium asks the fbdev helper for the panel size once and keeps it as its
 * display surface's dimensions; every later consumer derives from that copy
 * rather than re-querying. Reporting 0x0 therefore does not stay contained.
 * Radium falls back to its layout size for the projection, so the menus still
 * looked right, but the operator device-test pages that draw themselves through
 * the legacy 128x32 page pipeline size their sprite as
 * (surface_width, surface_width / 4) with no such fallback: a zero width
 * collapsed the quad to a point, and those pages presented black even though
 * their texture uploaded correctly. Other consumers divide by these values and
 * produced infinities. */
__attribute__((visibility("default")))
void fbGetDisplayGeometry(void *display, int *width, int *height)
{
	resolve_secondary_display();
	int secondary = kiki_secondary_index > 0 &&
		fbdev_index(display) == kiki_secondary_index;
	int primary_width = KIKI_FBDEV_PANEL_WIDTH;
	int primary_height = KIKI_FBDEV_PANEL_HEIGHT;
	(void)kiki_spike2_primary_display(&primary_width, &primary_height);
	if (width)
		*width = secondary ? kiki_secondary_width : primary_width;
	if (height)
		*height = secondary ? kiki_secondary_height : primary_height;
}

__attribute__((visibility("default")))
void *fbCreateWindow(
	void *display, int x, int y, int width, int height)
{
	(void)x;
	(void)y;
	(void)width;
	(void)height;
	return (void *)((uintptr_t)display | KIKI_FBDEV_WINDOW_TAG);
}

/*
 * Never pass the tagged fbdev handles into the real Vivante/Mesa EGL stack.
 * These are the twelve EGL entry points imported directly by Godzilla.  They
 * establish a benign headless context so display initialization can complete
 * without touching a host GPU or window system.
 */
__attribute__((visibility("default")))
void *eglGetDisplay(void *native_display)
{
	(void)native_display;
	return KIKI_EGL_DISPLAY;
}

__attribute__((visibility("default")))
unsigned eglInitialize(void *display, int *major, int *minor)
{
	(void)display;
	if (major)
		*major = 1;
	if (minor)
		*minor = 5;
	return 1;
}

__attribute__((visibility("default")))
unsigned eglBindAPI(unsigned api)
{
	(void)api;
	return 1;
}

__attribute__((visibility("default")))
unsigned eglChooseConfig(
	void *display, const int *attributes, void **configs,
	int config_size, int *config_count)
{
	(void)display;
	(void)attributes;
	if (config_count)
		*config_count = 1;
	if (configs && config_size > 0)
		configs[0] = KIKI_EGL_CONFIG;
	return 1;
}

__attribute__((visibility("default")))
void *eglCreateContext(
	void *display, void *config, void *shared_context, const int *attributes)
{
	(void)display;
	(void)config;
	(void)shared_context;
	(void)attributes;
	return KIKI_EGL_CONTEXT;
}

__attribute__((visibility("default")))
void *eglCreateWindowSurface(
	void *display, void *config, void *native_window, const int *attributes)
{
	(void)display;
	(void)config;
	(void)attributes;
	/* fbCreateWindow tags the native window with its fbdev display index. */
	return (void *)(uintptr_t)(KIKI_EGL_SURFACE_BASE |
	                           ((uintptr_t)native_window & 0xffu));
}

__attribute__((visibility("default")))
unsigned eglMakeCurrent(
	void *display, void *draw, void *read, void *context)
{
	(void)display;
	(void)read;
	(void)context;
	kiki_gl_guest_bind_window((unsigned)fbdev_index(draw));
	return 1;
}

/*
 * Radium's DisplayRenderer opens one glWindow per fbdev display it believes
 * exists: index 0 is the LCD, index 2 the CPU board's HDMI output (Star Wars
 * LE 2017's 4.3" playfield LCD, Stranger Things' projector). Each frame it
 * draws the secondary window's scene as a sprite over the default framebuffer
 * and swaps that window, then clears and draws the LCD frame and swaps the
 * primary. Every window shares this shim's single render target, so the
 * secondary swap is captured right here, at the window's native size, as
 * logical display 1; a window no profile declares is a phantom whose swap is
 * dropped (publishing it put a cleared frame between every real LCD frame).
 */
__attribute__((visibility("default")))
unsigned eglSwapBuffers(void *display, void *surface)
{
	(void)display;
	int index = fbdev_index(surface);
	if (index == 0) {
		kiki_gl_guest_present();
		return 1;
	}
	resolve_secondary_display();
	if (index == kiki_secondary_index)
		kiki_gl_guest_present_secondary(
			kiki_secondary_width, kiki_secondary_height);
	return 1;
}

__attribute__((visibility("default")))
unsigned eglTerminate(void *display)
{
	(void)display;
	return 1;
}

__attribute__((visibility("default")))
unsigned eglReleaseThread(void)
{
	return 1;
}

__attribute__((visibility("default")))
int eglGetError(void)
{
	return (int)KIKI_EGL_SUCCESS;
}

extern unsigned kiki_gl_guest_tex_direct(
	unsigned target, int width, int height, unsigned format, void **pixels);
extern unsigned kiki_gl_guest_tex_direct_map(
	unsigned target, int width, int height, unsigned format,
	void **logical, const unsigned *physical);
extern unsigned kiki_gl_guest_tex_direct_invalidate(unsigned target);

static unsigned kiki_glTexDirectVIV(
	unsigned target, int width, int height, unsigned format, void **pixels)
{
	return kiki_gl_guest_tex_direct(
		target, width, height, format, pixels);
}

static unsigned kiki_glTexDirectVIVMap(
	unsigned target, int width, int height, unsigned format,
	void **logical, const unsigned *physical)
{
	return kiki_gl_guest_tex_direct_map(
		target, width, height, format, logical, physical);
}

static unsigned kiki_glTexDirectInvalidateVIV(unsigned target)
{
	return kiki_gl_guest_tex_direct_invalidate(target);
}

__attribute__((visibility("default")))
kiki_proc_t eglGetProcAddress(const char *name)
{
	if (text_equal(name, "glTexDirectVIV"))
		return (kiki_proc_t)kiki_glTexDirectVIV;
	if (text_equal(name, "glTexDirectVIVMap"))
		return (kiki_proc_t)kiki_glTexDirectVIVMap;
	if (text_equal(name, "glTexDirectInvalidateVIV"))
		return (kiki_proc_t)kiki_glTexDirectInvalidateVIV;
	return (kiki_proc_t)0;
}
