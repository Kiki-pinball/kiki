/* Game-shaped GStreamer 0.10 harness for the vpudec substitute.
 * Builds: filesrc ! qtdemux ! queue ! vpudec ! fakesink (sync, handoff)
 * exactly as SpiVideoStreamDecoderBase does, prints every handoff with the
 * wall-clock and the buffer timestamp, loops once by seeking to 0, then
 * switches clips through READY -> location -> PLAYING. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <assert.h>

extern void fakehost_block_frames(int blocked) __attribute__((weak));
extern unsigned fakehost_packet_count(void) __attribute__((weak));
extern unsigned fakehost_redundant_acquire_count(void) __attribute__((weak));
extern uint32_t fakehost_last_packet_token(void) __attribute__((weak));
extern unsigned fakehost_packet_exchanges(void) __attribute__((weak));
extern unsigned fakehost_config_changes(void) __attribute__((weak));
extern unsigned kiki_video_test_config_inspections(void) __attribute__((weak));
extern uint32_t kiki_video_stream_cookie_for_token(uint32_t) __attribute__((weak));

typedef void *gpointer;
typedef int gboolean;
typedef unsigned int guint;
typedef uint64_t guint64;
typedef int64_t gint64;

extern void gst_init(int *argc, char ***argv);
extern gpointer gst_element_factory_make(const char *factory, const char *name);
extern gpointer gst_pipeline_new(const char *name);
extern void gst_bin_add_many(gpointer bin, ...);
extern gboolean gst_element_link_many(gpointer a, ...);
extern gboolean gst_element_link(gpointer a, gpointer b);
extern gpointer gst_element_get_static_pad(gpointer e, const char *name);
extern gboolean gst_pad_link(gpointer src, gpointer sink);
extern int gst_element_set_state(gpointer e, int state);
extern int gst_element_get_state(gpointer e, int *state, int *pending, guint64 timeout);
extern gpointer gst_pad_get_negotiated_caps(gpointer pad);
extern gpointer gst_caps_get_structure(gpointer caps, guint index);
extern gboolean gst_structure_get_int(gpointer s, const char *field, int *value);
extern char *gst_caps_to_string(gpointer caps);
extern void gst_caps_unref(gpointer caps);
extern void gst_object_unref(gpointer o);
extern gpointer gst_pipeline_get_bus(gpointer pipeline);
extern gpointer gst_bus_timed_pop_filtered(gpointer bus, guint64 timeout, int types);
extern int gst_message_get_type_wrap(gpointer m);
extern gpointer gst_event_new_seek(double rate, int format, int flags, int st, gint64 start, int et, gint64 stop);
extern gboolean gst_element_send_event(gpointer e, gpointer ev);
extern gboolean gst_element_seek(gpointer e, double rate, int format, int flags, int st, gint64 start, int et, gint64 stop);
extern gboolean gst_element_query_position(gpointer e, int *format, gint64 *pos);
extern gboolean gst_element_query_duration(gpointer e, int *format, gint64 *dur);
extern unsigned long g_signal_connect_data(gpointer instance, const char *signal, gpointer handler, gpointer data, gpointer destroy, int flags);
extern void g_object_set(gpointer object, const char *first, ...);
extern gpointer gst_mini_object_ref(gpointer o);
extern void gst_mini_object_unref(gpointer o);
extern const char *gst_pad_get_name_wrap(gpointer pad);
extern char *gst_object_get_name(gpointer o);
extern void g_free(gpointer p);
extern void gst_message_parse_error(gpointer m, gpointer *err, char **dbg);
extern void g_error_free(gpointer err);

#define GST_STATE_NULL 1
#define GST_STATE_READY 2
#define GST_STATE_PAUSED 3
#define GST_STATE_PLAYING 4
#define GST_FORMAT_TIME 3
#define GST_SEEK_TYPE_SET 2 /* GStreamer 0.10 */
#define GST_MESSAGE_EOS (1 << 0)
#define GST_MESSAGE_ERROR (1 << 1)
#define GST_MESSAGE_WARNING (1 << 2)
#define GST_MESSAGE_STATE_CHANGED (1 << 6)
#define BUF_DATA(b) (*(uint8_t **)((uint8_t *)(b) + 0x10u))
#define BUF_SIZE(b) (*(uint32_t *)((uint8_t *)(b) + 0x14u))
#define BUF_TS(b) (*(uint64_t *)((uint8_t *)(b) + 0x18u))
#define BUF_DUR(b) (*(uint64_t *)((uint8_t *)(b) + 0x20u))
#define MSG_TYPE(m) (*(uint32_t *)((uint8_t *)(m) + 0x10u))

static gpointer g_queue_element;
static gpointer g_current_frame;   /* like CompletedFrame: keep one reference */
static int g_handoffs;
static guint64 g_last_pts;
static struct timespec g_t0;

static double now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (t.tv_sec - g_t0.tv_sec) * 1000.0 + (t.tv_nsec - g_t0.tv_nsec) / 1e6;
}

static void on_pad_added(gpointer demux, gpointer pad, gpointer user)
{
	(void)demux; (void)user;
	char *name = gst_object_get_name(pad);
	gpointer sink = gst_element_get_static_pad(g_queue_element, "sink");
	int result = -99;
	if (name && strncmp(name, "video", 5) == 0)
		result = gst_pad_link(pad, sink);
	printf("[game] pad-added %s link=%d\n", name ? name : "?", result);
	g_free(name);
	gst_object_unref(sink);
}

static void on_handoff(gpointer sink, gpointer buffer, gpointer pad, gpointer user)
{
	(void)sink; (void)pad; (void)user;
	if (!g_handoffs) {
		const char *expected_text = getenv("HARNESS_FIRST_FRAME_DURATION_NS");
		if (expected_text) {
			guint64 expected = strtoull(expected_text, NULL, 10);
			/* Container time-base rounding may differ by a nanosecond. */
			assert(BUF_DUR(buffer) + 1 >= expected &&
			       BUF_DUR(buffer) <= expected + 1);
		}
	}
	g_handoffs++;
	g_last_pts = BUF_TS(buffer);
	printf("[game] handoff #%d at %8.1f ms  pts=%7.1f ms dur=%5.1f ms data=0x%08x size=%u\n",
		g_handoffs, now_ms(), BUF_TS(buffer) / 1e6, BUF_DUR(buffer) / 1e6,
		(unsigned)(uintptr_t)BUF_DATA(buffer), BUF_SIZE(buffer));
	fflush(stdout);
	gpointer previous = g_current_frame;
	g_current_frame = gst_mini_object_ref(buffer);
	if (previous)
		gst_mini_object_unref(previous);
}

static void report_caps(gpointer sink)
{
	gpointer pad = gst_element_get_static_pad(sink, "sink");
	gpointer caps = gst_pad_get_negotiated_caps(pad);
	if (caps) {
		int w = -1, h = -1;
		gpointer s = gst_caps_get_structure(caps, 0);
		gst_structure_get_int(s, "width", &w);
		gst_structure_get_int(s, "height", &h);
		char *text = gst_caps_to_string(caps);
		printf("[game] sink caps: %dx%d (%s)\n", w, h, text);
		g_free(text);
		gst_caps_unref(caps);
	} else {
		printf("[game] sink caps: NONE\n");
	}
	gst_object_unref(pad);
}

static int wait_message(gpointer bus, guint64 timeout_ns, const char *phase)
{
	for (;;) {
		gpointer m = gst_bus_timed_pop_filtered(bus, timeout_ns,
			GST_MESSAGE_EOS | GST_MESSAGE_ERROR | GST_MESSAGE_WARNING);
		if (!m) {
			printf("[game] %s: timeout waiting for EOS\n", phase);
			return -1;
		}
		uint32_t type = MSG_TYPE(m);
		if (type == GST_MESSAGE_ERROR) {
			gpointer err = NULL; char *dbg = NULL;
			gst_message_parse_error(m, &err, &dbg);
			printf("[game] %s: ERROR message: %s\n", phase, err ? *(char **)((uint8_t *)err + 8) : "?");
			printf("[game] debug: %s\n", dbg ? dbg : "");
			gst_mini_object_unref(m);
			return -2;
		}
		if (type == GST_MESSAGE_WARNING) {
			printf("[game] %s: warning message\n", phase);
			gst_mini_object_unref(m);
			continue;
		}
		printf("[game] %s: EOS at %8.1f ms after %d handoffs\n", phase, now_ms(), g_handoffs);
		gst_mini_object_unref(m);
		return 0;
	}
}

static int run(int argc, char **argv)
{
	if (argc < 3) {
		fprintf(stderr, "usage: harness clipA clipB\n");
		return 2;
	}
	clock_gettime(CLOCK_MONOTONIC, &g_t0);
	static int inited; if (!inited) { gst_init(&argc, &argv); inited = 1; }
	g_handoffs = 0;
	gpointer pipeline = gst_pipeline_new("video");
	gpointer src = gst_element_factory_make("filesrc", "src");
	gpointer demux = gst_element_factory_make("qtdemux", "demux");
	gpointer queue = gst_element_factory_make("queue", "videoqueue");
	gpointer dec = gst_element_factory_make("vpudec", "vpudec");
	gpointer sink = gst_element_factory_make("fakesink", "sink");
	printf("[game] elements src=%p demux=%p queue=%p vpudec=%p sink=%p\n", src, demux, queue, dec, sink);
	if (!src || !demux || !queue || !dec || !sink)
		return 3;
	g_queue_element = queue;
	g_object_set(src, "location", argv[1], NULL);
	g_object_set(dec, "output-format", 1, NULL);
	g_object_set(dec, "frame-plus", 1, NULL);
	g_object_set(sink, "sync", 1, NULL);
	g_object_set(sink, "signal-handoffs", 1, NULL);
	g_signal_connect_data(sink, "handoff", (gpointer)on_handoff, NULL, NULL, 0);
	g_signal_connect_data(demux, "pad-added", (gpointer)on_pad_added, NULL, NULL, 0);
	gst_bin_add_many(pipeline, src, demux, queue, dec, sink, NULL);
	printf("[game] link src-demux=%d\n", gst_element_link(src, demux));
	printf("[game] link queue-vpudec=%d vpudec-sink=%d\n", gst_element_link(queue, dec), gst_element_link(dec, sink));
	gpointer bus = gst_pipeline_get_bus(pipeline);

	/* InitializePipeline: PAUSED, wait for preroll, read the sink caps. */
	int r = gst_element_set_state(pipeline, GST_STATE_PAUSED);
	int state = 0, pending = 0;
	int g = gst_element_get_state(pipeline, &state, &pending, (guint64)5 * 1000000000ull);
	printf("[game] PAUSED set=%d get=%d state=%d pending=%d at %8.1f ms\n", r, g, state, pending, now_ms());
	if (getenv("HARNESS_EXPECT_CONFIG_FAILURE")) {
		assert(g == 0 && g_handoffs == 0 && fakehost_packet_count() == 0);
		gst_element_set_state(pipeline, GST_STATE_NULL);
		gst_object_unref(bus);
		gst_object_unref(pipeline);
		puts("[game] PASS: rejected CONFIG fails preroll without submitting packets");
		return 0;
	}
	report_caps(sink);
	assert(g == 1 && state == GST_STATE_PAUSED);
	usleep(200000); /* A parked preroll must not produce handoffs. */
	assert(g_handoffs == 0);
	if (fakehost_packet_count) {
		unsigned parked_packets = fakehost_packet_count();
		usleep(2300000);
		/* A full frame queue stays full until playback or cancellation.
		 * A timeout must not bypass backpressure during a long pause. */
		assert(fakehost_packet_count() == parked_packets);
		assert(g_handoffs == 0);
		printf("[game] PASS: long preroll pause admits no excess packets\n");
	}
	{ int f = GST_FORMAT_TIME; gint64 dur = -1; int ok = gst_element_query_duration(pipeline, &f, &dur);
	  printf("[game] duration query after PAUSED: ok=%d dur=%.1f ms\n", ok, dur / 1e6); }
	r = gst_element_set_state(pipeline, GST_STATE_PLAYING);
	printf("[game] PLAYING set=%d at %8.1f ms\n", r, now_ms());
	for (int q = 0; q < 6; q++) { int f = GST_FORMAT_TIME; gint64 pos = -1; usleep(150000);
		int ok = gst_element_query_position(pipeline, &f, &pos);
		printf("[game] position query at %8.1f ms: ok=%d pos=%.1f ms\n", now_ms(), ok, pos / 1e6); }
	gst_element_set_state(pipeline, GST_STATE_PAUSED);
	assert(gst_element_get_state(pipeline, &state, &pending, 5000000000ull) == 1);
	int paused_handoffs = g_handoffs;
	usleep(300000);
	assert(g_handoffs == paused_handoffs);
	assert(gst_element_set_state(pipeline, GST_STATE_PLAYING) != 0);
	if (wait_message(bus, (guint64)8 * 1000000000ull, "clip A play 1") != 0) return 4;
	int fmt = GST_FORMAT_TIME; gint64 pos = -1;
	gst_element_query_position(pipeline, &fmt, &pos);
	printf("[game] position after EOS: %.1f ms\n", pos / 1e6);

	/* Loop: flushing seek to 0 (gst_element_seek on the pipeline). */
	int handoffs_before = g_handoffs;
	r = gst_element_seek(pipeline, 1.0, GST_FORMAT_TIME, 1 /* FLUSH */, GST_SEEK_TYPE_SET, 0, 0 /* NONE */, -1);
	printf("[game] seek to 0 -> %d at %8.1f ms\n", r, now_ms());
	if (wait_message(bus, (guint64)8 * 1000000000ull, "clip A play 2 (loop)") != 0) return 5;
	printf("[game] loop delivered %d handoffs\n", g_handoffs - handoffs_before);

	/* Change clip through the same state sequence used by the game. */
	handoffs_before = g_handoffs;
	gst_element_seek(pipeline, 1.0, GST_FORMAT_TIME, 1, GST_SEEK_TYPE_SET, 0, 0, -1);
	r = gst_element_set_state(pipeline, GST_STATE_READY);
	printf("[game] READY -> %d at %8.1f ms\n", r, now_ms());
	g_object_set(src, "location", argv[2], NULL);
	r = gst_element_set_state(pipeline, GST_STATE_PAUSED);
	g = gst_element_get_state(pipeline, &state, &pending, (guint64)5 * 1000000000ull);
	printf("[game] clip B PAUSED set=%d get=%d state=%d at %8.1f ms\n", r, g, state, now_ms());
	report_caps(sink);
	r = gst_element_set_state(pipeline, GST_STATE_PLAYING);
	/* Mid-clip restart while PLAYING: the game's mode switch. */
	if (wait_message(bus, (guint64)700 * 1000000ull, "clip B first 700 ms") != -1) return 6;
	printf("[game] clip B mid-clip seek to 0 at %8.1f ms after %d handoffs\n", now_ms(), g_handoffs - handoffs_before);
	handoffs_before = g_handoffs;
	{
		/* Force frame acquisition to wait while a flushing seek interrupts
		 * the source. A need-data callback must yield its streaming lock. */
		assert(fakehost_block_frames);
		fakehost_block_frames(1);
		usleep(300000);
		/* HARNESS_RATE=<x>: the game's rate change (query position, then
		 * gst_element_send_event(SEEK rate=x start=position)). */
		const char *rate_text = getenv("HARNESS_RATE");
		double rate = rate_text ? atof(rate_text) : 1.0;
		if (rate != 1.0) {
			gint64 pos = 0; int fmt = GST_FORMAT_TIME;
			gst_element_query_position(pipeline, &fmt, &pos);
			gpointer ev = gst_event_new_seek(rate, GST_FORMAT_TIME, 3, GST_SEEK_TYPE_SET, pos, 0, -1);
			r = gst_element_send_event(sink, ev);
			printf("[game] rate seek %.2f at %lld ms -> %d\n", rate, (long long)(pos / 1000000), r);
		} else {
			r = gst_element_seek(pipeline, 1.0, GST_FORMAT_TIME, 1, GST_SEEK_TYPE_SET, 0, 0, -1);
		}
		assert(r != 0);
		handoffs_before = g_handoffs;
		fakehost_block_frames(0);
	}
	printf("[game] seek -> %d at %8.1f ms\n", r, now_ms());
	if (wait_message(bus, (guint64)12 * 1000000000ull, "clip B play after seek") != 0) return 7;
	printf("[game] clip B delivered %d handoffs after the seek\n", g_handoffs - handoffs_before);
	assert(g_handoffs > handoffs_before);

	/* Repeated nonzero song-sync corrections must return frames from the
	 * requested segment rather than success with no visible output. */
	static const gint64 positions[] = {800000000, 200000000, 1100000000, 400000000};
	for (unsigned i = 0; i < 12; ++i) {
		gint64 target = positions[i % 4];
		assert(gst_element_seek(pipeline, 1.0, GST_FORMAT_TIME, 1,
			GST_SEEK_TYPE_SET, target, 0, -1));
		int before = g_handoffs;
		usleep(200000);
		assert(gst_element_set_state(pipeline, GST_STATE_PAUSED) != 0);
		assert(gst_element_get_state(pipeline, &state, &pending, 5000000000ull) == 1);
		assert(g_handoffs > before);
		assert(g_last_pts >= (guint64)target && g_last_pts < (guint64)target + 500000000);
		assert(gst_element_set_state(pipeline, GST_STATE_PLAYING) != 0);
	}
	printf("[game] PASS: 12 nonzero song-sync seeks delivered in-segment frames\n");

	/* Stop while acquisition has no output, then restart the same object. */
	fakehost_block_frames(1);
	assert(gst_element_seek(pipeline, 1.0, GST_FORMAT_TIME, 1,
		GST_SEEK_TYPE_SET, 0, 0, -1));
	usleep(100000);
	assert(gst_element_set_state(pipeline, GST_STATE_READY) != 0);
	fakehost_block_frames(0);
	assert(gst_element_set_state(pipeline, GST_STATE_PAUSED) != 0);
	assert(gst_element_get_state(pipeline, &state, &pending, 5000000000ull) == 1);

	gst_element_set_state(pipeline, GST_STATE_NULL);
	if (g_current_frame) { gst_mini_object_unref(g_current_frame); g_current_frame = NULL; }
	gst_object_unref(bus);
	gst_object_unref(pipeline);
	printf("[game] done, total handoffs %d at %8.1f ms\n", g_handoffs, now_ms());
	return 0;
}

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	/* Two pipelines in a row: the game also changes clips by tearing one
	 * down and building another with a fresh vpudec. */
	int r = run(argc, argv);
	if (r) return r;
	if (getenv("HARNESS_EXPECT_CONFIG_FAILURE"))
		return r;
	printf("[game] ===== second pipeline =====\n");
	fflush(stdout);
	r = run(argc, argv);
	if (!r) {
		assert(fakehost_last_packet_token && kiki_video_stream_cookie_for_token);
		uint32_t token = fakehost_last_packet_token();
		assert(token != 0 && kiki_video_stream_cookie_for_token(token) == 0);
		printf("[game] PASS: proxy playback creates no legacy packet route\n");
	}
	const char *mode = getenv("KIKI_SPIKE2_VIDEO");
	if (!r && mode && strcmp(mode, "direct") == 0) {
		assert(fakehost_redundant_acquire_count);
		assert(fakehost_redundant_acquire_count() == 0u);
		printf("[game] PASS: no empty acquire after the last available frame\n");
		assert(fakehost_packet_exchanges && kiki_video_test_config_inspections);
		assert(fakehost_packet_exchanges() == fakehost_packet_count());
		assert(kiki_video_test_config_inspections() < fakehost_packet_count() / 10u);
		printf("[game] PASS: %u packets use combined exchanges; %u codec inspections\n",
			fakehost_packet_count(), kiki_video_test_config_inspections());
		const char *changed = getenv("HARNESS_REQUIRE_CONFIG_CHANGE");
		if (changed && strcmp(changed, "1") == 0) {
			assert(fakehost_config_changes && fakehost_config_changes() >= 2u);
			printf("[game] PASS: changed codec data negotiated %u times\n",
				fakehost_config_changes());
		}
	}
	return r;
}
