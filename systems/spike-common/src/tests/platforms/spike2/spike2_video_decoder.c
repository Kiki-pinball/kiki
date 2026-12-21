#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "video/kiki_video_decoder.h"
#include "host/host_thread.h"
#include "tests/video/h264_bframes.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>

#if defined(__linux__)
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#endif

static int failures;

typedef struct lifecycle_call {
	kiki_video_manager_t *manager;
	atomic_int *ready;
	atomic_int *go;
	kiki_video_status_t status;
} lifecycle_call_t;

typedef struct exchange_call {
	kiki_video_manager_t *manager;
	const uint8_t *message;
	size_t message_bytes;
	atomic_int returned;
	kiki_video_status_t status;
	int response_status;
} exchange_call_t;

static void await_lifecycle_gate(lifecycle_call_t *call)
{
	atomic_fetch_add_explicit(call->ready, 1, memory_order_release);
	while (!atomic_load_explicit(call->go, memory_order_acquire))
		host_thread_yield();
}

static void concurrent_start(void *argument)
{
	lifecycle_call_t *call = (lifecycle_call_t *)argument;
	await_lifecycle_gate(call);
	call->status = kiki_video_manager_start(call->manager);
}

static void concurrent_stop(void *argument)
{
	lifecycle_call_t *call = (lifecycle_call_t *)argument;
	await_lifecycle_gate(call);
	kiki_video_manager_stop(call->manager);
}

static void concurrent_exchange(void *argument)
{
	exchange_call_t *call = (exchange_call_t *)argument;
	uint8_t *response = NULL;
	size_t response_bytes = 0;
	call->status = kiki_video_manager_exchange(
		call->manager, call->message, call->message_bytes,
		&response, &response_bytes);
	if (response_bytes == sizeof(kiki_video_acquire_response_t))
		call->response_status =
			((kiki_video_acquire_response_t *)response)->status;
	kiki_video_free(response);
	atomic_store_explicit(&call->returned, 1, memory_order_release);
}

static void concurrent_reset(void *argument)
{
	exchange_call_t *call = argument;
	call->status = kiki_video_manager_reset(call->manager);
	atomic_store_explicit(&call->returned, 1, memory_order_release);
}

static void check_result(int passed, const char *expression, int line)
{
	if (!passed) {
		fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expression);
		++failures;
	}
}

#define CHECK(expression) check_result((expression) != 0, #expression, __LINE__)

static void check_software_backend_start(kiki_video_status_t status)
{
#if defined(KIKI_TEST_FFMPEG_PACKET)
	CHECK(status == KIKI_VIDEO_STATUS_OK);
#else
	CHECK(status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
#endif
}

static uint8_t *build_config_message(uint32_t stream_cookie,
	const uint8_t *avcc, uint32_t avcc_bytes, size_t *out_bytes)
{
	kiki_video_message_header_t header;
	kiki_video_config_payload_t config;
	size_t bytes = sizeof(header) + sizeof(config) + avcc_bytes;
	uint8_t *message = (uint8_t *)malloc(bytes);

	if (!message) {
		return NULL;
	}
	header.magic = KIKI_VIDEO_PROTOCOL_MAGIC;
	header.version = KIKI_VIDEO_PROTOCOL_VERSION;
	header.op = KIKI_VIDEO_OP_CONFIG;
	header.payload_bytes = (uint32_t)(sizeof(config) + avcc_bytes);
	config.stream_cookie = stream_cookie;
	config.extradata_bytes = avcc_bytes;
	memcpy(message, &header, sizeof(header));
	memcpy(message + sizeof(header), &config, sizeof(config));
	if (avcc_bytes)
		memcpy(message + sizeof(header) + sizeof(config), avcc,
			avcc_bytes);
	*out_bytes = bytes;
	return message;
}

static uint8_t *build_packet_message(uint32_t stream_cookie, uint32_t token,
	uint64_t timestamp_ns, uint32_t flags, const uint8_t *encoded,
	uint32_t encoded_bytes, size_t *out_bytes)
{
	kiki_video_message_header_t header;
	kiki_video_packet_payload_t packet;
	size_t bytes = sizeof(header) + sizeof(packet) + encoded_bytes;
	uint8_t *message = (uint8_t *)malloc(bytes);

	if (!message) {
		return NULL;
	}
	header.magic = KIKI_VIDEO_PROTOCOL_MAGIC;
	header.version = KIKI_VIDEO_PROTOCOL_VERSION;
	header.op = KIKI_VIDEO_OP_PACKET;
	header.payload_bytes = (uint32_t)(sizeof(packet) + encoded_bytes);
	packet.stream_cookie = stream_cookie;
	packet.token = token;
	packet.timestamp_ns = timestamp_ns;
	packet.flags = flags;
	packet.encoded_bytes = encoded_bytes;
	memcpy(message, &header, sizeof(header));
	memcpy(message + sizeof(header), &packet, sizeof(packet));
	if (encoded_bytes)
		memcpy(message + sizeof(header) + sizeof(packet),
			encoded, encoded_bytes);
	*out_bytes = bytes;
	return message;
}

static uint8_t *build_close_message(uint32_t stream_cookie, size_t *out_bytes)
{
	kiki_video_message_header_t header;
	kiki_video_reset_payload_t close_payload;
	size_t bytes = sizeof(header) + sizeof(close_payload);
	uint8_t *message = (uint8_t *)malloc(bytes);

	if (!message)
		return NULL;
	header.magic = KIKI_VIDEO_PROTOCOL_MAGIC;
	header.version = KIKI_VIDEO_PROTOCOL_VERSION;
	header.op = KIKI_VIDEO_OP_CLOSE_STREAM;
	header.payload_bytes = sizeof(close_payload);
	close_payload.stream_cookie = stream_cookie;
	memcpy(message, &header, sizeof(header));
	memcpy(message + sizeof(header), &close_payload, sizeof(close_payload));
	*out_bytes = bytes;
	return message;
}

static uint8_t *build_acquire_message(uint32_t stream_cookie, uint32_t token,
	size_t *out_bytes)
{
	kiki_video_message_header_t header;
	kiki_video_acquire_payload_t acquire;
	size_t bytes = sizeof(header) + sizeof(acquire);
	uint8_t *message = (uint8_t *)malloc(bytes);

	if (!message) {
		return NULL;
	}
	header.magic = KIKI_VIDEO_PROTOCOL_MAGIC;
	header.version = KIKI_VIDEO_PROTOCOL_VERSION;
	header.op = KIKI_VIDEO_OP_ACQUIRE_FRAME;
	header.payload_bytes = sizeof(acquire);
	acquire.stream_cookie = stream_cookie;
	acquire.token = token;
	memcpy(message, &header, sizeof(header));
	memcpy(message + sizeof(header), &acquire, sizeof(acquire));
	*out_bytes = bytes;
	return message;
}

static uint8_t *build_release_message(uint32_t sentinel, size_t *out_bytes)
{
	kiki_video_message_header_t header;
	kiki_video_release_payload_t release;
	size_t bytes = sizeof(header) + sizeof(release);
	uint8_t *message = (uint8_t *)malloc(bytes);

	if (!message) {
		return NULL;
	}
	header.magic = KIKI_VIDEO_PROTOCOL_MAGIC;
	header.version = KIKI_VIDEO_PROTOCOL_VERSION;
	header.op = KIKI_VIDEO_OP_RELEASE_FRAME;
	header.payload_bytes = sizeof(release);
	release.sentinel = sentinel;
	memcpy(message, &header, sizeof(header));
	memcpy(message + sizeof(header), &release, sizeof(release));
	*out_bytes = bytes;
	return message;
}

static void test_conversion(void)
{
	static const uint8_t avcc[] = {
		1, 0x42, 0xc0, 0x0a, 0xff, 0xe1,
		0, 4, 0x67, 0x42, 0xc0, 0x0a,
		1, 0, 3, 0x68, 0xce, 0x0f
	};
	static const uint8_t expected_config[] = {
		0, 0, 0, 1, 0x67, 0x42, 0xc0, 0x0a,
		0, 0, 0, 1, 0x68, 0xce, 0x0f
	};
	static const uint8_t packet[] = {
		0, 0, 0, 3, 0x65, 0x11, 0x22,
		0, 0, 0, 2, 0x06, 0x80
	};
	static const uint8_t expected_packet[] = {
		0, 0, 0, 1, 0x65, 0x11, 0x22,
		0, 0, 0, 1, 0x06, 0x80
	};
	static const uint8_t hvcc[] = {
		1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 3, 3,
		0xa0, 0, 1, 0, 2, 0x40, 0x01,
		0xa1, 0, 1, 0, 2, 0x42, 0x01,
		0xa2, 0, 1, 0, 2, 0x44, 0x01,
	};
	static const uint8_t expected_hevc_config[] = {
		0, 0, 0, 1, 0x40, 0x01,
		0, 0, 0, 1, 0x42, 0x01,
		0, 0, 0, 1, 0x44, 0x01,
	};
	static const uint8_t hevc_config_with_sei[] = {
		0, 0, 0, 1, 0x40, 0x01,
		0, 0, 0, 1, 0x4e, 0x01, 0xaa,
		0, 0, 0, 1, 0x42, 0x01,
		0, 0, 0, 1, 0x44, 0x01,
	};
	uint8_t *annexb = NULL;
	size_t annexb_bytes = 0;
	uint8_t nal_length_bytes = 0;
	uint32_t profile_idc = 0;

	CHECK(sizeof(kiki_video_message_header_t) == 12);
	CHECK(sizeof(kiki_video_packet_payload_t) == 24);
	CHECK(kiki_video_avcc_config_to_annexb(avcc, sizeof(avcc), &annexb,
		&annexb_bytes, &nal_length_bytes) == KIKI_VIDEO_STATUS_OK);
	CHECK(nal_length_bytes == 4);
	CHECK(annexb_bytes == sizeof(expected_config));
	CHECK(annexb && memcmp(annexb, expected_config,
		sizeof(expected_config)) == 0);
	kiki_video_free(annexb);
	annexb = NULL;
	CHECK(kiki_video_hvcc_config_to_annexb(hvcc, sizeof(hvcc),
		&annexb, &annexb_bytes, &nal_length_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(nal_length_bytes == 4);
	CHECK(annexb_bytes == sizeof(expected_hevc_config));
	CHECK(annexb && memcmp(annexb, expected_hevc_config,
		sizeof(expected_hevc_config)) == 0);
	kiki_video_free(annexb);
	annexb = NULL;
	CHECK(kiki_video_hevc_profile_idc_from_hvcc(
		hvcc, sizeof(hvcc), &profile_idc) == KIKI_VIDEO_STATUS_OK);
	CHECK(profile_idc == 1);
	CHECK(kiki_video_hevc_profile_idc_from_hvcc(
		hvcc, 22, &profile_idc) == KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	CHECK(kiki_video_hevc_sequence_header_from_annexb(
		hevc_config_with_sei, sizeof(hevc_config_with_sei),
		&annexb, &annexb_bytes) == KIKI_VIDEO_STATUS_OK);
	CHECK(annexb_bytes == sizeof(expected_hevc_config));
	CHECK(annexb && memcmp(annexb, expected_hevc_config,
		sizeof(expected_hevc_config)) == 0);
	kiki_video_free(annexb);
	annexb = NULL;
	CHECK(kiki_video_hevc_sequence_header_from_annexb(
		expected_hevc_config, sizeof(expected_hevc_config) - 6,
		&annexb, &annexb_bytes) == KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	CHECK(kiki_video_hevc_sequence_header_from_annexb(
		expected_hevc_config + 1, sizeof(expected_hevc_config) - 1,
		&annexb, &annexb_bytes) == KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	CHECK(kiki_video_hvcc_config_to_annexb(
		hvcc, sizeof(hvcc) - 1, &annexb, &annexb_bytes,
		&nal_length_bytes) == KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	CHECK(kiki_video_avcc_packet_to_annexb(packet, sizeof(packet), 4,
		&annexb, &annexb_bytes) == KIKI_VIDEO_STATUS_OK);
	CHECK(annexb_bytes == sizeof(expected_packet));
	CHECK(annexb && memcmp(annexb, expected_packet,
		sizeof(expected_packet)) == 0);
	kiki_video_free(annexb);
	annexb = NULL;
	CHECK(kiki_video_avcc_packet_to_annexb(packet, sizeof(packet) - 1, 4,
		&annexb, &annexb_bytes) == KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	CHECK(kiki_video_avcc_config_to_annexb(avcc, sizeof(avcc) - 1,
		&annexb, &annexb_bytes, &nal_length_bytes) ==
		KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
}

static void test_config_validation_before_queueing(void)
{
	static const uint8_t avcc[] = {
		1, 0x42, 0xc0, 0x0a, 0xff, 0xe1,
		0, 4, 0x67, 0x42, 0xc0, 0x0a,
		1, 0, 3, 0x68, 0xce, 0x0f
	};
	kiki_video_manager_t *manager = NULL;
	CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
	kiki_video_status_t started = kiki_video_manager_start(manager);
	CHECK(started == KIKI_VIDEO_STATUS_OK ||
		started == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	kiki_video_manager_test_pause_worker(manager, 1);
	/* AVCC must be complete before a setup request can enter the queue. */
	for (uint32_t bytes = 0; bytes <= sizeof(avcc); ++bytes) {
		size_t message_bytes;
		uint8_t *message = build_config_message(101, avcc, bytes, &message_bytes);
		CHECK(message != NULL);
		CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
			(bytes == sizeof(avcc) ? KIKI_VIDEO_STATUS_OK :
			 KIKI_VIDEO_STATUS_PROTOCOL_ERROR));
		free(message);
	}
	kiki_video_manager_stats_t stats;
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.queued_jobs == 1u && stats.submitted_configs == 1u);
	kiki_video_manager_destroy(manager);
}

static void test_protocol_and_limits(void)
{
	static const uint8_t encoded[] = { 0, 0, 0, 1, 0x65 };
	kiki_video_manager_config_t config;
	kiki_video_manager_t *manager = NULL;
	kiki_video_status_t start_status;
	uint8_t *message;
	size_t message_bytes;
	kiki_video_message_header_t *header;
	kiki_video_packet_payload_t *packet;
	kiki_video_manager_stats_t stats;

	kiki_video_manager_config_init(&config);
	config.max_queue_bytes = 32;
	CHECK(kiki_video_manager_create(&config, &manager) ==
		KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK ||
		start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	message = build_packet_message(1, 10, 20, 0, encoded,
		sizeof(encoded), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_QUEUE_FULL);
	header = (kiki_video_message_header_t *)message;
	header->magic = 0;
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	header->magic = KIKI_VIDEO_PROTOCOL_MAGIC;
	packet = (kiki_video_packet_payload_t *)(message + sizeof(*header));
	packet->flags = KIKI_VIDEO_PACKET_FLAG_DISCONTINUITY;
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_QUEUE_FULL);
	packet->flags = UINT32_C(2);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	packet->flags = KIKI_VIDEO_PACKET_FLAG_NONE;
	packet->encoded_bytes = KIKI_VIDEO_MAX_PACKET_BYTES + 1u;
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	free(message);
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.dropped_queue == 2);
	CHECK(stats.protocol_errors == 3);
	if (start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE) {
		char error[512];
		CHECK(kiki_video_manager_copy_last_error(manager, error,
			sizeof(error)) > 1);
	}
	kiki_video_manager_destroy(manager);
}

static void test_software_ffmpeg_is_the_no_device_default(void)
{
	kiki_video_manager_t *manager = NULL;
	kiki_video_manager_stats_t stats;
	kiki_video_manager_config_t config;
	kiki_video_manager_config_init(&config);
	/* This retained ABI field must not turn a normal decoder request into
	 * a dependency on a separately installed reference library. */
	config.module_path = "deliberately-missing-legacy-video-decoder";

	CHECK(kiki_video_manager_create(&config, &manager) == KIKI_VIDEO_STATUS_OK);
	kiki_video_status_t start_status = kiki_video_manager_start(manager);
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.preferred_backend == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE);
#if defined(KIKI_TEST_FFMPEG_PACKET)
	CHECK(start_status == KIKI_VIDEO_STATUS_OK);
	CHECK(stats.backend_available && stats.backend_mask == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE);
#else
	CHECK(start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	CHECK(!stats.backend_available && stats.backend_mask == KIKI_VIDEO_BACKEND_NONE);
	char error[512] = "";
	CHECK(kiki_video_manager_copy_last_error(manager, error, sizeof(error)) > 1);
	CHECK(strstr(error, "FFmpeg packet support") != NULL);
#endif
	kiki_video_manager_destroy(manager);
}

static void test_null_packet_protocol(void)
{
	static const uint8_t byte = 0x65;
	kiki_video_manager_t *manager = NULL;
	kiki_video_status_t start_status;
	uint8_t *message;
	size_t message_bytes;

	CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK ||
		start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	message = build_packet_message(7, 0, 0,
		KIKI_VIDEO_PACKET_FLAG_NULL, NULL, 0, &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	message = build_packet_message(7, 0, 0,
		KIKI_VIDEO_PACKET_FLAG_NULL, &byte, 1, &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	free(message);
	message = build_packet_message(7, 1, 0,
		UINT32_C(0x40000000), &byte, 1, &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	free(message);
	kiki_video_manager_destroy(manager);
}

static void test_frame_lookup_and_routes(void)
{
	static const uint8_t frame_a[16] = {
		1, 2, 3, 255, 4, 5, 6, 255,
		7, 8, 9, 255, 10, 11, 12, 255
	};
	static const uint8_t frame_b[16] = {
		20, 21, 22, 255, 23, 24, 25, 255,
		26, 27, 28, 255, 29, 30, 31, 255
	};
	static const uint8_t frame_c[16] = {
		40, 41, 42, 255, 43, 44, 45, 255,
		46, 47, 48, 255, 49, 50, 51, 255
	};
	static const uint8_t padded_frame[8] = {
		60, 61, 62, 255, 63, 64, 65, 255,
	};
	static const uint8_t encoded[] = { 0, 0, 0, 1, 0x65 };
	kiki_video_manager_config_t config;
	kiki_video_manager_t *manager = NULL;
	kiki_video_frame_view_t view;
	kiki_video_status_t start_status;
	uint8_t *message;
	size_t message_bytes;

	kiki_video_manager_config_init(&config);
	config.max_queue_bytes = 1024;
	config.max_frame_store_bytes = UINT32_MAX;
	CHECK(kiki_video_manager_create(&config, &manager) ==
		KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK ||
		start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 11, 100, 1000,
		2, 2, frame_a, sizeof(frame_a)) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_lock_frame(manager, 11, 100, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 11 && view.token == 100);
	CHECK(view.rgba_bytes == sizeof(frame_a));
	CHECK(memcmp(view.rgba, frame_a, sizeof(frame_a)) == 0);
	/* Uploads pin a slot rather than serializing all decoder publication. */
	CHECK(kiki_video_manager_test_publish_rgba(manager, 11, 101, 2000,
		2, 2, frame_b, sizeof(frame_b)) == KIKI_VIDEO_STATUS_OK);
	CHECK(memcmp(view.rgba, frame_a, sizeof(frame_a)) == 0);
	kiki_video_manager_unlock_frame(manager, &view);

	CHECK(kiki_video_manager_lock_frame(manager, 11, 999, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.token == 101 && view.timestamp_ns == 2000);
	kiki_video_manager_unlock_frame(manager, &view);
	/* No route and one stream at this size: the fallback is unambiguous. */
	CHECK(kiki_video_manager_lock_frame(manager, 0, 777, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 11 && view.token == 101);
	kiki_video_manager_unlock_frame(manager, &view);

	CHECK(kiki_video_manager_test_publish_rgba(manager, 22, 200, 3000,
		2, 2, frame_c, sizeof(frame_c)) == KIKI_VIDEO_STATUS_OK);
	/* An exact token remains safe even when two streams share dimensions and
	 * no recent submit route exists. */
	CHECK(kiki_video_manager_lock_frame(manager, 0, 200, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 22 && view.token == 200);
	kiki_video_manager_unlock_frame(manager, &view);
	/* Same-size streams must not be crossed without a token route. */
	CHECK(kiki_video_manager_lock_frame(manager, 0, 778, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_NOT_FOUND);

	CHECK(kiki_video_manager_test_publish_rgba(manager, 33, 300, 3500,
		2, 1, padded_frame, sizeof(padded_frame)) == KIKI_VIDEO_STATUS_OK);
	/* Hardware direct textures can be wider than their decoded video frame. */
	CHECK(kiki_video_manager_lock_frame(manager, 0, 779, 4, 1, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 33 && view.width == 2 && view.height == 1);
	kiki_video_manager_unlock_frame(manager, &view);
	/* A routed direct texture may be a scaled presentation surface rather than
	 * the decoder's native dimensions. Preserve the decoded frame for the
	 * renderer to convert instead of treating it as absent. */
	CHECK(kiki_video_manager_lock_frame(manager, 33, 300, 1, 1, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 33 && view.width == 2 && view.height == 1);
	kiki_video_manager_unlock_frame(manager, &view);

	message = build_packet_message(11, 900, 4000, 0, encoded,
		sizeof(encoded), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	/* Route is visible before decode; use the latest frame from that stream. */
	CHECK(kiki_video_manager_lock_frame(manager, 0, 900, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 11 && view.token == 101);
	kiki_video_manager_unlock_frame(manager, &view);

	message = build_packet_message(22, 901, 5000, 0, encoded,
		sizeof(encoded), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	CHECK(kiki_video_manager_lock_frame(manager, 0, 901, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 22 && view.token == 200);
	kiki_video_manager_unlock_frame(manager, &view);

	/* Present-time direct-texture refreshes use an explicit stream cookie with
	 * token zero. That selects the stream's newest frame while preserving exact
	 * token selection for the immediate map-time request. */
	CHECK(kiki_video_manager_test_publish_rgba(manager, 11, 102, 6000,
		2, 2, frame_b, sizeof(frame_b)) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 22, 201, 7000,
		2, 2, frame_c, sizeof(frame_c)) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_lock_frame(manager, 11, 0, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 11 && view.token == 102);
	kiki_video_manager_unlock_frame(manager, &view);
	CHECK(kiki_video_manager_lock_frame(manager, 22, 0, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 22 && view.token == 201);
	kiki_video_manager_unlock_frame(manager, &view);
	CHECK(kiki_video_manager_lock_frame(manager, 11, 100, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 11 && view.token == 100);
	kiki_video_manager_unlock_frame(manager, &view);
	kiki_video_manager_destroy(manager);
}

static void test_frame_sentinel_exchange(void)
{
	static const uint8_t frame[16] = {
		1, 2, 3, 255, 4, 5, 6, 255,
		7, 8, 9, 255, 10, 11, 12, 255
	};
	kiki_video_manager_config_t config;
	kiki_video_manager_t *manager = NULL;
	kiki_video_status_t start_status;
	kiki_video_acquire_response_t *acquire;
	kiki_video_frame_view_t view;
	enum { sentinel_capacity = 64 };
	uint32_t sentinels[sentinel_capacity];
	uint8_t *message;
	uint8_t *response;
	size_t message_bytes;
	size_t response_bytes;

	kiki_video_manager_config_init(&config);
	config.max_frame_slots = sentinel_capacity + 1u;
	config.max_frame_store_bytes = (sentinel_capacity + 1u) * sizeof(frame);
	CHECK(kiki_video_manager_create(&config, &manager) ==
		KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK ||
		start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);

	message = build_acquire_message(55, 999, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	CHECK(response_bytes == sizeof(kiki_video_acquire_response_t));
	acquire = (kiki_video_acquire_response_t *)response;
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	free(response);
	free(message);

	CHECK(kiki_video_manager_test_publish_rgba(manager, 55, 100, 1234,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OK);
	message = build_acquire_message(55, 100, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	acquire = (kiki_video_acquire_response_t *)response;
	CHECK(response_bytes == sizeof(*acquire));
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
	CHECK(acquire && acquire->sentinel > UINT32_C(0x10000000));
	CHECK(acquire && acquire->width == 2 && acquire->height == 2);
	CHECK(acquire && acquire->stride_bytes == 8 && acquire->format == 26);
	CHECK(acquire && acquire->pts == 1234);
	uint32_t first_sentinel = acquire ? acquire->sentinel : 0;
	free(response);
	free(message);

	CHECK(kiki_video_manager_test_publish_rgba(manager, 55, 101, 2345,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_lock_frame(manager, 0, first_sentinel,
		2, 2, &view) == KIKI_VIDEO_STATUS_OK);
	CHECK(view.token == 100 && view.timestamp_ns == 1234);
	kiki_video_manager_unlock_frame(manager, &view);

	message = build_release_message(first_sentinel, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	CHECK(response == NULL && response_bytes == 0);
	free(message);
	CHECK(kiki_video_manager_lock_frame(manager, 0, first_sentinel,
		2, 2, &view) == KIKI_VIDEO_STATUS_NOT_FOUND);

	for (uint32_t index = 0; index < sentinel_capacity; ++index) {
		uint32_t token = 1000u + index;
		CHECK(kiki_video_manager_test_publish_rgba(manager, 55, token,
			3000u + index, 2, 2, frame, sizeof(frame)) ==
			KIKI_VIDEO_STATUS_OK);
		message = build_acquire_message(55, token, &message_bytes);
		CHECK(message != NULL);
		response = NULL;
		response_bytes = 0;
		CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
			&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
		acquire = (kiki_video_acquire_response_t *)response;
		CHECK(acquire &&
			acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
		sentinels[index] = acquire ? acquire->sentinel : 0;
		free(response);
		free(message);
	}
	CHECK(kiki_video_manager_test_publish_rgba(manager, 55, 2000, 5000,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OK);
	message = build_acquire_message(55, 2000, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	acquire = (kiki_video_acquire_response_t *)response;
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
	uint32_t newest_sentinel = acquire ? acquire->sentinel : 0;
	free(response);
	free(message);
	CHECK(kiki_video_manager_lock_frame(manager, 0, sentinels[0],
		2, 2, &view) == KIKI_VIDEO_STATUS_NOT_FOUND);
	/* Release an unexpected successful lookup too, so failure cannot hang teardown. */
	kiki_video_manager_unlock_frame(manager, &view);
	CHECK(kiki_video_manager_lock_frame(manager, 0, newest_sentinel,
		2, 2, &view) == KIKI_VIDEO_STATUS_OK);
	CHECK(view.token == 2000 && view.timestamp_ns == 5000);
	kiki_video_manager_unlock_frame(manager, &view);
	kiki_video_manager_destroy(manager);
}

static void test_closed_stream_sentinel_lifetime(void)
{
	static const uint8_t frame[16] = {
		1, 2, 3, 255, 4, 5, 6, 255,
		7, 8, 9, 255, 10, 11, 12, 255
	};
	static const uint8_t replacement[16] = {
		20, 21, 22, 255, 23, 24, 25, 255,
		26, 27, 28, 255, 29, 30, 31, 255
	};
	kiki_video_manager_config_t config;
	kiki_video_manager_t *manager = NULL;
	kiki_video_frame_view_t view, retained_view, replacement_view;
	kiki_video_status_t status;
	uint8_t *message, *response = NULL;
	size_t message_bytes, response_bytes = 0;

	/* No codec configuration or encoded packet is needed to exercise close.
	 * Keep this regression active even when no decoder backend is installed. */
	kiki_video_manager_config_init(&config);
	config.max_frame_slots = 2;
	config.max_frame_store_bytes = 2u * sizeof(frame);
	CHECK(kiki_video_manager_create(&config, &manager) == KIKI_VIDEO_STATUS_OK);
	if (!manager)
		return;
	status = kiki_video_manager_start(manager);
	CHECK(status == KIKI_VIDEO_STATUS_OK ||
		status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 91, 500, 1000,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OK);
	message = build_acquire_message(91, 500, &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	kiki_video_acquire_response_t *acquire =
		(kiki_video_acquire_response_t *)response;
	CHECK(response_bytes == sizeof(*acquire));
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
	uint32_t sentinel = acquire ? acquire->sentinel : 0;
	free(response);
	free(message);

	for (unsigned close_count = 0; close_count < 2; ++close_count) {
		message = build_close_message(91, &message_bytes);
		CHECK(message != NULL);
		/* Exchange waits for close to finish even without a decoder session;
		 * polling session_count == 0 would already succeed before close. */
		CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
			&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
		CHECK(response == NULL && response_bytes == 0);
		free(response);
		free(message);
		CHECK(kiki_video_manager_lock_frame(manager, 91, 500, 2, 2,
			&view) == KIKI_VIDEO_STATUS_NOT_FOUND);
		kiki_video_manager_unlock_frame(manager, &view);
		CHECK(kiki_video_manager_lock_frame(manager, 0, 500, 2, 2,
			&view) == KIKI_VIDEO_STATUS_NOT_FOUND);
		kiki_video_manager_unlock_frame(manager, &view);
		CHECK(kiki_video_manager_lock_frame(manager, 0, sentinel, 2, 2,
			&view) == KIKI_VIDEO_STATUS_OK);
		CHECK(view.token == 500 && view.timestamp_ns == 1000);
		CHECK(view.rgba && memcmp(view.rgba, frame, sizeof(frame)) == 0);
		kiki_video_manager_unlock_frame(manager, &view);
	}

	/* A fresh acquisition cannot resurrect a retired frame. */
	message = build_acquire_message(91, 500, &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	acquire = (kiki_video_acquire_response_t *)response;
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	free(response);
	free(message);

	/* Reusing the stream/token must not retarget the old pinned sentinel. */
	CHECK(kiki_video_manager_test_publish_rgba(manager, 91, 500, 2000,
		2, 2, replacement, sizeof(replacement)) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_lock_frame(manager, 91, 500, 2, 2,
		&replacement_view) == KIKI_VIDEO_STATUS_OK);
	CHECK(replacement_view.timestamp_ns == 2000 && replacement_view.rgba &&
		memcmp(replacement_view.rgba, replacement, sizeof(replacement)) == 0);
	CHECK(kiki_video_manager_lock_frame(manager, 0, sentinel, 2, 2,
		&retained_view) == KIKI_VIDEO_STATUS_OK);
	CHECK(retained_view.timestamp_ns == 1000 && retained_view.rgba &&
		memcmp(retained_view.rgba, frame, sizeof(frame)) == 0);

	message = build_release_message(sentinel, &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	free(response);
	free(message);
	CHECK(kiki_video_manager_lock_frame(manager, 0, sentinel, 2, 2,
		&view) == KIKI_VIDEO_STATUS_NOT_FOUND);
	kiki_video_manager_unlock_frame(manager, &view);
	/* Releasing the guest pin must not release an outstanding host upload.
	 * Both slots are still reader-held, so a third frame cannot fit. */
	CHECK(retained_view.rgba &&
		memcmp(retained_view.rgba, frame, sizeof(frame)) == 0);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 92, 600, 3000,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OUT_OF_MEMORY);
	kiki_video_manager_unlock_frame(manager, &retained_view);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 92, 600, 3000,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OK);
	CHECK(replacement_view.rgba &&
		memcmp(replacement_view.rgba, replacement, sizeof(replacement)) == 0);
	kiki_video_manager_unlock_frame(manager, &replacement_view);
	kiki_video_manager_destroy(manager);
}

static void test_eight_stream_retained_frames(void)
{
	enum { stream_count = 8, frame_bytes = 16 };
	kiki_video_manager_config_t config;
	kiki_video_manager_t *manager = NULL;
	kiki_video_frame_view_t view;
	kiki_video_status_t start_status;
	uint8_t frames[stream_count][frame_bytes];
	uint8_t latest[frame_bytes];
	uint32_t sentinels[stream_count] = {0};

	for (uint32_t stream = 0; stream < stream_count; ++stream)
		for (uint32_t byte = 0; byte < frame_bytes; ++byte)
			frames[stream][byte] = (uint8_t)(stream * frame_bytes + byte);
	memset(latest, 0xa5, sizeof(latest));
	kiki_video_manager_config_init(&config);
	config.max_frame_slots = 17;
	config.max_frame_store_bytes = 17u * frame_bytes;
	CHECK(kiki_video_manager_create(&config, &manager) ==
		KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK ||
		start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);

	for (uint32_t stream = 0; stream < stream_count; ++stream) {
		uint32_t stream_cookie = 100u + stream;
		uint32_t token = 1000u + stream;
		uint8_t *message;
		uint8_t *response = NULL;
		size_t message_bytes;
		size_t response_bytes = 0;

		CHECK(kiki_video_manager_test_publish_rgba(
			manager, stream_cookie, token, 2000u + stream,
			2, 2, frames[stream], sizeof(frames[stream])) ==
			KIKI_VIDEO_STATUS_OK);
		message = build_acquire_message(
			stream_cookie, token, &message_bytes);
		CHECK(message != NULL);
		CHECK(kiki_video_manager_exchange(
			manager, message, message_bytes,
			&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
		kiki_video_acquire_response_t *acquire =
			(kiki_video_acquire_response_t *)response;
		CHECK(response_bytes == sizeof(*acquire));
		CHECK(acquire &&
			acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
		sentinels[stream] = acquire ? acquire->sentinel : 0;
		free(response);
		free(message);
	}

	for (uint32_t first = 0; first < stream_count; ++first)
		for (uint32_t second = first + 1u; second < stream_count; ++second)
			CHECK(sentinels[first] != sentinels[second]);

	for (uint32_t stream = 0; stream < stream_count; ++stream)
		CHECK(kiki_video_manager_test_publish_rgba(
			manager, 100u + stream, 2000u + stream, 3000u + stream,
			2, 2, latest, sizeof(latest)) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_test_publish_rgba(
		manager, 900, 9000, 9000, 2, 2, latest, sizeof(latest)) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_test_publish_rgba(
		manager, 901, 9001, 9001, 2, 2, latest, sizeof(latest)) ==
		KIKI_VIDEO_STATUS_OK);

	for (uint32_t stream = 0; stream < stream_count; ++stream) {
		kiki_video_status_t status = kiki_video_manager_lock_frame(
			manager, 0, sentinels[stream], 2, 2, &view);
		CHECK(status == KIKI_VIDEO_STATUS_OK);
		if (status == KIKI_VIDEO_STATUS_OK) {
			CHECK(view.stream_cookie == 100u + stream);
			CHECK(view.token == 1000u + stream);
			CHECK(view.timestamp_ns == 2000u + stream);
			CHECK(view.rgba_bytes == frame_bytes);
			CHECK(memcmp(view.rgba, frames[stream], frame_bytes) == 0);
			kiki_video_manager_unlock_frame(manager, &view);
		}
	}

	for (uint32_t stream = 0; stream < stream_count; ++stream) {
		uint8_t *message;
		uint8_t *response = NULL;
		size_t message_bytes;
		size_t response_bytes = 0;

		message = build_release_message(sentinels[stream], &message_bytes);
		CHECK(message != NULL);
		CHECK(kiki_video_manager_exchange(
			manager, message, message_bytes,
			&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
		CHECK(response == NULL && response_bytes == 0);
		free(response);
		free(message);
		CHECK(kiki_video_manager_lock_frame(
			manager, 0, sentinels[stream], 2, 2, &view) ==
			KIKI_VIDEO_STATUS_NOT_FOUND);
	}
	kiki_video_manager_destroy(manager);
}

static void test_ordered_guest_receive_and_eof(void)
{
	static const uint8_t first_frame[16] = {
		1, 2, 3, 255, 4, 5, 6, 255,
		7, 8, 9, 255, 10, 11, 12, 255
	};
	static const uint8_t second_frame[16] = {
		20, 21, 22, 255, 23, 24, 25, 255,
		26, 27, 28, 255, 29, 30, 31, 255
	};
	kiki_video_manager_t *manager = NULL;
	kiki_video_status_t start_status;
	kiki_video_acquire_response_t *acquire;
	kiki_video_frame_view_t view;
	uint8_t *message;
	uint8_t *response;
	size_t message_bytes;
	size_t response_bytes;

	CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK ||
		start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 66, 10, 100,
		2, 2, first_frame, sizeof(first_frame)) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 66, 11, 200,
		2, 2, second_frame, sizeof(second_frame)) == KIKI_VIDEO_STATUS_OK);

	for (uint32_t expected_token = 10; expected_token <= 11;
	     ++expected_token) {
		memset(&view, 0, sizeof(view));
		message = build_acquire_message(66, 0, &message_bytes);
		CHECK(message != NULL);
		response = NULL;
		response_bytes = 0;
		CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
			&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
		acquire = (kiki_video_acquire_response_t *)response;
		CHECK(acquire &&
			acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
		CHECK(acquire && kiki_video_manager_lock_frame(
			manager, 0, acquire->sentinel, 2, 2, &view) ==
			KIKI_VIDEO_STATUS_OK);
		CHECK(view.token == expected_token);
		if (view._slot)
			kiki_video_manager_unlock_frame(manager, &view);
		uint32_t sentinel = acquire ? acquire->sentinel : 0;
		free(response);
		free(message);
		message = build_release_message(sentinel, &message_bytes);
		CHECK(message != NULL);
		response = NULL;
		response_bytes = 0;
		CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
			&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
		free(message);
	}

	message = build_acquire_message(66, 0, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	acquire = (kiki_video_acquire_response_t *)response;
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	free(response);
	free(message);

	kiki_video_manager_test_set_stream_eof(manager, 66, 1);
	message = build_acquire_message(66, 0, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	acquire = (kiki_video_acquire_response_t *)response;
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_EOF);
	free(response);
	free(message);

	kiki_video_manager_test_set_stream_eof(manager, 66, 0);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 66, 12, 300,
		2, 2, first_frame, sizeof(first_frame)) == KIKI_VIDEO_STATUS_OK);
	message = build_acquire_message(66, 0, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	acquire = (kiki_video_acquire_response_t *)response;
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
	free(response);
	free(message);
	kiki_video_manager_destroy(manager);
}

static void test_dmabuf_frame_ownership(void)
{
#if defined(__linux__)
	kiki_video_manager_config_t config;
	kiki_video_manager_t *manager = NULL;
	kiki_video_dmabuf_frame_t frame;
	kiki_video_frame_view_t view;
	const kiki_video_dmabuf_frame_t *stored;
	int pipe_fds[2] = { -1, -1 };
	int stored_fd0 = -1;
	int stored_fd1 = -1;

	kiki_video_manager_config_init(&config);
	CHECK(kiki_video_manager_create(&config, &manager) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(pipe(pipe_fds) == 0);
	memset(&frame, 0, sizeof(frame));
	frame.width = 4;
	frame.height = 2;
	frame.fourcc = UINT32_C(0x3231564e);
	frame.plane_count = 2;
	frame.color_space = KIKI_VIDEO_YUV_COLOR_SPACE_BT709;
	frame.sample_range = KIKI_VIDEO_YUV_RANGE_LIMITED;
	frame.horizontal_siting = KIKI_VIDEO_CHROMA_SITING_ZERO;
	frame.vertical_siting = KIKI_VIDEO_CHROMA_SITING_HALF;
	frame.planes[0].fd = pipe_fds[0];
	frame.planes[0].pitch = 4;
	frame.planes[0].modifier = KIKI_VIDEO_DMABUF_MODIFIER_INVALID;
	frame.planes[1].fd = pipe_fds[0];
	frame.planes[1].offset = 8;
	frame.planes[1].pitch = 4;
	frame.planes[1].modifier = KIKI_VIDEO_DMABUF_MODIFIER_INVALID;
	CHECK(kiki_video_manager_test_publish_dmabuf_nv12(
		manager, 77, 88, 99, &frame) == KIKI_VIDEO_STATUS_OK);
	(void)close(pipe_fds[0]);
	pipe_fds[0] = -1;
	CHECK(kiki_video_manager_lock_frame(manager, 77, 88, 4, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.frame_kind == KIKI_VIDEO_FRAME_DMABUF_NV12);
	stored = (const kiki_video_dmabuf_frame_t *)view.native_handle;
	CHECK(stored != NULL && stored->plane_count == 2);
	if (stored) {
		stored_fd0 = stored->planes[0].fd;
		stored_fd1 = stored->planes[1].fd;
		CHECK(stored_fd0 >= 0 && stored_fd1 >= 0 &&
			stored_fd0 != stored_fd1);
		CHECK(fcntl(stored_fd0, F_GETFD) >= 0);
		CHECK(fcntl(stored_fd1, F_GETFD) >= 0);
	}
	kiki_video_manager_unlock_frame(manager, &view);
	kiki_video_manager_destroy(manager);
	manager = NULL;
	CHECK(stored_fd0 < 0 ||
		(fcntl(stored_fd0, F_GETFD) < 0 && errno == EBADF));
	CHECK(stored_fd1 < 0 ||
		(fcntl(stored_fd1, F_GETFD) < 0 && errno == EBADF));
	if (pipe_fds[0] >= 0) {
		(void)close(pipe_fds[0]);
	}
	if (pipe_fds[1] >= 0) {
		(void)close(pipe_fds[1]);
	}
#endif
}

static void test_concurrent_lifecycle(void)
{
	kiki_video_manager_t *manager = NULL;
	CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
	for (unsigned iteration = 0; iteration < 8u; ++iteration) {
		atomic_int ready;
		atomic_int go;
		atomic_init(&ready, 0);
		atomic_init(&go, 0);
		lifecycle_call_t first = { manager, &ready, &go,
			KIKI_VIDEO_STATUS_INVALID_STATE };
		lifecycle_call_t second = { manager, &ready, &go,
			KIKI_VIDEO_STATUS_INVALID_STATE };
		host_thread_t *first_thread = host_thread_create(
			concurrent_start, &first);
		host_thread_t *second_thread = host_thread_create(
			concurrent_start, &second);
		CHECK(first_thread != NULL && second_thread != NULL);
		if (!first_thread || !second_thread) {
			atomic_store_explicit(&go, 1, memory_order_release);
			host_thread_join(first_thread);
			host_thread_join(second_thread);
			kiki_video_manager_stop(manager);
			break;
		}
		while (atomic_load_explicit(&ready, memory_order_acquire) != 2)
			host_thread_yield();
		atomic_store_explicit(&go, 1, memory_order_release);
		host_thread_join(first_thread);
		host_thread_join(second_thread);
		int first_started = first.status == KIKI_VIDEO_STATUS_OK ||
			first.status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
		int second_started = second.status == KIKI_VIDEO_STATUS_OK ||
			second.status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
		CHECK(first_started + second_started == 1);
		CHECK(first.status == KIKI_VIDEO_STATUS_INVALID_STATE ||
			second.status == KIKI_VIDEO_STATUS_INVALID_STATE);

		atomic_store_explicit(&ready, 0, memory_order_relaxed);
		atomic_store_explicit(&go, 0, memory_order_relaxed);
		first.status = KIKI_VIDEO_STATUS_OK;
		second.status = KIKI_VIDEO_STATUS_OK;
		first_thread = host_thread_create(concurrent_stop, &first);
		second_thread = host_thread_create(concurrent_stop, &second);
		CHECK(first_thread != NULL && second_thread != NULL);
		if (!first_thread || !second_thread) {
			atomic_store_explicit(&go, 1, memory_order_release);
			host_thread_join(first_thread);
			host_thread_join(second_thread);
			kiki_video_manager_stop(manager);
			break;
		}
		while (atomic_load_explicit(&ready, memory_order_acquire) != 2)
			host_thread_yield();
		atomic_store_explicit(&go, 1, memory_order_release);
		host_thread_join(first_thread);
		host_thread_join(second_thread);
		kiki_video_manager_stats_t stats;
		kiki_video_manager_get_stats(manager, &stats);
		CHECK(stats.started == 0);
	}
	kiki_video_manager_destroy(manager);
}

static void test_timeline_reset(void)
{
	static const uint8_t frame[16] = {
		1, 2, 3, 255, 4, 5, 6, 255,
		7, 8, 9, 255, 10, 11, 12, 255
	};
	static const uint8_t encoded[] = { 0, 0, 0, 1, 0x65 };
	kiki_video_manager_t *manager = NULL;
	kiki_video_manager_stats_t stats;
	kiki_video_frame_view_t retained_view;
	kiki_video_frame_view_t view;
	kiki_video_status_t start_status;
	uint8_t *invalid_message;
	uint8_t *message;
	uint8_t *response;
	size_t invalid_message_bytes;
	size_t message_bytes;
	size_t response_bytes;

	CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK ||
		start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 11, 100, 1000,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_lock_frame(manager, 11, 100, 2, 2,
		&retained_view) == KIKI_VIDEO_STATUS_OK);
	CHECK(retained_view.rgba != NULL && retained_view.rgba[0] == 1 &&
		retained_view.rgba[15] == 255);
	invalid_message = build_packet_message(11, 101, 2000, 0, encoded,
		sizeof(encoded), &invalid_message_bytes);
	CHECK(invalid_message != NULL);
	((kiki_video_message_header_t *)invalid_message)->magic = 0;
	CHECK(kiki_video_manager_submit(manager, invalid_message,
		invalid_message_bytes) == KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	free(invalid_message);
	kiki_video_manager_test_set_stream_eof(manager, 11, 1);
	CHECK(kiki_video_manager_reset(manager) == KIKI_VIDEO_STATUS_OK);
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.started == 1);
	CHECK(stats.session_count == 0);
	CHECK(stats.submitted_configs == 0);
	CHECK(stats.submitted_packets == 0);
	CHECK(stats.decoded_frames == 0);
	CHECK(stats.dropped_queue == 0);
	CHECK(stats.dropped_backend == 0);
	CHECK(stats.dropped_tokens == 0);
	CHECK(stats.decode_errors == 0);
	CHECK(stats.protocol_errors == 0);
	CHECK(stats.frame_hits == 0);
	CHECK(stats.frame_misses == 0);
	CHECK(kiki_video_manager_lock_frame(manager, 11, 100, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_NOT_FOUND);
	message = build_acquire_message(11, 0, &message_bytes);
	response = NULL;
	response_bytes = 0;
	CHECK(message != NULL);
	CHECK(kiki_video_manager_exchange(
	          manager, message, message_bytes,
	          &response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	CHECK(response_bytes == sizeof(kiki_video_acquire_response_t));
	kiki_video_acquire_response_t *acquire =
		(kiki_video_acquire_response_t *)response;
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	free(response);
	free(message);
	CHECK(retained_view.rgba != NULL && retained_view.rgba[0] == 1 &&
		retained_view.rgba[15] == 255);
	kiki_video_manager_unlock_frame(manager, &retained_view);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 11, 102, 3000,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_lock_frame(manager, 11, 102, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	kiki_video_manager_unlock_frame(manager, &view);
	kiki_video_manager_stop(manager);
	CHECK(kiki_video_manager_reset(manager) ==
		KIKI_VIDEO_STATUS_INVALID_STATE);
	kiki_video_manager_destroy(manager);
}

static void test_reset_releases_exchange_waiter(void)
{
	static const uint8_t avcc[] = {
		1, 0x42, 0xc0, 0x0a, 0xff, 0xe1,
		0, 4, 0x67, 0x42, 0xc0, 0x0a,
		1, 0, 3, 0x68, 0xce, 0x0f,
	};
	kiki_video_manager_t *manager = NULL;
	kiki_video_status_t start_status;
	size_t message_bytes = 0;
	uint8_t *message = NULL;
	host_thread_t *worker = NULL;

	CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK ||
		start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	kiki_video_manager_test_pause_worker(manager, 1);
	message = build_config_message(121, avcc, sizeof(avcc), &message_bytes);
	CHECK(message != NULL);
	exchange_call_t call = {
		.manager = manager,
		.message = message,
		.message_bytes = message_bytes,
		.status = KIKI_VIDEO_STATUS_INVALID_STATE,
	};
	atomic_init(&call.returned, 0);
	worker = host_thread_create(concurrent_exchange, &call);
	CHECK(worker != NULL);
	unsigned attempts = 0;
	for (; attempts < 1000u; ++attempts) {
		kiki_video_manager_stats_t stats;
		kiki_video_manager_get_stats(manager, &stats);
		if (stats.queued_jobs == 1u)
			break;
		host_sleep_us(1000u);
	}
	CHECK(attempts < 1000u);
	CHECK(kiki_video_manager_reset(manager) == KIKI_VIDEO_STATUS_OK);
	for (attempts = 0; attempts < 1000u; ++attempts) {
		if (atomic_load_explicit(&call.returned, memory_order_acquire))
			break;
		host_sleep_us(1000u);
	}
	int returned = atomic_load_explicit(
		&call.returned, memory_order_acquire);
	CHECK(returned);
	if (returned)
		kiki_video_manager_test_pause_worker(manager, 0);
	else
		kiki_video_manager_stop(manager);
	if (worker)
		host_thread_join(worker);
	CHECK(call.status == KIKI_VIDEO_STATUS_OK);
	free(message);
	kiki_video_manager_destroy(manager);
}

static void test_packet_exchange_lifetime(void)
{
	for (int active = 0; active < 2; ++active) {
		for (int finish = 0; finish < 3; ++finish) {
			kiki_video_manager_t *manager = NULL;
			CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
			kiki_video_status_t start = kiki_video_manager_start(manager);
			CHECK(start == KIKI_VIDEO_STATUS_OK ||
				start == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
			if (active)
				kiki_video_manager_test_pause_active_worker(manager, 1);
			else
				kiki_video_manager_test_pause_worker(manager, 1);
			size_t bytes;
			uint8_t *message = build_packet_message(121, 1, 0, 0, NULL, 0, &bytes);
			((kiki_video_message_header_t *)message)->op = KIKI_VIDEO_OP_PACKET_ACQUIRE;
			CHECK(kiki_video_manager_submit(manager, message, bytes) ==
				KIKI_VIDEO_STATUS_INVALID_ARGUMENT);
			exchange_call_t call = {
				.manager = manager, .message = message, .message_bytes = bytes,
				.response_status = -1,
			};
			atomic_init(&call.returned, 0);
			host_thread_t *caller = host_thread_create(concurrent_exchange, &call);
			CHECK(caller != NULL);
			unsigned attempt;
			for (attempt = 0; attempt < 1000; ++attempt) {
				kiki_video_manager_stats_t stats;
				kiki_video_manager_get_stats(manager, &stats);
				if (stats.submitted_packets == 1u &&
				    stats.queued_jobs == (active ? 0u : 1u))
					break;
				host_sleep_us(1000);
			}
			CHECK(attempt < 1000);
			CHECK(!atomic_load_explicit(&call.returned, memory_order_acquire));
			exchange_call_t reset = { .manager = manager };
			atomic_init(&reset.returned, 0);
			host_thread_t *resetter = NULL;
			if (finish == 2) {
				kiki_video_manager_stop(manager);
			} else if (finish == 1 && active) {
				/* Reset discards a LATER queued job and advances the global
				 * sequence while the borrowed request is still active. */
				size_t close_bytes;
				uint8_t *close = build_close_message(122, &close_bytes);
				CHECK(kiki_video_manager_submit(manager, close, close_bytes) ==
					KIKI_VIDEO_STATUS_OK);
				free(close);
				resetter = host_thread_create(concurrent_reset, &reset);
				CHECK(resetter != NULL);
				for (attempt = 0; attempt < 1000; ++attempt) {
					kiki_video_manager_stats_t stats;
					kiki_video_manager_get_stats(manager, &stats);
					if (stats.queued_jobs == 0u)
						break;
					host_sleep_us(1000);
				}
				CHECK(attempt < 1000);
				CHECK(!atomic_load_explicit(&call.returned, memory_order_acquire));
				kiki_video_manager_test_pause_active_worker(manager, 0);
			} else if (finish == 1) {
				CHECK(kiki_video_manager_reset(manager) == KIKI_VIDEO_STATUS_OK);
			} else {
				kiki_video_manager_test_pause_worker(manager, 0);
				kiki_video_manager_test_pause_active_worker(manager, 0);
			}
			host_thread_join(caller);
			if (resetter) {
				host_thread_join(resetter);
				CHECK(reset.status == KIKI_VIDEO_STATUS_OK);
			}
			CHECK(call.status == KIKI_VIDEO_STATUS_OK);
			/* No configured decoder for this synthetic stream. Completion
			 * and both cancellation paths must return an explicit error. */
			CHECK(call.response_status == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
			free(message);
			kiki_video_manager_destroy(manager);
		}
	}
}

static void test_packet_exchange_rejection(void)
{
	kiki_video_manager_config_t config;
	kiki_video_manager_config_init(&config);
	config.max_queue_jobs = 1;
	kiki_video_manager_t *manager = NULL;
	CHECK(kiki_video_manager_create(&config, &manager) == KIKI_VIDEO_STATUS_OK);
	kiki_video_status_t started = kiki_video_manager_start(manager);
	CHECK(started == KIKI_VIDEO_STATUS_OK ||
		started == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	kiki_video_manager_test_pause_worker(manager, 1);
	size_t bytes;
	uint8_t *message = build_close_message(121, &bytes);
	CHECK(kiki_video_manager_submit(manager, message, bytes) == KIKI_VIDEO_STATUS_OK);
	free(message);
	message = build_packet_message(121, 1, 0, 0, NULL, 0, &bytes);
	((kiki_video_message_header_t *)message)->op = KIKI_VIDEO_OP_PACKET_ACQUIRE;
	uint8_t *reply = NULL;
	size_t reply_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, bytes, &reply,
		&reply_bytes) == KIKI_VIDEO_STATUS_QUEUE_FULL);
	CHECK(reply == NULL && reply_bytes == 0);
	kiki_video_packet_payload_t *packet =
		(kiki_video_packet_payload_t *)(message + sizeof(kiki_video_message_header_t));
	packet->encoded_bytes = 1; /* Claims an absent trailing byte. */
	CHECK(kiki_video_manager_exchange(manager, message, bytes, &reply,
		&reply_bytes) == KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	CHECK(reply == NULL && reply_bytes == 0);
	kiki_video_manager_stats_t stats;
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.submitted_packets == 0u && stats.queued_jobs == 1u);
	free(message);
	kiki_video_manager_destroy(manager);
}

static void test_acquire_submitted_work_barrier(void)
{
	for (int finish = 0; finish < 3; finish++) {
		kiki_video_manager_t *manager = NULL;
		CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
		kiki_video_status_t started = kiki_video_manager_start(manager);
		CHECK(started == KIKI_VIDEO_STATUS_OK ||
			started == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
		const uint8_t pixels[16] = { 1, 2, 3, 255 };
		if (finish == 0)
			CHECK(kiki_video_manager_test_publish_rgba(
				manager, 121, 42, 1000, 2, 2, pixels, sizeof(pixels)) ==
				KIKI_VIDEO_STATUS_OK);
		kiki_video_manager_test_pause_worker(manager, 1);
		size_t bytes = 0;
		uint8_t *close = build_close_message(121, &bytes);
		CHECK(kiki_video_manager_submit(manager, close, bytes) == KIKI_VIDEO_STATUS_OK);
		free(close);
		uint8_t *message = build_acquire_message(
			121, KIKI_VIDEO_ACQUIRE_TOKEN_SYNC, &bytes);
		exchange_call_t call = {
			.manager = manager, .message = message, .message_bytes = bytes,
			.response_status = -1,
		};
		atomic_init(&call.returned, 0);
		host_thread_t *worker = host_thread_create(concurrent_exchange, &call);
		CHECK(worker != NULL);
		host_sleep_us(20000);
		CHECK(!atomic_load_explicit(&call.returned, memory_order_acquire));
		if (finish == 2)
			kiki_video_manager_stop(manager);
		else if (finish == 1)
			CHECK(kiki_video_manager_reset(manager) == KIKI_VIDEO_STATUS_OK);
		else
			kiki_video_manager_test_pause_worker(manager, 0);
		if (worker)
			host_thread_join(worker);
		CHECK(call.status == KIKI_VIDEO_STATUS_OK);
		CHECK(call.response_status == (finish == 2 ? KIKI_VIDEO_FRAME_RESPONSE_ERROR :
			KIKI_VIDEO_FRAME_RESPONSE_EAGAIN));
		free(message);
		kiki_video_manager_destroy(manager);
	}
}

static void test_acquire_ignores_other_stream_work(void)
{
	for (int ready = 0; ready < 2; ++ready) {
		kiki_video_manager_t *manager = NULL;
		CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
		kiki_video_status_t started = kiki_video_manager_start(manager);
		CHECK(started == KIKI_VIDEO_STATUS_OK ||
			started == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
		const uint8_t pixels[16] = { 1, 2, 3, 255 };
		if (ready)
			CHECK(kiki_video_manager_test_publish_rgba(
				manager, 121, 42, 1000, 2, 2, pixels, sizeof(pixels)) ==
				KIKI_VIDEO_STATUS_OK);
		kiki_video_manager_test_pause_worker(manager, 1);
		size_t bytes = 0;
		uint8_t *message = build_close_message(122, &bytes);
		CHECK(kiki_video_manager_submit(manager, message, bytes) ==
			KIKI_VIDEO_STATUS_OK);
		free(message);
		message = build_acquire_message(121, KIKI_VIDEO_ACQUIRE_TOKEN_SYNC, &bytes);
		exchange_call_t call = {
			.manager = manager, .message = message, .message_bytes = bytes,
			.response_status = -1,
		};
		atomic_init(&call.returned, 0);
		host_thread_t *worker = host_thread_create(concurrent_exchange, &call);
		CHECK(worker != NULL);
		for (unsigned attempt = 0; attempt < 1000u; ++attempt) {
			if (atomic_load_explicit(&call.returned, memory_order_acquire))
				break;
			host_sleep_us(1000u);
		}
		/* Stream 122 remains deliberately unprocessed throughout acquisition. */
		CHECK(atomic_load_explicit(&call.returned, memory_order_acquire));
		kiki_video_manager_stats_t stats;
		kiki_video_manager_get_stats(manager, &stats);
		CHECK(stats.queued_jobs == 1u);
		kiki_video_manager_test_pause_worker(manager, 0);
		if (worker)
			host_thread_join(worker);
		CHECK(call.status == KIKI_VIDEO_STATUS_OK);
		CHECK(call.response_status == (ready ? KIKI_VIDEO_FRAME_RESPONSE_READY :
			KIKI_VIDEO_FRAME_RESPONSE_EAGAIN));
		free(message);
		kiki_video_manager_destroy(manager);
	}
}

#if defined(KIKI_TEST_FFMPEG_PACKET)
static void test_software_decode_and_reset(void)
{
	static const uint8_t sps[] = {
		0x67, 0x42, 0xc0, 0x0a, 0xdd, 0xec, 0x04, 0x40,
		0x00, 0x00, 0x03, 0x00, 0x40, 0x00, 0x00, 0x03,
		0x00, 0xa3, 0xc4, 0x89, 0xe0
	};
	static const uint8_t pps[] = { 0x68, 0xce, 0x0f, 0x2c, 0x80 };
	static const uint8_t idr[] = {
		0x65, 0x88, 0x84, 0x04, 0xbc, 0x46, 0x28, 0x00,
		0x0a, 0x8b, 0xc7, 0x00, 0x01, 0x28, 0xd8, 0xe0,
		0x00, 0x2f, 0xad, 0x80
	};
	uint8_t avcc[6 + 2 + sizeof(sps) + 1 + 2 + sizeof(pps)];
	uint8_t packet[4 + sizeof(idr)];
	uint8_t non_idr_packet[4 + sizeof(idr)];
	size_t offset = 0;
	size_t message_bytes;
	uint8_t *message;
	kiki_video_manager_t *manager = NULL;
	kiki_video_status_t start_status;
	kiki_video_frame_view_t view;
	unsigned attempts;

	avcc[offset++] = 1;
	avcc[offset++] = 0x42;
	avcc[offset++] = 0xc0;
	avcc[offset++] = 0x0a;
	avcc[offset++] = 0xff;
	avcc[offset++] = 0xe1;
	avcc[offset++] = 0;
	avcc[offset++] = (uint8_t)sizeof(sps);
	memcpy(avcc + offset, sps, sizeof(sps));
	offset += sizeof(sps);
	avcc[offset++] = 1;
	avcc[offset++] = 0;
	avcc[offset++] = (uint8_t)sizeof(pps);
	memcpy(avcc + offset, pps, sizeof(pps));
	packet[0] = packet[1] = packet[2] = 0;
	packet[3] = (uint8_t)sizeof(idr);
	memcpy(packet + 4, idr, sizeof(idr));
	memcpy(non_idr_packet, packet, sizeof(packet));
	non_idr_packet[4] = 0x41;

	CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK);
	if (start_status != KIKI_VIDEO_STATUS_OK) {
		kiki_video_manager_destroy(manager);
		return;
	}
	message = build_config_message(77, avcc, sizeof(avcc), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	message = build_packet_message(77, 1234, 6000, 0, packet,
		sizeof(packet), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	for (attempts = 0; attempts < 1000; ++attempts) {
		if (kiki_video_manager_lock_frame(manager, 0, 1234, 16, 16,
			&view) == KIKI_VIDEO_STATUS_OK) {
			CHECK(view.stream_cookie == 77 && view.token == 1234);
			CHECK(view.rgba_bytes == 16u * 16u * 4u);
			CHECK(view.rgba[0] > view.rgba[1]);
			CHECK(view.rgba[0] > view.rgba[2]);
			CHECK(view.rgba[3] == 255);
			kiki_video_manager_unlock_frame(manager, &view);
			break;
		}
		host_sleep_us(1000);
	}
	CHECK(attempts < 1000);
	CHECK(kiki_video_manager_get_stream_backend(manager, 77) == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE);
	CHECK(kiki_video_manager_reset(manager) == KIKI_VIDEO_STATUS_OK);
	kiki_video_manager_stats_t stats;
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.started == 1);
	CHECK(stats.session_count == 1);
	CHECK(stats.submitted_configs == 0);
	CHECK(stats.submitted_packets == 0);
	CHECK(stats.decoded_frames == 0);
	CHECK(stats.dropped_queue == 0);
	CHECK(stats.dropped_backend == 0);
	CHECK(stats.dropped_tokens == 0);
	CHECK(stats.decode_errors == 0);
	CHECK(kiki_video_manager_lock_frame(manager, 0, 1234, 16, 16,
		&view) == KIKI_VIDEO_STATUS_NOT_FOUND);
	message = build_packet_message(77, 1235, 7000, 0, non_idr_packet,
		sizeof(non_idr_packet), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	for (attempts = 0; attempts < 1000; ++attempts) {
		kiki_video_manager_get_stats(manager, &stats);
		if (stats.processed_jobs >= 1) {
			break;
		}
		host_sleep_us(1000);
	}
	CHECK(attempts < 1000);
	CHECK(kiki_video_manager_lock_frame(manager, 0, 1235, 16, 16,
		&view) == KIKI_VIDEO_STATUS_NOT_FOUND);
	message = build_packet_message(77, 1236, 8000, 0, packet,
		sizeof(packet), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	for (attempts = 0; attempts < 1000; ++attempts) {
		if (kiki_video_manager_lock_frame(manager, 0, 1236, 16, 16,
			&view) == KIKI_VIDEO_STATUS_OK) {
			CHECK(view.stream_cookie == 77 && view.token == 1236);
			kiki_video_manager_unlock_frame(manager, &view);
			break;
		}
		host_sleep_us(1000);
	}
	CHECK(attempts < 1000);
	CHECK(kiki_video_manager_get_stream_backend(manager, 77) == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE);
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.decoded_frames == 1 && stats.software_decoded_frames == 1);
	CHECK(stats.decode_errors == 0 && stats.hardware_fallbacks == 0);
	kiki_video_manager_destroy(manager);
}

static int check_decoded_reply(uint8_t *reply, size_t bytes, unsigned *received)
{
	CHECK(bytes == sizeof(kiki_video_acquire_response_t));
	if (bytes != sizeof(kiki_video_acquire_response_t))
		return -1;
	kiki_video_acquire_response_t frame;
	memcpy(&frame, reply, sizeof(frame));
	if (frame.status == KIKI_VIDEO_FRAME_RESPONSE_READY) {
		CHECK(frame.pts == (int64_t)*received * INT64_C(40000000));
		CHECK(frame.width == 16u && frame.height == 16u && frame.sentinel != 0);
		++*received;
	} else {
		CHECK(frame.status == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN ||
			frame.status == KIKI_VIDEO_FRAME_RESPONSE_EOF);
	}
	return frame.status;
}

static void submit_test_packet(kiki_video_manager_t *manager,
	uint8_t *message, size_t bytes, int combined, unsigned *received)
{
	if (!combined) {
		CHECK(kiki_video_manager_submit(manager, message, bytes) ==
			KIKI_VIDEO_STATUS_OK);
		return;
	}
	((kiki_video_message_header_t *)message)->op = KIKI_VIDEO_OP_PACKET_ACQUIRE;
	uint8_t *reply = NULL;
	size_t reply_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, bytes,
		&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
	check_decoded_reply(reply, reply_bytes, received);
	free(reply);
}

static void test_software_bframe_output_timestamps(int combined)
{
	enum { FRAMES = 9 };
	static const uint8_t *const nals[FRAMES] = {
		bframe_nal_0, bframe_nal_1, bframe_nal_2, bframe_nal_3,
		bframe_nal_4, bframe_nal_5, bframe_nal_6, bframe_nal_7,
		bframe_nal_8
	};
	static const size_t nal_bytes[FRAMES] = {
		sizeof(bframe_nal_0), sizeof(bframe_nal_1), sizeof(bframe_nal_2),
		sizeof(bframe_nal_3), sizeof(bframe_nal_4), sizeof(bframe_nal_5),
		sizeof(bframe_nal_6), sizeof(bframe_nal_7), sizeof(bframe_nal_8)
	};
	/* Display position of each packet, in decode (submission) order. */
	static const unsigned display[FRAMES] = { 0, 3, 1, 2, 6, 4, 5, 8, 7 };
	const uint64_t frame_ns = UINT64_C(40000000);
	uint8_t avcc[6 + 2 + sizeof(bframe_sps) + 1 + 2 + sizeof(bframe_pps)];
	uint8_t luma[FRAMES] = {0};
	size_t offset = 0;
	size_t message_bytes;
	uint8_t *message;
	kiki_video_manager_t *manager = NULL;
	kiki_video_status_t start_status;
	kiki_video_frame_view_t view;
	unsigned received = 0;

	avcc[offset++] = 1;
	avcc[offset++] = bframe_sps[1];
	avcc[offset++] = bframe_sps[2];
	avcc[offset++] = bframe_sps[3];
	avcc[offset++] = 0xff;
	avcc[offset++] = 0xe1;
	avcc[offset++] = 0;
	avcc[offset++] = (uint8_t)sizeof(bframe_sps);
	memcpy(avcc + offset, bframe_sps, sizeof(bframe_sps));
	offset += sizeof(bframe_sps);
	avcc[offset++] = 1;
	avcc[offset++] = 0;
	avcc[offset++] = (uint8_t)sizeof(bframe_pps);
	memcpy(avcc + offset, bframe_pps, sizeof(bframe_pps));

	CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK);
	if (start_status != KIKI_VIDEO_STATUS_OK) {
		kiki_video_manager_destroy(manager);
		return;
	}
	message = build_config_message(88, avcc, sizeof(avcc), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	for (unsigned packet_index = 0; packet_index < FRAMES; ++packet_index) {
		uint8_t packet[4 + 32];
		packet[0] = packet[1] = packet[2] = 0;
		packet[3] = (uint8_t)nal_bytes[packet_index];
		memcpy(packet + 4, nals[packet_index], nal_bytes[packet_index]);
		message = build_packet_message(88, 3000 + packet_index,
			display[packet_index] * frame_ns, 0, packet,
			(uint32_t)(4 + nal_bytes[packet_index]), &message_bytes);
		CHECK(message != NULL);
		submit_test_packet(manager, message, message_bytes, combined, &received);
		free(message);
	}
	/* The last packet may leave frames pending inside the decoder; an empty
	 * end-of-stream packet drains them in display order. */
	message = build_packet_message(88, 3100, 0, KIKI_VIDEO_PACKET_FLAG_NULL,
		NULL, 0, &message_bytes);
	CHECK(message != NULL);
	submit_test_packet(manager, message, message_bytes, combined, &received);
	free(message);
	if (combined) {
		int terminal = 0;
		for (unsigned remaining = 0; remaining <= FRAMES; ++remaining) {
			message = build_acquire_message(88, 0, &message_bytes);
			uint8_t *reply = NULL;
			size_t reply_bytes = 0;
			CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
				&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
			int status = check_decoded_reply(reply, reply_bytes, &received);
			free(reply);
			free(message);
			if (status == KIKI_VIDEO_FRAME_RESPONSE_EOF) {
				terminal = 1;
				break;
			}
		}
		CHECK(terminal && received == FRAMES);
	}
	for (unsigned packet_index = 0; packet_index < FRAMES; ++packet_index) {
		unsigned attempts;
		for (attempts = 0; attempts < 2000; ++attempts) {
			if (kiki_video_manager_lock_frame(manager, combined ? 88 : 0, 3000 + packet_index, 16, 16,
				&view) == KIKI_VIDEO_STATUS_OK) {
				/* A pending token may return the newest available frame.
				 * Wait for this packet before checking its decoded picture. */
				if (view.token != 3000 + packet_index) {
					kiki_video_manager_unlock_frame(manager, &view);
					host_sleep_us(1000);
					continue;
				}
				luma[packet_index] = view.rgba[0];
				/* Token and timestamp are popped together, so this holds
				 * with the old pairing too; the brightness check below is
				 * what detects a frame paired with the wrong packet. */
				CHECK(view.timestamp_ns == display[packet_index] * frame_ns);
				kiki_video_manager_unlock_frame(manager, &view);
				break;
			}
			host_sleep_us(1000);
		}
		CHECK(attempts < 2000);
	}
	/* Each packet's frame must be its own picture: brightness rises with
	 * display position. */
	for (unsigned packet_index = 0; packet_index < FRAMES; ++packet_index) {
		for (unsigned comparison_packet_index = 0; comparison_packet_index < FRAMES; ++comparison_packet_index) {
			if (display[packet_index] < display[comparison_packet_index])
				CHECK(luma[packet_index] < luma[comparison_packet_index]);
		}
	}
	/* Every output matched a queued packet by timestamp (no FIFO fallback). */
	kiki_video_manager_stats_t stats;
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.dropped_tokens == 0);
	CHECK(stats.decoded_frames == FRAMES && stats.software_decoded_frames == FRAMES);
	CHECK(stats.decode_errors == 0 && stats.hardware_fallbacks == 0);
	CHECK(kiki_video_manager_get_stream_backend(manager, 88) == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE);
	kiki_video_manager_destroy(manager);
}
#endif

static uint32_t poll_session_count(kiki_video_manager_t *manager,
	uint32_t expected)
{
	kiki_video_manager_stats_t stats;
	unsigned attempts;

	for (attempts = 0; attempts < 1000; ++attempts) {
		kiki_video_manager_get_stats(manager, &stats);
		if (stats.session_count == expected)
			return stats.session_count;
		host_sleep_us(1000);
	}
	kiki_video_manager_get_stats(manager, &stats);
	return stats.session_count;
}

/* A manager for the standard protocol (NULL) or with added wire formats. */
static kiki_video_status_t create_manager(
	const kiki_video_extension_t *extension, kiki_video_manager_t **manager)
{
	kiki_video_manager_config_t config;
	kiki_video_manager_config_init(&config);
	config.extension = extension;
	return kiki_video_manager_create(&config, manager);
}

static void test_close_stream(uint8_t *(*make_config)(uint32_t,
	const uint8_t *, uint32_t, size_t *), const kiki_video_extension_t *extension)
{
	static const uint8_t avcc[] = {
		1, 0x42, 0xc0, 0x0a, 0xff, 0xe1,
		0, 4, 0x67, 0x42, 0xc0, 0x0a,
		1, 0, 3, 0x68, 0xce, 0x0f
	};
	static const uint8_t frame[16] = {
		1, 2, 3, 255, 4, 5, 6, 255,
		7, 8, 9, 255, 10, 11, 12, 255
	};
	static const uint8_t encoded[] = { 0, 0, 0, 1, 0x65 };
	kiki_video_manager_t *manager = NULL;
	kiki_video_status_t start_status;
	kiki_video_manager_stats_t stats;
	kiki_video_acquire_response_t *acquire;
	kiki_video_frame_view_t view;
	uint8_t *message;
	uint8_t *response;
	size_t message_bytes;
	size_t response_bytes;
	uint64_t decode_errors_before;
	unsigned attempts;

	CHECK(create_manager(extension, &manager) == KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK ||
		start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);

	/* A zero-cookie close is a protocol error at submit validation. */
	message = build_close_message(0, &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_PROTOCOL_ERROR);
	free(message);

	if (start_status != KIKI_VIDEO_STATUS_OK) {
		check_software_backend_start(start_status);
		kiki_video_manager_destroy(manager);
		return;
	}

	message = make_config(91, avcc, sizeof(avcc), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	CHECK(poll_session_count(manager, 1) == 1);

	/* Pin a frame for the stream before closing it. */
	CHECK(kiki_video_manager_test_publish_rgba(manager, 91, 500, 1000,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OK);
	message = build_acquire_message(91, 500, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	acquire = (kiki_video_acquire_response_t *)response;
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
	uint32_t pinned_sentinel = acquire ? acquire->sentinel : 0;
	free(response);
	free(message);

	/* Close frees the session slot... */
	message = build_close_message(91, &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	CHECK(poll_session_count(manager, 0) == 0);

	/* ...but the pinned sentinel's frame survives (retired, not freed). */
	CHECK(kiki_video_manager_lock_frame(manager, 0, pinned_sentinel,
		2, 2, &view) == KIKI_VIDEO_STATUS_OK);
	CHECK(view.token == 500);
	kiki_video_manager_unlock_frame(manager, &view);

	/* Double-close is a no-op. */
	message = build_close_message(91, &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	CHECK(poll_session_count(manager, 0) == 0);

	/* A packet for the closed stream lands in "no configured decoder". */
	kiki_video_manager_get_stats(manager, &stats);
	decode_errors_before = stats.decode_errors;
	message = build_packet_message(91, 501, 2000, 0, encoded,
		sizeof(encoded), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	for (attempts = 0; attempts < 1000; ++attempts) {
		kiki_video_manager_get_stats(manager, &stats);
		if (stats.decode_errors > decode_errors_before)
			break;
		host_sleep_us(1000);
	}
	CHECK(stats.decode_errors > decode_errors_before);
	kiki_video_manager_destroy(manager);
}

/* Only a NULL drain ends the stream on the standard H.264 transport. */
static void test_empty_packet_drain(void)
{
	static const uint8_t avcc[] = {
		1, 0x42, 0xc0, 0x0a, 0xff, 0xe1,
		0, 4, 0x67, 0x42, 0xc0, 0x0a,
		1, 0, 3, 0x68, 0xce, 0x0f
	};
	kiki_video_manager_t *manager = NULL;
	kiki_video_status_t start_status;
	kiki_video_acquire_response_t *acquire;
	uint8_t *message;
	uint8_t *response;
	size_t message_bytes;
	size_t response_bytes;

	CHECK(kiki_video_manager_create(NULL, &manager) == KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	check_software_backend_start(start_status);
	if (start_status != KIKI_VIDEO_STATUS_OK) {
		kiki_video_manager_destroy(manager);
		return;
	}

	message = build_config_message(97, avcc, sizeof(avcc), &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	CHECK(poll_session_count(manager, 1) == 1);
	message = build_packet_message(97, 0, 0, 0, NULL, 0, &message_bytes);
	CHECK(message != NULL);
	CHECK(kiki_video_manager_submit(manager, message, message_bytes) ==
		KIKI_VIDEO_STATUS_OK);
	free(message);
	{
		unsigned attempts;
		int32_t status = -1;
		/* Give the worker time to (wrongly) drain, then assert it did not:
		 * acquire must still be EAGAIN, never EOF. */
		for (attempts = 0; attempts < 50; ++attempts) {
			message = build_acquire_message(97, 0, &message_bytes);
			CHECK(message != NULL);
			response = NULL;
			response_bytes = 0;
			CHECK(kiki_video_manager_exchange(manager, message,
				message_bytes, &response, &response_bytes) ==
				KIKI_VIDEO_STATUS_OK);
			acquire = (kiki_video_acquire_response_t *)response;
			status = acquire ? acquire->status : -1;
			free(response);
			free(message);
			CHECK(status == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
			host_sleep_us(1000);
		}
	}
	kiki_video_manager_destroy(manager);
}

static void expect_present_frame(kiki_video_manager_t *manager,
	uint32_t stream, uint64_t now, uint64_t pts)
{
	kiki_video_frame_view_t view;
	CHECK(kiki_video_manager_lock_present_frame(manager, stream, now,
		2, 2, &view) == KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == stream && view.timestamp_ns == pts);
	kiki_video_manager_unlock_frame(manager, &view);
}

static void test_burst_presentation(void)
{
	const uint8_t pixels[16] = {0};
	const uint64_t frame_ns = UINT64_C(41708333);
	const uint64_t origin = UINT64_C(1000000000);
	kiki_video_manager_config_t config;
	kiki_video_manager_config_init(&config);
	kiki_video_manager_t *manager = NULL;
	CHECK(kiki_video_manager_create(&config, &manager) == KIKI_VIDEO_STATUS_OK);
	kiki_video_status_t status = kiki_video_manager_start(manager);
	CHECK(status == KIKI_VIDEO_STATUS_OK || status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	/* Four frames arrive together. Decoding order must not dictate display
	 * order, and a second same-sized stream must have its own time origin. */
	const unsigned order[] = {0, 3, 1, 2};
	for (unsigned i = 0; i < 4; ++i) {
		CHECK(kiki_video_manager_test_publish_rgba(manager, 101, 10 + i,
			order[i] * frame_ns, 2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
		CHECK(kiki_video_manager_test_publish_rgba(manager, 102, 20 + i,
			UINT64_C(5000000000) + order[i] * frame_ns,
			2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	}
	expect_present_frame(manager, 101, origin, 0);
	for (unsigned i = 0; i < 4; ++i) {
		expect_present_frame(manager, 101, origin + i * frame_ns, i * frame_ns);
		expect_present_frame(manager, 101, origin + (i + 1) * frame_ns - 1, i * frame_ns);
	}
	expect_present_frame(manager, 102, origin + 4 * frame_ns, UINT64_C(5000000000));
	for (unsigned i = 4; i < 8; ++i)
		CHECK(kiki_video_manager_test_publish_rgba(manager, 101, 30 + i,
			i * frame_ns, 2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	for (unsigned i = 4; i < 8; ++i)
		expect_present_frame(manager, 101, origin + i * frame_ns, i * frame_ns);
	/* Stream close starts a new presentation epoch without rewinding a peer.
	 * A pinned old frame remains readable but is excluded from new playback. */
	kiki_video_frame_view_t held;
	CHECK(kiki_video_manager_lock_present_frame(manager, 101, origin + 7 * frame_ns,
		2, 2, &held) == KIKI_VIDEO_STATUS_OK);
	size_t close_bytes;
	uint8_t *close_message = build_close_message(101, &close_bytes);
	kiki_video_manager_stats_t before, after;
	kiki_video_manager_get_stats(manager, &before);
	CHECK(kiki_video_manager_submit(manager, close_message, close_bytes) == KIKI_VIDEO_STATUS_OK);
	free(close_message);
	for (unsigned i = 0; i < 1000; ++i) {
		kiki_video_manager_get_stats(manager, &after);
		if (after.processed_jobs > before.processed_jobs)
			break;
		host_sleep_us(1000);
	}
	CHECK(after.processed_jobs > before.processed_jobs);
	for (unsigned i = 0; i < 4; ++i)
		CHECK(kiki_video_manager_test_publish_rgba(manager, 101, 50 + i,
			i * frame_ns, 2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	expect_present_frame(manager, 101, origin + 8 * frame_ns, 0);
	expect_present_frame(manager, 102, origin + 8 * frame_ns, UINT64_C(5000000000) + 3 * frame_ns);
	CHECK(held.timestamp_ns == 7 * frame_ns && held.rgba != NULL);
	kiki_video_manager_unlock_frame(manager, &held);
	/* An underrun holds the last frame; a late render drops already-due
	 * frames instead of slowing playback. Both clocks reset on rewind. */
	expect_present_frame(manager, 101, origin + 100 * frame_ns, 3 * frame_ns);
	CHECK(kiki_video_manager_reset(manager) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 101, 99, 0,
		2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	CHECK(kiki_video_manager_test_publish_rgba(manager, 101, 100, frame_ns,
		2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	expect_present_frame(manager, 101, origin + 200 * frame_ns, 0);
	expect_present_frame(manager, 101, origin + 201 * frame_ns, 0);
	expect_present_frame(manager, 101, origin + 200 * frame_ns + UINT64_C(250000000), 0);
	expect_present_frame(manager, 101, origin + 201 * frame_ns + UINT64_C(250000000), frame_ns);
	/* One opening frame precedes a four-frame burst by 167 ms. Starting
	 * the clock at that opening frame would skip the late burst's B frames. */
	CHECK(kiki_video_manager_test_publish_rgba(manager, 104, 110, 0,
		2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	expect_present_frame(manager, 104, origin, 0);
	for (unsigned i = 1; i <= 4; ++i)
		CHECK(kiki_video_manager_test_publish_rgba(manager, 104, 110 + i,
			i * frame_ns, 2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	for (unsigned i = 0; i <= 4; ++i)
		expect_present_frame(manager, 104, origin + (4 + i) * frame_ns, i * frame_ns);
	/* Missing timestamps preserve newest-frame fallback. */
	CHECK(kiki_video_manager_test_publish_rgba(manager, 103, 101, UINT64_MAX,
		2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	expect_present_frame(manager, 103, origin, UINT64_MAX);
	kiki_video_manager_destroy(manager);
}

static void test_reused_packet_token_frame_lifetime(void)
{
	static const uint64_t timestamps[] = {200000000, 700000000};
	kiki_video_manager_config_t config;
	kiki_video_manager_config_init(&config);
	config.max_frame_slots = 8;
	config.max_frame_store_bytes = 8u * 16u;
	kiki_video_manager_t *manager = NULL;
	CHECK(kiki_video_manager_create(&config, &manager) == KIKI_VIDEO_STATUS_OK);
	if (!manager)
		return;
	kiki_video_status_t started = kiki_video_manager_start(manager);
	CHECK(started == KIKI_VIDEO_STATUS_OK ||
		started == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	uint8_t pixels[16] = {0};
	/* Metallica reused a packet pointer for 700 ms before the decoded
	 * 200 ms frame was acquired. Both must retain independent pixels. */
	for (unsigned i = 0; i < 2; ++i) {
		pixels[0] = (uint8_t)(i + 1);
		CHECK(kiki_video_manager_test_publish_rgba(manager, 91, 7,
			timestamps[i], 2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	}
	CHECK(kiki_video_manager_test_publish_rgba(manager, 92, 7, 900000000,
		2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	kiki_video_manager_stats_t stats;
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.frame_slots_used == 3 && stats.unread_frames == 3);
	CHECK(stats.slot_evictions == 0 && stats.budget_evictions == 0);
	/* Legacy token lookup still selects the newest matching frame. */
	kiki_video_frame_view_t view;
	CHECK(kiki_video_manager_lock_frame(manager, 91, 7, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.timestamp_ns == timestamps[1] && view.rgba && view.rgba[0] == 2);
	kiki_video_manager_unlock_frame(manager, &view);
	uint32_t sentinels[2] = {0};
	for (unsigned i = 0; i < 2; ++i) {
		size_t bytes, reply_bytes = 0;
		uint8_t *reply = NULL;
		uint8_t *message = build_acquire_message(91, 0, &bytes);
		CHECK(kiki_video_manager_exchange(manager, message, bytes,
			&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
		CHECK(reply && reply_bytes == sizeof(kiki_video_acquire_response_t));
		if (reply && reply_bytes == sizeof(kiki_video_acquire_response_t)) {
			kiki_video_acquire_response_t *acquired =
				(kiki_video_acquire_response_t *)reply;
			CHECK(acquired->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
			CHECK(acquired->pts == (int64_t)timestamps[i]);
			sentinels[i] = acquired->sentinel;
		}
		free(reply);
		free(message);
	}
	CHECK(sentinels[0] != 0 && sentinels[0] != sentinels[1]);
	size_t bytes, reply_bytes = 0;
	uint8_t *reply = NULL;
	uint8_t *message = build_close_message(91, &bytes);
	CHECK(kiki_video_manager_exchange(manager, message, bytes,
		&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
	free(reply);
	free(message);
	pixels[0] = 3;
	CHECK(kiki_video_manager_test_publish_rgba(manager, 91, 7, 1000000000,
		2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
	/* A new clip cannot alter either frame still owned by the game. */
	for (unsigned i = 0; i < 2; ++i) {
		CHECK(kiki_video_manager_lock_frame(manager, 0, sentinels[i], 2, 2,
			&view) == KIKI_VIDEO_STATUS_OK);
		CHECK(view.timestamp_ns == timestamps[i] && view.rgba &&
			view.rgba[0] == i + 1);
		kiki_video_manager_unlock_frame(manager, &view);
		message = build_release_message(sentinels[i], &bytes);
		CHECK(kiki_video_manager_exchange(manager, message, bytes,
			&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
		free(reply);
		free(message);
	}
	CHECK(kiki_video_manager_lock_frame(manager, 92, 7, 2, 2, &view) ==
		KIKI_VIDEO_STATUS_OK);
	CHECK(view.stream_cookie == 92 && view.timestamp_ns == 900000000);
	kiki_video_manager_unlock_frame(manager, &view);
	kiki_video_manager_destroy(manager);
}

static void test_capacity_eviction_stats(void)
{
	static const uint8_t pixels[16] = {0};
	for (unsigned byte_limited = 0; byte_limited < 2; ++byte_limited) {
		kiki_video_manager_config_t config;
		kiki_video_manager_config_init(&config);
		config.max_frame_slots = byte_limited ? 3u : 2u;
		config.max_frame_store_bytes = 2u * sizeof(pixels);
		kiki_video_manager_t *manager = NULL;
		CHECK(kiki_video_manager_create(&config, &manager) == KIKI_VIDEO_STATUS_OK);
		if (!manager)
			continue;
		kiki_video_status_t started = kiki_video_manager_start(manager);
		CHECK(started == KIKI_VIDEO_STATUS_OK ||
			started == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
		for (uint32_t token = 1; token <= 2; ++token)
			CHECK(kiki_video_manager_test_publish_rgba(manager, 91, token,
				token * 1000u, 2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
		size_t bytes, reply_bytes = 0;
		uint8_t *reply = NULL;
		uint8_t *message = build_acquire_message(91, 1, &bytes);
		CHECK(kiki_video_manager_exchange(manager, message, bytes,
			&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
		CHECK(reply_bytes == sizeof(kiki_video_acquire_response_t));
		if (!reply || reply_bytes != sizeof(kiki_video_acquire_response_t)) {
			free(message);
			free(reply);
			kiki_video_manager_destroy(manager);
			continue;
		}
		uint32_t sentinel = ((kiki_video_acquire_response_t *)reply)->sentinel;
		CHECK(((kiki_video_acquire_response_t *)reply)->status ==
			KIKI_VIDEO_FRAME_RESPONSE_READY);
		free(message);
		free(reply);
		kiki_video_frame_view_t held;
		CHECK(kiki_video_manager_lock_frame(manager, 91, 2, 2, 2, &held) ==
			KIKI_VIDEO_STATUS_OK);
		CHECK(kiki_video_manager_test_publish_rgba(manager, 91, 3, 3000,
			2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OUT_OF_MEMORY);
		kiki_video_manager_stats_t pinned;
		kiki_video_manager_get_stats(manager, &pinned);
		CHECK(pinned.slot_evictions + pinned.budget_evictions == 0);
		CHECK(pinned.unread_evictions == 0 && pinned.frame_slots_used == 2);
		kiki_video_manager_unlock_frame(manager, &held);
		message = build_release_message(sentinel, &bytes);
		CHECK(kiki_video_manager_exchange(manager, message, bytes,
			&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
		free(message);
		free(reply);
		/* Releasing a delivered sentinel immediately frees its frame slot
		 * and storage instead of leaving stale pixels until eviction. */
		{
			kiki_video_manager_stats_t after_release;
			kiki_video_manager_get_stats(manager, &after_release);
			CHECK(after_release.frame_slots_used == 1 &&
				after_release.frame_store_bytes == sizeof(pixels));
			CHECK(after_release.unread_frames == 1);
			CHECK(after_release.slot_evictions == 0 &&
				after_release.budget_evictions == 0);
		}
		/* Token 3 takes the reclaimed slot without eviction; token 4 fills
		 * past the 2-frame cap and evicts unread token 2. */
		for (uint32_t token = 3; token <= 4; ++token) {
			CHECK(kiki_video_manager_test_publish_rgba(manager, 91, token,
				token * 1000u, 2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
			kiki_video_manager_stats_t stats;
			kiki_video_manager_get_stats(manager, &stats);
			uint32_t expected_evictions = token > 3u ? token - 3u : 0u;
			CHECK(stats.slot_evictions == (byte_limited ? 0u : expected_evictions));
			CHECK(stats.budget_evictions == (byte_limited ? expected_evictions : 0u));
			CHECK(stats.unread_evictions == expected_evictions);
			CHECK(stats.frame_slots_used == 2 && stats.frame_store_bytes == 32);
			CHECK(stats.unread_frames == 2);
		}
		/* An exact request misses the evicted frame, while a next-frame
		 * request silently passes it. The trace must distinguish both. */
		message = build_acquire_message(91, 2, &bytes);
		CHECK(kiki_video_manager_exchange(manager, message, bytes,
			&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
		CHECK(reply && reply_bytes == sizeof(kiki_video_acquire_response_t));
		if (reply && reply_bytes == sizeof(kiki_video_acquire_response_t))
			CHECK(((kiki_video_acquire_response_t *)reply)->status ==
				KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
		free(message);
		free(reply);
		message = build_acquire_message(91, 0, &bytes);
		CHECK(kiki_video_manager_exchange(manager, message, bytes,
			&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
		CHECK(reply && reply_bytes == sizeof(kiki_video_acquire_response_t));
		sentinel = 0;
		if (reply && reply_bytes == sizeof(kiki_video_acquire_response_t)) {
			kiki_video_acquire_response_t *acquired =
				(kiki_video_acquire_response_t *)reply;
			CHECK(acquired->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
			CHECK(acquired->pts == 3000);
			sentinel = acquired->sentinel;
		}
		free(message);
		free(reply);
		message = build_release_message(sentinel, &bytes);
		CHECK(kiki_video_manager_exchange(manager, message, bytes,
			&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
		free(message);
		free(reply);
		/* Releasing token 3's sentinel reclaims its slot immediately, so
		 * publishing another frame reuses that free slot with no eviction. */
		CHECK(kiki_video_manager_test_publish_rgba(manager, 91, 4, 5000,
			2, 2, pixels, sizeof(pixels)) == KIKI_VIDEO_STATUS_OK);
		kiki_video_manager_stats_t stats;
		kiki_video_manager_get_stats(manager, &stats);
		CHECK(stats.slot_evictions + stats.budget_evictions == 1);
		CHECK(stats.unread_evictions == 1);
		CHECK(stats.frame_slots_used == 2 && stats.frame_store_bytes == 32);
		message = build_close_message(91, &bytes);
		CHECK(kiki_video_manager_exchange(manager, message, bytes,
			&reply, &reply_bytes) == KIKI_VIDEO_STATUS_OK);
		free(message);
		free(reply);
		kiki_video_manager_get_stats(manager, &stats);
		CHECK(stats.slot_evictions + stats.budget_evictions == 1);
		CHECK(stats.unread_evictions == 1 && stats.frame_slots_used == 0);
		CHECK(kiki_video_manager_reset(manager) == KIKI_VIDEO_STATUS_OK);
		kiki_video_manager_get_stats(manager, &stats);
		CHECK(stats.slot_evictions + stats.budget_evictions == 0);
		CHECK(stats.unread_evictions == 0 && stats.frame_slots_used == 0);
		CHECK(stats.frame_store_bytes == 0 && stats.unread_frames == 0);
		kiki_video_manager_destroy(manager);
	}
}

static void test_live_stream_sentinel_release_with_reader(void)
{
	static const uint8_t frame[16] = {
		11, 22, 33, 255, 44, 55, 66, 255,
		77, 88, 99, 255, 10, 20, 30, 255
	};
	kiki_video_manager_config_t config;
	kiki_video_manager_t *manager = NULL;
	kiki_video_status_t start_status;
	kiki_video_acquire_response_t *acquire;
	kiki_video_frame_view_t view, probe;
	kiki_video_manager_stats_t stats;
	enum { sentinel_capacity = 64 };
	uint32_t sentinels[sentinel_capacity];
	uint8_t *message;
	uint8_t *response;
	size_t message_bytes;
	size_t response_bytes;

	kiki_video_manager_config_init(&config);
	CHECK(config.max_frame_slots > sentinel_capacity);
	CHECK(kiki_video_manager_create(&config, &manager) ==
		KIKI_VIDEO_STATUS_OK);
	start_status = kiki_video_manager_start(manager);
	CHECK(start_status == KIKI_VIDEO_STATUS_OK ||
		start_status == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);

	/* Live (unclosed) stream: publish, acquire sentinel, lock via host reader,
	 * then release the sentinel while the upload still holds the frame. */
	CHECK(kiki_video_manager_test_publish_rgba(manager, 95, 700, 1000,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OK);
	message = build_acquire_message(95, 700, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	acquire = (kiki_video_acquire_response_t *)response;
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
	uint32_t sentinel = acquire ? acquire->sentinel : 0;
	free(response);
	free(message);

	CHECK(kiki_video_manager_lock_frame(manager, 0, sentinel, 2, 2,
		&view) == KIKI_VIDEO_STATUS_OK);
	CHECK(view.rgba && memcmp(view.rgba, frame, sizeof(frame)) == 0);

	message = build_release_message(sentinel, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	CHECK(response == NULL && response_bytes == 0);
	free(message);

	/* Sentinel is gone, but host upload view remains valid and keeps the slot
	 * alive until unlocked. */
	CHECK(kiki_video_manager_lock_frame(manager, 0, sentinel, 2, 2,
		&probe) == KIKI_VIDEO_STATUS_NOT_FOUND);
	kiki_video_manager_unlock_frame(manager, &probe);
	CHECK(view.rgba && memcmp(view.rgba, frame, sizeof(frame)) == 0);
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.frame_slots_used == 1 &&
		stats.frame_store_bytes == sizeof(frame));

	/* Unlocking the last reader immediately reclaims the retired slot. */
	kiki_video_manager_unlock_frame(manager, &view);
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.frame_slots_used == 0 && stats.frame_store_bytes == 0);

	/* Verify default configuration leaves headroom for sentinel rollover. */
	for (uint32_t index = 0; index < sentinel_capacity; ++index) {
		uint32_t token = 3000u + index;
		CHECK(kiki_video_manager_test_publish_rgba(manager, 95, token,
			4000u + index, 2, 2, frame, sizeof(frame)) ==
			KIKI_VIDEO_STATUS_OK);
		message = build_acquire_message(95, token, &message_bytes);
		CHECK(message != NULL);
		response = NULL;
		response_bytes = 0;
		CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
			&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
		acquire = (kiki_video_acquire_response_t *)response;
		CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
		sentinels[index] = acquire ? acquire->sentinel : 0;
		free(response);
		free(message);
	}
	CHECK(kiki_video_manager_test_publish_rgba(manager, 95, 4000, 9000,
		2, 2, frame, sizeof(frame)) == KIKI_VIDEO_STATUS_OK);
	message = build_acquire_message(95, 4000, &message_bytes);
	CHECK(message != NULL);
	response = NULL;
	response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, message, message_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	acquire = (kiki_video_acquire_response_t *)response;
	CHECK(acquire && acquire->status == KIKI_VIDEO_FRAME_RESPONSE_READY);
	uint32_t newest = acquire ? acquire->sentinel : 0;
	free(response);
	free(message);
	CHECK(kiki_video_manager_lock_frame(manager, 0, sentinels[0], 2, 2,
		&probe) == KIKI_VIDEO_STATUS_NOT_FOUND);
	kiki_video_manager_unlock_frame(manager, &probe);
	CHECK(kiki_video_manager_lock_frame(manager, 0, newest, 2, 2,
		&view) == KIKI_VIDEO_STATUS_OK);
	CHECK(view.token == 4000 && view.timestamp_ns == 9000);
	kiki_video_manager_unlock_frame(manager, &view);
	kiki_video_manager_get_stats(manager, &stats);
	CHECK(stats.frame_slots_used == sentinel_capacity &&
		stats.frame_store_bytes == sentinel_capacity * sizeof(frame));
	kiki_video_manager_destroy(manager);
}

#ifdef KIKI_ADDITIONAL_VIDEO_TESTS
#include KIKI_ADDITIONAL_VIDEO_TESTS
#endif

/* Feed the same small wire messages to independently built test binaries.
 * Observe admission while the worker is paused, without decoding any data. */
static int probe_messages(const char *path)
{
	FILE *input = fopen(path, "rb");
	if (!input)
		return 2;
	kiki_video_manager_t *manager = NULL;
	int result = 2;
	if (kiki_video_manager_create(NULL, &manager) != KIKI_VIDEO_STATUS_OK) {
		fclose(input);
		return 2;
	}
	kiki_video_status_t started = kiki_video_manager_start(manager);
	if (started != KIKI_VIDEO_STATUS_OK && started != KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE)
		goto done;
	kiki_video_manager_test_pause_worker(manager, 1);
	for (;;) {
		uint8_t message[1024];
		kiki_video_message_header_t header;
		size_t count = fread(message, 1, sizeof(header), input);
		if (!count && feof(input) && !ferror(input)) {
			result = 0;
			break;
		}
		if (count != sizeof(header))
			break;
		memcpy(&header, message, sizeof(header));
		if (header.payload_bytes > sizeof(message) - count ||
		    fread(message + count, 1, header.payload_bytes, input) != header.payload_bytes)
			break;
		kiki_video_manager_stats_t before, after;
		kiki_video_manager_get_stats(manager, &before);
		kiki_video_status_t status = kiki_video_manager_submit(manager, message,
			count + header.payload_bytes);
		kiki_video_manager_get_stats(manager, &after);
		if (status == KIKI_VIDEO_STATUS_OK &&
		    after.queued_jobs == before.queued_jobs + 1)
			puts("queued");
		else if (status == KIKI_VIDEO_STATUS_PROTOCOL_ERROR &&
		         after.queued_jobs == before.queued_jobs)
			puts("rejected");
		else
			break;
	}
done:
	fclose(input);
	kiki_video_manager_destroy(manager);
	return result;
}

int main(int argc, char **argv)
{
	/* This executable verifies the production default, independently of the
	 * caller's diagnostic overrides or an installed external decoder. */
#if defined(_WIN32)
	CHECK(_putenv_s("KIKI_VIDEO_FF", "") == 0);
	CHECK(_putenv_s("KIKI_VIDEO_FF_D3D11", "") == 0);
	CHECK(_putenv_s("KIKI_VIDEO_OPENH264", "") == 0);
#else
	CHECK(unsetenv("KIKI_VIDEO_FF") == 0);
	CHECK(unsetenv("KIKI_VIDEO_FF_D3D11") == 0);
	CHECK(unsetenv("KIKI_VIDEO_OPENH264") == 0);
#endif
	if (argc == 3 && strcmp(argv[1], "--probe") == 0)
		return probe_messages(argv[2]);
	if (argc != 1)
		return 2;
	test_reused_packet_token_frame_lifetime();
	test_capacity_eviction_stats();
	test_burst_presentation();
	test_conversion();
	test_config_validation_before_queueing();
	test_protocol_and_limits();
	test_software_ffmpeg_is_the_no_device_default();
	test_null_packet_protocol();
	test_close_stream(build_config_message, NULL);
#ifdef KIKI_ADDITIONAL_VIDEO_TESTS
	test_additional_video_protocol();
#endif
	test_empty_packet_drain();
	test_frame_lookup_and_routes();
	test_frame_sentinel_exchange();
	test_live_stream_sentinel_release_with_reader();
	test_closed_stream_sentinel_lifetime();
	test_eight_stream_retained_frames();
	test_ordered_guest_receive_and_eof();
	test_dmabuf_frame_ownership();
	test_concurrent_lifecycle();
	test_timeline_reset();
	test_reset_releases_exchange_waiter();
	test_packet_exchange_lifetime();
	test_packet_exchange_rejection();
	test_acquire_submitted_work_barrier();
	test_acquire_ignores_other_stream_work();
#if defined(KIKI_TEST_FFMPEG_PACKET)
	test_software_decode_and_reset();
	test_software_bframe_output_timestamps(0);
	test_software_bframe_output_timestamps(1);
#endif
	if (failures != 0) {
		fprintf(stderr, "%d video decoder test(s) failed\n", failures);
		return 1;
	}
	printf("spike2_video_decoder: PASS\n");
	return 0;
}
