/* Host-side test for the same media adapter that ships in the ARM guest.
 * No game files, GStreamer installation or decoder are required. */
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define check(expr) do { if (!(expr)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); abort(); \
} } while (0)

#ifdef _WIN32
#define vdprintf test_vdprintf
int test_vdprintf(int fd, const char *format, va_list args)
{
	return vfprintf(fd == 1 ? stdout : stderr, format, args);
}
#endif

static int text_equal(const char *a, const char *b) { return a && b && !strcmp(a, b); }
static int unit_rate_enabled(void) { return 0; }
#define video_trace(...) ((void)0)

#include "fakehost.c"
#include "platforms/spike2/guest/headless/spike2_video_adapter.inc"
#include "platforms/spike2/guest/headless/spike2_direct_media.inc"

struct playback {
	struct media_loop *loop;
	struct media_object *pipeline;
	struct media_buffer *retained;
	unsigned frames, idle, states, eos, errors, disposed;
};

static void need_data(void *source, unsigned count, void *data)
{
	(void)data;
	check(count);
	struct media_buffer *buffer = gst_buffer_new();
	check(buffer);
	buffer->size = clip_size;
	buffer->allocation = buffer->data = malloc(clip_size);
	check(buffer->data);
	for (unsigned i = 0; i < clip_size; ++i) buffer->data[i] = (uint8_t)i;
	check(!gst_app_src_push_buffer(source, buffer));
	check(!gst_app_src_end_of_stream(source));
}

static void handoff(void *sink, void *value, void *pad, void *user)
{
	struct playback *play = user;
	struct media_buffer *buffer = value;
	int width, height, format = 3;
	int64_t position;
	check(buffer && buffer->data && buffer->size == 64 * 48 * 3 / 2);
	check(buffer->duration && buffer->timestamp < 3 * frame_ns);
	check(gst_element_query_position(sink, &format, &position));
	check((uint64_t)position == buffer->timestamp);
	struct media_caps *caps = gst_pad_get_negotiated_caps(pad);
	check(gst_structure_get_int(gst_caps_get_structure(caps, 0), "width", &width));
	check(gst_structure_get_int(caps, "height", &height));
	check(width == 64 && height == 48);
	gst_caps_unref(caps);
	if (!play->frames++) {
		/* The game can retain the texture until after the source is closed. */
		play->retained = gst_mini_object_ref(&buffer->base);
		check(gst_element_send_event(play->pipeline,
			gst_event_new_seek(1., 3, 0, 2, frame_ns, 0, -1)));
	}
}

static int idle(void *data)
{
	((struct playback *)data)->idle++;
	return 0;
}

static void disconnected(void *data, void *closure)
{
	(void)closure;
	((struct playback *)data)->disposed++;
}

static int event(void *bus, void *value, void *user)
{
	struct playback *play = user;
	struct media_message *message = value;
	check(bus && message->source == play->pipeline);
	if (message->kind == 0x40) {
		int from, to, pending;
		gst_message_parse_state_changed(message, &from, &to, &pending);
		check(from != to && !pending);
		play->states++;
		return 1;
	}
	if (message->kind == 2) {
		struct media_error *error;
		char *debug;
		gst_message_parse_error(message, &error, &debug);
		check(error && error->message && !debug);
		g_error_free(error);
		play->errors++;
	} else {
		check(message->kind == 1);
		play->eos++;
	}
	/* A bus callback can tear down the active pipeline and the watch. */
	check(gst_element_set_state(play->pipeline, 1));
	gst_object_unref(play->pipeline);
	g_main_loop_quit(play->loop);
	return 0;
}

static void playback(int memory, int fail)
{
	memset(&host, 0, sizeof(host));
	host.decode_error = fail;
	struct playback play = {0};
	play.loop = g_main_loop_new(NULL, 0);
	play.pipeline = gst_pipeline_new("test");
	struct media_object *source = gst_element_factory_make(memory ? "appsrc" : "filesrc", "source");
	struct media_object *sink = gst_element_factory_make("fakesink", "sink");
	check(play.loop && play.pipeline && source && sink);
	gst_bin_add_many(play.pipeline, source, sink, NULL);
	check(gst_element_link_many(source, sink, NULL));
	if (memory) check(g_signal_connect_data(source, "need-data", need_data, &play, NULL, 0));
	else g_object_set(source, "location", __FILE__, NULL);
	check(g_signal_connect_data(sink, "handoff", handoff, &play, disconnected, 0));
	struct media_object *bus = gst_pipeline_get_bus(play.pipeline);
	unsigned watch = gst_bus_add_watch(bus, event, &play);
	check(watch);
	gst_object_unref(bus);
	check(gst_element_set_state(play.pipeline, 2));
	check(gst_element_set_state(play.pipeline, 3));
	/* A failed preroll may have posted its error by the time we get here. */
	if (!fail) {
		int format = 3;
		int64_t duration;
		check(gst_element_query_duration(sink, &format, &duration) && duration == 3 * frame_ns);
		check(!gst_element_seek(play.pipeline, -1., 3, 0, 2, 0, 0, -1));
		check(gst_element_set_state(play.pipeline, 3));
		check(gst_element_set_state(play.pipeline, 4));
	}
	check(g_idle_add(idle, &play));
	g_main_loop_run(play.loop);
	g_main_loop_unref(play.loop);
	check(!g_source_remove(watch));
	check(!watches && play.disposed == 1 && play.idle == 1);
	check(host.closed == 1 && host.opened == 1);
	if (fail) {
		check(play.errors == 1 && !play.eos && !play.frames && !host.released);
	} else {
		check(play.eos == 1 && !play.errors && play.frames == 3 && play.states >= 2);
		check(host.seeks == 1 && host.acquired == 3 && host.released == 2);
		check(play.retained && play.retained->caps->width == 64);
		gst_mini_object_unref(play.retained);
		check(host.released == host.acquired);
	}
}

static void release_from_handoff(void *sink, void *buffer, void *pad, void *data)
{
	(void)sink; (void)buffer; (void)pad;
	struct playback *play = data;
	play->frames++;
	gst_object_unref(play->pipeline);
}

static void finished(void *data, void *closure)
{
	disconnected(data, closure);
	g_main_loop_quit(((struct playback *)data)->loop);
}

static void shutdown_from_handoff(void)
{
	memset(&host, 0, sizeof(host));
	struct playback play = {0};
	play.loop = g_main_loop_new(NULL, 0);
	play.pipeline = gst_pipeline_new("handoff");
	struct media_object *source = gst_element_factory_make("filesrc", NULL);
	struct media_object *sink = gst_element_factory_make("fakesink", NULL);
	gst_bin_add_many(play.pipeline, source, sink, NULL);
	g_object_set(source, "location", __FILE__, NULL);
	check(g_signal_connect_data(sink, "handoff", release_from_handoff, &play, finished, 0));
	check(gst_element_set_state(play.pipeline, 4));
	g_main_loop_run(play.loop);
	g_main_loop_unref(play.loop);
	check(play.disposed == 1 && play.frames == 1);
	check(host.opened == 1 && host.closed == 1 && host.released == 1);
}

static void cancel_pending_messages(void)
{
	struct playback play = {0};
	play.pipeline = gst_pipeline_new("cancel");
	struct media_object *bus = gst_pipeline_get_bus(play.pipeline);
	unsigned watch = gst_bus_add_watch(bus, event, &play);
	check(watch && !gst_bus_add_watch(bus, event, &play));
	gst_object_unref(bus);
	check(gst_element_set_state(play.pipeline, 2));
	/* Pending state messages own the last references after the caller leaves. */
	gst_object_unref(play.pipeline);
	check(g_source_remove(watch) && !watches && !play.states);
}

int main(void)
{
	check(gst_init_check(NULL, NULL, NULL));
	for (int i = 0; i < 8; ++i) {
		playback(1, 0);
		playback(0, 0);
		playback(1, 1);
		shutdown_from_handoff();
		cancel_pending_messages();
	}
	struct media_object *pipeline = gst_pipeline_new(NULL);
	struct media_object *other = gst_pipeline_new(NULL);
	check(pipeline && other);
	check(direct_find(pipeline)->cookie && direct_find(other)->cookie &&
	      direct_find(pipeline)->cookie != direct_find(other)->cookie);
	check(!gst_element_set_state(pipeline, 4));
	gst_object_unref(other);
	gst_object_unref(pipeline);
	gst_deinit();
	puts("PASS: SPIKE 2 direct media callbacks, seeks, frame ownership and shutdown");
	return 0;
}
