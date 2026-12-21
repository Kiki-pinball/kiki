/* Exercise the real manager with deterministic FFmpeg and native adapters.
 * The production-policy build needs no external decoder. The reference build
 * also loads a real, explicitly supplied oracle to expose accidental fallback. */
#include "video/kiki_video_decoder.h"
#include "video/kiki_video_ff.h"
#include "video/kiki_video_ff_d3d11.h"
#include "video/kiki_video_mf.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

typedef enum failure_point {
	FAIL_NOTHING,
	FAIL_FFMPEG_LOAD,
	FAIL_FFMPEG_CREATE,
	FAIL_FFMPEG_DECODE,
	FAIL_FFMPEG_DRAIN,
	FAIL_D3D11_PROBE,
	FAIL_D3D11_H264_PROBE,
	FAIL_D3D11_CREATE,
	FAIL_D3D11_DECODE,
	FAIL_D3D11_DRAIN,
	FAIL_D3D11_RESET,
	FAIL_NATIVE_CONTEXT,
	FAIL_NATIVE_CREATE,
	FAIL_NATIVE_DECODE,
	FAIL_NATIVE_DRAIN,
	FAIL_NATIVE_RESET
} failure_point_t;

struct kiki_video_mf_context { int unused; };
struct kiki_video_mf_session { int unused; };
struct kiki_video_ff_session { int unused; };
struct kiki_video_ff_d3d11_session { int unused; };
static struct kiki_video_mf_context native_context;
static struct kiki_video_mf_session native_session;
static struct kiki_video_ff_session ffmpeg_session;
static struct kiki_video_ff_d3d11_session ffmpeg_d3d11_session;
static atomic_int injected_failure;
static atomic_uint native_context_creates;
static atomic_uint native_creates;
static atomic_uint ffmpeg_creates;
static atomic_uint native_decodes;
static atomic_uint ffmpeg_decodes;
static atomic_uint native_drains;
static atomic_uint ffmpeg_drains;
static atomic_uint ffmpeg_d3d11_creates;
static atomic_uint ffmpeg_d3d11_decodes;
static atomic_uint ffmpeg_d3d11_drains;
static atomic_uint ffmpeg_d3d11_flushes;
static int failures;
static const uint32_t stream_cookie = 301;

static void check(int passed, const char *description, int line)
{
	if (!passed) {
		fprintf(stderr, "FAIL line %d: %s\n", line, description);
		++failures;
	}
}
#define CHECK(expression) check((expression) != 0, #expression, __LINE__)

static int fails_at(failure_point_t failure, char *error, size_t error_bytes)
{
	if (atomic_load(&injected_failure) != (int)failure)
		return 0;
	if (error && error_bytes)
		(void)snprintf(error, error_bytes, "injected decoder failure %d", failure);
	return 1;
}

void kiki_video_mf_device_retain(void *device) { (void)device; }
void kiki_video_mf_device_release(void *device) { (void)device; }
int kiki_video_mf_worker_enter(void) { return 0; }
void kiki_video_mf_worker_leave(void) {}
int kiki_video_mf_context_create(void *device,
	kiki_video_mf_context_t **output, char *error, size_t error_bytes)
{
	(void)device;
	atomic_fetch_add(&native_context_creates, 1);
	*output = NULL;
	if (fails_at(FAIL_NATIVE_CONTEXT, error, error_bytes))
		return -1;
	*output = &native_context;
	return 0;
}
void kiki_video_mf_context_destroy(kiki_video_mf_context_t *context)
{
	(void)context;
}
int kiki_video_mf_session_create(kiki_video_mf_context_t *context,
	uint32_t codec_id, uint32_t profile_id, uint32_t width, uint32_t height,
	const uint8_t *configuration, size_t configuration_bytes,
	kiki_video_mf_session_t **output, char *error, size_t error_bytes)
{
	(void)context; (void)codec_id; (void)profile_id; (void)width; (void)height;
	(void)configuration; (void)configuration_bytes;
	atomic_fetch_add(&native_creates, 1);
	*output = NULL;
	if (fails_at(FAIL_NATIVE_CREATE, error, error_bytes) ||
	    fails_at(FAIL_NATIVE_RESET, error, error_bytes))
		return -1;
	*output = &native_session;
	return 0;
}
int kiki_video_mf_session_flush(kiki_video_mf_session_t *session,
	char *error, size_t error_bytes)
{
	(void)session;
	return fails_at(FAIL_NATIVE_RESET, error, error_bytes) ? -1 : 0;
}
void kiki_video_mf_session_destroy(kiki_video_mf_session_t *session)
{
	(void)session;
}
int kiki_video_mf_session_decode(kiki_video_mf_session_t *session,
	const uint8_t *encoded, size_t encoded_bytes, uint64_t timestamp,
	kiki_video_mf_frame_t *frames, uint32_t capacity, uint32_t *frame_count,
	char *error, size_t error_bytes)
{
	(void)session; (void)encoded; (void)encoded_bytes; (void)timestamp;
	(void)frames; (void)capacity;
	atomic_fetch_add(&native_decodes, 1);
	*frame_count = 0;
	return fails_at(FAIL_NATIVE_DECODE, error, error_bytes) ? -1 : 0;
}
int kiki_video_mf_session_drain(kiki_video_mf_session_t *session,
	kiki_video_mf_frame_t *frames, uint32_t capacity, uint32_t *frame_count,
	char *error, size_t error_bytes)
{
	(void)session; (void)frames; (void)capacity;
	atomic_fetch_add(&native_drains, 1);
	*frame_count = 0;
	return fails_at(FAIL_NATIVE_DRAIN, error, error_bytes) ? -1 : 0;
}
void kiki_video_mf_frame_release(kiki_video_mf_frame_t *frame)
{
	memset(frame, 0, sizeof(*frame));
}
int kiki_video_mf_fit_bgra_texture(void *device, void *texture,
	uint32_t source_width, uint32_t source_height,
	uint32_t target_width, uint32_t target_height, kiki_video_mf_frame_t *frame)
{
	(void)device; (void)texture; (void)source_width; (void)source_height;
	(void)target_width; (void)target_height; (void)frame;
	return -1;
}
int kiki_video_mf_create_bgra_texture(void *device,
	uint32_t width, uint32_t height, const uint8_t *pixels,
	size_t pixel_bytes, kiki_video_mf_frame_t *frame)
{
	(void)device; (void)width; (void)height; (void)pixels;
	(void)pixel_bytes; (void)frame;
	return -1;
}

int kiki_video_ff_load(char *error, size_t error_bytes)
{
	return fails_at(FAIL_FFMPEG_LOAD, error, error_bytes) ? -1 : 0;
}
int kiki_video_ff_probe_decoder(uint32_t codec_id)
{
	return codec_id == KIKI_VIDEO_CODEC_H264;
}
int kiki_video_ff_session_create(uint32_t codec_id,
	const uint8_t *configuration, size_t configuration_bytes,
	kiki_video_ff_session_t **output, char *error, size_t error_bytes)
{
	(void)codec_id; (void)configuration; (void)configuration_bytes;
	atomic_fetch_add(&ffmpeg_creates, 1);
	*output = NULL;
	if (fails_at(FAIL_FFMPEG_CREATE, error, error_bytes))
		return -1;
	*output = &ffmpeg_session;
	return 0;
}
void kiki_video_ff_session_destroy(kiki_video_ff_session_t *session)
{
	(void)session;
}
void kiki_video_ff_session_flush(kiki_video_ff_session_t *session)
{
	(void)session;
}
int kiki_video_ff_session_decode(kiki_video_ff_session_t *session,
	const uint8_t *encoded, size_t encoded_bytes, uint64_t correlation,
	int64_t presentation, int64_t decoding, uint32_t flags,
	uint32_t time_base_num, uint32_t time_base_den,
	kiki_video_ff_frame_t *frames, uint32_t capacity, uint32_t *frame_count,
	char *error, size_t error_bytes)
{
	(void)session; (void)encoded; (void)encoded_bytes; (void)correlation;
	(void)presentation; (void)decoding; (void)flags;
	(void)time_base_num; (void)time_base_den; (void)frames; (void)capacity;
	atomic_fetch_add(&ffmpeg_decodes, 1);
	*frame_count = 0;
	return fails_at(FAIL_FFMPEG_DECODE, error, error_bytes) ? -1 : 0;
}
int kiki_video_ff_session_drain(kiki_video_ff_session_t *session,
	kiki_video_ff_frame_t *frames, uint32_t capacity, uint32_t *frame_count,
	char *error, size_t error_bytes)
{
	(void)session; (void)frames; (void)capacity;
	atomic_fetch_add(&ffmpeg_drains, 1);
	*frame_count = 0;
	return fails_at(FAIL_FFMPEG_DRAIN, error, error_bytes) ? -1 : 0;
}
void kiki_video_ff_frame_release(kiki_video_ff_frame_t *frame)
{
	free(frame->rgba);
	memset(frame, 0, sizeof(*frame));
}

int kiki_video_ff_d3d11_probe_decoder(uint32_t codec_id)
{
	if (codec_id == KIKI_VIDEO_CODEC_H264 &&
		fails_at(FAIL_D3D11_H264_PROBE, NULL, 0))
		return 0;
	return (codec_id == KIKI_VIDEO_CODEC_H264 || codec_id == KIKI_VIDEO_CODEC_HEVC) &&
		!fails_at(FAIL_D3D11_PROBE, NULL, 0);
}
int kiki_video_ff_d3d11_session_create(void *device, uint32_t codec_id,
	const uint8_t *configuration, size_t configuration_bytes,
	kiki_video_ff_d3d11_session_t **output, char *error, size_t error_bytes)
{
	(void)configuration; (void)configuration_bytes;
	atomic_fetch_add(&ffmpeg_d3d11_creates, 1);
	*output = NULL;
	CHECK(device == &native_context);
	if (!device || (codec_id != KIKI_VIDEO_CODEC_H264 && codec_id != KIKI_VIDEO_CODEC_HEVC) ||
	    fails_at(FAIL_D3D11_CREATE, error, error_bytes) ||
	    fails_at(FAIL_D3D11_RESET, error, error_bytes))
		return -1;
	*output = &ffmpeg_d3d11_session;
	return 0;
}
void kiki_video_ff_d3d11_session_destroy(kiki_video_ff_d3d11_session_t *session)
{
	(void)session;
}
int kiki_video_ff_d3d11_session_flush(kiki_video_ff_d3d11_session_t *session,
	char *error, size_t error_bytes)
{
	(void)session;
	atomic_fetch_add(&ffmpeg_d3d11_flushes, 1);
	return fails_at(FAIL_D3D11_RESET, error, error_bytes) ? -1 : 0;
}
int kiki_video_ff_d3d11_session_decode(kiki_video_ff_d3d11_session_t *session,
	const uint8_t *encoded, size_t encoded_bytes, uint64_t correlation,
	int64_t presentation, int64_t decoding, uint32_t flags,
	uint32_t time_base_num, uint32_t time_base_den,
	kiki_video_ff_d3d11_frame_t *frames, uint32_t capacity, uint32_t *frame_count,
	char *error, size_t error_bytes)
{
	(void)session; (void)encoded; (void)encoded_bytes; (void)correlation;
	(void)presentation; (void)decoding; (void)flags;
	(void)time_base_num; (void)time_base_den; (void)frames; (void)capacity;
	atomic_fetch_add(&ffmpeg_d3d11_decodes, 1);
	*frame_count = 0;
	return fails_at(FAIL_D3D11_DECODE, error, error_bytes) ? -1 : 0;
}
int kiki_video_ff_d3d11_session_drain(kiki_video_ff_d3d11_session_t *session,
	kiki_video_ff_d3d11_frame_t *frames, uint32_t capacity, uint32_t *frame_count,
	char *error, size_t error_bytes)
{
	(void)session; (void)frames; (void)capacity;
	atomic_fetch_add(&ffmpeg_d3d11_drains, 1);
	*frame_count = 0;
	return fails_at(FAIL_D3D11_DRAIN, error, error_bytes) ? -1 : 0;
}
void kiki_video_ff_d3d11_frame_release(kiki_video_ff_d3d11_frame_t *frame)
{
	memset(frame, 0, sizeof(*frame));
}

static kiki_video_manager_t *create_manager_with_overrides(const char *module_path,
	int use_native_device, int use_ffmpeg, int use_ffmpeg_d3d11,
	failure_point_t failure)
{
	atomic_store(&injected_failure, failure);
	atomic_store(&native_context_creates, 0);
	atomic_store(&native_creates, 0);
	atomic_store(&ffmpeg_creates, 0);
	atomic_store(&native_decodes, 0);
	atomic_store(&ffmpeg_decodes, 0);
	atomic_store(&native_drains, 0);
	atomic_store(&ffmpeg_drains, 0);
	atomic_store(&ffmpeg_d3d11_creates, 0);
	atomic_store(&ffmpeg_d3d11_decodes, 0);
	atomic_store(&ffmpeg_d3d11_drains, 0);
	atomic_store(&ffmpeg_d3d11_flushes, 0);
	CHECK(_putenv_s("KIKI_VIDEO_FF", use_ffmpeg ? "1" : "") == 0);
	CHECK(_putenv_s("KIKI_VIDEO_FF_D3D11", use_ffmpeg_d3d11 ? "1" : "") == 0);
	CHECK(_putenv_s("KIKI_VIDEO_OPENH264", "") == 0);
	kiki_video_manager_config_t configuration;
	kiki_video_manager_config_init(&configuration);
	configuration.module_path = module_path;
	kiki_video_manager_t *manager = NULL;
	CHECK(kiki_video_manager_create(&configuration, &manager) == KIKI_VIDEO_STATUS_OK);
	if (manager && use_native_device)
		CHECK(kiki_video_manager_set_graphics_device(manager,
			KIKI_VIDEO_GRAPHICS_DEVICE_D3D11, &native_context) == KIKI_VIDEO_STATUS_OK);
	return manager;
}

static kiki_video_manager_t *create_manager(const char *module_path,
	int use_native_device, int use_ffmpeg, failure_point_t failure)
{
	kiki_video_manager_t *manager = create_manager_with_overrides(module_path, use_native_device,
		use_ffmpeg, 0, failure);
	/* Native reference cases must not depend on the production device default. */
	if (use_native_device && !use_ffmpeg)
		CHECK(_putenv_s("KIKI_VIDEO_FF_D3D11", "0") == 0);
	if (!use_native_device && !use_ffmpeg)
		CHECK(_putenv_s("KIKI_VIDEO_OPENH264", "1") == 0);
	return manager;
}

static int synchronize_stream(kiki_video_manager_t *manager)
{
	struct {
		kiki_video_message_header_t header;
		kiki_video_acquire_payload_t acquire;
	} request = {
		{ KIKI_VIDEO_PROTOCOL_MAGIC, KIKI_VIDEO_PROTOCOL_VERSION,
		  KIKI_VIDEO_OP_ACQUIRE_FRAME, sizeof(kiki_video_acquire_payload_t) },
		{ stream_cookie, KIKI_VIDEO_ACQUIRE_TOKEN_SYNC }
	};
	uint8_t *response = NULL;
	size_t response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, &request, sizeof(request),
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	CHECK(response_bytes == sizeof(kiki_video_acquire_response_t));
	int status = response_bytes == sizeof(kiki_video_acquire_response_t)
		? ((kiki_video_acquire_response_t *)response)->status : -1;
	kiki_video_free(response);
	return status;
}

/* The 16x16 fixture uses the same AVCC setup and length-prefixed IDR
 * as the standard guest. Both real and stub decoders receive valid data. */
static int configure_avcc(kiki_video_manager_t *manager)
{
	static const uint8_t avcc[] = {
		0x01, 0x42, 0xc0, 0x0a, 0xff, 0xe1, 0x00, 0x15, 0x67, 0x42,
		0xc0, 0x0a, 0xdd, 0xec, 0x04, 0x40, 0x00, 0x00, 0x03, 0x00,
		0x40, 0x00, 0x00, 0x03, 0x00, 0xa3, 0xc4, 0x89, 0xe0, 0x01,
		0x00, 0x05, 0x68, 0xce, 0x0f, 0x2c, 0x80
	};
	struct {
		kiki_video_message_header_t header;
		kiki_video_config_payload_t configuration;
		uint8_t extradata[sizeof(avcc)];
	} request = {
		{ KIKI_VIDEO_PROTOCOL_MAGIC, KIKI_VIDEO_PROTOCOL_VERSION,
		  KIKI_VIDEO_OP_CONFIG, sizeof(kiki_video_config_payload_t) + sizeof(avcc) },
		{ stream_cookie, sizeof(avcc) }, {0}
	};
	memcpy(request.extradata, avcc, sizeof(avcc));
	CHECK(kiki_video_manager_submit(manager, &request, sizeof(request)) == KIKI_VIDEO_STATUS_OK);
	return synchronize_stream(manager);
}

static int submit_encoded_packet(kiki_video_manager_t *manager,
	const uint8_t *encoded, size_t encoded_bytes, uint32_t packet_flags)
{
	kiki_video_message_header_t header = {
		KIKI_VIDEO_PROTOCOL_MAGIC, KIKI_VIDEO_PROTOCOL_VERSION,
		KIKI_VIDEO_OP_PACKET_ACQUIRE,
		(uint32_t)(sizeof(kiki_video_packet_payload_t) + encoded_bytes)
	};
	kiki_video_packet_payload_t packet = {
		stream_cookie, 17, 7000, packet_flags, (uint32_t)encoded_bytes
	};
	size_t request_bytes = sizeof(header) + sizeof(packet) + encoded_bytes;
	uint8_t *request = malloc(request_bytes);
	CHECK(request != NULL);
	if (!request)
		return -1;
	memcpy(request, &header, sizeof(header));
	memcpy(request + sizeof(header), &packet, sizeof(packet));
	memcpy(request + sizeof(header) + sizeof(packet), encoded, encoded_bytes);
	uint8_t *response = NULL;
	size_t response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, request, request_bytes,
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	free(request);
	CHECK(response_bytes == sizeof(kiki_video_acquire_response_t));
	int status = response_bytes == sizeof(kiki_video_acquire_response_t)
		? ((kiki_video_acquire_response_t *)response)->status : -1;
	kiki_video_free(response);
	return status;
}

static int decode_avcc(kiki_video_manager_t *manager)
{
	static const uint8_t packet[] = {
		0x00, 0x00, 0x00, 0x14, 0x65, 0x88, 0x84, 0x04, 0xbc, 0x46,
		0x28, 0x00, 0x0a, 0x8b, 0xc7, 0x00, 0x01, 0x28, 0xd8, 0xe0,
		0x00, 0x2f, 0xad, 0x80
	};
	return submit_encoded_packet(manager, packet, sizeof(packet), 0);
}

typedef int (*video_fixture_t)(kiki_video_manager_t *);
static video_fixture_t configure_stream = configure_avcc;
static video_fixture_t decode_frame = decode_avcc;

static void check_failed_stream(kiki_video_manager_t *manager)
{
	CHECK(kiki_video_manager_get_stream_backend(manager, stream_cookie) == KIKI_VIDEO_BACKEND_NONE);
	CHECK(synchronize_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
	kiki_video_manager_stats_t statistics;
	kiki_video_manager_get_stats(manager, &statistics);
	CHECK(statistics.decoded_frames == 0);
	CHECK(statistics.software_decoded_frames == 0);
	char error[256];
	CHECK(kiki_video_manager_copy_last_error(manager, error, sizeof(error)) > 1);
}

static void check_injected_error(kiki_video_manager_t *manager,
	failure_point_t failure)
{
	char error[256];
	char expected[64];
	(void)snprintf(expected, sizeof(expected), "injected decoder failure %d", failure);
	CHECK(kiki_video_manager_copy_last_error(manager, error, sizeof(error)) > 1);
	CHECK(strstr(error, expected) != NULL);
}

static void test_creation_failure(const char *module_path,
	int use_ffmpeg, failure_point_t failure)
{
	kiki_video_manager_t *manager = create_manager(module_path, 1, use_ffmpeg, failure);
	if (!manager)
		return;
	kiki_video_status_t start = kiki_video_manager_start(manager);
	CHECK(start == KIKI_VIDEO_STATUS_OK || start == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	CHECK(configure_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
	check_failed_stream(manager);
	check_injected_error(manager, failure);
	if (use_ffmpeg)
		CHECK(atomic_load(&native_creates) == 0);
	else
		CHECK(atomic_load(&ffmpeg_creates) == 0);
	kiki_video_manager_destroy(manager);
}

static void test_decode_failure(const char *module_path, int use_ffmpeg)
{
	failure_point_t failure = use_ffmpeg ? FAIL_FFMPEG_DECODE : FAIL_NATIVE_DECODE;
	kiki_video_backend_t expected = use_ffmpeg ? KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE
		: KIKI_VIDEO_BACKEND_MEDIA_FOUNDATION_D3D11;
	kiki_video_manager_t *manager = create_manager(module_path, 1, use_ffmpeg, failure);
	if (!manager)
		return;
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_OK);
	CHECK(configure_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	CHECK(kiki_video_manager_get_stream_backend(manager, stream_cookie) == expected);
	CHECK(decode_frame(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
	check_failed_stream(manager);
	CHECK(atomic_load(use_ffmpeg ? &ffmpeg_decodes : &native_decodes) == 1);
	CHECK(atomic_load(use_ffmpeg ? &native_creates : &ffmpeg_creates) == 0);
	kiki_video_manager_destroy(manager);
}

static int drain_stream(kiki_video_manager_t *manager, uint32_t packet_flags)
{
	struct {
		kiki_video_message_header_t header;
		kiki_video_packet_payload_t packet;
	} request = {
		{ KIKI_VIDEO_PROTOCOL_MAGIC, KIKI_VIDEO_PROTOCOL_VERSION,
		  KIKI_VIDEO_OP_PACKET_ACQUIRE, sizeof(kiki_video_packet_payload_t) },
		{ stream_cookie, 18, 8000, packet_flags, 0 }
	};
	uint8_t *response = NULL;
	size_t response_bytes = 0;
	CHECK(kiki_video_manager_exchange(manager, &request, sizeof(request),
		&response, &response_bytes) == KIKI_VIDEO_STATUS_OK);
	CHECK(response_bytes == sizeof(kiki_video_acquire_response_t));
	int status = response_bytes == sizeof(kiki_video_acquire_response_t)
		? ((kiki_video_acquire_response_t *)response)->status : -1;
	kiki_video_free(response);
	return status;
}

static void test_drain_failure(const char *module_path, int use_ffmpeg,
	uint32_t packet_flags)
{
	failure_point_t failure = use_ffmpeg ? FAIL_FFMPEG_DRAIN : FAIL_NATIVE_DRAIN;
	kiki_video_manager_t *manager = create_manager(module_path, 1, use_ffmpeg, failure);
	if (!manager)
		return;
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_OK);
	CHECK(configure_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	CHECK(drain_stream(manager, packet_flags) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
	check_failed_stream(manager);
	kiki_video_manager_stats_t statistics;
	kiki_video_manager_get_stats(manager, &statistics);
	CHECK(statistics.decode_errors == 1);
	CHECK(decode_frame(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
	CHECK(atomic_load(use_ffmpeg ? &ffmpeg_drains : &native_drains) == 1);
	CHECK(atomic_load(&native_decodes) == 0 && atomic_load(&ffmpeg_decodes) == 0);
	CHECK(atomic_load(use_ffmpeg ? &native_creates : &ffmpeg_creates) == 0);
	kiki_video_manager_destroy(manager);
}

static void test_import_and_reset_failure(const char *module_path, int fail_reset)
{
	kiki_video_manager_t *manager = create_manager(module_path, 1, 0, FAIL_NOTHING);
	if (!manager)
		return;
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_OK);
	CHECK(configure_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	CHECK(kiki_video_manager_get_stream_backend(manager, stream_cookie) ==
		KIKI_VIDEO_BACKEND_MEDIA_FOUNDATION_D3D11);
	if (fail_reset) {
		atomic_store(&injected_failure, FAIL_NATIVE_RESET);
		CHECK(kiki_video_manager_reset(manager) == KIKI_VIDEO_STATUS_DECODE_ERROR);
		check_injected_error(manager, FAIL_NATIVE_RESET);
	} else {
		kiki_video_manager_report_native_frame_failure(manager, stream_cookie);
		CHECK(decode_frame(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
	}
	check_failed_stream(manager);
	CHECK(atomic_load(&ffmpeg_creates) == 0);
	kiki_video_manager_destroy(manager);
}

static void test_explicit_ffmpeg_unavailable(const char *module_path)
{
	kiki_video_manager_t *manager = create_manager(module_path, 1, 1, FAIL_FFMPEG_LOAD);
	if (!manager)
		return;
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	CHECK(kiki_video_manager_get_stream_backend(manager, stream_cookie) == KIKI_VIDEO_BACKEND_NONE);
	kiki_video_manager_stats_t statistics;
	kiki_video_manager_get_stats(manager, &statistics);
	CHECK(!statistics.backend_available);
	CHECK(statistics.preferred_backend == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE);
	CHECK(atomic_load(&native_creates) == 0);
	kiki_video_manager_destroy(manager);
}

static void check_no_alternate_decoder_created(void)
{
	CHECK(atomic_load(&native_context_creates) == 0);
	CHECK(atomic_load(&native_creates) == 0);
	CHECK(atomic_load(&ffmpeg_creates) == 0);
}

static void test_ffmpeg_d3d11_unavailable(const char *module_path,
	video_fixture_t configure, int use_native_device, int use_hardware_override,
	failure_point_t failure)
{
	kiki_video_manager_t *manager = create_manager_with_overrides(
		module_path, use_native_device, 0, use_hardware_override, failure);
	if (!manager)
		return;
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
	CHECK(configure(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
	check_failed_stream(manager);
	kiki_video_manager_stats_t statistics;
	kiki_video_manager_get_stats(manager, &statistics);
	CHECK(!statistics.backend_available);
	CHECK(statistics.preferred_backend == KIKI_VIDEO_BACKEND_FFMPEG_D3D11);
	CHECK(atomic_load(&ffmpeg_d3d11_creates) == 0);
	check_no_alternate_decoder_created();
	kiki_video_manager_destroy(manager);
}

static void test_d3d11_device_selects_ffmpeg_by_default(const char *module_path,
	video_fixture_t configure)
{
	kiki_video_manager_t *manager = create_manager_with_overrides(
		module_path, 1, 0, 0, FAIL_NOTHING);
	if (!manager)
		return;
	CHECK(getenv("KIKI_VIDEO_FF_D3D11") == NULL);
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_OK);
	CHECK(configure(manager) == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	CHECK(kiki_video_manager_get_stream_backend(manager, stream_cookie) ==
		KIKI_VIDEO_BACKEND_FFMPEG_D3D11);
	kiki_video_manager_stats_t statistics;
	kiki_video_manager_get_stats(manager, &statistics);
	CHECK(statistics.backend_available);
	CHECK(statistics.preferred_backend == KIKI_VIDEO_BACKEND_FFMPEG_D3D11);
	CHECK(statistics.backend_mask == KIKI_VIDEO_BACKEND_FFMPEG_D3D11);
	CHECK(atomic_load(&ffmpeg_d3d11_creates) == 1);
	check_no_alternate_decoder_created();
	kiki_video_manager_destroy(manager);
}

static void test_conflicting_ffmpeg_overrides(const char *module_path)
{
	kiki_video_manager_t *manager = create_manager_with_overrides(
		module_path, 1, 1, 1, FAIL_NOTHING);
	if (!manager)
		return;
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_INVALID_ARGUMENT);
	kiki_video_manager_stats_t statistics;
	kiki_video_manager_get_stats(manager, &statistics);
	CHECK(!statistics.started);
	CHECK(atomic_load(&ffmpeg_d3d11_creates) == 0);
	check_no_alternate_decoder_created();
	kiki_video_manager_destroy(manager);
}

static void test_ffmpeg_d3d11_h264_selected(const char *module_path)
{
	kiki_video_manager_t *manager = create_manager_with_overrides(
		module_path, 1, 0, 1, FAIL_NOTHING);
	if (!manager)
		return;
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_OK);
	CHECK(configure_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	CHECK(kiki_video_manager_get_stream_backend(manager, stream_cookie) ==
		KIKI_VIDEO_BACKEND_FFMPEG_D3D11);
	/* The selected adapter consumes the packet but deliberately returns no frame. */
	CHECK(decode_frame(manager) == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	CHECK(atomic_load(&ffmpeg_d3d11_creates) == 1);
	CHECK(atomic_load(&ffmpeg_d3d11_decodes) == 1);
	check_no_alternate_decoder_created();
	kiki_video_manager_destroy(manager);
}

static void test_ffmpeg_d3d11_h264_creation_failure(const char *module_path)
{
	kiki_video_manager_t *manager = create_manager_with_overrides(
		module_path, 1, 0, 1, FAIL_D3D11_CREATE);
	if (!manager)
		return;
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_OK);
	CHECK(configure_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
	check_injected_error(manager, FAIL_D3D11_CREATE);
	/* This real H264 fixture would decode if selection silently fell back. */
	CHECK(decode_frame(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
	check_failed_stream(manager);
	CHECK(atomic_load(&ffmpeg_d3d11_creates) == 1);
	CHECK(atomic_load(&ffmpeg_d3d11_decodes) == 0);
	check_no_alternate_decoder_created();
	kiki_video_manager_destroy(manager);
}

static void test_no_device_selects_ffmpeg_by_default(const char *module_path,
	int request_legacy_reference)
{
	kiki_video_manager_t *manager = create_manager_with_overrides(
		module_path, 0, 0, 0, FAIL_NOTHING);
	if (!manager)
		return;
	if (request_legacy_reference)
		CHECK(_putenv_s("KIKI_VIDEO_OPENH264", "1") == 0);
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_OK);
	CHECK(configure_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	CHECK(kiki_video_manager_get_stream_backend(manager, stream_cookie) ==
		KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE);
	CHECK(decode_frame(manager) == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	CHECK(atomic_load(&ffmpeg_creates) == 1 && atomic_load(&ffmpeg_decodes) == 1);
	CHECK(atomic_load(&native_context_creates) == 0 && atomic_load(&native_creates) == 0 &&
		atomic_load(&ffmpeg_d3d11_creates) == 0);
	kiki_video_manager_stats_t statistics;
	kiki_video_manager_get_stats(manager, &statistics);
	CHECK(statistics.backend_available);
	CHECK(statistics.preferred_backend == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE);
	CHECK(statistics.backend_mask == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE);
	CHECK(statistics.decoded_frames == 0 && statistics.hardware_fallbacks == 0);
	kiki_video_manager_destroy(manager);
}

static void test_no_device_failure_never_selects_openh264(const char *module_path,
	failure_point_t failure)
{
	/* In the reference build the supplied DLL is usable: a fallback would
	 * produce a real frame and hide the injected FFmpeg failure. Production
	 * instead proves the policy without acquiring any external decoder. */
	kiki_video_manager_t *manager = create_manager_with_overrides(
		module_path, 0, 0, 0, failure);
	if (!manager)
		return;
	if (failure == FAIL_FFMPEG_LOAD) {
		CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
		kiki_video_manager_stats_t statistics;
		kiki_video_manager_get_stats(manager, &statistics);
		CHECK(!statistics.backend_available && statistics.backend_mask == 0);
		CHECK(statistics.preferred_backend == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE);
		check_injected_error(manager, failure);
	} else {
		CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_OK);
		if (failure == FAIL_FFMPEG_CREATE)
			CHECK(configure_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
		else {
			CHECK(configure_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
			if (failure == FAIL_FFMPEG_DECODE)
				CHECK(decode_frame(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
			else
				CHECK(drain_stream(manager, KIKI_VIDEO_PACKET_FLAG_NULL) ==
					KIKI_VIDEO_FRAME_RESPONSE_ERROR);
		}
		check_failed_stream(manager);
		check_injected_error(manager, failure);
		CHECK(decode_frame(manager) == KIKI_VIDEO_FRAME_RESPONSE_ERROR);
	}
	CHECK(atomic_load(&native_context_creates) == 0 && atomic_load(&native_creates) == 0 &&
		atomic_load(&ffmpeg_d3d11_creates) == 0);
	kiki_video_manager_destroy(manager);
}

#if defined(KIKI_TEST_OPENH264_REFERENCE)
static void test_conflicting_reference_overrides(const char *module_path)
{
	for (unsigned override_index = 0; override_index < 3; ++override_index) {
		kiki_video_manager_t *manager = create_manager_with_overrides(
			module_path, 1, override_index == 0, override_index == 1, FAIL_NOTHING);
		if (!manager)
			continue;
		CHECK(_putenv_s("KIKI_VIDEO_OPENH264", "1") == 0);
		if (override_index == 2)
			CHECK(_putenv_s("KIKI_VIDEO_FF_D3D11", "0") == 0);
		CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_INVALID_ARGUMENT);
		kiki_video_manager_stats_t statistics;
		kiki_video_manager_get_stats(manager, &statistics);
		CHECK(!statistics.started);
		CHECK(atomic_load(&ffmpeg_d3d11_creates) == 0);
		check_no_alternate_decoder_created();
		kiki_video_manager_destroy(manager);
	}
}

static void test_openh264_reference(const char *module_path)
{
	kiki_video_manager_t *manager = create_manager(module_path, 0, 0, FAIL_NOTHING);
	if (!manager)
		return;
	CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_OK);
	CHECK(configure_stream(manager) == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN);
	CHECK(kiki_video_manager_get_stream_backend(manager, stream_cookie) == KIKI_VIDEO_BACKEND_OPENH264);
	CHECK(decode_frame(manager) == KIKI_VIDEO_FRAME_RESPONSE_READY);
	kiki_video_manager_stats_t statistics;
	kiki_video_manager_get_stats(manager, &statistics);
	CHECK(statistics.decoded_frames == 1 && statistics.software_decoded_frames == 1);
	CHECK(atomic_load(&native_creates) == 0 && atomic_load(&ffmpeg_creates) == 0);
	kiki_video_manager_stop(manager);
	CHECK(kiki_video_manager_get_stream_backend(manager, stream_cookie) == KIKI_VIDEO_BACKEND_NONE);
	kiki_video_manager_destroy(manager);
}

static void test_explicit_module_path_is_authoritative(const char *module_path)
{
	wchar_t directory[4096];
	int converted = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, module_path, -1,
		directory, (int)(sizeof(directory) / sizeof(directory[0])));
	CHECK(converted > 0);
	if (!converted)
		return;
	wchar_t *separator = wcsrchr(directory, L'\\');
	wchar_t *forward_separator = wcsrchr(directory, L'/');
	if (!separator || (forward_separator && forward_separator > separator))
		separator = forward_separator;
	CHECK(separator != NULL);
	if (!separator)
		return;
	*separator = L'\0';
	DLL_DIRECTORY_COOKIE search_directory = AddDllDirectory(directory);
	CHECK(search_directory != NULL);
	if (!search_directory)
		return;
	kiki_video_manager_t *discoverable = create_manager(NULL, 0, 0, FAIL_NOTHING);
	if (discoverable) {
		CHECK(kiki_video_manager_start(discoverable) == KIKI_VIDEO_STATUS_OK);
		kiki_video_manager_destroy(discoverable);
	}
	/* Make the real library discoverable through the ordinary search path.
	 * An explicit invalid filename must still fail instead of selecting it. */
	kiki_video_manager_t *manager = create_manager(
		"missing-explicit-openh264-selection.dll", 0, 0, FAIL_NOTHING);
	if (manager) {
		CHECK(kiki_video_manager_start(manager) == KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE);
		kiki_video_manager_stats_t statistics;
		kiki_video_manager_get_stats(manager, &statistics);
		CHECK(!statistics.backend_available);
		kiki_video_manager_destroy(manager);
	}
	CHECK(RemoveDllDirectory(search_directory));
}
#endif

static void test_selection(const char *module_path,
	video_fixture_t configure, video_fixture_t decode)
{
	configure_stream = configure;
	decode_frame = decode;
	test_no_device_selects_ffmpeg_by_default(module_path, 0);
	test_no_device_selects_ffmpeg_by_default("missing-unused-openh264-selection.dll", 0);
#if !defined(KIKI_TEST_OPENH264_REFERENCE)
	/* Production has neither the oracle loader nor its diagnostic selector. */
	test_no_device_selects_ffmpeg_by_default(module_path, 1);
#endif
	test_no_device_failure_never_selects_openh264(module_path, FAIL_FFMPEG_LOAD);
	test_no_device_failure_never_selects_openh264(module_path, FAIL_FFMPEG_CREATE);
	test_no_device_failure_never_selects_openh264(module_path, FAIL_FFMPEG_DECODE);
	test_no_device_failure_never_selects_openh264(module_path, FAIL_FFMPEG_DRAIN);
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	test_conflicting_reference_overrides(module_path);
	test_openh264_reference(module_path);
	test_explicit_module_path_is_authoritative(module_path);
#endif
	test_explicit_ffmpeg_unavailable(module_path);
	test_creation_failure(module_path, 1, FAIL_FFMPEG_CREATE);
	test_creation_failure(module_path, 0, FAIL_NATIVE_CONTEXT);
	test_creation_failure(module_path, 0, FAIL_NATIVE_CREATE);
	test_decode_failure(module_path, 1);
	test_decode_failure(module_path, 0);
	test_drain_failure(module_path, 1, KIKI_VIDEO_PACKET_FLAG_NULL);
	test_drain_failure(module_path, 0, KIKI_VIDEO_PACKET_FLAG_NULL);
	test_import_and_reset_failure(module_path, 0);
	test_import_and_reset_failure(module_path, 1);
	test_ffmpeg_d3d11_unavailable(module_path, configure_stream, 0, 1, FAIL_NOTHING);
	test_ffmpeg_d3d11_unavailable(module_path, configure_stream, 1, 1, FAIL_D3D11_PROBE);
	test_ffmpeg_d3d11_unavailable(module_path, configure_stream, 1, 1, FAIL_D3D11_H264_PROBE);
	test_ffmpeg_d3d11_unavailable(module_path, configure_stream, 1, 0, FAIL_D3D11_PROBE);
	test_ffmpeg_d3d11_unavailable(module_path, configure_stream, 1, 0, FAIL_D3D11_H264_PROBE);
	test_d3d11_device_selects_ffmpeg_by_default(module_path, configure_stream);
	test_conflicting_ffmpeg_overrides(module_path);
	test_ffmpeg_d3d11_h264_selected(module_path);
	test_ffmpeg_d3d11_h264_creation_failure(module_path);
}

#ifdef KIKI_ADDITIONAL_SELECTION_TESTS
#include KIKI_ADDITIONAL_SELECTION_TESTS
#endif

int main(int argument_count, char **arguments)
{
	/* The backend overrides below are developer diagnostics. */
	if (_putenv_s("KIKI_DIAGNOSTICS", "1") != 0)
		return 1;
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	if (argument_count != 2) {
		fprintf(stderr, "usage: video_decoder_selection <absolute OpenH264 2.6 DLL>\n");
		return 2;
	}
	const char *module_path = arguments[1];
#else
	(void)arguments;
	if (argument_count != 1) {
		fprintf(stderr, "usage: video_decoder_selection (no external decoder required)\n");
		return 2;
	}
	const char *module_path = "missing-unused-openh264-selection.dll";
#endif
	char *saved_ffmpeg = NULL;
	size_t saved_ffmpeg_bytes = 0;
	char *saved_ffmpeg_d3d11 = NULL;
	size_t saved_ffmpeg_d3d11_bytes = 0;
	char *saved_openh264 = NULL;
	size_t saved_openh264_bytes = 0;
	CHECK(_dupenv_s(&saved_ffmpeg, &saved_ffmpeg_bytes, "KIKI_VIDEO_FF") == 0);
	CHECK(_dupenv_s(&saved_ffmpeg_d3d11, &saved_ffmpeg_d3d11_bytes,
		"KIKI_VIDEO_FF_D3D11") == 0);
	CHECK(_dupenv_s(&saved_openh264, &saved_openh264_bytes, "KIKI_VIDEO_OPENH264") == 0);
	test_selection(module_path, configure_avcc, decode_avcc);
#ifdef KIKI_ADDITIONAL_SELECTION_TESTS
	test_additional_selection(module_path);
#endif
	CHECK(_putenv_s("KIKI_VIDEO_FF", saved_ffmpeg ? saved_ffmpeg : "") == 0);
	CHECK(_putenv_s("KIKI_VIDEO_FF_D3D11", saved_ffmpeg_d3d11 ? saved_ffmpeg_d3d11 : "") == 0);
	CHECK(_putenv_s("KIKI_VIDEO_OPENH264", saved_openh264 ? saved_openh264 : "") == 0);
	free(saved_ffmpeg);
	free(saved_ffmpeg_d3d11);
	free(saved_openh264);
	if (failures)
		fprintf(stderr, "video_decoder_selection: %d failures\n", failures);
	else {
		puts("PASS FFmpeg defaults and selected decoder failures never fall back");
#if defined(KIKI_TEST_OPENH264_REFERENCE)
		puts("PASS explicit OpenH264 reference remains usable");
#endif
	}
	return failures ? 1 : 0;
}
