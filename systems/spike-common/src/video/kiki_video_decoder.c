#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "video/kiki_video_decoder.h"
#include "host/diagnostic_env.h"
#if defined(KIKI_TEST_OPENH264_REFERENCE)
#include "video/kiki_video_pixels.h"
#endif
#include "platforms/spike2/guest/headless/spike2_media_protocol.h"
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
#include "video/kiki_video_media.h"
#endif

#include "host/run_log.h"
#include "host/host_thread.h"
#if defined(KIKI_TEST_OPENH264_REFERENCE)
#include "host/utf8_path.h"
#endif
#if defined(_WIN32)
#include "video/kiki_video_mf.h"
#endif
#if defined(KIKI_HAVE_FFMPEG_PACKET)
#include "video/kiki_video_ff.h"
#endif
#if defined(KIKI_HAVE_FFMPEG_D3D11)
#include "video/kiki_video_ff_d3d11.h"
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
#include "video/kiki_video_va.h"
#endif
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
#include "video/kiki_video_vt.h"
#endif

#if defined(KIKI_TEST_OPENH264_REFERENCE)
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include "../third_party/openh264/wels/codec_api.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define fprintf(stream, ...) \
	kiki_run_log_fprintf((stream), "decode_daemon.log", __VA_ARGS__)

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#else
#if defined(KIKI_TEST_OPENH264_REFERENCE)
#include <dlfcn.h>
#endif
#include <fcntl.h>
#include <unistd.h>
#endif

#define KIKI_VIDEO_DEFAULT_QUEUE_JOBS UINT32_C(64)
#define KIKI_VIDEO_DEFAULT_QUEUE_BYTES \
	(UINT32_C(16) * UINT32_C(1024) * UINT32_C(1024))
#define KIKI_VIDEO_DEFAULT_SESSIONS UINT32_C(16)
/* Shared by every stream, including queued decoder output and live proxies.
 * Keep room for concurrent streams; storage is allocated per decoded frame,
 * not per slot, and both the slot count and byte budget bound retention. */
#define KIKI_VIDEO_DEFAULT_FRAME_SLOTS UINT32_C(80)
#define KIKI_VIDEO_DEFAULT_FRAME_STORE_BYTES \
	(UINT32_C(256) * UINT32_C(1024) * UINT32_C(1024))
#define KIKI_VIDEO_VA_MAX_EXTRA_HW_FRAMES UINT32_C(24)
#define KIKI_VIDEO_MAX_SESSIONS UINT32_C(64)
#define KIKI_VIDEO_MAX_FRAME_SLOTS UINT32_C(256)
#define KIKI_VIDEO_MAX_FRAME_BYTES \
	(UINT32_C(64) * UINT32_C(1024) * UINT32_C(1024))
#define KIKI_VIDEO_TOKEN_FIFO_CAPACITY 64u
#define KIKI_VIDEO_TOKEN_ROUTE_CAPACITY 256u
#define KIKI_VIDEO_SENTINEL_CAPACITY 64u
#define KIKI_VIDEO_SENTINEL_BASE UINT32_C(0x10000000)
#define KIKI_VIDEO_PATH_CAPACITY 4096u
#define KIKI_VIDEO_ERROR_CAPACITY 512u
#define KIKI_DRM_FORMAT_NV12 UINT32_C(0x3231564e)

/* Lifecycle/failure evidence is retained by default. KIKI_VIDEO_TIMING=1
 * also traces successful packet/frame operations and writes all traces to
 * the console and decode_daemon.log; =0 disables timing traces. */
static int video_timing_level(void)
{
	static int level = -1;
	if (level < 0) {
		const char *value = kiki_diagnostic_getenv("KIKI_VIDEO_TIMING");
		level = !value || !value[0] ? 1
			: value[0] == '1' && value[1] == '\0' ? 2
			: value[0] == '0' && value[1] == '\0' ? 0 : 1;
	}
	return level;
}

static int video_timing_enabled(void)
{
	return video_timing_level() != 0;
}

static int video_timing_printf(const char *format, ...)
{
	char message[512];
	va_list arguments;
	va_start(arguments, format);
	int count = vsnprintf(message, sizeof(message), format, arguments);
	va_end(arguments);
	if (count < 0)
		return count;
	if (video_timing_level() >= 2)
		return kiki_run_log_fprintf(stderr, "decode_daemon.log", "%s", message);
	return kiki_run_log_evidence_printf("decode_daemon.log", "%s", message);
}

#if defined(KIKI_TEST_OPENH264_REFERENCE)
typedef long (*kiki_wels_create_decoder_fn)(ISVCDecoder **decoder);
typedef void (*kiki_wels_destroy_decoder_fn)(ISVCDecoder *decoder);
typedef void (*kiki_wels_get_version_fn)(OpenH264Version *version);
#endif

typedef struct kiki_video_job {
	struct kiki_video_job *next;
	size_t bytes;
	uint64_t sequence;
	uint64_t submitted_ns;
	const uint8_t *message;
	/* Synchronous exchanges lend their request and stack job until done.
	 * All completion/cancellation fields are protected by manager->lock. */
	kiki_video_acquire_response_t *reply;
	uint64_t reset_generation;
	uint32_t stream_cookie;
	int done;
} kiki_video_job_t;

typedef struct kiki_video_token_entry {
	uint32_t token;
	uint64_t timestamp_ns;
	int64_t pts;
	int64_t dts;
} kiki_video_token_entry_t;

typedef struct kiki_video_session {
	uint32_t stream_cookie;
	uint32_t codec_id;
	uint32_t hevc_profile_idc;
	uint32_t frame_width;
	uint32_t frame_height;
	uint64_t last_activity;
	kiki_video_backend_t backend;
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	ISVCDecoder *decoder;
#endif
#if defined(_WIN32)
	kiki_video_mf_session_t *mf_session;
#endif
#if defined(KIKI_HAVE_FFMPEG_PACKET)
	kiki_video_ff_session_t *ff_session;
#endif
#if defined(KIKI_HAVE_FFMPEG_D3D11)
	kiki_video_ff_d3d11_session_t *ff_d3d11_session;
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	kiki_video_va_session_t *va_session;
#endif
	uint64_t va_pool_id;
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
	kiki_video_vt_session_t *vt_session;
#endif
	uint8_t *config_annexb;
	size_t config_annexb_bytes;
	uint8_t nal_length_bytes;
	uint8_t config_failed;
	/* Reserved decoders are detached from the active stream list. */
	uint8_t pooled;
	uint8_t codec_configured;
	kiki_video_token_entry_t tokens[KIKI_VIDEO_TOKEN_FIFO_CAPACITY];
	uint32_t token_head;
	uint32_t token_count;
	uint64_t next_correlation_ns;
	/* A freshly (re)initialised or flushed decoder has an empty reference
	 * buffer: feeding it a non-IDR slice yields "co located POCs unavailable"
	 * plus corruption. While set, non-IDR packets are dropped until an IDR
	 * refills the DPB. */
	uint8_t awaiting_keyframe;
} kiki_video_session_t;

typedef struct kiki_video_frame_slot {
	uint8_t *rgba;
	size_t rgba_alloc_bytes;
	uint8_t rgba_aligned;
	void *native_handle;
	void *native_owner;
	void (*retain_native)(void *owner);
	void (*release_native)(void *handle);
	void (*discard_native)(void *owner);
	uint64_t native_surface_id;
	kiki_video_frame_kind_t frame_kind;
	uint32_t rgba_bytes;
	uint32_t storage_bytes;
	uint32_t width;
	uint32_t height;
	uint32_t stride_bytes;
	uint32_t stream_cookie;
	uint32_t token;
	uint64_t timestamp_ns;
	uint64_t sequence;
	uint64_t va_pool_id;
	uint32_t reader_count;
	uint8_t retired;
	uint8_t guest_delivered;
} kiki_video_frame_slot_t;

typedef struct kiki_video_token_route {
	uint32_t token;
	uint32_t stream_cookie;
	uint64_t generation;
} kiki_video_token_route_t;

typedef struct kiki_video_sentinel {
	uint32_t id;
	kiki_video_frame_slot_t *slot;
} kiki_video_sentinel_t;

typedef struct kiki_video_terminal_state {
	uint32_t stream_cookie;
	uint8_t status;
} kiki_video_terminal_state_t;

/* Protected by the frame-store lock, independent of decoder worker sessions. */
typedef struct kiki_video_presentation_clock {
	uint32_t stream_cookie;
	uint64_t origin_pts;
	uint64_t origin_ns;
	uint64_t last_used_ns;
	uint8_t started;
} kiki_video_presentation_clock_t;

#if defined(KIKI_HAVE_FFMPEG_MEDIA)
typedef struct kiki_media_slot {
	struct kiki_media_slot *next;
	host_mutex_t lock;
	/* Registry fields: protected by media_lock, including queued callers. */
	uint32_t cookie, users;
	int closing;
	/* Reader fields: protected by this stream's lock. */
	uint32_t length, received;
	FILE *spool;
	kiki_video_media_t *media;
	uint8_t d3d11_counted;
	uint8_t last_published_native;
	/* Protected by manager->lock so rejection checks are atomic with
	 * publish_owned_frame_locked and scale without a fixed-size table limit. */
	int native_failed;
} kiki_media_slot_t;

#define KIKI_VIDEO_RGBA_CACHE_CAPACITY 2u
typedef struct kiki_video_rgba_cache_entry {
	uint8_t *data;
	size_t alloc_bytes;
} kiki_video_rgba_cache_entry_t;
#endif

struct kiki_video_manager {
	/* Never NULL: the standard protocol uses an empty table. */
	const kiki_video_extension_t *extension;
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	/* Never hold this registry lock while waiting for a stream lock or
	 * performing normal media I/O, decoding or conversion. */
	host_mutex_t media_lock;
	host_cond_t media_changed;
	int media_blocked;
	uint32_t test_media_pause_cookie, test_media_waiting_cookie;
	uint32_t media_session_count; /* Protected by the frame-store lock. */
	uint32_t media_d3d11_session_count; /* Protected by the frame-store lock. */
	kiki_video_rgba_cache_entry_t rgba_cache[KIKI_VIDEO_RGBA_CACHE_CAPACITY];
	uint32_t rgba_cache_count;
	uint64_t rgba_cache_bytes;
	kiki_media_slot_t *media;
#endif
	host_mutex_t lifecycle_lock;
	host_mutex_t lock;
	host_cond_t queue_changed;
	uint32_t queue_space_waiters;
	uint32_t pending_alloc_jobs;
	uint32_t pending_alloc_bytes;
	host_thread_t *worker;
	int started;
	int stop_requested;
	uint64_t reset_requested;
	uint64_t reset_completed;
	kiki_video_status_t reset_status;
	int test_worker_paused;
	int test_active_worker_paused;
	int backend_available;
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	int openh264_reference_available;
#endif
	int hardware_backend_available;
	int ff_backend_available;
	kiki_video_backend_t selected_backend;
	kiki_video_graphics_device_kind_t graphics_device_kind;
	void *graphics_device;
	uint32_t native_failure_streams[KIKI_VIDEO_MAX_SESSIONS];
	uint32_t native_failure_stream_count;
#if defined(_WIN32)
	kiki_video_mf_context_t *mf_context;
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	kiki_video_va_context_t *va_context;
#endif
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
	kiki_video_vt_context_t *vt_context;
#endif

	kiki_video_job_t *queue_head;
	kiki_video_job_t *queue_tail;
	const kiki_video_job_t *active_job;
	uint32_t queued_jobs;
	uint32_t queue_bytes;
	uint32_t max_queue_jobs;
	uint32_t max_queue_bytes;
	uint64_t next_job_sequence;
	uint64_t processed_job_sequence;

	kiki_video_session_t *sessions;
	uint32_t max_sessions;
	uint32_t session_count;
	uint64_t next_session_activity;
	kiki_video_presentation_clock_t presentation_clocks[KIKI_VIDEO_MAX_SESSIONS];
	kiki_video_frame_slot_t *frames;
	uint32_t max_frame_slots;
	uint64_t frame_store_bytes;
	uint32_t max_frame_store_bytes;
	uint64_t next_sequence;
	uint64_t next_va_pool_id;
	int eviction_trace_enabled;
	uint64_t eviction_trace_event;
	kiki_video_token_route_t token_routes[KIKI_VIDEO_TOKEN_ROUTE_CAPACITY];
	uint32_t next_token_route;
	uint64_t next_route_generation;
	kiki_video_sentinel_t sentinels[KIKI_VIDEO_SENTINEL_CAPACITY];
	uint32_t next_sentinel_slot;
	uint32_t next_sentinel_id;
	kiki_video_terminal_state_t terminal_states[KIKI_VIDEO_MAX_SESSIONS];
	uint32_t next_terminal_state;

#if defined(KIKI_TEST_OPENH264_REFERENCE)
	char *configured_module_path;
#endif
	char last_error[KIKI_VIDEO_ERROR_CAPACITY];
	kiki_video_manager_stats_t stats;

#if defined(KIKI_TEST_OPENH264_REFERENCE)
#if defined(_WIN32)
	HMODULE module;
#else
	void *module;
#endif
	kiki_wels_create_decoder_fn create_decoder;
	kiki_wels_destroy_decoder_fn destroy_decoder;
	kiki_wels_get_version_fn get_version;
#endif
};

/* Serialize these opt-in observations with the store mutation/request itself.
 * The event counter also exposes missing log records to offline analysis.
 * Never retain frame payloads or change selection to support diagnostics. */
static void trace_frame_store_locked(kiki_video_manager_t *manager,
	const char *action, uint32_t stream, uint32_t request_token,
	const kiki_video_frame_slot_t *frame, uint32_t status)
{
	if (!manager->eviction_trace_enabled)
		return;
	kiki_run_log_printf("video_eviction.log",
		"[frame-store] identity=sequence manager=%p event=%llu action=%s stream=%u "
		"request_token=%u status=%u sequence=%llu token=%u pts_ns=%llu "
		"delivered=%u selected_stream=%u host_ns=%llu\n",
		(void *)manager, (unsigned long long)++manager->eviction_trace_event,
		action, stream, request_token, status,
		(unsigned long long)(frame ? frame->sequence : 0),
		frame ? frame->token : 0,
		(unsigned long long)(frame ? frame->timestamp_ns : 0),
		frame ? frame->guest_delivered : 0,
		frame ? frame->stream_cookie : 0,
		(unsigned long long)host_now_ns());
}

static void set_stream_terminal(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint8_t status);
static void set_stream_terminal_locked(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint8_t status);
static uint8_t stream_terminal_locked(
	const kiki_video_manager_t *manager, uint32_t stream_cookie);
static const char *video_codec_name(uint32_t codec_id);
static int flush_session_decoder_in_place(kiki_video_manager_t *manager,
	kiki_video_session_t *session);
static const char *video_codec_name(uint32_t codec_id);
#if defined(KIKI_TEST_OPENH264_REFERENCE)
static DECODING_STATE guarded_openh264_decode(ISVCDecoder *decoder,
	const unsigned char *annexb, int annexb_bytes, unsigned char **planes,
	SBufferInfo *information, int *crashed);
#endif
static void abandon_session_decoder(kiki_video_session_t *session);

static void manager_set_error(kiki_video_manager_t *manager,
	const char *format, ...)
{
	va_list arguments;

	if (!manager || !format) {
		return;
	}
	host_mutex_lock(&manager->lock);
	va_start(arguments, format);
	(void)vsnprintf(manager->last_error, sizeof(manager->last_error), format,
		arguments);
	va_end(arguments);
	manager->last_error[sizeof(manager->last_error) - 1] = '\0';
	host_mutex_unlock(&manager->lock);
}

/* Classify an Annex-B packet by its first VCL NAL (types 1 and 5). Returns the
 * nal_unit_type of the first coded-slice NAL, or -1 if none is found. Type 5 is
 * an IDR slice — the keyframe a fresh decoder needs before B-frames resolve. */
static int annexb_first_vcl_nal_type(const uint8_t *data, size_t size)
{
	size_t index = 0;

	while (index + 3 < size) {
		int start_code;
		uint8_t nal_type;

		if (data[index] == 0 && data[index + 1] == 0 &&
			data[index + 2] == 1) {
			start_code = 3;
		} else if (index + 4 < size && data[index] == 0 &&
			data[index + 1] == 0 && data[index + 2] == 0 &&
			data[index + 3] == 1) {
			start_code = 4;
		} else {
			++index;
			continue;
		}
		nal_type = (uint8_t)(data[index + (size_t)start_code] & 0x1f);
		if (nal_type == 1 || nal_type == 5) {
			return (int)nal_type;
		}
		index += (size_t)start_code;
	}
	return -1;
}

/* Arm the keyframe gate after a decoder (re)init or flush. Every rebuild/flush
 * trigger routes through this so a fresh, empty DPB is never handed a
 * reference-less slice. */
static void note_decoder_reinit(kiki_video_session_t *session)
{
	if (!session) {
		return;
	}
	session->awaiting_keyframe = 1;
}

#if !defined(_WIN32) || defined(KIKI_TEST_OPENH264_REFERENCE)
static char *duplicate_string(const char *source)
{
	size_t bytes;
	char *copy;

	if (!source || source[0] == '\0') {
		return NULL;
	}
	bytes = strlen(source) + 1;
	copy = (char *)malloc(bytes);
	if (copy) {
		memcpy(copy, source, bytes);
	}
	return copy;
}
#endif

static int checked_add_size(size_t left, size_t right, size_t *result)
{
	if (left > SIZE_MAX - right) {
		return 0;
	}
	*result = left + right;
	return 1;
}

static int checked_multiply_size(size_t left, size_t right, size_t *result)
{
	if (left != 0 && right > SIZE_MAX / left) {
		return 0;
	}
	*result = left * right;
	return 1;
}

static int read_be_length(const uint8_t *bytes, uint8_t length_bytes,
	uint32_t *value)
{
	uint8_t index;
	uint32_t result = 0;

	if (!bytes || !value || length_bytes < 1 || length_bytes > 4) {
		return 0;
	}
	for (index = 0; index < length_bytes; ++index) {
		result = (result << 8) | bytes[index];
	}
	*value = result;
	return 1;
}

static void write_start_code(uint8_t *destination)
{
	destination[0] = 0;
	destination[1] = 0;
	destination[2] = 0;
	destination[3] = 1;
}

/* With no output buffer requested, perform the same structural validation
 * without allocating or copying a converted configuration. */
static kiki_video_status_t parse_avcc_config(
	const uint8_t *avcc,
	size_t avcc_bytes,
	uint8_t **out_annexb,
	size_t *out_annexb_bytes,
	uint8_t *out_nal_length_bytes)
{
	size_t offset;
	size_t output_bytes = 0;
	size_t output_offset = 0;
	uint8_t nal_length_bytes;
	uint8_t sps_count;
	uint8_t pps_count;
	uint8_t index;
	uint8_t *output;

	if (!avcc || !out_annexb_bytes ||
		!out_nal_length_bytes || avcc_bytes < 7 || avcc[0] != 1) {
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	}
	if (out_annexb)
		*out_annexb = NULL;
	*out_annexb_bytes = 0;
	*out_nal_length_bytes = 0;
	nal_length_bytes = (uint8_t)((avcc[4] & 3u) + 1u);
	sps_count = (uint8_t)(avcc[5] & 31u);
	if (sps_count == 0) {
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	}

	offset = 6;
	for (index = 0; index < sps_count; ++index) {
		uint32_t nal_bytes;
		if (offset + 2 > avcc_bytes) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		nal_bytes = ((uint32_t)avcc[offset] << 8) | avcc[offset + 1];
		offset += 2;
		if (nal_bytes == 0 || nal_bytes > avcc_bytes - offset ||
			!checked_add_size(output_bytes, 4u + nal_bytes,
				&output_bytes)) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		offset += nal_bytes;
	}
	if (offset >= avcc_bytes) {
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	}
	pps_count = avcc[offset++];
	if (pps_count == 0) {
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	}
	for (index = 0; index < pps_count; ++index) {
		uint32_t nal_bytes;
		if (offset + 2 > avcc_bytes) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		nal_bytes = ((uint32_t)avcc[offset] << 8) | avcc[offset + 1];
		offset += 2;
		if (nal_bytes == 0 || nal_bytes > avcc_bytes - offset ||
			!checked_add_size(output_bytes, 4u + nal_bytes,
				&output_bytes)) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		offset += nal_bytes;
	}
	if (output_bytes == 0 ||
		output_bytes > KIKI_VIDEO_MAX_EXTRADATA_BYTES + 1024u) {
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	}

	if (!out_annexb) {
		*out_annexb_bytes = output_bytes;
		*out_nal_length_bytes = nal_length_bytes;
		return KIKI_VIDEO_STATUS_OK;
	}
	output = (uint8_t *)malloc(output_bytes);
	if (!output) {
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	offset = 6;
	for (index = 0; index < sps_count; ++index) {
		uint32_t nal_bytes = ((uint32_t)avcc[offset] << 8) |
			avcc[offset + 1];
		offset += 2;
		write_start_code(output + output_offset);
		output_offset += 4;
		memcpy(output + output_offset, avcc + offset, nal_bytes);
		output_offset += nal_bytes;
		offset += nal_bytes;
	}
	pps_count = avcc[offset++];
	for (index = 0; index < pps_count; ++index) {
		uint32_t nal_bytes = ((uint32_t)avcc[offset] << 8) |
			avcc[offset + 1];
		offset += 2;
		write_start_code(output + output_offset);
		output_offset += 4;
		memcpy(output + output_offset, avcc + offset, nal_bytes);
		output_offset += nal_bytes;
		offset += nal_bytes;
	}

	*out_annexb = output;
	*out_annexb_bytes = output_bytes;
	*out_nal_length_bytes = nal_length_bytes;
	return KIKI_VIDEO_STATUS_OK;
}

kiki_video_status_t kiki_video_avcc_config_to_annexb(
	const uint8_t *avcc, size_t avcc_bytes, uint8_t **out_annexb,
	size_t *out_annexb_bytes, uint8_t *out_nal_length_bytes)
{
	if (!out_annexb)
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	return parse_avcc_config(avcc, avcc_bytes, out_annexb,
		out_annexb_bytes, out_nal_length_bytes);
}

static kiki_video_status_t parse_hvcc_config(
	const uint8_t *hvcc, size_t hvcc_bytes, uint8_t **out_annexb,
	size_t *out_annexb_bytes, uint8_t *out_nal_length_bytes)
{
	if (!hvcc || !out_annexb_bytes ||
	    !out_nal_length_bytes || hvcc_bytes < 23 || hvcc[0] != 1)
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	if (out_annexb)
		*out_annexb = NULL;
	*out_annexb_bytes = 0;
	*out_nal_length_bytes = 0;
	uint8_t nal_length_bytes = (uint8_t)((hvcc[21] & 3u) + 1u);
	uint8_t array_count = hvcc[22];
	if (!array_count)
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	size_t offset = 23;
	size_t output_bytes = 0;
	uint32_t nal_count = 0;
	for (uint8_t array = 0; array < array_count; ++array) {
		if (hvcc_bytes - offset < 3)
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		++offset; /* array completeness/reserved bit plus NAL unit type */
		uint32_t entries =
			((uint32_t)hvcc[offset] << 8) | hvcc[offset + 1];
		offset += 2;
		for (uint32_t entry = 0; entry < entries; ++entry) {
			if (hvcc_bytes - offset < 2)
				return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
			uint32_t bytes =
				((uint32_t)hvcc[offset] << 8) | hvcc[offset + 1];
			offset += 2;
			if (!bytes || bytes > hvcc_bytes - offset ||
			    !checked_add_size(output_bytes, 4u + bytes,
				    &output_bytes))
				return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
			offset += bytes;
			++nal_count;
		}
	}
	if (!nal_count || !output_bytes ||
	    output_bytes > KIKI_VIDEO_MAX_EXTRADATA_BYTES + 65536u)
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	if (!out_annexb) {
		*out_annexb_bytes = output_bytes;
		*out_nal_length_bytes = nal_length_bytes;
		return KIKI_VIDEO_STATUS_OK;
	}
	uint8_t *output = (uint8_t *)malloc(output_bytes);
	if (!output)
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	offset = 23;
	size_t output_offset = 0;
	for (uint8_t array = 0; array < array_count; ++array) {
		++offset;
		uint32_t entries =
			((uint32_t)hvcc[offset] << 8) | hvcc[offset + 1];
		offset += 2;
		for (uint32_t entry = 0; entry < entries; ++entry) {
			uint32_t bytes =
				((uint32_t)hvcc[offset] << 8) | hvcc[offset + 1];
			offset += 2;
			write_start_code(output + output_offset);
			output_offset += 4;
			memcpy(output + output_offset, hvcc + offset, bytes);
			output_offset += bytes;
			offset += bytes;
		}
	}
	*out_annexb = output;
	*out_annexb_bytes = output_bytes;
	*out_nal_length_bytes = nal_length_bytes;
	return KIKI_VIDEO_STATUS_OK;
}

kiki_video_status_t kiki_video_hvcc_config_to_annexb(
	const uint8_t *hvcc, size_t hvcc_bytes, uint8_t **out_annexb,
	size_t *out_annexb_bytes, uint8_t *out_nal_length_bytes)
{
	if (!out_annexb)
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	return parse_hvcc_config(hvcc, hvcc_bytes, out_annexb,
		out_annexb_bytes, out_nal_length_bytes);
}

kiki_video_status_t kiki_video_hevc_profile_idc_from_hvcc(
	const uint8_t *hvcc, size_t hvcc_bytes, uint32_t *out_profile_idc)
{
	if (!hvcc || hvcc_bytes < 23u || hvcc[0] != 1u || !out_profile_idc)
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	*out_profile_idc = hvcc[1] & 0x1fu;
	return *out_profile_idc != 0
		? KIKI_VIDEO_STATUS_OK : KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
}

static int annexb_has_four_byte_start_code(
	const uint8_t *bytes, size_t byte_count, size_t offset)
{
	return offset <= byte_count && byte_count - offset >= 4u &&
		bytes[offset] == 0 && bytes[offset + 1u] == 0 &&
		bytes[offset + 2u] == 0 && bytes[offset + 3u] == 1;
}

kiki_video_status_t kiki_video_hevc_sequence_header_from_annexb(
	const uint8_t *annexb, size_t annexb_bytes,
	uint8_t **out_sequence_header, size_t *out_sequence_header_bytes)
{
	if (!annexb || annexb_bytes < 6u || !out_sequence_header ||
		!out_sequence_header_bytes) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	*out_sequence_header = NULL;
	*out_sequence_header_bytes = 0;
	size_t output_bytes = 0;
	uint32_t found_types = 0;
	for (size_t offset = 0; offset < annexb_bytes;) {
		if (!annexb_has_four_byte_start_code(annexb, annexb_bytes, offset))
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		size_t nal_offset = offset + 4u;
		if (annexb_bytes - nal_offset < 2u)
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		size_t next = nal_offset + 2u;
		while (next + 4u <= annexb_bytes &&
			!annexb_has_four_byte_start_code(annexb, annexb_bytes, next)) {
			++next;
		}
		if (next + 4u > annexb_bytes)
			next = annexb_bytes;
		uint8_t nal_type = (uint8_t)((annexb[nal_offset] >> 1u) & 0x3fu);
		if (nal_type >= 32u && nal_type <= 34u) {
			if (!checked_add_size(output_bytes, next - offset,
				&output_bytes)) {
				return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
			}
			found_types |= 1u << (nal_type - 32u);
		}
		offset = next;
	}
	if (found_types != 0x7u || output_bytes == 0 ||
		output_bytes > KIKI_VIDEO_MAX_EXTRADATA_BYTES + 65536u) {
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	}
	uint8_t *output = (uint8_t *)malloc(output_bytes);
	if (!output)
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	size_t output_offset = 0;
	for (size_t offset = 0; offset < annexb_bytes;) {
		size_t nal_offset = offset + 4u;
		size_t next = nal_offset + 2u;
		while (next + 4u <= annexb_bytes &&
			!annexb_has_four_byte_start_code(annexb, annexb_bytes, next)) {
			++next;
		}
		if (next + 4u > annexb_bytes)
			next = annexb_bytes;
		uint8_t nal_type = (uint8_t)((annexb[nal_offset] >> 1u) & 0x3fu);
		if (nal_type >= 32u && nal_type <= 34u) {
			memcpy(output + output_offset, annexb + offset, next - offset);
			output_offset += next - offset;
		}
		offset = next;
	}
	*out_sequence_header = output;
	*out_sequence_header_bytes = output_bytes;
	return KIKI_VIDEO_STATUS_OK;
}

kiki_video_status_t kiki_video_avcc_packet_to_annexb(
	const uint8_t *packet,
	size_t packet_bytes,
	uint8_t nal_length_bytes,
	uint8_t **out_annexb,
	size_t *out_annexb_bytes)
{
	size_t offset = 0;
	size_t output_bytes = 0;
	size_t output_offset = 0;
	uint8_t *output;

	if (!packet || packet_bytes == 0 || !out_annexb || !out_annexb_bytes ||
		nal_length_bytes < 1 || nal_length_bytes > 4) {
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	}
	*out_annexb = NULL;
	*out_annexb_bytes = 0;
	while (offset < packet_bytes) {
		uint32_t nal_bytes;
		if (packet_bytes - offset < nal_length_bytes ||
			!read_be_length(packet + offset, nal_length_bytes, &nal_bytes)) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		offset += nal_length_bytes;
		if (nal_bytes == 0 || nal_bytes > packet_bytes - offset ||
			!checked_add_size(output_bytes, 4u + nal_bytes,
				&output_bytes)) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		offset += nal_bytes;
	}
	if (output_bytes == 0 ||
		output_bytes > (size_t)KIKI_VIDEO_MAX_PACKET_BYTES * 4u) {
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	}
	output = (uint8_t *)malloc(output_bytes);
	if (!output) {
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	offset = 0;
	while (offset < packet_bytes) {
		uint32_t nal_bytes;
		(void)read_be_length(packet + offset, nal_length_bytes, &nal_bytes);
		offset += nal_length_bytes;
		write_start_code(output + output_offset);
		output_offset += 4;
		memcpy(output + output_offset, packet + offset, nal_bytes);
		output_offset += nal_bytes;
		offset += nal_bytes;
	}
	*out_annexb = output;
	*out_annexb_bytes = output_bytes;
	return KIKI_VIDEO_STATUS_OK;
}

void kiki_video_free(void *allocation)
{
	free(allocation);
}

#if defined(KIKI_TEST_OPENH264_REFERENCE)
/* The separately acquired oracle exists only in qualification binaries. */
#if defined(_WIN32)

static HMODULE load_library_long_path(const wchar_t *path, DWORD flags)
{
	const wchar_t *prefix = L"\\\\?\\";
	size_t length;
	size_t prefix_length;
	size_t skip = 0;
	wchar_t *extended;
	HMODULE module;

	if (!path || !path[0]) {
		return NULL;
	}
	length = wcslen(path);
	if (length < MAX_PATH || wcsncmp(path, L"\\\\?\\", 4u) == 0) {
		return LoadLibraryExW(path, NULL, flags);
	}
	if (wcsncmp(path, L"\\\\", 2u) == 0) {
		prefix = L"\\\\?\\UNC\\";
		skip = 2u;
	}
	prefix_length = wcslen(prefix);
	if (length - skip > SIZE_MAX / sizeof(wchar_t) - prefix_length - 1u) {
		return NULL;
	}
	extended = (wchar_t *)malloc(
		(prefix_length + length - skip + 1u) * sizeof(wchar_t));
	if (!extended) {
		return NULL;
	}
	memcpy(extended, prefix, prefix_length * sizeof(wchar_t));
	memcpy(extended + prefix_length, path + skip,
		(length - skip + 1u) * sizeof(wchar_t));
	module = LoadLibraryExW(extended, NULL, flags);
	free(extended);
	return module;
}

static HMODULE try_load_module_path(const char *path)
{
	wchar_t *wide = kiki_utf8_windows(path);
	wchar_t *absolute = NULL;
	const wchar_t *load_path = wide;
	DWORD flags = LOAD_LIBRARY_SEARCH_DEFAULT_DIRS;
	HMODULE module;

	if (!wide) {
		return NULL;
	}
	if (wcschr(wide, L'\\') || wcschr(wide, L'/')) {
		absolute = kiki_path_windows_extended(path);
		if (!absolute) {
			free(wide);
			return NULL;
		}
		load_path = absolute;
		flags |= LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR;
	}
	module = load_library_long_path(load_path, flags);
	free(absolute);
	free(wide);
	return module;

}

static HMODULE try_load_sibling(const wchar_t *name)
{
	HMODULE own_module = NULL;
	DWORD capacity = 512u;
	wchar_t *path = NULL;
	wchar_t *separator;
	size_t directory_length;
	size_t name_length;
	wchar_t *complete;
	HMODULE module;

	if (!name || !GetModuleHandleExW(
		GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
			GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		(LPCWSTR)(const void *)&kiki_video_manager_start, &own_module)) {
		return NULL;
	}
	for (;;) {
		wchar_t *larger = (wchar_t *)realloc(
			path, (size_t)capacity * sizeof(wchar_t));
		DWORD copied;
		if (!larger) {
			free(path);
			return NULL;
		}
		path = larger;
		SetLastError(ERROR_SUCCESS);
		copied = GetModuleFileNameW(own_module, path, capacity);
		if (!copied) {
			free(path);
			return NULL;
		}
		if (copied < capacity - 1u &&
			GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
			break;
		}
		if (capacity >= 32768u) {
			free(path);
			return NULL;
		}
		capacity = capacity > 16384u ? 32768u : capacity * 2u;
	}
	separator = wcsrchr(path, L'\\');
	if (!separator) {
		separator = wcsrchr(path, L'/');
	}
	if (!separator) {
		free(path);
		return NULL;
	}
	separator[1] = L'\0';
	directory_length = wcslen(path);
	name_length = wcslen(name);
	if (directory_length > SIZE_MAX - name_length - 1u ||
		directory_length + name_length + 1u > SIZE_MAX / sizeof(wchar_t)) {
		free(path);
		return NULL;
	}
	complete = (wchar_t *)realloc(path,
		(directory_length + name_length + 1u) * sizeof(wchar_t));
	if (!complete) {
		free(path);
		return NULL;
	}
	memcpy(complete + directory_length, name,
		(name_length + 1u) * sizeof(wchar_t));
	module = load_library_long_path(complete,
		LOAD_LIBRARY_SEARCH_DEFAULT_DIRS | LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR);
	free(complete);
	return module;
}

static void unload_backend_module(kiki_video_manager_t *manager)
{
	if (manager->module) {
		FreeLibrary(manager->module);
		manager->module = NULL;
	}
}

static void *backend_symbol(kiki_video_manager_t *manager, const char *name)
{
	return (void *)(uintptr_t)GetProcAddress(manager->module, name);
}

#else

static void *try_load_module_path(const char *path)
{
	if (!path || !path[0]) {
		return NULL;
	}
	return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

static int own_module_directory(char *destination, size_t capacity)
{
	Dl_info information;
	char *slash;

	if (!destination || capacity < 2 ||
		dladdr((const void *)(uintptr_t)&kiki_video_manager_start,
			&information) == 0 || !information.dli_fname) {
		return 0;
	}
	if (strlen(information.dli_fname) + 1 > capacity) {
		return 0;
	}
	memcpy(destination, information.dli_fname,
		strlen(information.dli_fname) + 1);
	slash = strrchr(destination, '/');
	if (!slash) {
		return 0;
	}
	slash[1] = '\0';
	return 1;
}

static void *try_load_sibling(const char *directory, const char *name)
{
	char path[KIKI_VIDEO_PATH_CAPACITY];
	int written;

	if (!directory || !name) {
		return NULL;
	}
	written = snprintf(path, sizeof(path), "%s%s", directory, name);
	if (written < 0 || (size_t)written >= sizeof(path)) {
		return NULL;
	}
	return try_load_module_path(path);
}

static void unload_backend_module(kiki_video_manager_t *manager)
{
	if (manager->module) {
		dlclose(manager->module);
		manager->module = NULL;
	}
}

static void *backend_symbol(kiki_video_manager_t *manager, const char *name)
{
	return dlsym(manager->module, name);
}

#endif

static int load_backend_symbols(kiki_video_manager_t *manager)
{
	void *create_symbol;
	void *destroy_symbol;
	void *version_symbol;
	OpenH264Version version;

	create_symbol = backend_symbol(manager, "WelsCreateDecoder");
	destroy_symbol = backend_symbol(manager, "WelsDestroyDecoder");
	version_symbol = backend_symbol(manager, "WelsGetCodecVersionEx");
	if (!create_symbol || !destroy_symbol || !version_symbol ||
		sizeof(manager->create_decoder) != sizeof(create_symbol) ||
		sizeof(manager->destroy_decoder) != sizeof(destroy_symbol) ||
		sizeof(manager->get_version) != sizeof(version_symbol)) {
		return 0;
	}
	memcpy(&manager->create_decoder, &create_symbol,
		sizeof(manager->create_decoder));
	memcpy(&manager->destroy_decoder, &destroy_symbol,
		sizeof(manager->destroy_decoder));
	memcpy(&manager->get_version, &version_symbol,
		sizeof(manager->get_version));
	memset(&version, 0, sizeof(version));
	manager->get_version(&version);
	if (version.uMajor != 2 || version.uMinor != 6) {
		manager_set_error(manager,
			"OpenH264 2.6 is required (found %u.%u.%u)", version.uMajor,
			version.uMinor, version.uRevision);
		return 0;
	}
	return 1;
}

static int load_backend(kiki_video_manager_t *manager)
{
#if !defined(_WIN32)
	char directory[KIKI_VIDEO_PATH_CAPACITY];
#endif
#if defined(_WIN32)
#if defined(_WIN64)
	static const wchar_t *const names[] = {
		L"openh264.dll", L"openh264-2.6.0-win64.dll"
	};
#else
	static const wchar_t *const names[] = {
		L"openh264.dll", L"openh264-2.6.0-win32.dll"
	};
#endif
#elif defined(__APPLE__)
	static const char *const names[] = {
		"libopenh264.8.dylib", "libopenh264.2.6.0.dylib",
#if defined(__aarch64__) || defined(__arm64__)
		"libopenh264-2.6.0-mac-arm64.dylib",
#else
		"libopenh264-2.6.0-mac-x64.dylib",
#endif
		"libopenh264.dylib"
	};
#else
	static const char *const names[] = {
		"libopenh264.so.8", "libopenh264.so.2.6.0",
		"libopenh264-2.6.0-linux64.8.so", "libopenh264.so"
	};
#endif
	size_t index;

	manager->module = NULL;
	manager->create_decoder = NULL;
	manager->destroy_decoder = NULL;
	manager->get_version = NULL;
	if (manager->configured_module_path) {
		manager->module = try_load_module_path(
			manager->configured_module_path);
		if (manager->module && load_backend_symbols(manager)) {
			goto loaded;
		}
		unload_backend_module(manager);
		manager->create_decoder = NULL;
		manager->destroy_decoder = NULL;
		manager->get_version = NULL;
		manager_set_error(manager,
			"The selected OpenH264 module could not be loaded as version 2.6: %s",
			manager->configured_module_path);
		return 0;
	}
	for (index = 0; index < sizeof(names) / sizeof(names[0]); ++index) {
#if defined(_WIN32)
		manager->module = try_load_sibling(names[index]);
#else
		if (!own_module_directory(directory, sizeof(directory))) {
			break;
		}
		manager->module = try_load_sibling(directory, names[index]);
#endif
		if (manager->module && load_backend_symbols(manager)) {
			goto loaded;
		}
		unload_backend_module(manager);
	}
	for (index = 0; index < sizeof(names) / sizeof(names[0]); ++index) {
#if defined(_WIN32)
		manager->module = load_library_long_path(
			names[index], LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
#else
		manager->module = try_load_module_path(names[index]);
#endif
		if (manager->module && load_backend_symbols(manager)) {
			goto loaded;
		}
		unload_backend_module(manager);
	}
	manager->create_decoder = NULL;
	manager->destroy_decoder = NULL;
	manager->get_version = NULL;
	manager_set_error(manager,
		"OpenH264 2.6 was not found beside the host module or in the "
		"user-installed library paths");
	return 0;

loaded:
	host_mutex_lock(&manager->lock);
	manager->last_error[0] = '\0';
	host_mutex_unlock(&manager->lock);
	return 1;
}
#endif

static void increment_counter(kiki_video_manager_t *manager,
	uint64_t *counter)
{
	host_mutex_lock(&manager->lock);
	++*counter;
	host_mutex_unlock(&manager->lock);
}

static void destroy_session_decoder(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
#if defined(KIKI_HAVE_FFMPEG_D3D11)
	if (session->ff_d3d11_session) {
		kiki_video_ff_d3d11_session_destroy(session->ff_d3d11_session);
		session->ff_d3d11_session = NULL;
	}
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	if (session->va_session) {
		kiki_video_va_session_destroy(session->va_session);
		session->va_session = NULL;
	}
#endif
	session->va_pool_id = 0;
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
	if (session->vt_session) {
		kiki_video_vt_session_destroy(session->vt_session);
		session->vt_session = NULL;
	}
#endif
#if defined(KIKI_HAVE_FFMPEG_PACKET)
	if (session->ff_session) {
		kiki_video_ff_session_destroy(session->ff_session);
		session->ff_session = NULL;
	}
#endif
#if defined(_WIN32)
	if (session->mf_session) {
		kiki_video_mf_session_destroy(session->mf_session);
		session->mf_session = NULL;
	}
#endif
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	if (session->decoder) {
		(void)(*session->decoder)->Uninitialize(session->decoder);
		manager->destroy_decoder(session->decoder);
		session->decoder = NULL;
	}
#else
	(void)manager;
#endif
	session->backend = KIKI_VIDEO_BACKEND_NONE;
}

static int initialize_session_decoder(kiki_video_manager_t *manager,
	kiki_video_session_t *session);

/* Reset a running decoder for a stream discontinuity. Where the backend offers
 * an in-place DPB flush (FFmpeg/VAAPI), use it — a discontinuity does not need a
 * full teardown, and rebuilding per packet is ruinous when the producer flags
 * DISCONT often. Backends without a cheap flush fall back to destroy+rebuild.
 * Returns 1 on success, 0 if a required rebuild failed. */
static int reset_session_for_discontinuity(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	kiki_video_backend_t previous_backend = session->backend;
	if (flush_session_decoder_in_place(manager, session)) {
		return 1;
	}
	if (previous_backend != KIKI_VIDEO_BACKEND_NONE &&
	    session->backend == KIKI_VIDEO_BACKEND_NONE)
		return 0; /* Crash containment abandoned the failed decoder. */
	return initialize_session_decoder(manager, session);
}

static int frame_slot_occupied(const kiki_video_frame_slot_t *slot)
{
	return slot && (slot->rgba || slot->native_handle);
}

static void trim_rgba_cache_locked(
	kiki_video_manager_t *manager, uint64_t max_idle_bytes)
{
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	if (!manager)
		return;
	while (manager->rgba_cache_count > 0 &&
	       manager->rgba_cache_bytes > max_idle_bytes) {
		--manager->rgba_cache_count;
		kiki_video_rgba_cache_entry_t entry =
			manager->rgba_cache[manager->rgba_cache_count];
		manager->rgba_cache[manager->rgba_cache_count].data = NULL;
		manager->rgba_cache[manager->rgba_cache_count].alloc_bytes = 0;
		manager->rgba_cache_bytes -= entry.alloc_bytes;
		kiki_video_media_aligned_free(entry.data);
	}
#else
	(void)manager;
	(void)max_idle_bytes;
#endif
}

static void release_frame_slot(
	kiki_video_manager_t *manager, kiki_video_frame_slot_t *slot)
{
	if (!slot) {
		return;
	}
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	if (slot->rgba && slot->rgba_aligned) {
		if (manager &&
		    manager->rgba_cache_count < KIKI_VIDEO_RGBA_CACHE_CAPACITY &&
		    manager->frame_store_bytes + manager->rgba_cache_bytes +
		        slot->rgba_alloc_bytes <= manager->max_frame_store_bytes) {
			manager->rgba_cache[manager->rgba_cache_count].data = slot->rgba;
			manager->rgba_cache[manager->rgba_cache_count].alloc_bytes =
				slot->rgba_alloc_bytes;
			++manager->rgba_cache_count;
			manager->rgba_cache_bytes += slot->rgba_alloc_bytes;
		} else {
			kiki_video_media_aligned_free(slot->rgba);
		}
	} else
#endif
	{
		free(slot->rgba);
	}
	if (slot->release_native) {
		if (slot->native_owner)
			slot->release_native(slot->native_owner);
		else if (slot->native_handle)
			slot->release_native(slot->native_handle);
	}
	memset(slot, 0, sizeof(*slot));
}

#if defined(_WIN32)
static void release_mf_texture(void *handle)
{
	kiki_video_mf_frame_t frame;

	memset(&frame, 0, sizeof(frame));
	frame.texture = handle;
	kiki_video_mf_frame_release(&frame);
}
#endif

#if defined(__linux__)
static void release_dmabuf_frame(void *handle)
{
	kiki_video_dmabuf_frame_t *frame =
		(kiki_video_dmabuf_frame_t *)handle;
	uint32_t index;

	if (!frame) {
		return;
	}
	for (index = 0; index < frame->plane_count &&
		index < KIKI_VIDEO_DMABUF_MAX_PLANES; ++index) {
		if (frame->planes[index].fd >= 0) {
			(void)close(frame->planes[index].fd);
		}
	}
	free(frame);
}
#endif

#if defined(KIKI_HAVE_FFMPEG_VAAPI)
static void release_va_frame(void *handle)
{
	kiki_video_va_frame_t *frame = (kiki_video_va_frame_t *)handle;

	if (!frame) {
		return;
	}
	kiki_video_va_frame_release(frame);
	free(frame);
}
#endif

#if defined(KIKI_HAVE_VIDEOTOOLBOX)
static void release_vt_frame(void *handle)
{
	kiki_video_vt_frame_t *frame = (kiki_video_vt_frame_t *)handle;

	if (!frame) {
		return;
	}
	kiki_video_vt_frame_release(frame);
	free(frame);
}
#endif

static void forget_native_failure(kiki_video_manager_t *manager,
	uint32_t stream_cookie)
{
	uint32_t index;

	host_mutex_lock(&manager->lock);
	for (index = 0; index < manager->native_failure_stream_count; ++index) {
		if (manager->native_failure_streams[index] != stream_cookie) {
			continue;
		}
		for (; index + 1u < manager->native_failure_stream_count; ++index) {
			manager->native_failure_streams[index] =
				manager->native_failure_streams[index + 1u];
		}
		manager->native_failure_streams[
			--manager->native_failure_stream_count] = 0;
		break;
	}
	host_mutex_unlock(&manager->lock);
}

static void release_session(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	if (!session || (!session->pooled && session->stream_cookie == 0)) {
		return;
	}
	if (!session->pooled) {
		forget_native_failure(manager, session->stream_cookie);
	}
	destroy_session_decoder(manager, session);
	free(session->config_annexb);
	memset(session, 0, sizeof(*session));
}

static void release_all_sessions(kiki_video_manager_t *manager)
{
	uint32_t index;

	for (index = 0; index < manager->max_sessions; ++index) {
		release_session(manager, &manager->sessions[index]);
	}
	manager->session_count = 0;
	host_mutex_lock(&manager->lock);
	manager->stats.session_count = 0;
	host_mutex_unlock(&manager->lock);
}

static kiki_video_session_t *find_session(kiki_video_manager_t *manager,
	uint32_t stream_cookie)
{
	uint32_t index;

	for (index = 0; index < manager->max_sessions; ++index) {
		if (!manager->sessions[index].pooled &&
			manager->sessions[index].stream_cookie == stream_cookie) {
			return &manager->sessions[index];
		}
	}
	return NULL;
}

static int session_config_matches(const kiki_video_session_t *session,
	uint32_t codec_id, uint32_t hevc_profile_idc, uint32_t frame_width,
	uint32_t frame_height, const uint8_t *annexb, size_t annexb_bytes,
	uint8_t nal_length_bytes, uint8_t codec_configured)
{
	return session && session->codec_id == codec_id &&
		session->hevc_profile_idc == hevc_profile_idc &&
		session->frame_width == frame_width &&
		session->frame_height == frame_height &&
		session->config_annexb_bytes == annexb_bytes &&
		session->nal_length_bytes == nal_length_bytes &&
		session->codec_configured == codec_configured &&
		(annexb_bytes == 0
			? session->config_annexb == NULL
			: session->config_annexb && annexb &&
				memcmp(session->config_annexb, annexb, annexb_bytes) == 0);
}

static void clear_stream_frames(kiki_video_manager_t *manager,
	uint32_t stream_cookie);

static kiki_video_session_t *find_or_create_session(
	kiki_video_manager_t *manager, uint32_t stream_cookie)
{
	kiki_video_session_t *session;
	kiki_video_session_t *oldest_active = NULL;
	kiki_video_session_t *oldest_pooled = NULL;
	uint32_t index;

	session = find_session(manager, stream_cookie);
	if (session) {
		session->last_activity = ++manager->next_session_activity;
		return session;
	}
	for (index = 0; index < manager->max_sessions; ++index) {
		if (!manager->sessions[index].pooled &&
			manager->sessions[index].stream_cookie == 0) {
			session = &manager->sessions[index];
			session->stream_cookie = stream_cookie;
			session->last_activity = ++manager->next_session_activity;
			++manager->session_count;
			host_mutex_lock(&manager->lock);
			manager->stats.session_count = manager->session_count;
			host_mutex_unlock(&manager->lock);
			return session;
		}
		kiki_video_session_t *candidate = &manager->sessions[index];
		kiki_video_session_t **oldest = candidate->pooled
			? &oldest_pooled : &oldest_active;
		if (!*oldest || candidate->last_activity < (*oldest)->last_activity) {
			*oldest = candidate;
		}
	}
	/* A dormant decoder has no protocol owner and must be the first eviction
	 * choice. Only evict an active LRU stream when every slot is active. */
	kiki_video_session_t *oldest = oldest_pooled
		? oldest_pooled : oldest_active;
	if (!oldest)
		return NULL;
	uint32_t evicted_stream = oldest->stream_cookie;
	int evicted_pooled = oldest->pooled;
	if (!evicted_pooled) {
		clear_stream_frames(manager, evicted_stream);
	}
	release_session(manager, oldest);
	oldest->stream_cookie = stream_cookie;
	oldest->last_activity = ++manager->next_session_activity;
	if (evicted_pooled) {
		++manager->session_count;
		host_mutex_lock(&manager->lock);
		manager->stats.session_count = manager->session_count;
		host_mutex_unlock(&manager->lock);
	}
	return oldest;
}

static void clear_stream_frames(kiki_video_manager_t *manager,
	uint32_t stream_cookie)
{
	uint32_t index;

	host_mutex_lock(&manager->lock);
	trace_frame_store_locked(manager, "clear", stream_cookie, 0, NULL, 0);
	for (index = 0; index < KIKI_VIDEO_MAX_SESSIONS; ++index) {
		if (manager->presentation_clocks[index].stream_cookie == stream_cookie)
			memset(&manager->presentation_clocks[index], 0,
				sizeof(manager->presentation_clocks[index]));
	}
	for (index = 0; index < manager->max_frame_slots; ++index) {
		kiki_video_frame_slot_t *slot = &manager->frames[index];
		if (slot->stream_cookie != stream_cookie) {
			continue;
		}
		if (slot->reader_count != 0) {
			slot->retired = 1;
			continue;
		}
		manager->frame_store_bytes -= slot->storage_bytes;
		release_frame_slot(manager, slot);
	}
	host_mutex_unlock(&manager->lock);
}

static void clear_all_stream_frames(kiki_video_manager_t *manager)
{
	uint32_t index;

	host_mutex_lock(&manager->lock);
	trace_frame_store_locked(manager, "clear_all", 0, 0, NULL, 0);
	memset(manager->presentation_clocks, 0, sizeof(manager->presentation_clocks));
	for (index = 0; index < manager->max_frame_slots; ++index) {
		kiki_video_frame_slot_t *slot = &manager->frames[index];
		if (!frame_slot_occupied(slot)) {
			continue;
		}
		if (slot->reader_count != 0) {
			slot->retired = 1;
			continue;
		}
		manager->frame_store_bytes -= slot->storage_bytes;
		release_frame_slot(manager, slot);
	}
	trim_rgba_cache_locked(manager, 0);
	host_mutex_unlock(&manager->lock);
}

static kiki_video_frame_slot_t *oldest_frame_slot(
	kiki_video_manager_t *manager, const kiki_video_frame_slot_t *excluded)
{
	kiki_video_frame_slot_t *oldest = NULL;
	uint32_t index;

	for (index = 0; index < manager->max_frame_slots; ++index) {
		kiki_video_frame_slot_t *slot = &manager->frames[index];
		if (slot == excluded || !frame_slot_occupied(slot) ||
			slot->reader_count != 0 || slot->retired) {
			continue;
		}
		if (!oldest || slot->sequence < oldest->sequence) {
			oldest = slot;
		}
	}
	return oldest;
}

/* Caller holds manager->lock. Takes ownership of every payload regardless of status. */
static void discard_rejected_frame_slot(kiki_video_frame_slot_t *slot)
{
	if (!slot)
		return;
	if (slot->discard_native && slot->native_owner) {
		slot->discard_native(slot->native_owner);
		slot->native_owner = NULL;
		slot->native_handle = NULL;
		slot->retain_native = NULL;
		slot->release_native = NULL;
		slot->discard_native = NULL;
	}
	release_frame_slot(NULL, slot);
}

static kiki_video_status_t publish_owned_frame_locked(kiki_video_manager_t *manager,
	kiki_video_frame_slot_t *incoming)
{
	kiki_video_frame_slot_t *slot = NULL;
	int slot_pressure = 0;
	uint32_t index;

	if (!incoming || !frame_slot_occupied(incoming) ||
		incoming->storage_bytes == 0 ||
		incoming->storage_bytes > manager->max_frame_store_bytes) {
		discard_rejected_frame_slot(incoming);
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	/* VAAPI sessions allocate extra_hw_frames surfaces up front per decoder
	 * pool. Keep retained DMABUF frames within that pool cap (keyed by pool
	 * identity, or stream cookie for synthetic test frames) so a burst cannot
	 * exhaust the decoder's hardware surfaces. */
	if (incoming->frame_kind == KIKI_VIDEO_FRAME_DMABUF_NV12) {
		uint32_t pool_va_limit = manager->max_frame_slots < KIKI_VIDEO_VA_MAX_EXTRA_HW_FRAMES
			? manager->max_frame_slots : KIKI_VIDEO_VA_MAX_EXTRA_HW_FRAMES;
		uint32_t pool_va_count = 0;
		kiki_video_frame_slot_t *oldest_pool_va = NULL;
		for (index = 0; index < manager->max_frame_slots; ++index) {
			kiki_video_frame_slot_t *candidate = &manager->frames[index];
			int same_pool = incoming->va_pool_id != 0
				? candidate->va_pool_id == incoming->va_pool_id
				: candidate->stream_cookie == incoming->stream_cookie;
			if (!frame_slot_occupied(candidate) ||
			    candidate->frame_kind != KIKI_VIDEO_FRAME_DMABUF_NV12 ||
			    !same_pool)
				continue;
			++pool_va_count;
			if (candidate->reader_count == 0 && !candidate->retired &&
			    (!oldest_pool_va || candidate->sequence < oldest_pool_va->sequence))
				oldest_pool_va = candidate;
		}
		if (pool_va_count >= pool_va_limit) {
			if (!oldest_pool_va) {
				discard_rejected_frame_slot(incoming);
				return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
			}
			slot = oldest_pool_va;
			slot_pressure = 1;
		}
	}
	/* A packet token can be a recycled guest buffer address. It routes
	 * lookups, but does not identify the lifetime of a decoded frame.
	 * Each publication owns distinct storage until reset or capacity
	 * eviction; reader-held frames remain pinned through either. */
	for (index = 0; !slot && index < manager->max_frame_slots; ++index) {
		kiki_video_frame_slot_t *candidate = &manager->frames[index];
		if (!frame_slot_occupied(candidate)) {
			slot = candidate;
			break;
		}
	}
	if (!slot) {
		slot = oldest_frame_slot(manager, NULL);
		slot_pressure = slot != NULL;
	}
	if (!slot) {
		discard_rejected_frame_slot(incoming);
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	/* Reclaim idle cached RGBA buffers first so the shared memory budget
	 * covers both live frame slots and any cached idle buffers. */
	{
		uint64_t projected = manager->frame_store_bytes -
			(uint64_t)slot->storage_bytes + incoming->storage_bytes;
		uint64_t allowed_idle = projected < manager->max_frame_store_bytes
			? manager->max_frame_store_bytes - projected : 0;
		trim_rgba_cache_locked(manager, allowed_idle);
	}
	while (manager->frame_store_bytes - (uint64_t)slot->storage_bytes +
		incoming->storage_bytes > manager->max_frame_store_bytes) {
		kiki_video_frame_slot_t *evicted = oldest_frame_slot(manager, slot);
		if (!evicted) {
			discard_rejected_frame_slot(incoming);
			return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
		}
		manager->frame_store_bytes -= evicted->storage_bytes;
		trace_frame_store_locked(manager, "evict_budget",
			evicted->stream_cookie, 0, evicted, 0);
		++manager->stats.budget_evictions;
		if (!evicted->guest_delivered)
			++manager->stats.unread_evictions;
		release_frame_slot(NULL, evicted);
	}
	manager->frame_store_bytes -= slot->storage_bytes;
	if (slot_pressure) {
		trace_frame_store_locked(manager, "evict_slot",
			slot->stream_cookie, 0, slot, 0);
		++manager->stats.slot_evictions;
		if (!slot->guest_delivered)
			++manager->stats.unread_evictions;
	}
	release_frame_slot(manager, slot);
	*slot = *incoming;
	memset(incoming, 0, sizeof(*incoming));
	slot->sequence = ++manager->next_sequence;
	trace_frame_store_locked(manager, "publish", slot->stream_cookie, 0, slot, 0);
	manager->frame_store_bytes += slot->storage_bytes;
	{
		uint64_t allowed_idle =
			manager->frame_store_bytes < manager->max_frame_store_bytes
			? manager->max_frame_store_bytes - manager->frame_store_bytes : 0;
		trim_rgba_cache_locked(manager, allowed_idle);
	}
	manager->stats.latest_sequence = slot->sequence;
	++manager->stats.decoded_frames;
	if (slot->frame_kind == KIKI_VIDEO_FRAME_RGBA8) {
		++manager->stats.software_decoded_frames;
	} else {
		++manager->stats.hardware_decoded_frames;
	}
	return KIKI_VIDEO_STATUS_OK;
}

static kiki_video_status_t publish_owned_frame(kiki_video_manager_t *manager,
	kiki_video_frame_slot_t *incoming)
{
	host_mutex_lock(&manager->lock);
	kiki_video_status_t status = publish_owned_frame_locked(manager, incoming);
	host_mutex_unlock(&manager->lock);
	return status;
}

/* Caller holds manager->lock. Takes ownership of rgba regardless of status. */
static kiki_video_status_t publish_owned_strided_rgba_locked(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint32_t token,
	uint64_t timestamp_ns, uint32_t width, uint32_t height,
	uint32_t stride_bytes, uint8_t *rgba, uint32_t rgba_bytes,
	size_t rgba_alloc_bytes, uint8_t rgba_aligned)
{
	kiki_video_frame_slot_t incoming;

	memset(&incoming, 0, sizeof(incoming));
	incoming.rgba = rgba;
	incoming.rgba_alloc_bytes = rgba_alloc_bytes;
	incoming.rgba_aligned = rgba_aligned;
	incoming.frame_kind = KIKI_VIDEO_FRAME_RGBA8;
	incoming.rgba_bytes = rgba_bytes;
	incoming.storage_bytes = (rgba_aligned && rgba_alloc_bytes &&
		rgba_alloc_bytes <= UINT32_MAX)
		? (uint32_t)rgba_alloc_bytes : rgba_bytes;
	incoming.width = width;
	incoming.height = height;
	incoming.stride_bytes = stride_bytes;
	incoming.stream_cookie = stream_cookie;
	incoming.token = token;
	incoming.timestamp_ns = timestamp_ns;
	return publish_owned_frame_locked(manager, &incoming);
}

/* Caller holds manager->lock. Takes ownership of rgba regardless of status. */
static kiki_video_status_t publish_owned_rgba_locked(kiki_video_manager_t *manager,
	uint32_t stream_cookie, uint32_t token, uint64_t timestamp_ns,
	uint32_t width, uint32_t height, uint8_t *rgba, uint32_t rgba_bytes)
{
	return publish_owned_strided_rgba_locked(manager, stream_cookie, token,
		timestamp_ns, width, height, width * 4u, rgba, rgba_bytes, 0, 0);
}

/* Takes ownership of rgba regardless of the returned status. */
static kiki_video_status_t publish_owned_rgba(kiki_video_manager_t *manager,
	uint32_t stream_cookie, uint32_t token, uint64_t timestamp_ns,
	uint32_t width, uint32_t height, uint8_t *rgba, uint32_t rgba_bytes)
{
	host_mutex_lock(&manager->lock);
	kiki_video_status_t status = publish_owned_rgba_locked(manager, stream_cookie,
		token, timestamp_ns, width, height, rgba, rgba_bytes);
	host_mutex_unlock(&manager->lock);
	return status;
}

#if defined(_WIN32)
/* Takes ownership of frame->texture regardless of the returned status. */
static kiki_video_status_t publish_owned_mf_frame(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint32_t token,
	uint64_t timestamp_ns, kiki_video_mf_frame_t *frame)
{
	kiki_video_frame_slot_t incoming;

	memset(&incoming, 0, sizeof(incoming));
	incoming.native_handle = frame->texture;
	if (frame->pooled_surface && frame->release_surface) {
		incoming.native_owner = frame->pooled_surface;
		incoming.retain_native = frame->retain_surface;
		incoming.release_native = frame->release_surface;
		incoming.discard_native = frame->discard_surface;
		incoming.native_surface_id = frame->surface_id;
	} else {
		incoming.release_native = release_mf_texture;
	}
	incoming.frame_kind = KIKI_VIDEO_FRAME_D3D11_BGRA8;
	incoming.storage_bytes = frame->storage_bytes;
	incoming.width = frame->width;
	incoming.height = frame->height;
	incoming.stream_cookie = stream_cookie;
	incoming.token = token;
	incoming.timestamp_ns = timestamp_ns;
	frame->texture = NULL;
	frame->pooled_surface = NULL;
	frame->retain_surface = NULL;
	frame->release_surface = NULL;
	frame->discard_surface = NULL;
	frame->surface_id = 0;
	return publish_owned_frame(manager, &incoming);
}
#endif

#if defined(KIKI_HAVE_FFMPEG_VAAPI)
/* Takes ownership of every fd in frame regardless of the returned status. */
static kiki_video_status_t publish_owned_va_frame(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint64_t va_pool_id,
	uint32_t token, uint64_t timestamp_ns, kiki_video_va_frame_t *frame)
{
	kiki_video_frame_slot_t incoming;
	kiki_video_va_frame_t *owned;
	uint32_t index;

	owned = (kiki_video_va_frame_t *)malloc(sizeof(*owned));
	if (!owned) {
		kiki_video_va_frame_release(frame);
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	*owned = *frame;
	for (index = 0; index < frame->dmabuf.plane_count &&
		index < KIKI_VIDEO_DMABUF_MAX_PLANES; ++index) {
		frame->dmabuf.planes[index].fd = -1;
	}
	frame->dmabuf.plane_count = 0;
	frame->retained_surface = NULL;
	frame->release_context = NULL;
	memset(&incoming, 0, sizeof(incoming));
	/* dmabuf is the first member, so the renderer can view this owned wrapper
	 * as kiki_video_dmabuf_frame_t while the release callback retains the
	 * associated AVFrame as well. */
	incoming.native_handle = owned;
	incoming.release_native = release_va_frame;
	incoming.frame_kind = KIKI_VIDEO_FRAME_DMABUF_NV12;
	incoming.storage_bytes = frame->storage_bytes;
	incoming.width = owned->dmabuf.width;
	incoming.height = owned->dmabuf.height;
	incoming.stream_cookie = stream_cookie;
	incoming.va_pool_id = va_pool_id;
	incoming.token = token;
	incoming.timestamp_ns = timestamp_ns;
	return publish_owned_frame(manager, &incoming);
}
#endif

#if defined(KIKI_HAVE_VIDEOTOOLBOX)
/* Takes ownership of the retained pixel buffer regardless of returned status. */
static kiki_video_status_t publish_owned_vt_frame(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint32_t token,
	uint64_t timestamp_ns, kiki_video_vt_frame_t *frame)
{
	kiki_video_frame_slot_t incoming;
	kiki_video_vt_frame_t *owned;

	owned = (kiki_video_vt_frame_t *)malloc(sizeof(*owned));
	if (!owned) {
		kiki_video_vt_frame_release(frame);
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	*owned = *frame;
	frame->retained_surface = NULL;
	frame->iosurface.surface = NULL;
	memset(&incoming, 0, sizeof(incoming));
	/* iosurface is the first member, so the renderer can view this owned
	 * wrapper as kiki_video_iosurface_frame_t while the release callback drops
	 * the retained pixel buffer that keeps the surface alive. */
	incoming.native_handle = owned;
	incoming.release_native = release_vt_frame;
	incoming.frame_kind = KIKI_VIDEO_FRAME_IOSURFACE_BGRA8;
	incoming.storage_bytes = owned->storage_bytes;
	incoming.width = owned->iosurface.width;
	incoming.height = owned->iosurface.height;
	incoming.stream_cookie = stream_cookie;
	incoming.token = token;
	incoming.timestamp_ns = timestamp_ns;
	return publish_owned_frame(manager, &incoming);
}
#endif

#if defined(KIKI_TEST_OPENH264_REFERENCE)
static kiki_video_status_t convert_i420_to_rgba(const uint8_t *const planes[3],
	const SBufferInfo *information, uint8_t **out_rgba,
	uint32_t *out_rgba_bytes)
{
	uint32_t width;
	uint32_t height;
	uint32_t rgba_bytes;
	uint8_t *rgba;
	int luma_stride;
	int chroma_stride;

	if (!planes || !information || !out_rgba || !out_rgba_bytes ||
		!planes[0] || !planes[1] || !planes[2]) {
		return KIKI_VIDEO_STATUS_DECODE_ERROR;
	}
	if (information->UsrData.sSystemBuffer.iWidth <= 0 ||
		information->UsrData.sSystemBuffer.iHeight <= 0) {
		return KIKI_VIDEO_STATUS_DECODE_ERROR;
	}
	width = (uint32_t)information->UsrData.sSystemBuffer.iWidth;
	height = (uint32_t)information->UsrData.sSystemBuffer.iHeight;
	luma_stride = information->UsrData.sSystemBuffer.iStride[0];
	chroma_stride = information->UsrData.sSystemBuffer.iStride[1];
	if (width > KIKI_VIDEO_MAX_DIMENSION ||
		height > KIKI_VIDEO_MAX_DIMENSION || luma_stride < (int)width ||
		chroma_stride < (int)((width + 1u) / 2u) ||
		width > UINT32_MAX / 4u || height > UINT32_MAX / (width * 4u)) {
		return KIKI_VIDEO_STATUS_DECODE_ERROR;
	}
	rgba_bytes = width * height * 4u;
	if (rgba_bytes == 0 || rgba_bytes > KIKI_VIDEO_MAX_FRAME_BYTES) {
		return KIKI_VIDEO_STATUS_DECODE_ERROR;
	}
	rgba = (uint8_t *)malloc(rgba_bytes);
	if (!rgba) {
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	const int strides[3] = { luma_stride, chroma_stride, chroma_stride };
	if (kiki_video_convert_i420_to_rgba(planes, strides, width, height,
		rgba, rgba_bytes) != 0) {
		free(rgba);
		return KIKI_VIDEO_STATUS_DECODE_ERROR;
	}
	*out_rgba = rgba;
	*out_rgba_bytes = rgba_bytes;
	return KIKI_VIDEO_STATUS_OK;
}
#endif

static int stream_has_native_failure(kiki_video_manager_t *manager,
	uint32_t stream_cookie)
{
	int failed = 0;
	uint32_t index;

	host_mutex_lock(&manager->lock);
	for (index = 0; index < manager->native_failure_stream_count; ++index) {
		if (manager->native_failure_streams[index] == stream_cookie) {
			failed = 1;
			break;
		}
	}
	host_mutex_unlock(&manager->lock);
	return failed;
}

static void clear_native_failure(kiki_video_manager_t *manager,
	uint32_t stream_cookie)
{
	uint32_t index;

	if (!stream_cookie) {
		return;
	}
	host_mutex_lock(&manager->lock);
	for (index = 0; index < manager->native_failure_stream_count; ++index) {
		if (manager->native_failure_streams[index] == stream_cookie) {
			manager->native_failure_streams[index] =
				manager->native_failure_streams[
					--manager->native_failure_stream_count];
			break;
		}
	}
	host_mutex_unlock(&manager->lock);
}

static void record_native_failure(kiki_video_manager_t *manager,
	uint32_t stream_cookie)
{
	uint32_t index;

	if (!stream_cookie) {
		return;
	}
	host_mutex_lock(&manager->lock);
	for (index = 0; index < manager->native_failure_stream_count; ++index) {
		if (manager->native_failure_streams[index] == stream_cookie) {
			host_mutex_unlock(&manager->lock);
			return;
		}
	}
	if (manager->native_failure_stream_count < KIKI_VIDEO_MAX_SESSIONS) {
		manager->native_failure_streams[
			manager->native_failure_stream_count++] = stream_cookie;
	}
	/* This records an unusable native stream, not a backend transition.
	 * The public hardware_fallbacks counter remains zero: selection is fixed. */
	host_mutex_unlock(&manager->lock);
}

static void log_native_failure(const kiki_video_session_t *session,
	const char *backend, const char *detail, const char *disposition)
{
	fprintf(stderr,
		"[video] %s %s stream %u failed with %zu config bytes (%s); %s\n",
		backend, session && session->codec_id == KIKI_VIDEO_CODEC_HEVC
			? "HEVC" : "H.264",
		session ? session->stream_cookie : 0,
		session ? session->config_annexb_bytes : 0,
		detail && detail[0] ? detail : "unknown error",
		disposition ? disposition : "session failed");
}

#if defined(KIKI_TEST_OPENH264_REFERENCE)
static int initialize_openh264_decoder(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	SDecodingParam parameters;
	unsigned char *planes[3] = { NULL, NULL, NULL };
	SBufferInfo information;
	long result;

	if (session->codec_id != KIKI_VIDEO_CODEC_H264 ||
		!manager->openh264_reference_available || !manager->create_decoder ||
		manager->create_decoder(&session->decoder) != 0 ||
		!session->decoder) {
		session->decoder = NULL;
		/* An unavailable module already has a specific startup diagnostic. */
		if (manager->openh264_reference_available)
			manager_set_error(manager, "Selected OpenH264 backend could not open %s stream %u",
				video_codec_name(session->codec_id), session->stream_cookie);
		return 0;
	}
	memset(&parameters, 0, sizeof(parameters));
	parameters.eEcActiveIdc = ERROR_CON_DISABLE;
	parameters.bParseOnly = false;
	parameters.sVideoProperty.size = sizeof(parameters.sVideoProperty);
	parameters.sVideoProperty.eVideoBsType = VIDEO_BITSTREAM_AVC;
	result = (*session->decoder)->Initialize(session->decoder, &parameters);
	if (result != 0) {
		destroy_session_decoder(manager, session);
		manager_set_error(manager, "OpenH264 stream %u initialization failed (%ld)",
			session->stream_cookie, result);
		return 0;
	}
	if (session->config_annexb && session->config_annexb_bytes > 0 &&
		session->config_annexb_bytes <= INT_MAX) {
		int crashed = 0;
		memset(&information, 0, sizeof(information));
		(void)guarded_openh264_decode(session->decoder,
			session->config_annexb, (int)session->config_annexb_bytes,
			planes, &information, &crashed);
		if (crashed) {
			manager_set_error(manager,
				"OpenH264 stream %u decoder crashed on config "
				"(contained); session failed", session->stream_cookie);
			abandon_session_decoder(session);
			return 0;
		}
	}
	session->backend = KIKI_VIDEO_BACKEND_OPENH264;
	return 1;
}
#endif

static int initialize_session_decoder_backends(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	char error[KIKI_VIDEO_ERROR_CAPACITY] = "";
	destroy_session_decoder(manager, session);
	/* The manager selects once at start. Reconfiguration and reset may create
	 * a fresh decoder of that kind, but never substitute another backend. */
	switch (manager->selected_backend) {
#if defined(KIKI_HAVE_FFMPEG_D3D11)
	case KIKI_VIDEO_BACKEND_FFMPEG_D3D11:
		if (manager->hardware_backend_available &&
			kiki_video_ff_d3d11_session_create(manager->graphics_device, session->codec_id,
				session->config_annexb, session->config_annexb_bytes,
				&session->ff_d3d11_session, error, sizeof(error)) == 0) {
			session->backend = KIKI_VIDEO_BACKEND_FFMPEG_D3D11;
			return 1;
		}
		break;
#endif
#if defined(KIKI_HAVE_FFMPEG_PACKET)
	case KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE:
		if (manager->ff_backend_available &&
		    kiki_video_ff_session_create(session->codec_id,
			    session->config_annexb, session->config_annexb_bytes,
			    &session->ff_session, error, sizeof(error)) == 0) {
			session->backend = KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE;
			return 1;
		}
		break;
#endif
#if defined(_WIN32)
	case KIKI_VIDEO_BACKEND_MEDIA_FOUNDATION_D3D11:
		if (manager->hardware_backend_available && manager->mf_context &&
		    kiki_video_mf_session_create(manager->mf_context,
			    session->codec_id, session->hevc_profile_idc,
			    session->frame_width, session->frame_height,
			    session->config_annexb, session->config_annexb_bytes,
			    &session->mf_session, error, sizeof(error)) == 0) {
			session->backend = KIKI_VIDEO_BACKEND_MEDIA_FOUNDATION_D3D11;
			return 1;
		}
		break;
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	case KIKI_VIDEO_BACKEND_FFMPEG_VAAPI:
		if (manager->hardware_backend_available && manager->va_context) {
			/* Allocate one spare surface above the per-pool retention cap so
			 * fixed-size VAAPI pools always have a free decode target before
			 * publish_owned_frame_locked() evicts or rejects the output. */
			uint32_t va_extra_frames =
				(manager->max_frame_slots < KIKI_VIDEO_VA_MAX_EXTRA_HW_FRAMES
					? manager->max_frame_slots
					: KIKI_VIDEO_VA_MAX_EXTRA_HW_FRAMES) + UINT32_C(1);
			if (kiki_video_va_session_create(manager->va_context, session->codec_id,
				    session->config_annexb, session->config_annexb_bytes,
				    va_extra_frames, &session->va_session,
				    error, sizeof(error)) == 0) {
				session->backend = KIKI_VIDEO_BACKEND_FFMPEG_VAAPI;
				session->va_pool_id = ++manager->next_va_pool_id;
				return 1;
			}
		}
		break;
#endif
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
	case KIKI_VIDEO_BACKEND_VIDEOTOOLBOX:
		if (manager->hardware_backend_available && manager->vt_context &&
		    kiki_video_vt_session_create(manager->vt_context, session->codec_id,
			    session->config_annexb, session->config_annexb_bytes,
			    manager->max_frame_slots, &session->vt_session,
			    error, sizeof(error)) == 0) {
			session->backend = KIKI_VIDEO_BACKEND_VIDEOTOOLBOX;
			return 1;
		}
		break;
#endif
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	case KIKI_VIDEO_BACKEND_OPENH264:
		/* This initializer preserves load errors and reports its own failure. */
		return initialize_openh264_decoder(manager, session);
#endif
	default:
		break;
	}
	if (error[0])
		manager_set_error(manager, "Selected video backend %u could not open %s stream %u: %s",
			(unsigned)manager->selected_backend, video_codec_name(session->codec_id),
			session->stream_cookie, error);
	else if (manager->backend_available)
		manager_set_error(manager, "Selected video backend %u could not open %s stream %u",
			(unsigned)manager->selected_backend, video_codec_name(session->codec_id),
			session->stream_cookie);
	return 0;
}

static int initialize_session_decoder(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	int initialized = initialize_session_decoder_backends(manager, session);

	/* process_config skips bring-up for a byte-identical config that already
	 * failed (the guest retries rejected configs at storm rate). */
	session->config_failed = !initialized;
	return initialized;
}

#if defined(_WIN32) && defined(_MSC_VER)
#define KIKI_VIDEO_CONTAIN_CRASHES 1
#endif

static void contain_backend_crash(kiki_video_manager_t *manager,
	kiki_video_session_t *session, const char *backend);

/* Keep negotiated hardware/device state alive when a backend exposes an
 * in-place DPB flush. This is the common reset path for explicit guest flushes
 * and packet discontinuities; unsupported or failed flushes rebuild below. */
static int flush_session_decoder_in_place(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	(void)manager;
	(void)session;
#if defined(KIKI_HAVE_FFMPEG_D3D11)
	if (session->backend == KIKI_VIDEO_BACKEND_FFMPEG_D3D11 && session->ff_d3d11_session) {
		char error[KIKI_VIDEO_ERROR_CAPACITY] = "";
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
		__try {
#endif
		return kiki_video_ff_d3d11_session_flush(session->ff_d3d11_session, error, sizeof(error)) == 0;
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			contain_backend_crash(manager, session, "FFmpeg D3D11");
			return 0;
		}
#endif
	}
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	if (session->backend == KIKI_VIDEO_BACKEND_FFMPEG_VAAPI &&
		session->va_session) {
		kiki_video_va_session_flush(session->va_session);
		return 1;
	}
#endif
#if defined(_WIN32)
	if (session->backend == KIKI_VIDEO_BACKEND_MEDIA_FOUNDATION_D3D11 &&
		session->mf_session) {
		char error[KIKI_VIDEO_ERROR_CAPACITY];
		if (kiki_video_mf_session_flush(
			session->mf_session, error, sizeof(error)) == 0) {
			return 1;
		}
	}
#endif
#if defined(KIKI_HAVE_FFMPEG_PACKET)
	if (session->backend == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE &&
		session->ff_session) {
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
		__try {
			kiki_video_ff_session_flush(session->ff_session);
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			contain_backend_crash(manager, session, "FFmpeg");
			return 0;
		}
#else
		kiki_video_ff_session_flush(session->ff_session);
#endif
		return 1;
	}
#endif
	return 0;
}

static int reset_session_decoder(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	kiki_video_backend_t previous_backend = session->backend;
	if (flush_session_decoder_in_place(manager, session)) {
		return 1;
	}
	if (previous_backend != KIKI_VIDEO_BACKEND_NONE &&
	    session->backend == KIKI_VIDEO_BACKEND_NONE)
		return 0;
	return initialize_session_decoder(manager, session);
}

static void token_fifo_clear(kiki_video_session_t *session)
{
	session->token_head = 0;
	session->token_count = 0;
}

static uint64_t token_output_timestamp(
	const kiki_video_token_entry_t *entry)
{
	int64_t value = entry->pts != INT64_MIN ? entry->pts : entry->dts;
	return (uint64_t)value;
}

static void token_fifo_push(kiki_video_manager_t *manager,
	kiki_video_session_t *session, uint32_t token, uint64_t timestamp_ns,
	int64_t pts, int64_t dts)
{
	uint32_t tail;

	if (session->token_count == KIKI_VIDEO_TOKEN_FIFO_CAPACITY) {
		session->token_head = (session->token_head + 1u) %
			KIKI_VIDEO_TOKEN_FIFO_CAPACITY;
		--session->token_count;
		increment_counter(manager, &manager->stats.dropped_tokens);
	}
	tail = (session->token_head + session->token_count) %
		KIKI_VIDEO_TOKEN_FIFO_CAPACITY;
	session->tokens[tail].token = token;
	session->tokens[tail].timestamp_ns = timestamp_ns;
	session->tokens[tail].pts = pts;
	session->tokens[tail].dts = dts;
	++session->token_count;
}

static int token_fifo_pop(kiki_video_session_t *session,
	kiki_video_token_entry_t *entry)
{
	if (session->token_count == 0) {
		return 0;
	}
	*entry = session->tokens[session->token_head];
	session->token_head = (session->token_head + 1u) %
		KIKI_VIDEO_TOKEN_FIFO_CAPACITY;
	--session->token_count;
	return 1;
}

static int token_fifo_take_position(kiki_video_session_t *session,
	uint32_t position, kiki_video_token_entry_t *entry)
{
	uint32_t index = (session->token_head + position) %
		KIKI_VIDEO_TOKEN_FIFO_CAPACITY;
	uint32_t shifted;

	*entry = session->tokens[index];
	for (shifted = position; shifted + 1u < session->token_count; ++shifted) {
		uint32_t destination = (session->token_head + shifted) %
			KIKI_VIDEO_TOKEN_FIFO_CAPACITY;
		uint32_t source = (destination + 1u) %
			KIKI_VIDEO_TOKEN_FIFO_CAPACITY;
		session->tokens[destination] = session->tokens[source];
	}
	--session->token_count;
	return 1;
}

static int token_fifo_take_timestamp(kiki_video_session_t *session,
	uint64_t timestamp_ns, kiki_video_token_entry_t *entry)
{
	uint32_t position;

	for (position = 0; position < session->token_count; ++position) {
		uint32_t index = (session->token_head + position) %
			KIKI_VIDEO_TOKEN_FIFO_CAPACITY;
		if (session->tokens[index].timestamp_ns / 100u ==
			timestamp_ns / 100u) {
			return token_fifo_take_position(session, position, entry);
		}
	}
	return 0;
}

static int token_fifo_take_packet_timestamp(kiki_video_session_t *session,
	int64_t timestamp, kiki_video_token_entry_t *entry)
{
	uint32_t position;

	if (timestamp == INT64_MIN)
		return 0;
	for (position = 0; position < session->token_count; ++position) {
		uint32_t index = (session->token_head + position) %
			KIKI_VIDEO_TOKEN_FIFO_CAPACITY;
		if (session->tokens[index].pts == timestamp)
			return token_fifo_take_position(session, position, entry);
	}
	for (position = 0; position < session->token_count; ++position) {
		uint32_t index = (session->token_head + position) %
			KIKI_VIDEO_TOKEN_FIFO_CAPACITY;
		if (session->tokens[index].dts == timestamp)
			return token_fifo_take_position(session, position, entry);
	}
	return 0;
}

#if defined(KIKI_TEST_OPENH264_REFERENCE)
static void token_fifo_pop_back(kiki_video_session_t *session)
{
	if (session->token_count > 0) {
		--session->token_count;
	}
}
#endif

/* ---- Backend crash containment. -------------------------------------------
 * Decode/drain calls cross into external decoder DLLs that have crashed the
 * host process in the field (badaddr 0x1/-1 after flush timeouts; the
 * Store-MFT null deref). Under MSVC every DLL-boundary call below runs inside
 * an SEH guard: a hardware fault fails the SESSION, not the process. The
 * crashed backend is abandoned un-freed — its state is suspect and a destroy
 * call could fault again; one leaked session is the containment price. No
 * manager lock is held at any guarded call site. Non-MSVC hosts (where the
 * crash evidence does not exist) take the direct call. */

static void abandon_session_decoder(kiki_video_session_t *session)
{
#if defined(KIKI_HAVE_FFMPEG_D3D11)
	session->ff_d3d11_session = NULL;
#endif
#if defined(_WIN32)
	session->mf_session = NULL;
#endif
#if defined(KIKI_HAVE_FFMPEG_PACKET)
	session->ff_session = NULL;
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	session->va_session = NULL;
#endif
	session->va_pool_id = 0;
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
	session->vt_session = NULL;
#endif
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	session->decoder = NULL;
#endif
	session->backend = KIKI_VIDEO_BACKEND_NONE;
}

static void contain_backend_crash(kiki_video_manager_t *manager,
	kiki_video_session_t *session, const char *backend)
{
	manager_set_error(manager,
		"%s stream %u decoder crashed (contained); session failed",
		backend, session->stream_cookie);
	abandon_session_decoder(session);
	record_native_failure(manager, session->stream_cookie);
	increment_counter(manager, &manager->stats.decode_errors);
}

static void fail_session_decoder(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	/* A contained DLL crash already abandoned its unsafe decoder and counted
	 * the failure. Never try to destroy that object or substitute a decoder. */
	int decoder_was_owned = session->backend != KIKI_VIDEO_BACKEND_NONE;
	destroy_session_decoder(manager, session);
	token_fifo_clear(session);
	clear_stream_frames(manager, session->stream_cookie);
	session->config_failed = 1;
	set_stream_terminal(manager, session->stream_cookie, 2);
	if (decoder_was_owned)
		increment_counter(manager, &manager->stats.decode_errors);
}

#if defined(KIKI_TEST_OPENH264_REFERENCE)
static DECODING_STATE guarded_openh264_decode(ISVCDecoder *decoder,
	const unsigned char *annexb, int annexb_bytes, unsigned char **planes,
	SBufferInfo *information, int *crashed)
{
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
	__try {
		return (*decoder)->DecodeFrameNoDelay(decoder, annexb,
			annexb_bytes, planes, information);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		*crashed = 1;
		return dsInvalidArgument;
	}
#else
	(void)crashed;
	return (*decoder)->DecodeFrameNoDelay(decoder, annexb,
		annexb_bytes, planes, information);
#endif
}

static DECODING_STATE guarded_openh264_flush(ISVCDecoder *decoder,
	unsigned char **planes, SBufferInfo *information, int *crashed)
{
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
	__try {
		return (*decoder)->FlushFrame(decoder, planes, information);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		*crashed = 1;
		return dsInvalidArgument;
	}
#else
	(void)crashed;
	return (*decoder)->FlushFrame(decoder, planes, information);
#endif
}
#endif

#if defined(_WIN32)
static int guarded_mf_decode(kiki_video_mf_session_t *mf_session,
	const uint8_t *annexb, size_t annexb_bytes, uint64_t timestamp_ns,
	kiki_video_mf_frame_t *frames, uint32_t max_frames,
	uint32_t *frame_count, char *error, size_t error_bytes, int *crashed)
{
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
	__try {
		return kiki_video_mf_session_decode(mf_session, annexb,
			annexb_bytes, timestamp_ns, frames, max_frames,
			frame_count, error, error_bytes);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		*crashed = 1;
		return -1;
	}
#else
	(void)crashed;
	return kiki_video_mf_session_decode(mf_session, annexb, annexb_bytes,
		timestamp_ns, frames, max_frames, frame_count, error, error_bytes);
#endif
}

static int guarded_mf_drain(kiki_video_mf_session_t *mf_session,
	kiki_video_mf_frame_t *frames, uint32_t max_frames,
	uint32_t *frame_count, char *error, size_t error_bytes, int *crashed)
{
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
	__try {
		return kiki_video_mf_session_drain(mf_session, frames, max_frames,
			frame_count, error, error_bytes);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		*crashed = 1;
		return -1;
	}
#else
	(void)crashed;
	return kiki_video_mf_session_drain(mf_session, frames, max_frames,
		frame_count, error, error_bytes);
#endif
}
#endif

#if defined(KIKI_HAVE_FFMPEG_PACKET)
static int guarded_ff_decode(kiki_video_ff_session_t *ff_session,
	const uint8_t *annexb, size_t annexb_bytes, uint64_t correlation_ns,
	int64_t pts, int64_t dts, uint32_t av_packet_flags,
	uint32_t time_base_num, uint32_t time_base_den,
	kiki_video_ff_frame_t *frames, uint32_t max_frames,
	uint32_t *frame_count, char *error, size_t error_bytes, int *crashed)
{
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
	__try {
		return kiki_video_ff_session_decode(ff_session, annexb,
			annexb_bytes, correlation_ns, pts, dts, av_packet_flags,
			time_base_num, time_base_den, frames, max_frames,
			frame_count, error, error_bytes);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		*crashed = 1;
		return -1;
	}
#else
	(void)crashed;
	return kiki_video_ff_session_decode(ff_session, annexb, annexb_bytes,
		correlation_ns, pts, dts, av_packet_flags,
		time_base_num, time_base_den, frames, max_frames, frame_count,
		error, error_bytes);
#endif
}

static int guarded_ff_drain(kiki_video_ff_session_t *ff_session,
	kiki_video_ff_frame_t *frames, uint32_t max_frames,
	uint32_t *frame_count, char *error, size_t error_bytes, int *crashed)
{
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
	__try {
		return kiki_video_ff_session_drain(ff_session, frames, max_frames,
			frame_count, error, error_bytes);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		*crashed = 1;
		return -1;
	}
#else
	(void)crashed;
	return kiki_video_ff_session_drain(ff_session, frames, max_frames,
		frame_count, error, error_bytes);
#endif
}
#endif /* KIKI_HAVE_FFMPEG_PACKET */

#if defined(_WIN32)
static int process_mf_packet(kiki_video_manager_t *manager,
	kiki_video_session_t *session, const uint8_t *annexb,
	size_t annexb_bytes, uint64_t timestamp_ns)
{
	kiki_video_mf_frame_t frames[KIKI_VIDEO_MF_MAX_OUTPUT_FRAMES];
	uint32_t frame_count = 0;
	uint32_t index;
	int crashed = 0;
	char error[KIKI_VIDEO_ERROR_CAPACITY];

	if (guarded_mf_decode(session->mf_session, annexb,
		annexb_bytes, timestamp_ns, frames,
		KIKI_VIDEO_MF_MAX_OUTPUT_FRAMES, &frame_count,
		error, sizeof(error), &crashed) != 0) {
		if (crashed) {
			contain_backend_crash(manager, session, "Media Foundation");
			return 0;
		}
		manager_set_error(manager, "Media Foundation %s stream %u failed (%s); session failed",
			video_codec_name(session->codec_id), session->stream_cookie,
			error[0] ? error : "unknown error");
		log_native_failure(session, "Media Foundation", error, "session failed");
		return 0;
	}
	for (index = 0; index < frame_count; ++index) {
		kiki_video_token_entry_t output_token;
		kiki_video_status_t status;

		if (!token_fifo_take_timestamp(session, frames[index].timestamp_ns,
			&output_token) && !token_fifo_pop(session, &output_token)) {
			increment_counter(manager, &manager->stats.dropped_tokens);
			kiki_video_mf_frame_release(&frames[index]);
			continue;
		}
		status = publish_owned_mf_frame(manager, session->stream_cookie,
			output_token.token, token_output_timestamp(&output_token),
			&frames[index]);
		if (status != KIKI_VIDEO_STATUS_OK) {
			increment_counter(manager, &manager->stats.decode_errors);
		}
		kiki_video_mf_frame_release(&frames[index]);
	}
	return 1;
}

#endif

#if defined(KIKI_HAVE_FFMPEG_PACKET)
static int process_ff_packet(kiki_video_manager_t *manager,
	kiki_video_session_t *session, const uint8_t *annexb,
	size_t annexb_bytes, uint64_t correlation_ns,
	int64_t pts, int64_t dts, uint32_t av_packet_flags,
	uint32_t time_base_num, uint32_t time_base_den)
{
	kiki_video_ff_frame_t frames[KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES];
	uint32_t frame_count = 0;
	uint32_t index;
	int crashed = 0;
	char error[KIKI_VIDEO_ERROR_CAPACITY];

	if (guarded_ff_decode(session->ff_session, annexb,
		annexb_bytes, correlation_ns, pts, dts, av_packet_flags,
		time_base_num, time_base_den, frames,
		KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, &frame_count,
		error, sizeof(error), &crashed) != 0) {
		if (crashed) {
			contain_backend_crash(manager, session, "FFmpeg");
			return 0;
		}
		manager_set_error(manager, "FFmpeg %s stream %u failed (%s); session failed",
			video_codec_name(session->codec_id), session->stream_cookie,
			error[0] ? error : "unknown error");
		log_native_failure(session, "FFmpeg", error, "session failed");
		return 0;
	}
	for (index = 0; index < frame_count; ++index) {
		kiki_video_token_entry_t output_token;
		kiki_video_status_t status;

		if (!token_fifo_take_packet_timestamp(
			session, frames[index].packet_timestamp, &output_token) &&
			!token_fifo_take_timestamp(session, frames[index].timestamp_ns,
			&output_token) && !token_fifo_pop(session, &output_token)) {
			increment_counter(manager, &manager->stats.dropped_tokens);
			kiki_video_ff_frame_release(&frames[index]);
			continue;
		}
		status = publish_owned_rgba(manager, session->stream_cookie,
			output_token.token, token_output_timestamp(&output_token),
			frames[index].width, frames[index].height,
			frames[index].rgba, frames[index].rgba_bytes);
		frames[index].rgba = NULL;
		if (status != KIKI_VIDEO_STATUS_OK) {
			increment_counter(manager, &manager->stats.decode_errors);
		}
	}
	return 1;
}
#endif

#if defined(KIKI_HAVE_FFMPEG_VAAPI)
static int process_va_packet(kiki_video_manager_t *manager,
	kiki_video_session_t *session, const uint8_t *annexb,
	size_t annexb_bytes, uint64_t correlation_ns,
	int64_t pts, int64_t dts, uint32_t av_packet_flags,
	uint32_t time_base_num, uint32_t time_base_den)
{
	kiki_video_va_frame_t frames[KIKI_VIDEO_VA_MAX_OUTPUT_FRAMES];
	uint32_t frame_count = 0;
	uint32_t index;
	char error[KIKI_VIDEO_ERROR_CAPACITY];

	if (kiki_video_va_session_decode(session->va_session, annexb,
		annexb_bytes, correlation_ns, pts, dts, av_packet_flags,
		time_base_num, time_base_den, frames,
		KIKI_VIDEO_VA_MAX_OUTPUT_FRAMES, &frame_count,
		error, sizeof(error)) != 0) {
		manager_set_error(manager, "FFmpeg VAAPI %s stream %u failed (%s); session failed",
			video_codec_name(session->codec_id), session->stream_cookie,
			error[0] ? error : "unknown error");
		log_native_failure(session, "FFmpeg VAAPI", error, "session failed");
		return 0;
	}
	for (index = 0; index < frame_count; ++index) {
		kiki_video_token_entry_t output_token;
		kiki_video_status_t status;

		if (!token_fifo_take_packet_timestamp(
			session, frames[index].packet_timestamp, &output_token) &&
			!token_fifo_take_timestamp(session, frames[index].timestamp_ns,
			&output_token) && !token_fifo_pop(session, &output_token)) {
			increment_counter(manager, &manager->stats.dropped_tokens);
			kiki_video_va_frame_release(&frames[index]);
			continue;
		}
		status = publish_owned_va_frame(manager, session->stream_cookie,
			session->va_pool_id, output_token.token,
			token_output_timestamp(&output_token), &frames[index]);
		if (status != KIKI_VIDEO_STATUS_OK) {
			increment_counter(manager, &manager->stats.decode_errors);
		}
		kiki_video_va_frame_release(&frames[index]);
	}
	return 1;
}
#endif

#if defined(KIKI_HAVE_VIDEOTOOLBOX)
static int process_vt_packet(kiki_video_manager_t *manager,
	kiki_video_session_t *session, const uint8_t *annexb,
	size_t annexb_bytes, uint64_t timestamp_ns)
{
	kiki_video_vt_frame_t frames[KIKI_VIDEO_VT_MAX_OUTPUT_FRAMES];
	uint32_t frame_count = 0;
	uint32_t index;
	char error[KIKI_VIDEO_ERROR_CAPACITY];

	if (kiki_video_vt_session_decode(session->vt_session, annexb,
		annexb_bytes, timestamp_ns, frames,
		KIKI_VIDEO_VT_MAX_OUTPUT_FRAMES, &frame_count,
		error, sizeof(error)) != 0) {
		manager_set_error(manager, "VideoToolbox %s stream %u failed (%s); session failed",
			video_codec_name(session->codec_id), session->stream_cookie,
			error[0] ? error : "unknown error");
		log_native_failure(session, "VideoToolbox", error, "session failed");
		return 0;
	}
	for (index = 0; index < frame_count; ++index) {
		kiki_video_token_entry_t output_token;
		kiki_video_status_t status;

		if (!token_fifo_take_timestamp(session, frames[index].timestamp_ns,
			&output_token) && !token_fifo_pop(session, &output_token)) {
			increment_counter(manager, &manager->stats.dropped_tokens);
			kiki_video_vt_frame_release(&frames[index]);
			continue;
		}
		status = publish_owned_vt_frame(manager, session->stream_cookie,
			output_token.token, token_output_timestamp(&output_token),
			&frames[index]);
		if (status != KIKI_VIDEO_STATUS_OK) {
			increment_counter(manager, &manager->stats.decode_errors);
		}
		kiki_video_vt_frame_release(&frames[index]);
	}
	return 1;
}
#endif

#if defined(KIKI_TEST_OPENH264_REFERENCE)
static int publish_openh264_output(kiki_video_manager_t *manager,
	kiki_video_session_t *session, unsigned char *planes[3],
	const SBufferInfo *information)
{
	kiki_video_token_entry_t output_token;
	const uint8_t *i420_planes[3];
	uint8_t *rgba = NULL;
	uint32_t rgba_bytes = 0;
	kiki_video_status_t status;

	if (!token_fifo_take_timestamp(session,
			(uint64_t)information->uiOutYuvTimeStamp, &output_token)) {
		/* The decoder's timestamp matched no queued packet. Fall back to the
		 * oldest token, but count it so a pairing regression is visible. */
		increment_counter(manager, &manager->stats.dropped_tokens);
		if (!token_fifo_pop(session, &output_token))
			return 0;
	}
	i420_planes[0] = planes[0] ? planes[0] : information->pDst[0];
	i420_planes[1] = planes[1] ? planes[1] : information->pDst[1];
	i420_planes[2] = planes[2] ? planes[2] : information->pDst[2];
	status = convert_i420_to_rgba(
		i420_planes, information, &rgba, &rgba_bytes);
	if (status != KIKI_VIDEO_STATUS_OK) {
		increment_counter(manager, &manager->stats.decode_errors);
		return 0;
	}
	uint32_t width =
		(uint32_t)information->UsrData.sSystemBuffer.iWidth;
	uint32_t height =
		(uint32_t)information->UsrData.sSystemBuffer.iHeight;
	status = publish_owned_rgba(manager, session->stream_cookie,
		output_token.token, token_output_timestamp(&output_token),
		width, height, rgba, rgba_bytes);
	if (status != KIKI_VIDEO_STATUS_OK) {
		increment_counter(manager, &manager->stats.decode_errors);
		return 0;
	}
	return 1;
}

static int process_openh264_drain(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	for (uint32_t count = 0; count < manager->max_frame_slots; ++count) {
		unsigned char *planes[3] = { NULL, NULL, NULL };
		SBufferInfo information;
		int crashed = 0;
		memset(&information, 0, sizeof(information));
		DECODING_STATE state = guarded_openh264_flush(
			session->decoder, planes, &information, &crashed);
		if (crashed) {
			contain_backend_crash(manager, session, "OpenH264");
			return 0;
		}
		if (state != dsErrorFree && state != dsFramePending) {
			increment_counter(manager, &manager->stats.decode_errors);
			return 0;
		}
		if (information.iBufferStatus != 1)
			return 1;
		if (!publish_openh264_output(
			manager, session, planes, &information))
			return 0;
	}
	manager_set_error(manager,
		"OpenH264 stream %u exceeded the bounded drain output",
		session->stream_cookie);
	increment_counter(manager, &manager->stats.decode_errors);
	return 0;
}
#endif

#if defined(_WIN32)
static int process_mf_drain(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	kiki_video_mf_frame_t frames[KIKI_VIDEO_MF_MAX_OUTPUT_FRAMES];
	uint32_t frame_count = 0;
	int crashed = 0;
	char error[KIKI_VIDEO_ERROR_CAPACITY];
	if (guarded_mf_drain(session->mf_session, frames,
		KIKI_VIDEO_MF_MAX_OUTPUT_FRAMES, &frame_count,
		error, sizeof(error), &crashed) != 0) {
		if (crashed) {
			contain_backend_crash(manager, session, "Media Foundation");
			return 0;
		}
		manager_set_error(manager, "Media Foundation stream %u drain failed (%s)",
			session->stream_cookie, error[0] ? error : "unknown error");
		return 0;
	}
	for (uint32_t index = 0; index < frame_count; ++index) {
		kiki_video_token_entry_t output_token;
		if (!token_fifo_take_timestamp(session, frames[index].timestamp_ns,
			&output_token) && !token_fifo_pop(session, &output_token)) {
			kiki_video_mf_frame_release(&frames[index]);
			increment_counter(manager, &manager->stats.dropped_tokens);
			continue;
		}
		kiki_video_status_t status = publish_owned_mf_frame(
			manager, session->stream_cookie, output_token.token,
			token_output_timestamp(&output_token), &frames[index]);
		if (status != KIKI_VIDEO_STATUS_OK)
			increment_counter(manager, &manager->stats.decode_errors);
		kiki_video_mf_frame_release(&frames[index]);
	}
	return 1;
}

#endif

#if defined(KIKI_HAVE_FFMPEG_PACKET)
static int process_ff_drain(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	kiki_video_ff_frame_t frames[KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES];
	uint32_t frame_count = 0;
	int crashed = 0;
	char error[KIKI_VIDEO_ERROR_CAPACITY];
	if (guarded_ff_drain(session->ff_session, frames,
		KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, &frame_count,
		error, sizeof(error), &crashed) != 0) {
		if (crashed) {
			contain_backend_crash(manager, session, "FFmpeg");
			return 0;
		}
		manager_set_error(manager, "FFmpeg stream %u drain failed (%s)",
			session->stream_cookie, error[0] ? error : "unknown error");
		return 0;
	}
	for (uint32_t index = 0; index < frame_count; ++index) {
		kiki_video_token_entry_t output_token;
		if (!token_fifo_take_packet_timestamp(
			session, frames[index].packet_timestamp, &output_token) &&
			!token_fifo_take_timestamp(session, frames[index].timestamp_ns,
			&output_token) && !token_fifo_pop(session, &output_token)) {
			kiki_video_ff_frame_release(&frames[index]);
			increment_counter(manager, &manager->stats.dropped_tokens);
			continue;
		}
		kiki_video_status_t status = publish_owned_rgba(
			manager, session->stream_cookie, output_token.token,
			token_output_timestamp(&output_token), frames[index].width,
			frames[index].height, frames[index].rgba,
			frames[index].rgba_bytes);
		frames[index].rgba = NULL;
		if (status != KIKI_VIDEO_STATUS_OK)
			increment_counter(manager, &manager->stats.decode_errors);
	}
	return 1;
}
#endif

#if defined(KIKI_HAVE_FFMPEG_VAAPI)
static int process_va_drain(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	kiki_video_va_frame_t frames[KIKI_VIDEO_VA_MAX_OUTPUT_FRAMES];
	uint32_t frame_count = 0;
	char error[KIKI_VIDEO_ERROR_CAPACITY];
	if (kiki_video_va_session_drain(session->va_session, frames,
		KIKI_VIDEO_VA_MAX_OUTPUT_FRAMES, &frame_count,
		error, sizeof(error)) != 0) {
		manager_set_error(manager, "FFmpeg VAAPI stream %u drain failed (%s)",
			session->stream_cookie, error[0] ? error : "unknown error");
		return 0;
	}
	for (uint32_t index = 0; index < frame_count; ++index) {
		kiki_video_token_entry_t output_token;
		if (!token_fifo_take_packet_timestamp(
			session, frames[index].packet_timestamp, &output_token) &&
			!token_fifo_take_timestamp(session, frames[index].timestamp_ns,
			&output_token) && !token_fifo_pop(session, &output_token)) {
			kiki_video_va_frame_release(&frames[index]);
			increment_counter(manager, &manager->stats.dropped_tokens);
			continue;
		}
		kiki_video_status_t status = publish_owned_va_frame(
			manager, session->stream_cookie, session->va_pool_id,
			output_token.token, token_output_timestamp(&output_token),
			&frames[index]);
		if (status != KIKI_VIDEO_STATUS_OK)
			increment_counter(manager, &manager->stats.decode_errors);
		kiki_video_va_frame_release(&frames[index]);
	}
	return 1;
}
#endif

#if defined(KIKI_HAVE_VIDEOTOOLBOX)
static int process_vt_drain(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	kiki_video_vt_frame_t frames[KIKI_VIDEO_VT_MAX_OUTPUT_FRAMES];
	uint32_t frame_count = 0;
	char error[KIKI_VIDEO_ERROR_CAPACITY];
	if (kiki_video_vt_session_drain(session->vt_session, frames,
		KIKI_VIDEO_VT_MAX_OUTPUT_FRAMES, &frame_count,
		error, sizeof(error)) != 0) {
		manager_set_error(manager, "VideoToolbox stream %u drain failed (%s)",
			session->stream_cookie, error[0] ? error : "unknown error");
		return 0;
	}
	for (uint32_t index = 0; index < frame_count; ++index) {
		kiki_video_token_entry_t output_token;
		if (!token_fifo_take_timestamp(session, frames[index].timestamp_ns,
			&output_token) && !token_fifo_pop(session, &output_token)) {
			kiki_video_vt_frame_release(&frames[index]);
			increment_counter(manager, &manager->stats.dropped_tokens);
			continue;
		}
		kiki_video_status_t status = publish_owned_vt_frame(
			manager, session->stream_cookie, output_token.token,
			token_output_timestamp(&output_token), &frames[index]);
		if (status != KIKI_VIDEO_STATUS_OK)
			increment_counter(manager, &manager->stats.decode_errors);
		kiki_video_vt_frame_release(&frames[index]);
	}
	return 1;
}
#endif

#if defined(KIKI_HAVE_FFMPEG_D3D11)
/* Decode and drain share the same owned-texture publication and token contract. */
static int process_ff_d3d11_output(kiki_video_manager_t *manager, kiki_video_session_t *session,
	const uint8_t *annexb, size_t annexb_bytes, uint64_t correlation_ns,
	int64_t pts, int64_t dts, uint32_t packet_flags,
	uint32_t time_base_num, uint32_t time_base_den, int draining)
{
	kiki_video_ff_d3d11_frame_t frames[KIKI_VIDEO_FF_D3D11_MAX_OUTPUT_FRAMES] = {{0}};
	uint32_t frame_count = 0;
	char error[KIKI_VIDEO_ERROR_CAPACITY] = "";
	int result;
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
	__try {
#endif
		result = draining
			? kiki_video_ff_d3d11_session_drain(session->ff_d3d11_session, frames,
				KIKI_VIDEO_FF_D3D11_MAX_OUTPUT_FRAMES, &frame_count, error, sizeof(error))
			: kiki_video_ff_d3d11_session_decode(session->ff_d3d11_session, annexb, annexb_bytes,
				correlation_ns, pts, dts, packet_flags, time_base_num, time_base_den, frames,
				KIKI_VIDEO_FF_D3D11_MAX_OUTPUT_FRAMES, &frame_count, error, sizeof(error));
#if defined(KIKI_VIDEO_CONTAIN_CRASHES)
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		contain_backend_crash(manager, session, "FFmpeg D3D11");
		return 0;
	}
#endif
	if (result != 0) {
		manager_set_error(manager, "FFmpeg D3D11 stream %u %s failed: %s",
			session->stream_cookie, draining ? "drain" : "decode", error);
		return 0;
	}
	for (uint32_t frame_index = 0; frame_index < frame_count; ++frame_index) {
		kiki_video_ff_d3d11_frame_t *frame = &frames[frame_index];
		kiki_video_token_entry_t output_token;
		if (!token_fifo_take_packet_timestamp(session, frame->packet_timestamp, &output_token) &&
			!token_fifo_take_timestamp(session, frame->timestamp_ns, &output_token) &&
			!token_fifo_pop(session, &output_token)) {
			increment_counter(manager, &manager->stats.dropped_tokens);
			kiki_video_ff_d3d11_frame_release(frame);
			continue;
		}
		kiki_video_mf_frame_t native_frame;
		memset(&native_frame, 0, sizeof(native_frame));
		native_frame.texture = frame->texture;
		native_frame.pooled_surface = frame->pooled_surface;
		native_frame.retain_surface = frame->retain_surface;
		native_frame.release_surface = frame->release_surface;
		native_frame.discard_surface = frame->discard_surface;
		native_frame.surface_id = frame->surface_id;
		native_frame.width = frame->width;
		native_frame.height = frame->height;
		native_frame.storage_bytes = frame->storage_bytes;
		native_frame.timestamp_ns = frame->timestamp_ns;
		frame->texture = NULL;
		frame->pooled_surface = NULL;
		frame->retain_surface = NULL;
		frame->release_surface = NULL;
		frame->discard_surface = NULL;
		frame->surface_id = 0;
		if (publish_owned_mf_frame(manager, session->stream_cookie, output_token.token,
			token_output_timestamp(&output_token), &native_frame) != KIKI_VIDEO_STATUS_OK)
			increment_counter(manager, &manager->stats.decode_errors);
		kiki_video_ff_d3d11_frame_release(frame);
	}
	return 1;
}
#endif

static int process_video_drain(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	switch (session->backend) {
#if defined(KIKI_HAVE_FFMPEG_D3D11)
	case KIKI_VIDEO_BACKEND_FFMPEG_D3D11:
		return session->ff_d3d11_session
			? process_ff_d3d11_output(manager, session, NULL, 0, 0, 0, 0, 0, 0, 0, 1) : 0;
#endif
#if defined(_WIN32)
	case KIKI_VIDEO_BACKEND_MEDIA_FOUNDATION_D3D11:
		return session->mf_session
			? process_mf_drain(manager, session) : 0;
#endif
#if defined(KIKI_HAVE_FFMPEG_PACKET)
	case KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE:
		return session->ff_session
			? process_ff_drain(manager, session) : 0;
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	case KIKI_VIDEO_BACKEND_FFMPEG_VAAPI:
		return process_va_drain(manager, session);
#endif
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
	case KIKI_VIDEO_BACKEND_VIDEOTOOLBOX:
		return process_vt_drain(manager, session);
#endif
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	case KIKI_VIDEO_BACKEND_OPENH264:
		return session->decoder
			? process_openh264_drain(manager, session) : 0;
#endif
	default:
		return 0;
	}
}

static const char *video_codec_name(uint32_t codec_id)
{
	switch (codec_id) {
	case KIKI_VIDEO_CODEC_H264: return "H.264";
	case KIKI_VIDEO_CODEC_HEVC: return "HEVC";
	default: return "unsupported";
	}
}

/* An extension attached to the manager may add wire formats. Validate the
 * original message before routing the operation to the shared decoder. A
 * manager without one rejects every unassigned operation. */
typedef kiki_video_stream_config_t video_stream_config_t;

static const kiki_video_extension_t standard_protocol = {0};

static uint16_t video_operation(const kiki_video_manager_t *manager, uint16_t op)
{
	return manager->extension->operation ? manager->extension->operation(op) : op;
}

kiki_video_status_t kiki_video_avcc_config_check(const uint8_t *avcc, size_t avcc_bytes)
{
	size_t annexb_bytes = 0;
	uint8_t nal_length_bytes = 0;
	return parse_avcc_config(avcc, avcc_bytes, NULL, &annexb_bytes, &nal_length_bytes);
}

kiki_video_status_t kiki_video_hvcc_config_check(const uint8_t *hvcc, size_t hvcc_bytes)
{
	size_t annexb_bytes = 0;
	uint8_t nal_length_bytes = 0;
	return parse_hvcc_config(hvcc, hvcc_bytes, NULL, &annexb_bytes, &nal_length_bytes);
}

#if defined(KIKI_HAVE_FFMPEG_VAAPI)
static int va_pool_has_retained_frames(kiki_video_manager_t *manager,
	uint64_t va_pool_id)
{
	uint32_t index;
	int retained = 0;

	if (va_pool_id == 0)
		return 0;
	host_mutex_lock(&manager->lock);
	for (index = 0; index < manager->max_frame_slots; ++index) {
		const kiki_video_frame_slot_t *slot = &manager->frames[index];
		if (frame_slot_occupied(slot) &&
		    slot->frame_kind == KIKI_VIDEO_FRAME_DMABUF_NV12 &&
		    slot->va_pool_id == va_pool_id) {
			retained = 1;
			break;
		}
	}
	host_mutex_unlock(&manager->lock);
	return retained;
}
#endif

/* Reuse a parked decoder whose configuration matches. Only managers whose
 * extension sets decoder_pool_capacity park decoders. */
static kiki_video_session_t *take_pooled_session(
	kiki_video_manager_t *manager, const video_stream_config_t *config)
{
	uint32_t index;
	const uint32_t stream_cookie = config->stream_cookie;

	for (index = 0; index < manager->max_sessions; ++index) {
		kiki_video_session_t *session = &manager->sessions[index];
		if (!session->pooled || session->backend == KIKI_VIDEO_BACKEND_NONE ||
			!session_config_matches(session, config->codec_id,
				config->hevc_profile_idc, config->frame_width,
				config->frame_height, config->annexb, config->annexb_bytes,
				config->nal_length_bytes, 1)) {
			continue;
		}
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
		/* Do not reuse a pooled VAAPI decoder while pinned frames from its
		 * previous stream still hold surfaces from its fixed-size pool. */
		if (session->backend == KIKI_VIDEO_BACKEND_FFMPEG_VAAPI &&
		    va_pool_has_retained_frames(manager, session->va_pool_id)) {
			continue;
		}
#endif
		session->pooled = 0;
		session->stream_cookie = stream_cookie;
		session->last_activity = ++manager->next_session_activity;
		if (!flush_session_decoder_in_place(manager, session)) {
			release_session(manager, session);
			continue;
		}
		/* A pooled decoder has no guest identity. The incoming cookie starts a
		 * new logical generation, so discard only its stale failure mark. */
		forget_native_failure(manager, stream_cookie);
		++manager->session_count;
		host_mutex_lock(&manager->lock);
		manager->stats.session_count = manager->session_count;
		host_mutex_unlock(&manager->lock);
		if (video_timing_enabled()) {
			video_timing_printf(
				"[video-timing] decoder pool reuse stream=%u "
				"codec=%s config=%zuB\n",
				stream_cookie,
				video_codec_name(config->codec_id), config->annexb_bytes);
		}
		return session;
	}
	return NULL;
}

/* A bounded pool of decoders from closed streams, for transports that
 * reopen the same configuration often. Only streams configured through an
 * extension's codec operation are parked; standard streams release their
 * decoder on close. */
static int park_session_decoder(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	kiki_video_session_t *oldest_pooled = NULL;
	uint32_t closed_stream_cookie;
	uint32_t pooled_count = 0;
	uint32_t index;

	if (!session || !session->codec_configured ||
		session->backend == KIKI_VIDEO_BACKEND_NONE ||
		stream_has_native_failure(manager, session->stream_cookie) ||
		!flush_session_decoder_in_place(manager, session)) {
		return 0;
	}
	closed_stream_cookie = session->stream_cookie;
	token_fifo_clear(session);
	note_decoder_reinit(session);
	session->pooled = 1;
	session->stream_cookie = 0;
	session->last_activity = ++manager->next_session_activity;
	if (manager->session_count) {
		--manager->session_count;
	}
	host_mutex_lock(&manager->lock);
	manager->stats.session_count = manager->session_count;
	host_mutex_unlock(&manager->lock);
	if (video_timing_enabled()) {
		video_timing_printf(
			"[video-timing] decoder pool park stream=%u codec=%s config=%zuB\n",
			closed_stream_cookie, video_codec_name(session->codec_id),
			session->config_annexb_bytes);
	}

	for (index = 0; index < manager->max_sessions; ++index) {
		kiki_video_session_t *candidate = &manager->sessions[index];
		if (!candidate->pooled) {
			continue;
		}
		++pooled_count;
		if (!oldest_pooled || candidate->last_activity <
			oldest_pooled->last_activity) {
			oldest_pooled = candidate;
		}
	}
	if (pooled_count > manager->extension->decoder_pool_capacity && oldest_pooled) {
		release_session(manager, oldest_pooled);
	}
	return 1;
}

/* Streams configured through an extension's codec operation also drain
 * delayed frames on an empty non-null packet. Repeated drains after EOF or
 * an error must remain no-ops. */
static int drain_empty_packet(kiki_video_manager_t *manager,
	kiki_video_session_t *session)
{
	if (!session->codec_configured)
		return 0;
	host_mutex_lock(&manager->lock);
	uint8_t terminal = stream_terminal_locked(manager, session->stream_cookie);
	host_mutex_unlock(&manager->lock);
	return terminal == 0;
}

static void process_config(kiki_video_manager_t *manager,
	const uint8_t *payload, size_t payload_bytes, uint16_t config_op)
{
	int timing = video_timing_enabled();
	uint64_t process_started_ns = timing ? host_now_ns() : 0;
	video_stream_config_t setup = {0};
	kiki_video_session_t *session;
	uint8_t previous_terminal_status;
	kiki_video_status_t status;
	int codec_config = config_op != KIKI_VIDEO_OP_CONFIG;
	if (codec_config) {
		if (!manager->extension->config)
			return;
		status = manager->extension->config(config_op, payload, payload_bytes, &setup);
	} else {
		kiki_video_config_payload_t config;
		memcpy(&config, payload, sizeof(config));
		setup.stream_cookie = config.stream_cookie;
		setup.codec_id = KIKI_VIDEO_CODEC_H264;
		status = kiki_video_avcc_config_to_annexb(
			payload + sizeof(config), payload_bytes - sizeof(config),
			&setup.annexb, &setup.annexb_bytes, &setup.nal_length_bytes);
	}
	const uint32_t stream_cookie = setup.stream_cookie;
	const uint32_t codec_id = setup.codec_id;
	if (status != KIKI_VIDEO_STATUS_OK) {
		increment_counter(manager, &manager->stats.decode_errors);
		manager_set_error(manager, "%s video config became invalid in worker",
			video_codec_name(codec_id));
		set_stream_terminal(manager, stream_cookie, 2);
		return;
	}
	uint64_t converted_ns = timing ? host_now_ns() : 0;
	uint8_t requested_codec_configured = codec_config ? 1u : 0u;
	session = find_session(manager, stream_cookie);
	if (!session && codec_config && manager->extension->decoder_pool_capacity)
		session = take_pooled_session(manager, &setup);
	if (!session) {
		session = find_or_create_session(manager, stream_cookie);
	}
	if (!session) {
		free(setup.annexb);
		increment_counter(manager, &manager->stats.decode_errors);
		manager_set_error(manager, "video session limit reached");
		return;
	}
	host_mutex_lock(&manager->lock);
	previous_terminal_status = stream_terminal_locked(manager, stream_cookie);
	set_stream_terminal_locked(manager, stream_cookie, 0);
	host_mutex_unlock(&manager->lock);
	uint64_t session_ready_ns = timing ? host_now_ns() : 0;
	/* Streams re-send an identical config regularly. Rebuilding the decoder
	 * each time is wasted work on every backend and outright harmful for the
	 * hardware ones, whose fresh session then meets a non-IDR packet. Keep the
	 * decoder when nothing changed; the stream still resets its tokens and
	 * published frames below. */
	int config_unchanged = session_config_matches(session, codec_id,
		setup.hevc_profile_idc, setup.frame_width, setup.frame_height, setup.annexb, setup.annexb_bytes,
		setup.nal_length_bytes, requested_codec_configured);
	session->codec_configured = requested_codec_configured;
	if (session->backend != KIKI_VIDEO_BACKEND_NONE && config_unchanged &&
		(!codec_config || previous_terminal_status == 0)) {
		free(setup.annexb);
		token_fifo_clear(session);
		clear_stream_frames(manager, session->stream_cookie);
		/* The kept decoder still holds the previous clip's undelivered
		 * reorder/DPB frames; without a flush they surface on the next
		 * ProcessInput and bind to the NEW clip's first tokens, so the new
		 * video opens on the old video's tail frames. Flush in place
		 * (rebuild only when the backend has no in-place flush) and gate
		 * until the clip's keyframe, mirroring process_reset. */
		if (!reset_session_decoder(manager, session)) {
			increment_counter(manager, &manager->stats.decode_errors);
			set_stream_terminal(manager, stream_cookie, 2);
		}
		note_decoder_reinit(session);
		return;
	}
	/* Repeated failures with identical configuration need no new decoder. */
	if ((codec_config || manager->ff_backend_available) &&
		session->config_failed && config_unchanged) {
		free(setup.annexb);
		token_fifo_clear(session);
		clear_stream_frames(manager, session->stream_cookie);
		set_stream_terminal(manager, stream_cookie, 2);
		return;
	}
	forget_native_failure(manager, session->stream_cookie);
	destroy_session_decoder(manager, session);
	uint64_t decoder_destroyed_ns = timing ? host_now_ns() : 0;
	free(session->config_annexb);
	session->config_annexb = setup.annexb;
	session->config_annexb_bytes = setup.annexb_bytes;
	session->nal_length_bytes = setup.nal_length_bytes;
	session->codec_id = codec_id;
	session->hevc_profile_idc = setup.hevc_profile_idc;
	session->frame_width = setup.frame_width;
	session->frame_height = setup.frame_height;
	token_fifo_clear(session);
	clear_stream_frames(manager, session->stream_cookie);
	int initialized = initialize_session_decoder(manager, session);
	uint64_t decoder_initialized_ns = timing ? host_now_ns() : 0;
	if (!initialized) {
		increment_counter(manager, &manager->stats.decode_errors);
		set_stream_terminal(manager, stream_cookie, 2);
	}
	note_decoder_reinit(session);
	if (timing && codec_id == KIKI_VIDEO_CODEC_HEVC) {
		video_timing_printf(
			"[video-timing] host CONFIG stream=%u frame=%ux%u "
			"convert_us=%llu session_us=%llu destroy_us=%llu "
			"initialize_us=%llu total_us=%llu result=%s\n",
			stream_cookie, setup.frame_width, setup.frame_height,
			(unsigned long long)((converted_ns - process_started_ns) / 1000u),
			(unsigned long long)((session_ready_ns - converted_ns) / 1000u),
			(unsigned long long)((decoder_destroyed_ns - session_ready_ns) / 1000u),
			(unsigned long long)((decoder_initialized_ns - decoder_destroyed_ns) /
				1000u),
			(unsigned long long)((decoder_initialized_ns - process_started_ns) /
				1000u),
			initialized ? "ok" : "failed");
	}
}

static void process_reset(kiki_video_manager_t *manager,
	const uint8_t *payload)
{
	kiki_video_reset_payload_t reset;
	kiki_video_session_t *session;

	memcpy(&reset, payload, sizeof(reset));
	set_stream_terminal(manager, reset.stream_cookie, 0);
	session = find_session(manager, reset.stream_cookie);
	clear_stream_frames(manager, reset.stream_cookie);
	if (!session) {
		return;
	}
	session->last_activity = ++manager->next_session_activity;
	token_fifo_clear(session);
	if (!reset_session_decoder(manager, session)) {
		increment_counter(manager, &manager->stats.decode_errors);
		set_stream_terminal(manager, reset.stream_cookie, 2);
	}
	note_decoder_reinit(session);
}

/* Retire reader-held frames on close. Existing sentinels stay valid
 * until their readers release them. */
static void process_close(kiki_video_manager_t *manager,
	const uint8_t *payload)
{
	kiki_video_reset_payload_t request;
	kiki_video_session_t *session;

	memcpy(&request, payload, sizeof(request));
	set_stream_terminal(manager, request.stream_cookie, 0);
	session = find_session(manager, request.stream_cookie);
	clear_stream_frames(manager, request.stream_cookie);
	if (!session) {
		return;
	}
	token_fifo_clear(session);
	if (manager->extension->decoder_pool_capacity && park_session_decoder(manager, session)) {
		return;
	}
	release_session(manager, session);
	if (manager->session_count) {
		--manager->session_count;
	}
	host_mutex_lock(&manager->lock);
	manager->stats.session_count = manager->session_count;
	host_mutex_unlock(&manager->lock);
}

static int reset_sessions_for_rewind(kiki_video_manager_t *manager)
{
	uint32_t index;
	int success = 1;

	clear_all_stream_frames(manager);
	for (index = 0; index < manager->max_sessions; ++index) {
		kiki_video_session_t *session = &manager->sessions[index];
		if (session->stream_cookie == 0 || session->pooled) {
			continue;
		}
		token_fifo_clear(session);
		if (!initialize_session_decoder(manager, session)) {
			increment_counter(manager, &manager->stats.decode_errors);
			set_stream_terminal(manager, session->stream_cookie, 2);
			success = 0;
		}
		note_decoder_reinit(session);
	}
	return success;
}

static void process_packet(kiki_video_manager_t *manager,
	const uint8_t *payload, size_t payload_bytes, uint16_t packet_op)
{
	kiki_video_decoded_packet_t packet;
	kiki_video_session_t *session;
	uint8_t *annexb = NULL;
	size_t annexb_bytes = 0;
	kiki_video_status_t status;

	memset(&packet, 0, sizeof(packet));
	const int extended = manager->extension->packet &&
		manager->extension->packet(packet_op, payload, &packet);
	if (!extended) {
		kiki_video_packet_payload_t legacy;
		memcpy(&legacy, payload, sizeof(legacy));
		packet.stream_cookie = legacy.stream_cookie;
		packet.token = legacy.token;
		packet.timestamp_ns = legacy.timestamp_ns;
		packet.pts = (int64_t)legacy.timestamp_ns;
		packet.dts = (int64_t)legacy.timestamp_ns;
		packet.flags = legacy.flags;
		packet.encoded_bytes = legacy.encoded_bytes;
		packet.time_base_num = 1;
		packet.time_base_den = 1000000000u;
		packet.header_bytes = sizeof(legacy);
	}
	session = find_session(manager, packet.stream_cookie);
	if (!session || session->backend == KIKI_VIDEO_BACKEND_NONE) {
		increment_counter(manager, &manager->stats.decode_errors);
		manager_set_error(manager,
			"video packet has no configured decoder for stream cookie %u",
			packet.stream_cookie);
		set_stream_terminal(manager, packet.stream_cookie, 2);
		return;
	}
	session->last_activity = ++manager->next_session_activity;
	if (stream_has_native_failure(manager, session->stream_cookie)) {
		manager_set_error(manager, "Native video frame import failed for stream %u; session failed",
			session->stream_cookie);
		fail_session_decoder(manager, session);
		free(annexb);
		return;
	}
	if (extended && manager->extension->clock_ns)
		packet.timestamp_ns = manager->extension->clock_ns(
			&session->next_correlation_ns, packet.pts, packet.dts);
	if (packet.flags & KIKI_VIDEO_PACKET_FLAG_DISCONTINUITY) {
		token_fifo_clear(session);
		clear_stream_frames(manager, packet.stream_cookie);
		/* Flush the DPB in place where possible instead of tearing the decoder
		 * down; note_decoder_reinit() then arms the keyframe gate so the next
		 * non-IDR slice is dropped rather than decoded against an empty DPB. */
		if (!reset_session_for_discontinuity(manager, session)) {
			increment_counter(manager, &manager->stats.decode_errors);
			/* A failed reset cannot produce more frames. Report the failure
			 * immediately instead of leaving the guest waiting on EAGAIN. */
			set_stream_terminal(manager, packet.stream_cookie, 2);
			return;
		}
		/* A successful seek starts a new timeline even after the old one
		 * reached EOF. Delayed pictures must report EAGAIN until ready. */
		set_stream_terminal(manager, packet.stream_cookie, 0);
		note_decoder_reinit(session);
	}
	if ((packet.flags & KIKI_VIDEO_PACKET_FLAG_NULL) || packet.encoded_bytes == 0) {
		/* A non-null empty packet is a no-op on the standard transport. */
		if (!(packet.flags & KIKI_VIDEO_PACKET_FLAG_NULL) &&
		    (!manager->extension->drain_empty_packets ||
		     !drain_empty_packet(manager, session)))
			return;
		if (process_video_drain(manager, session)) {
			token_fifo_clear(session);
			set_stream_terminal(manager, packet.stream_cookie, 1);
		} else {
			fail_session_decoder(manager, session);
		}
		return;
	}
	if (session->nal_length_bytes == 0) {
		/* Zero-extradata session: packets are already Annex-B framed. */
		annexb_bytes = payload_bytes - packet.header_bytes;
		annexb = (uint8_t *)malloc(annexb_bytes);
		if (!annexb || annexb_bytes > INT_MAX) {
			free(annexb);
			increment_counter(manager, &manager->stats.decode_errors);
			return;
		}
		memcpy(annexb, payload + packet.header_bytes, annexb_bytes);
	} else {
		status = kiki_video_avcc_packet_to_annexb(
			payload + packet.header_bytes,
			payload_bytes - packet.header_bytes, session->nal_length_bytes,
			&annexb, &annexb_bytes);
		if (status != KIKI_VIDEO_STATUS_OK || annexb_bytes > INT_MAX) {
			free(annexb);
			increment_counter(manager, &manager->stats.decode_errors);
			manager_set_error(manager,
				"malformed AVCC packet for stream cookie %u",
				packet.stream_cookie);
			return;
		}
	}
	/* The H.264 decoder needs an IDR after a discontinuity. Other codecs
	 * have different random access markers. */
	if (session->awaiting_keyframe &&
	    session->codec_id == KIKI_VIDEO_CODEC_H264) {
		if (annexb_first_vcl_nal_type(annexb, annexb_bytes) != 5) {
			free(annexb);
			return;
		}
		session->awaiting_keyframe = 0;
	}
	token_fifo_push(manager, session, packet.token, packet.timestamp_ns,
		packet.pts, packet.dts);
	int handled_by_selected_backend = 1;
	int decoded = 0;
	switch (session->backend) {
#if defined(KIKI_HAVE_FFMPEG_D3D11)
	case KIKI_VIDEO_BACKEND_FFMPEG_D3D11:
		decoded = process_ff_d3d11_output(manager, session, annexb, annexb_bytes,
			packet.timestamp_ns, packet.pts, packet.dts, packet.av_packet_flags,
			packet.time_base_num, packet.time_base_den, 0);
		break;
#endif
#if defined(_WIN32)
	case KIKI_VIDEO_BACKEND_MEDIA_FOUNDATION_D3D11:
		decoded = process_mf_packet(manager, session, annexb, annexb_bytes,
			packet.timestamp_ns);
		break;
#endif
#if defined(KIKI_HAVE_FFMPEG_PACKET)
	case KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE:
		decoded = process_ff_packet(manager, session, annexb, annexb_bytes,
			packet.timestamp_ns, packet.pts, packet.dts, packet.av_packet_flags,
			packet.time_base_num, packet.time_base_den);
		break;
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	case KIKI_VIDEO_BACKEND_FFMPEG_VAAPI:
		decoded = process_va_packet(manager, session, annexb, annexb_bytes,
			packet.timestamp_ns, packet.pts, packet.dts, packet.av_packet_flags,
			packet.time_base_num, packet.time_base_den);
		break;
#endif
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
	case KIKI_VIDEO_BACKEND_VIDEOTOOLBOX:
		decoded = process_vt_packet(manager, session, annexb, annexb_bytes,
			packet.timestamp_ns);
		break;
#endif
	default:
		handled_by_selected_backend = 0;
		break;
	}
	if (handled_by_selected_backend) {
		if (!decoded)
			fail_session_decoder(manager, session);
		free(annexb);
		return;
	}
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	if (session->backend != KIKI_VIDEO_BACKEND_OPENH264 ||
		!session->decoder) {
		free(annexb);
		increment_counter(manager, &manager->stats.decode_errors);
		return;
	}
	unsigned char *planes[3] = { NULL, NULL, NULL };
	SBufferInfo information;
	memset(&information, 0, sizeof(information));
	information.uiInBsTimeStamp = packet.timestamp_ns;
	int openh264_crashed = 0;
	DECODING_STATE decode_state = guarded_openh264_decode(session->decoder,
		annexb, (int)annexb_bytes, planes, &information, &openh264_crashed);
	free(annexb);
	if (openh264_crashed) {
		contain_backend_crash(manager, session, "OpenH264");
		fail_session_decoder(manager, session);
		return;
	}
	if (decode_state != dsErrorFree && decode_state != dsFramePending) {
		increment_counter(manager, &manager->stats.decode_errors);
	}
	if (information.iBufferStatus != 1) {
		if (decode_state != dsErrorFree && decode_state != dsFramePending) {
			token_fifo_pop_back(session);
		}
		return;
	}
	(void)publish_openh264_output(
		manager, session, planes, &information);
#else
	free(annexb);
	fail_session_decoder(manager, session);
#endif
}

static kiki_video_status_t validate_message(const kiki_video_manager_t *manager,
	const void *message,
	size_t message_bytes, kiki_video_message_header_t *out_header,
	kiki_video_packet_payload_t *out_packet)
{
	const uint8_t *bytes = (const uint8_t *)message;
	kiki_video_message_header_t header;

	if (!message || message_bytes < sizeof(header) || !out_header) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	memcpy(&header, bytes, sizeof(header));
	if (header.magic != KIKI_VIDEO_PROTOCOL_MAGIC ||
		header.version != KIKI_VIDEO_PROTOCOL_VERSION ||
		header.payload_bytes != message_bytes - sizeof(header)) {
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	}
	switch (header.op) {
	case KIKI_VIDEO_OP_CONFIG: {
		kiki_video_config_payload_t config;
		size_t annexb_bytes = 0;
		uint8_t nal_length_bytes = 0;
		kiki_video_status_t status;
		if (header.payload_bytes < sizeof(config)) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		memcpy(&config, bytes + sizeof(header), sizeof(config));
		if (config.stream_cookie == 0 || config.extradata_bytes == 0 ||
			config.extradata_bytes > KIKI_VIDEO_MAX_EXTRADATA_BYTES ||
			config.extradata_bytes !=
				header.payload_bytes - sizeof(config)) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		status = parse_avcc_config(
			bytes + sizeof(header) + sizeof(config),
			config.extradata_bytes, NULL, &annexb_bytes,
			&nal_length_bytes);
		if (status != KIKI_VIDEO_STATUS_OK)
			return status;
		break;
	}
	case KIKI_VIDEO_OP_PACKET:
	case KIKI_VIDEO_OP_PACKET_ACQUIRE: {
		kiki_video_packet_payload_t packet;
		if (header.payload_bytes < sizeof(packet)) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		memcpy(&packet, bytes + sizeof(header), sizeof(packet));
		const uint32_t allowed_flags =
			KIKI_VIDEO_PACKET_FLAG_DISCONTINUITY |
			KIKI_VIDEO_PACKET_FLAG_NULL;
		const int null_packet =
			(packet.flags & KIKI_VIDEO_PACKET_FLAG_NULL) != 0;
		if (packet.stream_cookie == 0 ||
			packet.encoded_bytes > KIKI_VIDEO_MAX_PACKET_BYTES ||
			packet.encoded_bytes != header.payload_bytes - sizeof(packet) ||
			(packet.flags & ~allowed_flags) != 0 ||
			(null_packet && packet.encoded_bytes != 0)) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		if (out_packet) {
			*out_packet = packet;
		}
		break;
	}
	case KIKI_VIDEO_OP_RESET:
	case KIKI_VIDEO_OP_CLOSE_STREAM: {
		kiki_video_reset_payload_t reset;
		if (header.payload_bytes != sizeof(reset)) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		memcpy(&reset, bytes + sizeof(header), sizeof(reset));
		if (reset.stream_cookie == 0) {
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		}
		break;
	}
	default: {
		if (!manager->extension->validate)
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		kiki_video_status_t status = manager->extension->validate(header, bytes, out_packet);
		if (status != KIKI_VIDEO_STATUS_OK)
			return status;
		break;
	}
	}
	*out_header = header;
	return KIKI_VIDEO_STATUS_OK;
}

static void record_token_route_locked(kiki_video_manager_t *manager,
	uint32_t token, uint32_t stream_cookie)
{
	kiki_video_token_route_t *route =
		&manager->token_routes[manager->next_token_route];

	route->token = token;
	route->stream_cookie = stream_cookie;
	route->generation = ++manager->next_route_generation;
	manager->next_token_route = (manager->next_token_route + 1u) %
		KIKI_VIDEO_TOKEN_ROUTE_CAPACITY;
}

static void process_job(kiki_video_manager_t *manager,
	const kiki_video_job_t *job)
{
	kiki_video_message_header_t header;
	const uint8_t *payload;

	memcpy(&header, job->message, sizeof(header));
	payload = job->message + sizeof(header);
	/* Closing retires retained frames even when no codec backend is available.
	 * It needs no decoder to release an empty or already-closed session. */
	if (!manager->backend_available && header.op != KIKI_VIDEO_OP_CLOSE_STREAM) {
		increment_counter(manager, &manager->stats.dropped_backend);
		if (header.payload_bytes >= sizeof(uint32_t)) {
			uint32_t stream_cookie;
			memcpy(&stream_cookie, payload, sizeof(stream_cookie));
			if (stream_cookie)
				set_stream_terminal(manager, stream_cookie, 2);
		}
		return;
	}
	switch (video_operation(manager, header.op)) {
	case KIKI_VIDEO_OP_CONFIG:
		if (video_timing_enabled() && header.payload_bytes >= sizeof(uint32_t)) {
			uint32_t stream_cookie;
			memcpy(&stream_cookie, payload, sizeof(stream_cookie));
			video_timing_printf(
				"[video-timing] host CONFIG dequeued stream=%u "
				"queue_us=%llu sequence=%llu\n",
				stream_cookie,
				(unsigned long long)((host_now_ns() - job->submitted_ns) /
					1000u),
				(unsigned long long)job->sequence);
		}
		process_config(manager, payload, header.payload_bytes, header.op);
		break;
	case KIKI_VIDEO_OP_PACKET:
	case KIKI_VIDEO_OP_PACKET_ACQUIRE:
		if (video_timing_level() >= 2 &&
		    header.payload_bytes >= sizeof(kiki_video_packet_payload_t)) {
			kiki_video_packet_payload_t trace;
			memcpy(&trace, payload, sizeof(trace));
			video_timing_printf(
				"[video-timing] PACKET stream=%u flags=%u bytes=%u "
				"ts_ms=%llu host_ms=%llu\n",
				trace.stream_cookie, trace.flags, trace.encoded_bytes,
				(unsigned long long)(trace.timestamp_ns / 1000000u),
				(unsigned long long)(host_now_ns() / 1000000u));
		}
		process_packet(manager, payload, header.payload_bytes, header.op);
		break;
	case KIKI_VIDEO_OP_RESET:
		if (video_timing_enabled() && header.payload_bytes >= sizeof(uint32_t)) {
			uint32_t trace_cookie;
			memcpy(&trace_cookie, payload, sizeof(trace_cookie));
			video_timing_printf( "[video-timing] RESET stream=%u host_ms=%llu\n",
				trace_cookie,
				(unsigned long long)(host_now_ns() / 1000000u));
		}
		process_reset(manager, payload);
		break;
	case KIKI_VIDEO_OP_CLOSE_STREAM:
		process_close(manager, payload);
		break;
	default:
		break;
	}
}

static void reset_observation_stats_locked(kiki_video_manager_t *manager)
{
	uint32_t started = manager->stats.started;
	uint32_t backend_available = manager->stats.backend_available;
	uint32_t session_count = manager->stats.session_count;
	uint32_t backend_mask = manager->stats.backend_mask;
	uint32_t preferred_backend = manager->stats.preferred_backend;

	memset(&manager->stats, 0, sizeof(manager->stats));
	manager->stats.struct_size = sizeof(manager->stats);
	manager->stats.started = started;
	manager->stats.backend_available = backend_available;
	manager->stats.session_count = session_count;
	manager->stats.queued_jobs = manager->queued_jobs;
	manager->stats.queue_bytes = manager->queue_bytes;
	manager->stats.backend_mask = backend_mask;
	manager->stats.preferred_backend = preferred_backend;
}

static void acquire_frame_locked(
	kiki_video_manager_t *manager,
	const kiki_video_acquire_payload_t *request,
	kiki_video_acquire_response_t *response);

#if defined(KIKI_HAVE_FFMPEG_D3D11)
static int ffmpeg_d3d11_requirements_available(const kiki_video_manager_t *manager)
{
	/* A title can mix H.264 menus and HEVC gameplay in the same manager.
	 * Require both compiled decoders before accepting the device default. */
	return manager->graphics_device_kind == KIKI_VIDEO_GRAPHICS_DEVICE_D3D11 &&
		manager->graphics_device &&
		kiki_video_ff_d3d11_probe_decoder(KIKI_VIDEO_CODEC_H264) &&
		kiki_video_ff_d3d11_probe_decoder(KIKI_VIDEO_CODEC_HEVC);
}
#endif

static void video_worker(void *argument)
{
	kiki_video_manager_t *manager = (kiki_video_manager_t *)argument;
	int hardware_available = 0;
#if defined(KIKI_HAVE_FFMPEG_D3D11)
	if (manager->selected_backend == KIKI_VIDEO_BACKEND_FFMPEG_D3D11)
		hardware_available = ffmpeg_d3d11_requirements_available(manager);
#endif
#if defined(_WIN32)
	int com_entered = 0;
	if (manager->selected_backend == KIKI_VIDEO_BACKEND_MEDIA_FOUNDATION_D3D11) {
		char error[KIKI_VIDEO_ERROR_CAPACITY] = "";
		com_entered = kiki_video_mf_worker_enter() == 0;
		if (com_entered && kiki_video_mf_context_create(manager->graphics_device,
			&manager->mf_context, error, sizeof(error)) == 0)
			hardware_available = 1;
		else
			manager_set_error(manager, "Selected Media Foundation backend is unavailable: %s",
				error[0] ? error : "could not initialize its worker");
	}
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	if (manager->selected_backend == KIKI_VIDEO_BACKEND_FFMPEG_VAAPI) {
		char error[KIKI_VIDEO_ERROR_CAPACITY] = "";
		if (kiki_video_va_context_create((const char *)manager->graphics_device,
			&manager->va_context, error, sizeof(error)) == 0)
			hardware_available = 1;
		else
			manager_set_error(manager, "Selected FFmpeg VAAPI backend is unavailable: %s",
				error[0] ? error : "unknown error");
	}
#endif
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
	if (manager->selected_backend == KIKI_VIDEO_BACKEND_VIDEOTOOLBOX) {
		char error[KIKI_VIDEO_ERROR_CAPACITY] = "";
		if (kiki_video_vt_context_create(&manager->vt_context, error, sizeof(error)) == 0)
			hardware_available = 1;
		else
			manager_set_error(manager, "Selected VideoToolbox backend is unavailable: %s",
				error[0] ? error : "unknown error");
	}
#endif
	host_mutex_lock(&manager->lock);
	manager->hardware_backend_available = hardware_available;
	manager->backend_available = hardware_available || manager->ff_backend_available;
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	manager->backend_available |= manager->openh264_reference_available;
#endif
	manager->stats.backend_available = (uint32_t)manager->backend_available;
	manager->stats.backend_mask = manager->backend_available
		? (uint32_t)manager->selected_backend : KIKI_VIDEO_BACKEND_NONE;
	host_mutex_unlock(&manager->lock);

	for (;;) {
		kiki_video_job_t *job;
		host_mutex_lock(&manager->lock);
		while ((!manager->queue_head || manager->test_worker_paused) &&
			manager->reset_requested == manager->reset_completed &&
			!manager->stop_requested) {
			(void)host_cond_timedwait(&manager->queue_changed,
				&manager->lock, 1000);
		}
		if (manager->stop_requested) {
			host_mutex_unlock(&manager->lock);
			break;
		}
		if (manager->reset_requested != manager->reset_completed) {
			uint64_t reset_generation = manager->reset_requested;
			reset_observation_stats_locked(manager);
			host_mutex_unlock(&manager->lock);
			int reset_succeeded = reset_sessions_for_rewind(manager);
			host_mutex_lock(&manager->lock);
			manager->reset_status = reset_succeeded
				? KIKI_VIDEO_STATUS_OK
				: KIKI_VIDEO_STATUS_DECODE_ERROR;
			manager->reset_completed = reset_generation;
			host_cond_broadcast(&manager->queue_changed);
			host_mutex_unlock(&manager->lock);
			continue;
		}
		job = manager->queue_head;
		manager->queue_head = job->next;
		if (!manager->queue_head) {
			manager->queue_tail = NULL;
		}
		--manager->queued_jobs;
		manager->queue_bytes -= (uint32_t)job->bytes;
		manager->stats.queued_jobs = manager->queued_jobs;
		manager->stats.queue_bytes = manager->queue_bytes;
		manager->active_job = job;
		if (manager->queue_space_waiters > 0)
			host_cond_broadcast(&manager->queue_changed);
		while (manager->test_active_worker_paused && !manager->stop_requested)
			(void)host_cond_timedwait(
				&manager->queue_changed, &manager->lock, 50u);
		host_mutex_unlock(&manager->lock);

		process_job(manager, job);
		host_mutex_lock(&manager->lock);
		manager->active_job = NULL;
		if (job->sequence > manager->processed_job_sequence)
			manager->processed_job_sequence = job->sequence;
		++manager->stats.processed_jobs;
		int borrowed = job->reply != NULL;
		if (borrowed) {
			if (manager->stop_requested ||
			    manager->reset_requested != job->reset_generation) {
				job->reply->status = KIKI_VIDEO_FRAME_RESPONSE_ERROR;
			} else {
				kiki_video_acquire_payload_t request = {
					job->stream_cookie, 0,
				};
				acquire_frame_locked(manager, &request, job->reply);
			}
			job->done = 1;
		}
		host_cond_broadcast(&manager->queue_changed);
		host_mutex_unlock(&manager->lock);
		/* Publishing done permits the caller's stack to disappear. */
		if (!borrowed)
			free(job);
	}
	release_all_sessions(manager);
#if defined(_WIN32)
	if (manager->mf_context) {
		kiki_video_mf_context_destroy(manager->mf_context);
		manager->mf_context = NULL;
	}
	if (com_entered) {
		kiki_video_mf_worker_leave();
	}
#endif
}

void kiki_video_manager_config_init(kiki_video_manager_config_t *config)
{
	if (!config) {
		return;
	}
	memset(config, 0, sizeof(*config));
	config->struct_size = sizeof(*config);
	config->version = KIKI_VIDEO_MANAGER_CONFIG_VERSION;
	config->max_queue_jobs = KIKI_VIDEO_DEFAULT_QUEUE_JOBS;
	config->max_queue_bytes = KIKI_VIDEO_DEFAULT_QUEUE_BYTES;
	config->max_sessions = KIKI_VIDEO_DEFAULT_SESSIONS;
	config->max_frame_slots = KIKI_VIDEO_DEFAULT_FRAME_SLOTS;
	config->max_frame_store_bytes = KIKI_VIDEO_DEFAULT_FRAME_STORE_BYTES;
}

kiki_video_status_t kiki_video_manager_set_graphics_device(
	kiki_video_manager_t *manager, kiki_video_graphics_device_kind_t kind,
	void *device)
{
	char *device_copy = NULL;

	if (!manager ||
		(kind == KIKI_VIDEO_GRAPHICS_DEVICE_NONE && device) ||
		(kind == KIKI_VIDEO_GRAPHICS_DEVICE_D3D11 && !device) ||
		(kind == KIKI_VIDEO_GRAPHICS_DEVICE_DRM_RENDER_NODE && !device) ||
		(kind == KIKI_VIDEO_GRAPHICS_DEVICE_IOSURFACE && device) ||
		(kind != KIKI_VIDEO_GRAPHICS_DEVICE_NONE &&
		 kind != KIKI_VIDEO_GRAPHICS_DEVICE_D3D11 &&
		 kind != KIKI_VIDEO_GRAPHICS_DEVICE_DRM_RENDER_NODE &&
		 kind != KIKI_VIDEO_GRAPHICS_DEVICE_IOSURFACE)) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
#if defined(_WIN32)
	if (kind == KIKI_VIDEO_GRAPHICS_DEVICE_DRM_RENDER_NODE ||
		kind == KIKI_VIDEO_GRAPHICS_DEVICE_IOSURFACE) {
		return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
	}
#else
	if (kind == KIKI_VIDEO_GRAPHICS_DEVICE_D3D11) {
		return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
	}
#if !defined(KIKI_HAVE_FFMPEG_VAAPI) && !defined(KIKI_HAVE_MEDIA_VAAPI)
	if (kind == KIKI_VIDEO_GRAPHICS_DEVICE_DRM_RENDER_NODE) {
		return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
	}
#endif
#if !defined(KIKI_HAVE_VIDEOTOOLBOX) && !defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
	if (kind == KIKI_VIDEO_GRAPHICS_DEVICE_IOSURFACE) {
		return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
	}
#endif
	if (kind == KIKI_VIDEO_GRAPHICS_DEVICE_DRM_RENDER_NODE) {
		device_copy = duplicate_string((const char *)device);
		if (!device_copy) {
			return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
		}
	}
#endif
	host_mutex_lock(&manager->lifecycle_lock);
	host_mutex_lock(&manager->lock);
	if (manager->started) {
		host_mutex_unlock(&manager->lock);
		host_mutex_unlock(&manager->lifecycle_lock);
		free(device_copy);
		return KIKI_VIDEO_STATUS_INVALID_STATE;
	}
#if defined(_WIN32)
	if (device != manager->graphics_device) {
		kiki_video_mf_device_retain(device);
		kiki_video_mf_device_release(manager->graphics_device);
	}
#else
	free(manager->graphics_device);
	device = device_copy;
#endif
	manager->graphics_device_kind = kind;
	manager->graphics_device = device;
	host_mutex_unlock(&manager->lock);
	host_mutex_unlock(&manager->lifecycle_lock);
	return KIKI_VIDEO_STATUS_OK;
}

void kiki_video_manager_report_native_frame_failure(
	kiki_video_manager_t *manager, uint32_t stream_cookie)
{
	if (!manager || stream_cookie == 0) {
		return;
	}
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	/* Acquire media_lock -> lock (matching kiki_video_manager_reset order)
	 * so setting slot->native_failed is atomic with publish_owned_frame_locked. */
	host_mutex_lock(&manager->media_lock);
	host_mutex_lock(&manager->lock);
	for (kiki_media_slot_t *slot = manager->media; slot; slot = slot->next) {
		if (slot->cookie == stream_cookie) {
			slot->native_failed = 1;
			break;
		}
	}
	host_mutex_unlock(&manager->lock);
	host_mutex_unlock(&manager->media_lock);
#endif
	record_native_failure(manager, stream_cookie);
}

kiki_video_backend_t kiki_video_manager_get_stream_backend(
	kiki_video_manager_t *manager, uint32_t stream_cookie)
{
	kiki_video_backend_t backend = KIKI_VIDEO_BACKEND_NONE;
	if (!manager || !stream_cookie)
		return backend;
	/* Worker session changes occur during an active job or reset. Lifecycle
	 * ownership also keeps stop from releasing the session array underneath
	 * this observation. The caller synchronizes queued stream work first. */
	host_mutex_lock(&manager->lifecycle_lock);
	host_mutex_lock(&manager->lock);
	while (manager->started && !manager->stop_requested &&
	       (manager->active_job ||
	        manager->reset_requested != manager->reset_completed)) {
		(void)host_cond_timedwait(
			&manager->queue_changed, &manager->lock, 50u);
	}
	if (manager->started && !manager->stop_requested) {
		kiki_video_session_t *session = find_session(manager, stream_cookie);
		if (session)
			backend = (kiki_video_backend_t)session->backend;
	}
	host_mutex_unlock(&manager->lock);
	host_mutex_unlock(&manager->lifecycle_lock);
	return backend;
}

kiki_video_status_t kiki_video_manager_create(
	const kiki_video_manager_config_t *configuration,
	kiki_video_manager_t **out_manager)
{
	kiki_video_manager_config_t defaults;
	const kiki_video_manager_config_t *config;
	kiki_video_manager_t *manager;

	if (!out_manager) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	*out_manager = NULL;
	kiki_video_manager_config_init(&defaults);
	config = configuration ? configuration : &defaults;
	if (config->struct_size != sizeof(*config) ||
		config->version != KIKI_VIDEO_MANAGER_CONFIG_VERSION ||
		config->max_queue_jobs == 0 || config->max_queue_bytes == 0 ||
		config->max_sessions == 0 ||
		config->max_sessions > KIKI_VIDEO_MAX_SESSIONS ||
		config->max_frame_slots == 0 ||
		config->max_frame_slots > KIKI_VIDEO_MAX_FRAME_SLOTS ||
		config->max_frame_store_bytes == 0) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	manager = (kiki_video_manager_t *)calloc(1, sizeof(*manager));
	if (!manager) {
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	manager->extension = config->extension ? config->extension : &standard_protocol;
	manager->sessions = (kiki_video_session_t *)calloc(config->max_sessions,
		sizeof(*manager->sessions));
	manager->frames = (kiki_video_frame_slot_t *)calloc(
		config->max_frame_slots, sizeof(*manager->frames));
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	manager->configured_module_path = duplicate_string(config->module_path);
	if (config->module_path && config->module_path[0] && !manager->configured_module_path) {
		free(manager->frames);
		free(manager->sessions);
		free(manager);
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
#endif
	/* module_path remains reserved in the public ABI. Production never reads
	 * it or loads an external software decoder. */
	if (!manager->sessions || !manager->frames) {
#if defined(KIKI_TEST_OPENH264_REFERENCE)
		free(manager->configured_module_path);
#endif
		free(manager->frames);
		free(manager->sessions);
		free(manager);
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	manager->max_queue_jobs = config->max_queue_jobs;
	manager->max_queue_bytes = config->max_queue_bytes;
	manager->max_sessions = config->max_sessions;
	manager->max_frame_slots = config->max_frame_slots;
	manager->max_frame_store_bytes = config->max_frame_store_bytes;
	manager->next_sentinel_id = KIKI_VIDEO_SENTINEL_BASE;
	const char *eviction_trace = kiki_diagnostic_getenv("KIKI_VIDEO_EVICTION_TRACE");
	manager->eviction_trace_enabled = eviction_trace &&
		strcmp(eviction_trace, "1") == 0;
	manager->stats.struct_size = sizeof(manager->stats);
	host_mutex_init(&manager->lifecycle_lock);
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	host_mutex_init(&manager->media_lock);
	host_cond_init(&manager->media_changed);
#endif
	host_mutex_init(&manager->lock);
	host_cond_init(&manager->queue_changed);
	*out_manager = manager;
	return KIKI_VIDEO_STATUS_OK;
}

kiki_video_status_t kiki_video_manager_start(kiki_video_manager_t *manager)
{
	int available;
	int hardware_candidate = 0;
	host_thread_t *worker;

	if (!manager) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	host_mutex_lock(&manager->lifecycle_lock);
	host_mutex_lock(&manager->lock);
	if (manager->started) {
		host_mutex_unlock(&manager->lock);
		host_mutex_unlock(&manager->lifecycle_lock);
		return KIKI_VIDEO_STATUS_INVALID_STATE;
	}
	manager->stop_requested = 0;
	host_mutex_unlock(&manager->lock);
	const char *ffmpeg_selection = kiki_diagnostic_getenv("KIKI_VIDEO_FF");
	int ffmpeg_requested = ffmpeg_selection && strcmp(ffmpeg_selection, "1") == 0;
	const char *d3d11_selection = kiki_diagnostic_getenv("KIKI_VIDEO_FF_D3D11");
	int d3d11_requested = d3d11_selection && strcmp(d3d11_selection, "1") == 0;
	int native_reference_requested = d3d11_selection && strcmp(d3d11_selection, "0") == 0;
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	const char *openh264_selection = kiki_diagnostic_getenv("KIKI_VIDEO_OPENH264");
	int openh264_reference_requested = openh264_selection && strcmp(openh264_selection, "1") == 0;
	if (openh264_reference_requested && (ffmpeg_requested || d3d11_requested || native_reference_requested)) {
		manager_set_error(manager, "Select only one video packet backend override");
		host_mutex_unlock(&manager->lifecycle_lock);
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
#endif
	if (ffmpeg_requested && d3d11_requested) {
		manager_set_error(manager, "Select only one video packet backend override");
		host_mutex_unlock(&manager->lifecycle_lock);
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	/* A host without a graphics device uses the same pinned FFmpeg decoder. */
	manager->selected_backend = KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE;
	if (d3d11_requested)
		manager->selected_backend = KIKI_VIDEO_BACKEND_FFMPEG_D3D11;
	else if (ffmpeg_requested)
		manager->selected_backend = KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE;
	else if (manager->graphics_device_kind == KIKI_VIDEO_GRAPHICS_DEVICE_D3D11)
		manager->selected_backend = native_reference_requested
			? KIKI_VIDEO_BACKEND_MEDIA_FOUNDATION_D3D11 : KIKI_VIDEO_BACKEND_FFMPEG_D3D11;
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	else if (manager->graphics_device_kind == KIKI_VIDEO_GRAPHICS_DEVICE_DRM_RENDER_NODE)
		manager->selected_backend = KIKI_VIDEO_BACKEND_FFMPEG_VAAPI;
#endif
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
	else if (manager->graphics_device_kind == KIKI_VIDEO_GRAPHICS_DEVICE_IOSURFACE)
		manager->selected_backend = KIKI_VIDEO_BACKEND_VIDEOTOOLBOX;
#endif
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	if (openh264_reference_requested)
		manager->selected_backend = KIKI_VIDEO_BACKEND_OPENH264;
#endif

	available = 0;
	manager->ff_backend_available = 0;
	if (manager->selected_backend == KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE) {
#if defined(KIKI_HAVE_FFMPEG_PACKET)
		char error[KIKI_VIDEO_ERROR_CAPACITY] = "";
		manager->ff_backend_available = kiki_video_ff_load(error, sizeof(error)) == 0;
		if (!manager->ff_backend_available)
			manager_set_error(manager, "Selected FFmpeg packet backend is unavailable: %s",
				error[0] ? error : "unknown error");
#else
		manager_set_error(manager,
			"Selected FFmpeg packet backend requires a build with FFmpeg packet support");
#endif
	} else if (manager->selected_backend == KIKI_VIDEO_BACKEND_FFMPEG_D3D11) {
#if defined(KIKI_HAVE_FFMPEG_D3D11)
		hardware_candidate = ffmpeg_d3d11_requirements_available(manager);
		if (!hardware_candidate)
			manager_set_error(manager, "FFmpeg D3D11 requires a D3D11 device and the H.264 and HEVC hardware decoders");
#else
		manager_set_error(manager, "Selected FFmpeg D3D11 backend requires a build with FFmpeg D3D11 support");
#endif
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	} else if (manager->selected_backend == KIKI_VIDEO_BACKEND_OPENH264) {
		available = load_backend(manager);
#endif
	} else {
		hardware_candidate = 1;
	}
	host_mutex_lock(&manager->lock);
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	manager->openh264_reference_available = available;
#endif
	manager->hardware_backend_available = 0;
	manager->backend_available = available || hardware_candidate || manager->ff_backend_available;
	manager->stats.backend_available = (uint32_t)manager->backend_available;
	manager->stats.backend_mask = (available || manager->ff_backend_available)
		? (uint32_t)manager->selected_backend : KIKI_VIDEO_BACKEND_NONE;
	manager->stats.preferred_backend = (uint32_t)manager->selected_backend;
	manager->started = 1;
	manager->stats.started = 1;
	host_mutex_unlock(&manager->lock);
	worker = host_thread_create(video_worker, manager);
	if (!worker) {
		host_mutex_lock(&manager->lock);
		manager->started = 0;
		manager->backend_available = 0;
#if defined(KIKI_TEST_OPENH264_REFERENCE)
		manager->openh264_reference_available = 0;
#endif
		manager->hardware_backend_available = 0;
		manager->ff_backend_available = 0;
		manager->stats.started = 0;
		manager->stats.backend_available = 0;
		host_mutex_unlock(&manager->lock);
#if defined(KIKI_TEST_OPENH264_REFERENCE)
		unload_backend_module(manager);
		manager->create_decoder = NULL;
		manager->destroy_decoder = NULL;
		manager->get_version = NULL;
#endif
		manager_set_error(manager, "could not create video decoder worker");
		host_mutex_unlock(&manager->lifecycle_lock);
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	host_mutex_lock(&manager->lock);
	manager->worker = worker;
	kiki_video_status_t start_status =
		(available || hardware_candidate || manager->ff_backend_available)
			? KIKI_VIDEO_STATUS_OK : KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
	host_mutex_unlock(&manager->lock);
	host_mutex_unlock(&manager->lifecycle_lock);
	return start_status;
}

static void clear_queue(kiki_video_manager_t *manager)
{
	kiki_video_job_t *job = manager->queue_head;
	uint64_t discarded_sequence = manager->processed_job_sequence;

	while (job) {
		kiki_video_job_t *next = job->next;
		if (job->sequence > discarded_sequence)
			discarded_sequence = job->sequence;
		if (job->reply) {
			job->reply->status = KIKI_VIDEO_FRAME_RESPONSE_ERROR;
			job->done = 1;
		} else {
			free(job);
		}
		job = next;
	}
	manager->processed_job_sequence = discarded_sequence;
	manager->queue_head = NULL;
	manager->queue_tail = NULL;
	manager->queued_jobs = 0;
	manager->queue_bytes = 0;
	manager->stats.queued_jobs = 0;
	manager->stats.queue_bytes = 0;
	host_cond_broadcast(&manager->queue_changed);
}

#if defined(KIKI_HAVE_FFMPEG_MEDIA)
/* Caller holds media_lock. Closing admission before draining prevents new
 * requests from entering an epoch that reset or stop is about to destroy. */
static void drain_media_locked(kiki_video_manager_t *manager)
{
	manager->media_blocked = 1;
	host_cond_broadcast(&manager->media_changed);
	for (;;) {
		unsigned users = 0;
		for (kiki_media_slot_t *slot = manager->media; slot; slot = slot->next)
			users |= slot->users;
		if (!users) return;
		(void)host_cond_timedwait(&manager->media_changed, &manager->media_lock, 50);
	}
}

/* Caller has drained all admitted requests and holds media_lock. */
static void close_all_media_locked(kiki_video_manager_t *manager)
{
	for (kiki_media_slot_t *slot = manager->media; slot; slot = slot->next) {
		kiki_video_media_close(slot->media);
		if (slot->spool) fclose(slot->spool);
		slot->media = NULL;
		slot->spool = NULL;
		slot->cookie = slot->length = slot->received = 0;
		slot->closing = 0;
		slot->d3d11_counted = 0;
		slot->native_failed = 0;
	}
	host_mutex_lock(&manager->lock);
	manager->media_session_count = 0;
	manager->media_d3d11_session_count = 0;
	trim_rgba_cache_locked(manager, 0);
	host_mutex_unlock(&manager->lock);
}
#endif

kiki_video_status_t kiki_video_manager_reset(kiki_video_manager_t *manager)
{
	uint64_t reset_generation;
	kiki_video_status_t status;

	if (!manager) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	host_mutex_lock(&manager->lifecycle_lock);
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	host_mutex_lock(&manager->media_lock);
#endif
	host_mutex_lock(&manager->lock);
	if (!manager->started || manager->stop_requested) {
		host_mutex_unlock(&manager->lock);
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
		host_mutex_unlock(&manager->media_lock);
#endif
		host_mutex_unlock(&manager->lifecycle_lock);
		return KIKI_VIDEO_STATUS_INVALID_STATE;
	}
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	host_mutex_unlock(&manager->lock);
	drain_media_locked(manager);
	host_mutex_lock(&manager->lock);
#endif
	clear_queue(manager);
	memset(manager->token_routes, 0, sizeof(manager->token_routes));
	manager->next_token_route = 0;
	manager->next_route_generation = 0;
	memset(manager->terminal_states, 0, sizeof(manager->terminal_states));
	manager->next_terminal_state = 0;
	reset_generation = ++manager->reset_requested;
	host_cond_broadcast(&manager->queue_changed);
	while (manager->reset_completed < reset_generation &&
		!manager->stop_requested) {
		(void)host_cond_timedwait(
			&manager->queue_changed, &manager->lock, 50u);
	}
	status = manager->reset_completed >= reset_generation
		? manager->reset_status
		: KIKI_VIDEO_STATUS_INVALID_STATE;
	host_mutex_unlock(&manager->lock);
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	close_all_media_locked(manager);
	manager->media_blocked = 0;
	host_mutex_unlock(&manager->media_lock);
#endif
	host_mutex_unlock(&manager->lifecycle_lock);
	return status;
}

static void clear_all_frames_locked(kiki_video_manager_t *manager)
{
	uint32_t index;

	trace_frame_store_locked(manager, "clear_all", 0, 0, NULL, 0);
	memset(manager->presentation_clocks, 0, sizeof(manager->presentation_clocks));
	for (index = 0; index < manager->max_frame_slots; ++index) {
		release_frame_slot(NULL, &manager->frames[index]);
	}
	manager->frame_store_bytes = 0;
	trim_rgba_cache_locked(manager, 0);
}

static void release_sentinel_locked(
	kiki_video_manager_t *manager, kiki_video_sentinel_t *sentinel)
{
	if (!manager || !sentinel || !sentinel->id)
		return;
	kiki_video_frame_slot_t *slot = sentinel->slot;
	memset(sentinel, 0, sizeof(*sentinel));
	if (!slot || slot->reader_count == 0)
		return;
	--slot->reader_count;
	/* Once a guest-delivered sentinel is released, that frame can never be
	 * acquired again. Retire it so its RAM/VRAM storage is freed immediately
	 * when the last reader (including any concurrent GL upload) drops it. */
	if (slot->guest_delivered)
		slot->retired = 1;
	if (slot->reader_count == 0 && slot->retired) {
		trace_frame_store_locked(manager, "retire_release",
			slot->stream_cookie, 0, slot, 0);
		manager->frame_store_bytes -= slot->storage_bytes;
		release_frame_slot(manager, slot);
	}
}

static void clear_sentinels_locked(kiki_video_manager_t *manager)
{
	for (uint32_t index = 0;
	     index < KIKI_VIDEO_SENTINEL_CAPACITY; ++index)
		release_sentinel_locked(manager, &manager->sentinels[index]);
	manager->next_sentinel_slot = 0;
	manager->next_sentinel_id = KIKI_VIDEO_SENTINEL_BASE;
	host_cond_broadcast(&manager->queue_changed);
}

static void set_stream_terminal_locked(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint8_t status)
{
	kiki_video_terminal_state_t *state = NULL;
	for (uint32_t index = 0; index < KIKI_VIDEO_MAX_SESSIONS; ++index) {
		if (manager->terminal_states[index].stream_cookie == stream_cookie) {
			state = &manager->terminal_states[index];
			break;
		}
	}
	if (!state) {
		state = &manager->terminal_states[manager->next_terminal_state];
		manager->next_terminal_state =
			(manager->next_terminal_state + 1u) %
			KIKI_VIDEO_MAX_SESSIONS;
		state->stream_cookie = stream_cookie;
	}
	state->status = status;
}

static void set_stream_terminal(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint8_t status)
{
	host_mutex_lock(&manager->lock);
	set_stream_terminal_locked(manager, stream_cookie, status);
	host_mutex_unlock(&manager->lock);
}

static uint8_t stream_terminal_locked(
	const kiki_video_manager_t *manager, uint32_t stream_cookie)
{
	for (uint32_t index = 0; index < KIKI_VIDEO_MAX_SESSIONS; ++index) {
		if (manager->terminal_states[index].stream_cookie == stream_cookie)
			return manager->terminal_states[index].status;
	}
	return 0;
}

static int frame_readers_active_locked(kiki_video_manager_t *manager)
{
	uint32_t index;

	for (index = 0; index < manager->max_frame_slots; ++index) {
		if (manager->frames[index].reader_count != 0) {
			return 1;
		}
	}
	return 0;
}

static void wait_for_frame_readers_locked(kiki_video_manager_t *manager)
{
	while (frame_readers_active_locked(manager)) {
		(void)host_cond_timedwait(
			&manager->queue_changed, &manager->lock, 50u);
	}
}

void kiki_video_manager_stop(kiki_video_manager_t *manager)
{
	host_thread_t *worker;

	if (!manager) {
		return;
	}
	host_mutex_lock(&manager->lifecycle_lock);
	host_mutex_lock(&manager->lock);
	if (!manager->started) {
		host_mutex_unlock(&manager->lock);
		host_mutex_unlock(&manager->lifecycle_lock);
		return;
	}
	manager->stop_requested = 1;
	worker = manager->worker;
	host_cond_broadcast(&manager->queue_changed);
	host_mutex_unlock(&manager->lock);
	host_thread_join(worker);

#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	host_mutex_lock(&manager->media_lock);
	drain_media_locked(manager);
	close_all_media_locked(manager);
#endif
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	unload_backend_module(manager);
	manager->create_decoder = NULL;
	manager->destroy_decoder = NULL;
	manager->get_version = NULL;
#endif
	host_mutex_lock(&manager->lock);
	clear_sentinels_locked(manager);
	wait_for_frame_readers_locked(manager);
	clear_queue(manager);
	clear_all_frames_locked(manager);
	memset(manager->token_routes, 0, sizeof(manager->token_routes));
	manager->next_token_route = 0;
	memset(manager->terminal_states, 0, sizeof(manager->terminal_states));
	manager->next_terminal_state = 0;
	manager->next_job_sequence = 0;
	manager->processed_job_sequence = 0;
	manager->worker = NULL;
	manager->started = 0;
	manager->backend_available = 0;
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	manager->openh264_reference_available = 0;
#endif
	manager->hardware_backend_available = 0;
	manager->ff_backend_available = 0;
	manager->stats.started = 0;
	manager->stats.backend_available = 0;
	manager->stats.backend_mask = 0;
	manager->stats.preferred_backend = KIKI_VIDEO_BACKEND_NONE;
	memset(manager->native_failure_streams, 0,
		sizeof(manager->native_failure_streams));
	manager->native_failure_stream_count = 0;
	host_mutex_unlock(&manager->lock);
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	manager->media_blocked = 0;
	host_mutex_unlock(&manager->media_lock);
#endif
#if defined(KIKI_HAVE_FFMPEG_VAAPI)
	if (manager->va_context) {
		kiki_video_va_context_destroy(manager->va_context);
		manager->va_context = NULL;
	}
#endif
#if defined(KIKI_HAVE_VIDEOTOOLBOX)
	if (manager->vt_context) {
		kiki_video_vt_context_destroy(manager->vt_context);
		manager->vt_context = NULL;
	}
#endif
	host_mutex_unlock(&manager->lifecycle_lock);
}

void kiki_video_manager_destroy(kiki_video_manager_t *manager)
{
	if (!manager) {
		return;
	}
	kiki_video_manager_stop(manager);
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	while (manager->media) {
		kiki_media_slot_t *slot = manager->media;
		manager->media = slot->next;
		host_mutex_destroy(&slot->lock);
		free(slot);
	}
	host_cond_destroy(&manager->media_changed);
	host_mutex_destroy(&manager->media_lock);
#endif
	host_mutex_lock(&manager->lock);
	clear_sentinels_locked(manager);
	wait_for_frame_readers_locked(manager);
	clear_queue(manager);
	clear_all_frames_locked(manager);
	host_mutex_unlock(&manager->lock);
	host_cond_destroy(&manager->queue_changed);
	host_mutex_destroy(&manager->lock);
	host_mutex_destroy(&manager->lifecycle_lock);
#if defined(_WIN32)
	kiki_video_mf_device_release(manager->graphics_device);
#else
	free(manager->graphics_device);
#endif
#if defined(KIKI_TEST_OPENH264_REFERENCE)
	free(manager->configured_module_path);
#endif
	free(manager->frames);
	free(manager->sessions);
	free(manager);
}

/* The extension of a manager for its scans, or NULL for the standard
 * protocol. Scans take it as a parameter and are called once with a literal
 * NULL, so the standard path is compiled without any callback checks. */
static const kiki_video_extension_t *scan_extension(const kiki_video_manager_t *manager)
{
	return manager->extension == &standard_protocol ? NULL : manager->extension;
}

static inline uint16_t scan_operation(const kiki_video_extension_t *extension, uint16_t op)
{
	return extension && extension->operation ? extension->operation(op) : op;
}

static inline int scan_pending_recovery_locked(const kiki_video_manager_t *manager,
	uint32_t stream_cookie, const kiki_video_extension_t *extension)
{
	const kiki_video_job_t *job = manager->active_job;
	if (!job)
		job = manager->queue_head;
	while (job) {
		if (job->message &&
		    job->bytes >= sizeof(kiki_video_message_header_t) + sizeof(uint32_t)) {
			kiki_video_message_header_t hdr;
			uint32_t cookie = 0;
			memcpy(&hdr, job->message, sizeof(hdr));
			memcpy(&cookie, job->message + sizeof(hdr), sizeof(cookie));
			if (cookie == stream_cookie) {
				if (scan_operation(extension, hdr.op) == KIKI_VIDEO_OP_CONFIG ||
				    hdr.op == KIKI_VIDEO_OP_RESET)
					return 1;
				if (extension && extension->recovery &&
				    extension->recovery(hdr, job->message + sizeof(hdr)))
					return 1;
				if (hdr.op == KIKI_VIDEO_OP_PACKET &&
				    hdr.payload_bytes >= sizeof(kiki_video_packet_payload_t)) {
					kiki_video_packet_payload_t pkt;
					memcpy(&pkt, job->message + sizeof(hdr), sizeof(pkt));
					if (pkt.flags & KIKI_VIDEO_PACKET_FLAG_DISCONTINUITY)
						return 1;
				}
			}
		}
		job = job == manager->active_job ? manager->queue_head : job->next;
	}
	return 0;
}

static int stream_has_pending_recovery_locked(
	const kiki_video_manager_t *manager, uint32_t stream_cookie)
{
	const kiki_video_extension_t *extension = scan_extension(manager);
	return extension
		? scan_pending_recovery_locked(manager, stream_cookie, extension)
		: scan_pending_recovery_locked(manager, stream_cookie, NULL);
}

static kiki_video_status_t manager_submit_internal_ex(
	kiki_video_manager_t *manager,
	const void *message,
	size_t message_bytes,
	uint64_t *out_sequence,
	int wait_for_space,
	uint32_t async_high_water,
	uint32_t check_terminal_cookie)
{
	kiki_video_message_header_t header;
	kiki_video_packet_payload_t packet;
	kiki_video_job_t *job;
	kiki_video_status_t status;

	if (!manager) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	if (out_sequence)
		*out_sequence = 0;
	memset(&packet, 0, sizeof(packet));
	status = validate_message(manager, message, message_bytes, &header, &packet);
	if (status != KIKI_VIDEO_STATUS_OK) {
		increment_counter(manager, &manager->stats.protocol_errors);
		return status;
	}
	if (header.op == KIKI_VIDEO_OP_PACKET_ACQUIRE)
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	if (message_bytes > UINT32_MAX || message_bytes == 0 ||
		message_bytes > SIZE_MAX - sizeof(*job)) {
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	}
	host_mutex_lock(&manager->lock);
	if (!manager->started || manager->stop_requested) {
		host_mutex_unlock(&manager->lock);
		return KIKI_VIDEO_STATUS_INVALID_STATE;
	}
	uint64_t reset_generation = manager->reset_requested;
	if (check_terminal_cookie &&
	    stream_terminal_locked(manager, check_terminal_cookie) == 2 &&
	    !stream_has_pending_recovery_locked(manager, check_terminal_cookie)) {
		host_mutex_unlock(&manager->lock);
		return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
	}
	uint32_t limit = manager->max_queue_jobs;
	if (async_high_water > 0) {
		uint32_t reserved_cap = manager->max_queue_jobs > 1u
			? manager->max_queue_jobs - 1u : 1u;
		limit = async_high_water < reserved_cap ? async_high_water : reserved_cap;
	}
	if (wait_for_space) {
		if (message_bytes > manager->max_queue_bytes) {
			++manager->stats.dropped_queue;
			host_mutex_unlock(&manager->lock);
			return KIKI_VIDEO_STATUS_QUEUE_FULL;
		}
		if (manager->queued_jobs + manager->pending_alloc_jobs >= limit ||
		    message_bytes > manager->max_queue_bytes -
		        (manager->queue_bytes + manager->pending_alloc_bytes)) {
			++manager->queue_space_waiters;
			while ((manager->queued_jobs + manager->pending_alloc_jobs >= limit ||
			        message_bytes > manager->max_queue_bytes -
			            (manager->queue_bytes + manager->pending_alloc_bytes)) &&
			       manager->started && !manager->stop_requested &&
			       manager->reset_requested == reset_generation) {
				if (check_terminal_cookie &&
				    stream_terminal_locked(manager, check_terminal_cookie) == 2 &&
				    !stream_has_pending_recovery_locked(manager, check_terminal_cookie)) {
					--manager->queue_space_waiters;
					host_mutex_unlock(&manager->lock);
					return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
				}
				(void)host_cond_timedwait(
					&manager->queue_changed, &manager->lock, 50u);
			}
			--manager->queue_space_waiters;
			if (!manager->started || manager->stop_requested ||
			    manager->reset_requested != reset_generation) {
				host_mutex_unlock(&manager->lock);
				return KIKI_VIDEO_STATUS_INVALID_STATE;
			}
			if (check_terminal_cookie &&
			    stream_terminal_locked(manager, check_terminal_cookie) == 2 &&
			    !stream_has_pending_recovery_locked(manager, check_terminal_cookie)) {
				host_mutex_unlock(&manager->lock);
				return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
			}
		}
	} else if (manager->queued_jobs + manager->pending_alloc_jobs >= limit ||
		message_bytes > manager->max_queue_bytes -
		    (manager->queue_bytes + manager->pending_alloc_bytes)) {
		++manager->stats.dropped_queue;
		host_mutex_unlock(&manager->lock);
		return KIKI_VIDEO_STATUS_QUEUE_FULL;
	}
	/* Reserve queue budget before allocating so waiting callers never hold
	 * unbounded message copies outside max_queue_bytes. */
	++manager->pending_alloc_jobs;
	manager->pending_alloc_bytes += (uint32_t)message_bytes;
	host_mutex_unlock(&manager->lock);

	job = (kiki_video_job_t *)malloc(sizeof(*job) + message_bytes);
	if (job) {
		memset(job, 0, sizeof(*job));
		job->message = (uint8_t *)(job + 1);
		job->bytes = message_bytes;
		job->sequence = 0;
		job->submitted_ns = host_now_ns();
		memcpy((uint8_t *)(job + 1), message, message_bytes);
	}

	host_mutex_lock(&manager->lock);
	--manager->pending_alloc_jobs;
	manager->pending_alloc_bytes -= (uint32_t)message_bytes;
	if (!job) {
		if (manager->queue_space_waiters > 0)
			host_cond_broadcast(&manager->queue_changed);
		host_mutex_unlock(&manager->lock);
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	if (!manager->started || manager->stop_requested ||
	    manager->reset_requested != reset_generation) {
		if (manager->queue_space_waiters > 0)
			host_cond_broadcast(&manager->queue_changed);
		host_mutex_unlock(&manager->lock);
		free(job);
		return KIKI_VIDEO_STATUS_INVALID_STATE;
	}
	if (check_terminal_cookie &&
	    stream_terminal_locked(manager, check_terminal_cookie) == 2 &&
	    !stream_has_pending_recovery_locked(manager, check_terminal_cookie)) {
		if (manager->queue_space_waiters > 0)
			host_cond_broadcast(&manager->queue_changed);
		host_mutex_unlock(&manager->lock);
		free(job);
		return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
	}
	if (manager->queue_tail) {
		manager->queue_tail->next = job;
	} else {
		manager->queue_head = job;
	}
	manager->queue_tail = job;
	job->sequence = ++manager->next_job_sequence;
	if (!job->sequence)
		job->sequence = ++manager->next_job_sequence;
	if (out_sequence)
		*out_sequence = job->sequence;
	++manager->queued_jobs;
	manager->queue_bytes += (uint32_t)message_bytes;
	manager->stats.queued_jobs = manager->queued_jobs;
	manager->stats.queue_bytes = manager->queue_bytes;
	++manager->stats.submitted_jobs;
	switch (video_operation(manager, header.op)) {
	case KIKI_VIDEO_OP_CONFIG:
		++manager->stats.submitted_configs;
		break;
	case KIKI_VIDEO_OP_PACKET:
		++manager->stats.submitted_packets;
		if (packet.token)
			record_token_route_locked(manager, packet.token,
				packet.stream_cookie);
		break;
	case KIKI_VIDEO_OP_RESET:
		++manager->stats.submitted_resets;
		break;
	default:
		break;
	}
	host_cond_broadcast(&manager->queue_changed);
	host_mutex_unlock(&manager->lock);
	return KIKI_VIDEO_STATUS_OK;
}

static inline uint32_t count_queued_packets(const kiki_video_manager_t *manager,
	uint32_t stream_cookie, const kiki_video_extension_t *extension)
{
	uint32_t queued = 0;
	for (const kiki_video_job_t *job = manager->queue_head; job; job = job->next) {
		kiki_video_message_header_t header;
		if (job->bytes < sizeof(header) + sizeof(uint32_t))
			continue;
		memcpy(&header, job->message, sizeof(header));
		if (scan_operation(extension, header.op) != KIKI_VIDEO_OP_PACKET &&
		    header.op != KIKI_VIDEO_OP_PACKET_ACQUIRE)
			continue;
		uint32_t cookie;
		memcpy(&cookie, job->message + sizeof(header), sizeof(cookie));
		if (cookie == stream_cookie)
			++queued;
	}
	return queued;
}

static kiki_video_status_t manager_submit_internal(
	kiki_video_manager_t *manager,
	const void *message,
	size_t message_bytes,
	uint64_t *out_sequence)
{
	return manager_submit_internal_ex(
		manager, message, message_bytes, out_sequence, 0, 0, 0);
}

kiki_video_status_t kiki_video_manager_submit(
	kiki_video_manager_t *manager,
	const void *message,
	size_t message_bytes)
{
	return manager_submit_internal(
		manager, message, message_bytes, NULL);
}

/* Select the frame while counting backlog, so acquisition visits the store
 * once. Legacy token requests select the newest match; sequential delivery
 * selects the oldest unread frame. */
static kiki_video_frame_slot_t *inspect_stream_backlog_locked(
	const kiki_video_manager_t *manager, uint32_t stream_cookie,
	uint32_t token, kiki_video_acquire_response_t *response)
{
	uint32_t pending = 0, queued = 0;
	kiki_video_frame_slot_t *selected = NULL;
	for (uint32_t index = 0; index < manager->max_frame_slots; ++index) {
		kiki_video_frame_slot_t *slot = &manager->frames[index];
		if (!frame_slot_occupied(slot) || slot->retired ||
		    slot->guest_delivered || slot->stream_cookie != stream_cookie)
			continue;
		++pending;
		if (token && slot->token != token)
			continue;
		if (!selected || (token ? slot->sequence > selected->sequence :
		    slot->sequence < selected->sequence))
			selected = slot;
	}
	const kiki_video_extension_t *extension = scan_extension(manager);
	queued = extension ? count_queued_packets(manager, stream_cookie, extension)
		: count_queued_packets(manager, stream_cookie, NULL);
	response->pending_frames = pending;
	response->queued_packets = queued;
	return selected;
}

static void acquire_frame_locked(
	kiki_video_manager_t *manager,
	const kiki_video_acquire_payload_t *request,
	kiki_video_acquire_response_t *response)
{
	memset(response, 0, sizeof(*response));
	response->status = KIKI_VIDEO_FRAME_RESPONSE_EAGAIN;
	if (!manager->started || manager->stop_requested) {
		response->status = KIKI_VIDEO_FRAME_RESPONSE_ERROR;
		return;
	}
	kiki_video_frame_slot_t *slot = inspect_stream_backlog_locked(
		manager, request->stream_cookie, request->token, response);
	if (request->token == KIKI_VIDEO_ACQUIRE_TOKEN_PEEK)
		return;
	if (!slot) {
		uint8_t terminal =
			stream_terminal_locked(manager, request->stream_cookie);
		if (terminal == 1)
			response->status = KIKI_VIDEO_FRAME_RESPONSE_EOF;
		else if (terminal == 2)
			response->status = KIKI_VIDEO_FRAME_RESPONSE_ERROR;
		return;
	}
	if (slot->reader_count == UINT32_MAX) {
		response->status = KIKI_VIDEO_FRAME_RESPONSE_ERROR;
		return;
	}
	/* Prefer a free entry: the table is a ring only as a last resort. A
	 * sentinel the game still holds (a parked pipeline's preroll frame,
	 * kept for seconds while another clip plays) must not be recycled by
	 * the traffic of other streams, or its texture map misses. */
	kiki_video_sentinel_t *sentinel = NULL;
	for (uint32_t probe = 0; probe < KIKI_VIDEO_SENTINEL_CAPACITY; ++probe) {
		uint32_t index = (manager->next_sentinel_slot + probe) %
			KIKI_VIDEO_SENTINEL_CAPACITY;
		if (!manager->sentinels[index].id) {
			sentinel = &manager->sentinels[index];
			manager->next_sentinel_slot =
				(index + 1u) % KIKI_VIDEO_SENTINEL_CAPACITY;
			break;
		}
	}
	if (!sentinel) {
		sentinel = &manager->sentinels[manager->next_sentinel_slot];
		manager->next_sentinel_slot =
			(manager->next_sentinel_slot + 1u) %
			KIKI_VIDEO_SENTINEL_CAPACITY;
		release_sentinel_locked(manager, sentinel);
	}
	uint32_t id = ++manager->next_sentinel_id;
	if (id <= KIKI_VIDEO_SENTINEL_BASE) {
		id = KIKI_VIDEO_SENTINEL_BASE + 1u;
		manager->next_sentinel_id = id;
	}
	sentinel->id = id;
	sentinel->slot = slot;
	++slot->reader_count;
	slot->guest_delivered = 1;
	response->status = KIKI_VIDEO_FRAME_RESPONSE_READY;
	response->sentinel = id;
	response->width = slot->width;
	response->height = slot->height;
	response->stride_bytes = slot->width * 4u;
	response->format = 26u; /* AV_PIX_FMT_RGBA */
	response->pts = (int64_t)slot->timestamp_ns;
}

static void release_frame_sentinel_locked(
	kiki_video_manager_t *manager, uint32_t id)
{
	for (uint32_t index = 0;
	     index < KIKI_VIDEO_SENTINEL_CAPACITY; ++index) {
		if (manager->sentinels[index].id == id) {
			release_sentinel_locked(manager, &manager->sentinels[index]);
			host_cond_broadcast(&manager->queue_changed);
			return;
		}
	}
}

/* The FIFO worker completes jobs in sequence order. An acquire only needs
 * the last outstanding job for its own stream, including a job already
 * removed from the queue for decoding. Later work for other streams is
 * unrelated to this frame's readiness. Caller holds manager->lock. */
static uint64_t stream_submitted_sequence_locked(
	const kiki_video_manager_t *manager, uint32_t stream_cookie)
{
	uint64_t sequence = manager->processed_job_sequence;
	const kiki_video_job_t *job = manager->active_job;
	if (!job)
		job = manager->queue_head;
	while (job) {
		uint32_t cookie;
		memcpy(&cookie, job->message + sizeof(kiki_video_message_header_t),
			sizeof(cookie));
		if (cookie == stream_cookie && job->sequence > sequence)
			sequence = job->sequence;
		job = job == manager->active_job ? manager->queue_head : job->next;
	}
	return sequence;
}

static kiki_video_status_t exchange_packet(
	kiki_video_manager_t *manager, const void *message, size_t message_bytes,
	uint8_t **out_response, size_t *out_response_bytes)
{
	kiki_video_message_header_t header;
	kiki_video_packet_payload_t packet;
	kiki_video_status_t status = validate_message(
		manager, message, message_bytes, &header, &packet);
	if (status != KIKI_VIDEO_STATUS_OK) {
		increment_counter(manager, &manager->stats.protocol_errors);
		return status;
	}
	/* Reserve the reply before consuming the packet. The worker borrows
	 * the caller's immutable request until completion or cancellation. */
	kiki_video_acquire_response_t *reply = calloc(1, sizeof(*reply));
	if (!reply)
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	reply->status = KIKI_VIDEO_FRAME_RESPONSE_ERROR;
	kiki_video_job_t job = {
		.bytes = message_bytes,
		.message = message,
		.reply = reply,
		.stream_cookie = packet.stream_cookie,
		.submitted_ns = host_now_ns(),
	};
	host_mutex_lock(&manager->lock);
	if (!manager->started || manager->stop_requested) {
		status = KIKI_VIDEO_STATUS_INVALID_STATE;
	} else {
		int wait_for_drain = (packet.flags & KIKI_VIDEO_PACKET_FLAG_NULL) != 0;
		uint64_t reset_generation = manager->reset_requested;
		if (wait_for_drain) {
			if (message_bytes > manager->max_queue_bytes) {
				++manager->stats.dropped_queue;
				status = KIKI_VIDEO_STATUS_QUEUE_FULL;
			} else if (manager->queued_jobs + manager->pending_alloc_jobs >=
			               manager->max_queue_jobs ||
			           message_bytes > manager->max_queue_bytes -
			               (manager->queue_bytes + manager->pending_alloc_bytes)) {
				++manager->queue_space_waiters;
				while ((manager->queued_jobs + manager->pending_alloc_jobs >=
				            manager->max_queue_jobs ||
				        message_bytes > manager->max_queue_bytes -
				            (manager->queue_bytes + manager->pending_alloc_bytes)) &&
				       manager->started && !manager->stop_requested &&
				       manager->reset_requested == reset_generation) {
					(void)host_cond_timedwait(
						&manager->queue_changed, &manager->lock, 50u);
				}
				--manager->queue_space_waiters;
				if (!manager->started || manager->stop_requested ||
				    manager->reset_requested != reset_generation)
					status = KIKI_VIDEO_STATUS_INVALID_STATE;
			}
		} else if (manager->queued_jobs + manager->pending_alloc_jobs >=
		               manager->max_queue_jobs ||
		           message_bytes > manager->max_queue_bytes -
		               (manager->queue_bytes + manager->pending_alloc_bytes)) {
			++manager->stats.dropped_queue;
			status = KIKI_VIDEO_STATUS_QUEUE_FULL;
		}
		if (status == KIKI_VIDEO_STATUS_OK) {
			job.reset_generation = manager->reset_requested;
			job.sequence = ++manager->next_job_sequence;
			if (!job.sequence)
				job.sequence = ++manager->next_job_sequence;
			if (manager->queue_tail)
				manager->queue_tail->next = &job;
			else
				manager->queue_head = &job;
			manager->queue_tail = &job;
			++manager->queued_jobs;
			manager->queue_bytes += (uint32_t)message_bytes;
			manager->stats.queued_jobs = manager->queued_jobs;
			manager->stats.queue_bytes = manager->queue_bytes;
			++manager->stats.submitted_jobs;
			++manager->stats.submitted_packets;
			host_cond_broadcast(&manager->queue_changed);
			/* Stop flags and global sequence advances do not prove that an
			 * active worker has relinquished this stack/request. */
			while (!job.done)
				(void)host_cond_timedwait(
					&manager->queue_changed, &manager->lock, 50u);
		}
	}
	host_mutex_unlock(&manager->lock);
	if (status != KIKI_VIDEO_STATUS_OK) {
		free(reply);
		return status;
	}
	*out_response = (uint8_t *)reply;
	*out_response_bytes = sizeof(*reply);
	if (video_timing_enabled() &&
	    (video_timing_level() >= 2 ||
	     reply->status == KIKI_VIDEO_FRAME_RESPONSE_ERROR))
		video_timing_printf(
			"[video-timing] PACKET_ACQUIRE stream=%u status=%d sentinel=%u "
			"pts_ms=%lld host_ms=%llu\n",
			packet.stream_cookie, reply->status, reply->sentinel,
			(long long)(reply->pts / 1000000),
			(unsigned long long)(host_now_ns() / 1000000u));
	return KIKI_VIDEO_STATUS_OK;
}

#if defined(KIKI_HAVE_FFMPEG_MEDIA)
static int media_software_override_enabled(void)
{
	const char *ff_override = kiki_diagnostic_getenv("KIKI_VIDEO_FF");
	if (ff_override && strcmp(ff_override, "1") == 0)
		return 1;
	const char *media_sw = kiki_diagnostic_getenv("KIKI_VIDEO_MEDIA_SW");
	if (media_sw && strcmp(media_sw, "1") == 0)
		return 1;
	return 0;
}

static uint8_t *media_acquire_aligned_rgba(void *context, size_t alloc_bytes)
{
	kiki_video_manager_t *manager = (kiki_video_manager_t *)context;
	uint8_t *buffer = NULL;

	if (manager) {
		host_mutex_lock(&manager->lock);
		for (uint32_t i = 0; i < manager->rgba_cache_count; ++i) {
			if (manager->rgba_cache[i].alloc_bytes == alloc_bytes) {
				buffer = manager->rgba_cache[i].data;
				manager->rgba_cache_bytes -= alloc_bytes;
				manager->rgba_cache[i] =
					manager->rgba_cache[--manager->rgba_cache_count];
				manager->rgba_cache[manager->rgba_cache_count].data = NULL;
				manager->rgba_cache[manager->rgba_cache_count].alloc_bytes = 0;
				break;
			}
		}
		host_mutex_unlock(&manager->lock);
	}
	return buffer ? buffer : kiki_video_media_aligned_alloc(alloc_bytes);
}

static kiki_video_status_t media_exchange(kiki_video_manager_t *manager,
	uint16_t op, const uint8_t *payload, uint32_t bytes,
	uint8_t **out, size_t *out_bytes, FILE **input,
	const kiki_host_fs_extent_t *input_extent)
{
	if (bytes < sizeof(kiki_media_request_t)) return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	kiki_media_request_t request;
	memcpy(&request, payload, sizeof(request));
	if (!request.cookie || request.reserved ||
	    (op != KIKI_MEDIA_APPEND && bytes != sizeof(request)))
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	kiki_media_info_t info = {-1, 0, 0};
	kiki_video_acquire_response_t frame_response = {0};
	frame_response.status = KIKI_VIDEO_FRAME_RESPONSE_ERROR;
	/* Allocate before acquiring a sentinel so allocation failure cannot pin
	 * an invisible frame that the guest has no way to release. */
	*out_bytes = op == KIKI_MEDIA_NEXT ? sizeof(frame_response) : sizeof(info);
	*out = malloc(*out_bytes);
	if (!*out) {
		*out_bytes = 0;
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	host_mutex_lock(&manager->media_lock);
	host_mutex_lock(&manager->lock);
	int running = manager->started && !manager->stop_requested;
	host_mutex_unlock(&manager->lock);
	if (!running || manager->media_blocked) {
		host_mutex_unlock(&manager->media_lock);
		free(*out); *out = NULL; *out_bytes = 0;
		return KIKI_VIDEO_STATUS_INVALID_STATE;
	}
	int created = 0;
	kiki_media_slot_t *slot;
	for (slot = manager->media; slot && slot->cookie != request.cookie; slot = slot->next) {}
	if (!slot &&
	    ((op == KIKI_MEDIA_BEGIN && request.value > 0 && request.value <= KIKI_MEDIA_MAX_BYTES) ||
	     (op == KIKI_MEDIA_OPEN_FD && input && *input))) {
		for (slot = manager->media; slot && slot->cookie; slot = slot->next) {}
		if (!slot) {
			slot = calloc(1, sizeof(*slot));
			if (slot) {
				host_mutex_init(&slot->lock);
				slot->next = manager->media; manager->media = slot;
			}
		}
		if (slot) { slot->cookie = request.cookie; created = 1; }
	}
	int missing = slot == NULL;
	if (slot && (slot->closing || slot->users == UINT32_MAX)) slot = NULL;
	if (slot) {
		++slot->users;
		if (op == KIKI_MEDIA_CLOSE) {
			slot->closing = 1;
			/* Earlier callers finish first. The close request itself pins
			 * the slot while this wait releases the registry lock. */
			while (slot->users > 1)
				(void)host_cond_timedwait(&manager->media_changed, &manager->media_lock, 50);
		}
	}
	host_mutex_unlock(&manager->media_lock);
	if (slot) {
		host_mutex_lock(&slot->lock);
		if (op == KIKI_MEDIA_NEXT) {
			/* Test gate models a slow decode while holding only this
			 * stream's lock, allowing deterministic isolation checks. */
			host_mutex_lock(&manager->media_lock);
			if (manager->test_media_pause_cookie == request.cookie) {
				manager->test_media_waiting_cookie = request.cookie;
				host_cond_broadcast(&manager->media_changed);
				while (manager->test_media_pause_cookie == request.cookie)
					(void)host_cond_timedwait(&manager->media_changed, &manager->media_lock, 50);
				manager->test_media_waiting_cookie = 0;
			}
			host_mutex_unlock(&manager->media_lock);
		}
		switch (op) {
		case KIKI_MEDIA_BEGIN:
			if (!created) break;
			slot->spool = tmpfile();
			if (slot->spool) {
				slot->length = (uint32_t)request.value;
				info.status = 0;
			}
			break;
		case KIKI_MEDIA_APPEND: {
			uint32_t count = bytes - sizeof(request);
			if (slot->spool && !slot->media && request.value == slot->received &&
			    count <= slot->length - slot->received) {
				if (fwrite(payload + sizeof(request), 1, count, slot->spool) != count) {
					/* A partial write cannot be safely retried at the old offset. */
					fclose(slot->spool); slot->spool = NULL;
					break;
				}
				slot->received += count;
				info.status = 0;
			}
			break;
		}
		case KIKI_MEDIA_OPEN:
			if (slot->spool && !slot->media &&
			    slot->received == slot->length) {
				FILE *file = slot->spool; slot->spool = NULL;
				void *hw_device = NULL;
				char *render_node_copy = NULL;
				host_mutex_lock(&manager->lock);
				slot->native_failed = 0;
				host_mutex_unlock(&manager->lock);
				clear_native_failure(manager, request.cookie);
#if defined(_WIN32)
				if (!media_software_override_enabled()) {
					host_mutex_lock(&manager->lock);
					if (manager->graphics_device_kind == KIKI_VIDEO_GRAPHICS_DEVICE_D3D11 &&
					    manager->graphics_device) {
						hw_device = manager->graphics_device;
						kiki_video_mf_device_retain(hw_device);
					}
					host_mutex_unlock(&manager->lock);
				}
#elif defined(KIKI_HAVE_MEDIA_VAAPI)
				if (!media_software_override_enabled()) {
					host_mutex_lock(&manager->lock);
					if (manager->graphics_device_kind == KIKI_VIDEO_GRAPHICS_DEVICE_DRM_RENDER_NODE &&
					    manager->graphics_device) {
						render_node_copy = strdup((const char *)manager->graphics_device);
						hw_device = render_node_copy;
					}
					host_mutex_unlock(&manager->lock);
				}
#elif defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
				if (!media_software_override_enabled()) {
					host_mutex_lock(&manager->lock);
					if (manager->graphics_device_kind == KIKI_VIDEO_GRAPHICS_DEVICE_IOSURFACE)
						hw_device = (void *)(uintptr_t)1u;
					host_mutex_unlock(&manager->lock);
				}
#endif
				slot->media = kiki_video_media_open_file_extent_with_device(
					file, NULL, hw_device);
#if defined(_WIN32)
				kiki_video_mf_device_release(hw_device);
#endif
				free(render_node_copy);
				if (slot->media) {
					slot->last_published_native = 0;
					slot->d3d11_counted =
						kiki_video_media_using_d3d11(slot->media) ? 1u : 0u;
					host_mutex_lock(&manager->lock);
					++manager->media_session_count;
					if (slot->d3d11_counted)
						++manager->media_d3d11_session_count;
					host_mutex_unlock(&manager->lock);
				}
			}
			if (slot->media) {
				info.status = 0;
				info.duration_ns = kiki_video_media_duration(slot->media);
			}
			break;
		case KIKI_MEDIA_OPEN_FD: {
			if (!created || !input || !*input) break;
			void *hw_device = NULL;
			char *render_node_copy = NULL;
			host_mutex_lock(&manager->lock);
			slot->native_failed = 0;
			host_mutex_unlock(&manager->lock);
			clear_native_failure(manager, request.cookie);
#if defined(_WIN32)
			if (!media_software_override_enabled()) {
				host_mutex_lock(&manager->lock);
				if (manager->graphics_device_kind == KIKI_VIDEO_GRAPHICS_DEVICE_D3D11 &&
				    manager->graphics_device) {
					hw_device = manager->graphics_device;
					kiki_video_mf_device_retain(hw_device);
				}
				host_mutex_unlock(&manager->lock);
			}
#elif defined(KIKI_HAVE_MEDIA_VAAPI)
			if (!media_software_override_enabled()) {
				host_mutex_lock(&manager->lock);
				if (manager->graphics_device_kind == KIKI_VIDEO_GRAPHICS_DEVICE_DRM_RENDER_NODE &&
				    manager->graphics_device) {
					render_node_copy = strdup((const char *)manager->graphics_device);
					hw_device = render_node_copy;
				}
				host_mutex_unlock(&manager->lock);
			}
#elif defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
			if (!media_software_override_enabled()) {
				host_mutex_lock(&manager->lock);
				if (manager->graphics_device_kind == KIKI_VIDEO_GRAPHICS_DEVICE_IOSURFACE)
					hw_device = (void *)(uintptr_t)1u;
				host_mutex_unlock(&manager->lock);
			}
#endif
			slot->media = kiki_video_media_open_file_extent_with_device(
				*input, input_extent, hw_device);
#if defined(_WIN32)
			kiki_video_mf_device_release(hw_device);
#endif
			free(render_node_copy);
			*input = NULL;
			if (slot->media) {
				slot->last_published_native = 0;
				slot->d3d11_counted =
					kiki_video_media_using_d3d11(slot->media) ? 1u : 0u;
				host_mutex_lock(&manager->lock);
				++manager->media_session_count;
				if (slot->d3d11_counted)
					++manager->media_d3d11_session_count;
				host_mutex_unlock(&manager->lock);
				info.status = 0;
				info.duration_ns = kiki_video_media_duration(slot->media);
			}
			break;
		}
		case KIKI_MEDIA_SEEK:
			info.status = kiki_video_media_seek(slot->media, request.value);
			if (!info.status) {
				slot->last_published_native = 0;
				clear_stream_frames(manager, request.cookie);
			}
			break;
		case KIKI_MEDIA_NEXT: {
			kiki_video_media_rgba_allocator_t allocator = {
				manager, media_acquire_aligned_rgba
			};
			kiki_video_media_decoded_frame_t frame;
			for (int attempt = 0; attempt < 2; ++attempt) {
				int native_failed = 0;
				host_mutex_lock(&manager->lock);
				native_failed = slot->native_failed;
				host_mutex_unlock(&manager->lock);
				if (!native_failed)
					native_failed = stream_has_native_failure(manager, request.cookie);
				if (slot->media && native_failed &&
				    kiki_video_media_using_hardware(slot->media)) {
					int sw_rc = slot->last_published_native
						? kiki_video_media_disable_hardware_replay_last(slot->media)
						: kiki_video_media_disable_hardware(slot->media);
					slot->last_published_native = 0;
					if (slot->d3d11_counted && !kiki_video_media_using_d3d11(slot->media)) {
						slot->d3d11_counted = 0;
						host_mutex_lock(&manager->lock);
						if (manager->media_d3d11_session_count)
							--manager->media_d3d11_session_count;
						host_mutex_unlock(&manager->lock);
					}
					if (sw_rc != 0)
						break;
				}
				int rc = kiki_video_media_next_frame(slot->media, &allocator, &frame);
				if (slot->d3d11_counted &&
				    (!slot->media || !kiki_video_media_using_d3d11(slot->media))) {
					slot->d3d11_counted = 0;
					host_mutex_lock(&manager->lock);
					if (manager->media_d3d11_session_count)
						--manager->media_d3d11_session_count;
					host_mutex_unlock(&manager->lock);
				}
				if (rc == 0) {
					frame_response.status = KIKI_VIDEO_FRAME_RESPONSE_EOF;
					break;
				}
				if (rc != 1)
					break;
				/* Direct playback has no decoded backlog. Keep only frames
				 * still held by the guest; retained sentinels survive retirement. */
				clear_stream_frames(manager, request.cookie);
				/* Pin the publication and atomically re-check slot->native_failed
				 * under manager->lock so a concurrent rejection cannot race
				 * publish_owned_frame_locked(). */
				host_mutex_lock(&manager->lock);
				if ((frame.d3d11_texture || frame.native_frame) && slot->native_failed) {
					host_mutex_unlock(&manager->lock);
					if (frame.d3d11_texture) {
						if (frame.discard_d3d11 && frame.d3d11_owner)
							frame.discard_d3d11(frame.d3d11_owner);
						else if (frame.release_d3d11)
							frame.release_d3d11(
								frame.d3d11_owner ? frame.d3d11_owner : frame.d3d11_texture);
					}
					if (frame.native_frame && frame.release_native_frame)
						frame.release_native_frame(frame.native_frame);
					memset(&frame, 0, sizeof(frame));
					continue;
				}
				kiki_video_status_t status;
				uint64_t pts_ns = frame.pts_ns < 0 ? 0 : (uint64_t)frame.pts_ns;
				if (frame.d3d11_texture) {
					kiki_video_frame_slot_t incoming;
					memset(&incoming, 0, sizeof(incoming));
					incoming.native_handle = frame.d3d11_texture;
					incoming.native_owner = frame.d3d11_owner;
					incoming.retain_native = frame.retain_d3d11;
					incoming.release_native = frame.release_d3d11;
					incoming.discard_native = frame.discard_d3d11;
					incoming.native_surface_id = frame.d3d11_surface_id;
					incoming.frame_kind = KIKI_VIDEO_FRAME_D3D11_BGRA8;
					incoming.storage_bytes = frame.storage_bytes;
					incoming.width = frame.width;
					incoming.height = frame.height;
					incoming.stream_cookie = request.cookie;
					incoming.token = 0;
					incoming.timestamp_ns = pts_ns;
					status = publish_owned_frame_locked(manager, &incoming);
				} else if (frame.native_frame) {
					kiki_video_frame_slot_t incoming;
					memset(&incoming, 0, sizeof(incoming));
					incoming.native_handle = frame.native_frame;
					incoming.release_native = frame.release_native_frame;
					incoming.frame_kind = (kiki_video_frame_kind_t)frame.native_frame_kind;
					incoming.storage_bytes = frame.storage_bytes;
					incoming.width = frame.width;
					incoming.height = frame.height;
					incoming.stream_cookie = request.cookie;
					incoming.token = 0;
					incoming.timestamp_ns = pts_ns;
					status = publish_owned_frame_locked(manager, &incoming);
				} else {
					status = publish_owned_strided_rgba_locked(
						manager, request.cookie, 0, pts_ns,
						frame.width, frame.height, frame.stride_bytes,
						frame.rgba, frame.rgba_bytes,
						frame.rgba_alloc_bytes, 1u);
				}
				if (status == KIKI_VIDEO_STATUS_OK) {
					kiki_video_acquire_payload_t acquire = {request.cookie, 0};
					acquire_frame_locked(manager, &acquire, &frame_response);
				}
				host_mutex_unlock(&manager->lock);
				if (frame_response.status == KIKI_VIDEO_FRAME_RESPONSE_READY) {
					slot->last_published_native =
						(frame.d3d11_texture || frame.native_frame) ? 1u : 0u;
					kiki_video_media_commit_pts(slot->media, frame.pts_ns);
				}
				break;
			}
			break;
		}
		case KIKI_MEDIA_CLOSE:
			if (slot->media) {
				host_mutex_lock(&manager->lock);
				--manager->media_session_count;
				if (slot->d3d11_counted && manager->media_d3d11_session_count)
					--manager->media_d3d11_session_count;
				host_mutex_unlock(&manager->lock);
			}
			slot->d3d11_counted = 0;
			slot->last_published_native = 0;
			host_mutex_lock(&manager->lock);
			slot->native_failed = 0;
			host_mutex_unlock(&manager->lock);
			clear_native_failure(manager, request.cookie);
			kiki_video_media_close(slot->media);
			if (slot->spool) fclose(slot->spool);
			slot->media = NULL; slot->spool = NULL;
			slot->length = slot->received = 0;
			clear_stream_frames(manager, request.cookie);
			info.status = 0;
			break;
		}
		host_mutex_unlock(&slot->lock);
		host_mutex_lock(&manager->media_lock);
		--slot->users;
		if (created && info.status) slot->closing = 1;
		if (slot->closing && !slot->users) {
			slot->cookie = 0;
			slot->closing = 0;
		}
		host_cond_broadcast(&manager->media_changed);
		host_mutex_unlock(&manager->media_lock);
	} else if (op == KIKI_MEDIA_CLOSE && missing) info.status = 0;
	memcpy(*out, op == KIKI_MEDIA_NEXT ? (const void *)&frame_response : (const void *)&info,
		*out_bytes);
	return KIKI_VIDEO_STATUS_OK;
}
#endif

int kiki_video_direct_media_available(void)
{
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	return 1;
#else
	return 0;
#endif
}

kiki_video_status_t kiki_video_manager_open_media_file(kiki_video_manager_t *manager,
	uint32_t cookie, FILE *file, uint8_t **out, size_t *out_bytes)
{
	return kiki_video_manager_open_media_file_extent(
		manager, cookie, file, NULL, out, out_bytes);
}

kiki_video_status_t kiki_video_manager_open_media_file_extent(
	kiki_video_manager_t *manager, uint32_t cookie, FILE *file,
	const kiki_host_fs_extent_t *extent, uint8_t **out, size_t *out_bytes)
{
	kiki_video_status_t status = KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
	if (!out || !out_bytes) {
		if (file) fclose(file);
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	*out = NULL; *out_bytes = 0;
	if (!manager || !cookie || !file) {
		if (file) fclose(file);
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	kiki_media_request_t request = {cookie, 0, 0};
	status = media_exchange(manager, KIKI_MEDIA_OPEN_FD,
		(const uint8_t *)&request, sizeof(request), out, out_bytes, &file,
		extent);
#else
	(void)extent;
#endif
	if (file) fclose(file);
	return status;
}

void kiki_video_manager_test_pause_media(kiki_video_manager_t *manager, uint32_t cookie)
{
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	host_mutex_lock(&manager->media_lock);
	manager->test_media_pause_cookie = cookie;
	host_cond_broadcast(&manager->media_changed);
	host_mutex_unlock(&manager->media_lock);
#else
	(void)manager; (void)cookie;
#endif
}

unsigned kiki_video_manager_test_media_state(kiki_video_manager_t *manager,
	uint32_t cookie, uint32_t *users)
{
	*users = 0;
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	/* A regressed global lock must fail the test deadline rather than hang
	 * its observer behind the intentionally stalled stream. */
	if (!host_mutex_trylock(&manager->media_lock)) return 0;
	unsigned state = manager->media_blocked ? 4u : 0u;
	if (manager->test_media_waiting_cookie == cookie) state |= 1u;
	for (kiki_media_slot_t *slot = manager->media; slot; slot = slot->next) {
		if (slot->cookie != cookie) continue;
		*users = slot->users;
		if (slot->closing) state |= 2u;
		break;
	}
	host_mutex_unlock(&manager->media_lock);
	return state;
#else
	(void)manager; (void)cookie;
	return 0;
#endif
}

kiki_video_status_t kiki_video_manager_exchange(
	kiki_video_manager_t *manager,
	const void *message, size_t message_bytes,
	uint8_t **out_response, size_t *out_response_bytes)
{
	if (!manager || !message || !out_response || !out_response_bytes)
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	*out_response = NULL;
	*out_response_bytes = 0;
	if (message_bytes < sizeof(kiki_video_message_header_t))
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	kiki_video_message_header_t header;
	memcpy(&header, message, sizeof(header));
	if (header.magic != KIKI_VIDEO_PROTOCOL_MAGIC ||
	    header.version != KIKI_VIDEO_PROTOCOL_VERSION ||
	    header.payload_bytes !=
		    message_bytes - sizeof(kiki_video_message_header_t))
		return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
	const uint8_t *payload =
		(const uint8_t *)message + sizeof(kiki_video_message_header_t);
	if (header.op >= KIKI_MEDIA_BEGIN && header.op <= KIKI_MEDIA_CLOSE) {
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
		return media_exchange(manager, header.op, payload, header.payload_bytes,
			out_response, out_response_bytes, NULL, NULL);
#else
		return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
#endif
	}
	if (header.op == KIKI_VIDEO_OP_PACKET_ACQUIRE)
		return exchange_packet(manager, message, message_bytes,
			out_response, out_response_bytes);
	if (header.op == KIKI_VIDEO_OP_ACQUIRE_FRAME) {
		if (header.payload_bytes != sizeof(kiki_video_acquire_payload_t))
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		kiki_video_acquire_payload_t request;
		memcpy(&request, payload, sizeof(request));
		if (!request.stream_cookie)
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		kiki_video_acquire_response_t *response =
			(kiki_video_acquire_response_t *)malloc(sizeof(*response));
		if (!response)
			return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
		host_mutex_lock(&manager->lock);
		if (request.token == KIKI_VIDEO_ACQUIRE_TOKEN_SYNC) {
			uint64_t submitted = stream_submitted_sequence_locked(
				manager, request.stream_cookie);
			while (manager->processed_job_sequence < submitted &&
			       manager->started && !manager->stop_requested) {
				(void)host_cond_timedwait(
					&manager->queue_changed, &manager->lock, 50u);
			}
			request.token = 0;
		}
		acquire_frame_locked(manager, &request, response);
		if (request.token != KIKI_VIDEO_ACQUIRE_TOKEN_PEEK &&
		    manager->eviction_trace_enabled) {
			const kiki_video_frame_slot_t *selected = NULL;
			if (response->sentinel) {
				for (uint32_t i = 0; i < KIKI_VIDEO_SENTINEL_CAPACITY; ++i)
					if (manager->sentinels[i].id == response->sentinel)
						selected = manager->sentinels[i].slot;
			}
			trace_frame_store_locked(manager, "acquire", request.stream_cookie,
				request.token, selected, response->status);
		}
		host_mutex_unlock(&manager->lock);
		if (video_timing_enabled() &&
		    (video_timing_level() >= 2 ||
		     response->status == KIKI_VIDEO_FRAME_RESPONSE_ERROR) &&
		    response->status != KIKI_VIDEO_FRAME_RESPONSE_EAGAIN)
			video_timing_printf(
				"[video-timing] ACQUIRE stream=%u status=%u sentinel=%u "
				"pts_ms=%lld host_ms=%llu\n",
				request.stream_cookie, response->status,
				response->sentinel,
				(long long)(response->pts / 1000000),
				(unsigned long long)(host_now_ns() / 1000000u));
		*out_response = (uint8_t *)response;
		*out_response_bytes = sizeof(*response);
		return KIKI_VIDEO_STATUS_OK;
	}
	if (header.op == KIKI_VIDEO_OP_RELEASE_FRAME) {
		if (header.payload_bytes != sizeof(kiki_video_release_payload_t))
			return KIKI_VIDEO_STATUS_PROTOCOL_ERROR;
		kiki_video_release_payload_t request;
		memcpy(&request, payload, sizeof(request));
		host_mutex_lock(&manager->lock);
		release_frame_sentinel_locked(manager, request.sentinel);
		host_mutex_unlock(&manager->lock);
		if (video_timing_level() >= 2)
			video_timing_printf(
				"[video-timing] RELEASE sentinel=%u host_ms=%llu\n",
				request.sentinel,
				(unsigned long long)(host_now_ns() / 1000000u));
		return KIKI_VIDEO_STATUS_OK;
	}
	if (manager->extension->async_cookie) {
		uint32_t cookie = manager->extension->async_cookie(header, payload);
		if (cookie)
			return manager_submit_internal_ex(manager, message, message_bytes,
				NULL, 1, manager->extension->async_high_water, cookie);
	}
	uint64_t sequence = 0;
	kiki_video_status_t status = manager_submit_internal_ex(
		manager, message, message_bytes, &sequence, 1, 0, 0);
	if (status != KIKI_VIDEO_STATUS_OK)
		return status;
	host_mutex_lock(&manager->lock);
	while (manager->processed_job_sequence < sequence &&
	       manager->started && !manager->stop_requested) {
		(void)host_cond_timedwait(
			&manager->queue_changed, &manager->lock, 50u);
	}
	if (manager->processed_job_sequence < sequence) {
		host_mutex_unlock(&manager->lock);
		return KIKI_VIDEO_STATUS_INVALID_STATE;
	}
	uint32_t stream_cookie = 0;
	if (header.payload_bytes >= sizeof(stream_cookie))
		memcpy(&stream_cookie, payload, sizeof(stream_cookie));
	uint8_t terminal = stream_cookie
		? stream_terminal_locked(manager, stream_cookie) : 0;
	host_mutex_unlock(&manager->lock);
	return terminal == 2
		? KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE
		: KIKI_VIDEO_STATUS_OK;
}

static uint32_t resolve_token_route_locked(kiki_video_manager_t *manager,
	uint32_t token)
{
	uint64_t newest_generation = 0;
	uint32_t stream_cookie = 0;
	uint32_t index;

	for (index = 0; index < KIKI_VIDEO_TOKEN_ROUTE_CAPACITY; ++index) {
		const kiki_video_token_route_t *route = &manager->token_routes[index];
		if (route->generation > newest_generation && route->token == token) {
			newest_generation = route->generation;
			stream_cookie = route->stream_cookie;
		}
	}
	return stream_cookie;
}

static int frame_available(const kiki_video_frame_slot_t *slot)
{
	return frame_slot_occupied(slot) && !slot->retired;
}

static int frame_fits_surface(
	const kiki_video_frame_slot_t *slot, uint32_t width, uint32_t height)
{
	return frame_available(slot) &&
		slot->width <= width &&
		slot->height == height;
}

static kiki_video_frame_slot_t *find_frame_locked(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint32_t token,
	uint32_t width, uint32_t height)
{
	kiki_video_frame_slot_t *newest = NULL;
	uint32_t resolved_stream = stream_cookie;
	uint32_t index;

	/* A caller-supplied stream cookie is authoritative. Pointer-shaped guest
	 * packet tokens can overlap the host-only sentinel id range. */
	if (stream_cookie == 0 && token > KIKI_VIDEO_SENTINEL_BASE) {
		for (index = 0; index < KIKI_VIDEO_SENTINEL_CAPACITY; ++index) {
			const kiki_video_sentinel_t *sentinel =
				&manager->sentinels[index];
			kiki_video_frame_slot_t *slot = sentinel->slot;
			/* An existing sentinel pins retired storage through stream close.
			 * Ordinary lookups below must still exclude retired frames. */
			if (sentinel->id != token || !slot ||
			    !frame_slot_occupied(slot))
				continue;
			return slot;
		}
		/* Issued sentinel ids name one pinned frame exactly. Once released or
		 * evicted they must not enter the ordinary newest-frame fallback.
		 * Values above the issued range remain valid Spike 2 pointer tokens. */
		if (token <= manager->next_sentinel_id)
			return NULL;
	}
	if (resolved_stream == 0) {
		resolved_stream = resolve_token_route_locked(manager, token);
	}
	if (resolved_stream != 0) {
		for (index = 0; index < manager->max_frame_slots; ++index) {
			kiki_video_frame_slot_t *slot = &manager->frames[index];
			if (!frame_available(slot) ||
				slot->stream_cookie != resolved_stream) {
				continue;
			}
			if (slot->token == token &&
				(!newest || slot->sequence > newest->sequence)) {
				newest = slot;
			}
		}
		if (newest) {
			return newest;
		}
		for (index = 0; index < manager->max_frame_slots; ++index) {
			kiki_video_frame_slot_t *slot = &manager->frames[index];
			if (frame_available(slot) &&
				slot->stream_cookie == resolved_stream &&
				(!newest || slot->sequence > newest->sequence)) {
				newest = slot;
			}
		}
		return newest;
	}
	/* Test-produced frames and a freshly recreated manager can predate the
	 * short token-route ring. Accept an otherwise unambiguous exact token
	 * before considering the looser same-size fallback. */
	if (token != 0) {
		uint32_t exact_stream = 0;
		for (index = 0; index < manager->max_frame_slots; ++index) {
			kiki_video_frame_slot_t *slot = &manager->frames[index];
			if (!frame_available(slot) ||
			    slot->token != token)
				continue;
			if (exact_stream != 0 && exact_stream != slot->stream_cookie)
				return NULL;
			exact_stream = slot->stream_cookie;
			if (!newest || slot->sequence > newest->sequence)
				newest = slot;
		}
		if (newest)
			return newest;
	}

	/* No token route: only one stream may own this size. */
	{
		uint32_t unique_stream = 0;
		for (index = 0; index < manager->max_frame_slots; ++index) {
			kiki_video_frame_slot_t *slot = &manager->frames[index];
			if (!frame_fits_surface(slot, width, height)) {
				continue;
			}
			if (unique_stream == 0) {
				unique_stream = slot->stream_cookie;
			} else if (unique_stream != slot->stream_cookie) {
				return NULL;
			}
			if (!newest || slot->sequence > newest->sequence) {
				newest = slot;
			}
		}
	}
	return newest;
}

/* Spike 2's identity decoder passes compressed buffers in decode order.
 * B-frame PTS can make its downstream sink deliver four packets together.
 * Selecting the newest output collapses that burst to one displayed frame.
 * Keep decoding asynchronous and select the due PTS on each render refresh.
 * Exact-frame sentinels remain on their own clock. */
static kiki_video_frame_slot_t *find_present_frame_locked(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint64_t now_ns)
{
	kiki_video_frame_slot_t *first = NULL;
	kiki_video_frame_slot_t *newest = NULL;
	uint32_t timed_frames = 0;
	for (uint32_t i = 0; i < manager->max_frame_slots; ++i) {
		kiki_video_frame_slot_t *slot = &manager->frames[i];
		if (!frame_available(slot) || slot->stream_cookie != stream_cookie)
			continue;
		if (!newest || slot->sequence > newest->sequence)
			newest = slot;
		if (slot->timestamp_ns != UINT64_MAX)
			++timed_frames;
		/* GST_CLOCK_TIME_NONE is not a presentation timestamp. */
		if (slot->timestamp_ns != UINT64_MAX &&
		    (!first || slot->timestamp_ns < first->timestamp_ns))
			first = slot;
	}
	if (!first)
		return newest;
	kiki_video_presentation_clock_t *clock = NULL;
	kiki_video_presentation_clock_t *available = NULL;
	for (uint32_t i = 0; i < KIKI_VIDEO_MAX_SESSIONS; ++i) {
		kiki_video_presentation_clock_t *candidate = &manager->presentation_clocks[i];
		if (candidate->stream_cookie == stream_cookie) {
			clock = candidate;
			break;
		}
		if (!available || !candidate->stream_cookie ||
		    (available->stream_cookie && candidate->last_used_ns < available->last_used_ns))
			available = candidate;
	}
	if (!clock) {
		clock = available;
		memset(clock, 0, sizeof(*clock));
		clock->stream_cookie = stream_cookie;
		clock->origin_pts = first->timestamp_ns;
		clock->origin_ns = now_ns;
	}
	clock->last_used_ns = now_ns;
	if (!clock->started) {
		/* The opening output can precede the first reordered burst. Anchor
		 * only once a small decoded preroll is available, otherwise the first
		 * two B frames of every later burst are already late. Bound the wait
		 * for very short clips, missing frames and small frame stores. */
		uint32_t preroll = manager->max_frame_slots < 4u
			? manager->max_frame_slots : 4u;
		if (timed_frames < preroll &&
		    (now_ns < clock->origin_ns || now_ns - clock->origin_ns < UINT64_C(250000000)))
			return first;
		clock->origin_pts = first->timestamp_ns;
		clock->origin_ns = now_ns;
		clock->started = 1;
	}
	uint64_t elapsed = now_ns >= clock->origin_ns ? now_ns - clock->origin_ns : 0;
	uint64_t due = elapsed > UINT64_MAX - clock->origin_pts
		? UINT64_MAX : clock->origin_pts + elapsed;
	kiki_video_frame_slot_t *selected = NULL;
	for (uint32_t i = 0; i < manager->max_frame_slots; ++i) {
		kiki_video_frame_slot_t *slot = &manager->frames[i];
		if (!frame_available(slot) || slot->stream_cookie != stream_cookie ||
		    slot->timestamp_ns == UINT64_MAX || slot->timestamp_ns > due)
			continue;
		if (!selected || slot->timestamp_ns > selected->timestamp_ns ||
		    (slot->timestamp_ns == selected->timestamp_ns && slot->sequence > selected->sequence))
			selected = slot;
	}
	/* A bounded store can lose the due frame under pressure. Keep the existing
	 * texture until another frame becomes due; never jump into future video. */
	return selected;
}

static kiki_video_status_t lock_frame(
	kiki_video_manager_t *manager,
	uint32_t stream_cookie,
	uint32_t token,
	uint32_t width,
	uint32_t height,
	kiki_video_frame_view_t *out_view, int presentation, uint64_t now_ns)
{
	kiki_video_frame_slot_t *slot;

	if (!manager || !out_view || width == 0 || height == 0) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	memset(out_view, 0, sizeof(*out_view));
	host_mutex_lock(&manager->lock);
	if (manager->stop_requested) {
		host_mutex_unlock(&manager->lock);
		return KIKI_VIDEO_STATUS_INVALID_STATE;
	}
	++manager->stats.frame_lookups;
	slot = presentation
		? find_present_frame_locked(manager, stream_cookie, now_ns)
		: find_frame_locked(manager, stream_cookie, token, width, height);
	trace_frame_store_locked(manager, presentation ? "present" : "lookup",
		stream_cookie, token, slot, slot ? KIKI_VIDEO_STATUS_OK :
		KIKI_VIDEO_STATUS_NOT_FOUND);
	if (!slot) {
		++manager->stats.frame_misses;
		host_mutex_unlock(&manager->lock);
		return KIKI_VIDEO_STATUS_NOT_FOUND;
	}
	if (slot->reader_count == UINT32_MAX) {
		host_mutex_unlock(&manager->lock);
		return KIKI_VIDEO_STATUS_INVALID_STATE;
	}
	++manager->stats.frame_hits;
	out_view->rgba = slot->rgba;
	out_view->native_handle = slot->native_handle;
	out_view->native_surface_id = slot->native_surface_id;
	out_view->native_owner = slot->native_owner;
	out_view->retain_native = slot->retain_native;
	out_view->release_native = slot->native_owner ? slot->release_native : NULL;
	out_view->frame_kind = slot->frame_kind;
	out_view->width = slot->width;
	out_view->height = slot->height;
	out_view->stride_bytes = slot->stride_bytes;
	out_view->rgba_bytes = slot->rgba_bytes;
	out_view->stream_cookie = slot->stream_cookie;
	out_view->token = slot->token;
	out_view->timestamp_ns = slot->timestamp_ns;
	out_view->sequence = slot->sequence;
	out_view->_slot = slot;
	++slot->reader_count;
	host_mutex_unlock(&manager->lock);
	return KIKI_VIDEO_STATUS_OK;
}

kiki_video_status_t kiki_video_manager_lock_frame(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint32_t token,
	uint32_t width, uint32_t height, kiki_video_frame_view_t *out_view)
{
	return lock_frame(manager, stream_cookie, token, width, height, out_view, 0, 0);
}

kiki_video_status_t kiki_video_manager_lock_present_frame(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint64_t now_ns,
	uint32_t width, uint32_t height, kiki_video_frame_view_t *out_view)
{
	if (!stream_cookie)
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	return lock_frame(manager, stream_cookie, 0, width, height, out_view, 1, now_ns);
}

void kiki_video_manager_unlock_frame(kiki_video_manager_t *manager,
	kiki_video_frame_view_t *view)
{
	kiki_video_frame_slot_t *slot;

	if (!manager || !view || !view->_slot) {
		return;
	}
	slot = (kiki_video_frame_slot_t *)view->_slot;
	host_mutex_lock(&manager->lock);
	if (slot->reader_count != 0) {
		--slot->reader_count;
	}
	if (slot->reader_count == 0 && slot->retired) {
		manager->frame_store_bytes -= slot->storage_bytes;
		release_frame_slot(manager, slot);
	}
	memset(view, 0, sizeof(*view));
	host_cond_broadcast(&manager->queue_changed);
	host_mutex_unlock(&manager->lock);
}

void kiki_video_manager_get_stats(kiki_video_manager_t *manager,
	kiki_video_manager_stats_t *out_stats)
{
	if (!manager || !out_stats) {
		return;
	}
	host_mutex_lock(&manager->lock);
	*out_stats = manager->stats;
#if defined(KIKI_HAVE_FFMPEG_MEDIA)
	/* Packet-worker statistics do not see native media readers. */
	if (manager->media_session_count) {
		out_stats->session_count += manager->media_session_count;
		out_stats->backend_available = 1;
		if (manager->media_d3d11_session_count) {
			out_stats->backend_mask |= KIKI_VIDEO_BACKEND_FFMPEG_D3D11;
			out_stats->preferred_backend = KIKI_VIDEO_BACKEND_FFMPEG_D3D11;
		}
		if (manager->media_session_count > manager->media_d3d11_session_count) {
			out_stats->backend_mask |= KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE;
			if (!manager->media_d3d11_session_count)
				out_stats->preferred_backend = KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE;
		}
	}
#endif
	out_stats->struct_size = sizeof(*out_stats);
	out_stats->frame_store_bytes = manager->frame_store_bytes;
	out_stats->max_frame_slots = manager->max_frame_slots;
	out_stats->max_frame_store_bytes = manager->max_frame_store_bytes;
	for (uint32_t i = 0; i < manager->max_frame_slots; ++i) {
		const kiki_video_frame_slot_t *slot = &manager->frames[i];
		if (frame_slot_occupied(slot)) {
			++out_stats->frame_slots_used;
			if (!slot->retired && !slot->guest_delivered)
				++out_stats->unread_frames;
		}
	}
	host_mutex_unlock(&manager->lock);
}

size_t kiki_video_manager_copy_last_error(kiki_video_manager_t *manager,
	char *destination, size_t destination_bytes)
{
	size_t required;

	if (!manager) {
		return 0;
	}
	host_mutex_lock(&manager->lock);
	required = strlen(manager->last_error) + 1;
	if (destination && destination_bytes > 0) {
		size_t copied = required;
		if (copied > destination_bytes) {
			copied = destination_bytes;
		}
		memcpy(destination, manager->last_error, copied - 1);
		destination[copied - 1] = '\0';
	}
	host_mutex_unlock(&manager->lock);
	return required;
}

kiki_video_status_t kiki_video_manager_test_publish_rgba(
	kiki_video_manager_t *manager,
	uint32_t stream_cookie,
	uint32_t token,
	uint64_t timestamp_ns,
	uint32_t width,
	uint32_t height,
	const uint8_t *rgba,
	size_t rgba_bytes)
{
	size_t row_bytes;
	size_t expected_bytes;
	uint8_t *copy;

	if (!manager || stream_cookie == 0 || width == 0 || height == 0 ||
		width > KIKI_VIDEO_MAX_DIMENSION ||
		height > KIKI_VIDEO_MAX_DIMENSION || !rgba ||
		!checked_multiply_size(width, 4u, &row_bytes) ||
		!checked_multiply_size(row_bytes, height, &expected_bytes)) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	if (rgba_bytes != expected_bytes || expected_bytes > UINT32_MAX ||
		expected_bytes > KIKI_VIDEO_MAX_FRAME_BYTES) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	copy = (uint8_t *)malloc(expected_bytes);
	if (!copy) {
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	memcpy(copy, rgba, expected_bytes);
	return publish_owned_rgba(manager, stream_cookie, token, timestamp_ns,
		width, height, copy, (uint32_t)expected_bytes);
}

kiki_video_status_t kiki_video_manager_test_publish_strided_rgba(
	kiki_video_manager_t *manager,
	uint32_t stream_cookie,
	uint32_t token,
	uint64_t timestamp_ns,
	uint32_t width,
	uint32_t height,
	uint32_t stride_bytes,
	const uint8_t *rgba,
	size_t rgba_bytes)
{
	size_t row_bytes;
	size_t expected_bytes;
	uint8_t *copy;

	if (!manager || stream_cookie == 0 || width == 0 || height == 0 ||
		width > KIKI_VIDEO_MAX_DIMENSION ||
		height > KIKI_VIDEO_MAX_DIMENSION || !rgba ||
		!checked_multiply_size(width, 4u, &row_bytes) ||
		stride_bytes < row_bytes || (stride_bytes & 3u) != 0 ||
		!checked_multiply_size(stride_bytes, height, &expected_bytes) ||
		expected_bytes > UINT32_MAX || rgba_bytes < expected_bytes) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	copy = (uint8_t *)malloc(expected_bytes);
	if (!copy) {
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	memcpy(copy, rgba, expected_bytes);
	host_mutex_lock(&manager->lock);
	kiki_video_status_t status = publish_owned_strided_rgba_locked(
		manager, stream_cookie, token, timestamp_ns, width, height,
		stride_bytes, copy, (uint32_t)expected_bytes, 0, 0);
	host_mutex_unlock(&manager->lock);
	return status;
}

void kiki_video_manager_test_set_stream_eof(
	kiki_video_manager_t *manager, uint32_t stream_cookie, int eof)
{
	if (!manager || !stream_cookie)
		return;
	set_stream_terminal(manager, stream_cookie, eof ? 1 : 0);
}

void kiki_video_manager_test_pause_worker(
	kiki_video_manager_t *manager, int paused)
{
	if (!manager)
		return;
	host_mutex_lock(&manager->lock);
	manager->test_worker_paused = paused != 0;
	host_cond_broadcast(&manager->queue_changed);
	host_mutex_unlock(&manager->lock);
}

void kiki_video_manager_test_pause_active_worker(
	kiki_video_manager_t *manager, int paused)
{
	if (!manager)
		return;
	host_mutex_lock(&manager->lock);
	manager->test_active_worker_paused = paused != 0;
	host_cond_broadcast(&manager->queue_changed);
	host_mutex_unlock(&manager->lock);
}

int kiki_video_test_packet_timestamp_routing(void)
{
	kiki_video_manager_t manager;
	kiki_video_session_t session;
	kiki_video_token_entry_t entry;

	memset(&manager, 0, sizeof(manager));
	memset(&session, 0, sizeof(session));
	token_fifo_push(&manager, &session, 1, UINT64_C(2000000000),
		INT64_C(180000), INT64_C(90000));
	token_fifo_push(&manager, &session, 2, UINT64_C(1000000000),
		INT64_C(90000), INT64_C(45000));
	if (!token_fifo_take_packet_timestamp(&session, INT64_C(90000), &entry) ||
		entry.token != 2 ||
		!token_fifo_take_packet_timestamp(&session, INT64_C(180000), &entry) ||
		entry.token != 1)
		return 0;
	token_fifo_push(&manager, &session, 3, 3, INT64_MIN, INT64_C(90000));
	token_fifo_push(&manager, &session, 4, 4, -INT64_C(45000),
		-INT64_C(90000));
	if (!token_fifo_take_packet_timestamp(&session, -INT64_C(45000), &entry) ||
		entry.token != 4 ||
		!token_fifo_take_packet_timestamp(&session, INT64_C(90000), &entry) ||
		entry.token != 3)
		return 0;
	token_fifo_push(&manager, &session, 5, 5, INT64_C(270000),
		INT64_C(225000));
	token_fifo_push(&manager, &session, 6, 6, INT64_C(270000),
		INT64_C(225000));
	return token_fifo_take_packet_timestamp(
			&session, INT64_C(270000), &entry) && entry.token == 5 &&
		token_fifo_take_packet_timestamp(
			&session, INT64_C(270000), &entry) && entry.token == 6 &&
		session.token_count == 0;
}

kiki_video_status_t kiki_video_manager_test_publish_d3d11_bgra(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint32_t token,
	uint64_t timestamp_ns, uint32_t width, uint32_t height,
	const uint8_t *bgra, size_t bgra_bytes)
{
#if defined(_WIN32)
	kiki_video_mf_frame_t frame;
	void *device;

	if (!manager || stream_cookie == 0 || width == 0 || height == 0 ||
		!bgra || width > KIKI_VIDEO_MAX_DIMENSION ||
		height > KIKI_VIDEO_MAX_DIMENSION) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	host_mutex_lock(&manager->lock);
	device = manager->graphics_device_kind ==
		KIKI_VIDEO_GRAPHICS_DEVICE_D3D11
		? manager->graphics_device : NULL;
	host_mutex_unlock(&manager->lock);
	if (!device) {
		return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
	}
	memset(&frame, 0, sizeof(frame));
	if (kiki_video_mf_create_bgra_texture(device, width, height,
		bgra, bgra_bytes, &frame) != 0) {
		return KIKI_VIDEO_STATUS_DECODE_ERROR;
	}
	return publish_owned_mf_frame(manager, stream_cookie, token,
		timestamp_ns, &frame);
#else
	(void)manager;
	(void)stream_cookie;
	(void)token;
	(void)timestamp_ns;
	(void)width;
	(void)height;
	(void)bgra;
	(void)bgra_bytes;
	return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
#endif
}

kiki_video_status_t kiki_video_manager_test_publish_dmabuf_nv12(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint32_t token,
	uint64_t timestamp_ns, const kiki_video_dmabuf_frame_t *frame)
{
#if defined(__linux__)
	kiki_video_frame_slot_t incoming;
	kiki_video_dmabuf_frame_t *owned;
	uint64_t storage_bytes;
	uint32_t index;

	if (!manager || stream_cookie == 0 || !frame || frame->width == 0 ||
		frame->height == 0 || frame->width > KIKI_VIDEO_MAX_DIMENSION ||
		frame->height > KIKI_VIDEO_MAX_DIMENSION ||
		frame->fourcc != KIKI_DRM_FORMAT_NV12 || frame->plane_count != 2) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	storage_bytes = (uint64_t)frame->width * frame->height * 4u;
	if (storage_bytes == 0 || storage_bytes > UINT32_MAX ||
		storage_bytes > KIKI_VIDEO_MAX_FRAME_BYTES) {
		return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
	}
	owned = (kiki_video_dmabuf_frame_t *)malloc(sizeof(*owned));
	if (!owned) {
		return KIKI_VIDEO_STATUS_OUT_OF_MEMORY;
	}
	*owned = *frame;
	for (index = 0; index < KIKI_VIDEO_DMABUF_MAX_PLANES; ++index) {
		owned->planes[index].fd = -1;
	}
	for (index = 0; index < frame->plane_count; ++index) {
		if (frame->planes[index].fd < 0 || frame->planes[index].pitch == 0) {
			release_dmabuf_frame(owned);
			return KIKI_VIDEO_STATUS_INVALID_ARGUMENT;
		}
		owned->planes[index] = frame->planes[index];
		owned->planes[index].fd = fcntl(
			frame->planes[index].fd, F_DUPFD_CLOEXEC, 0);
		if (owned->planes[index].fd < 0) {
			release_dmabuf_frame(owned);
			return KIKI_VIDEO_STATUS_DECODE_ERROR;
		}
	}
	memset(&incoming, 0, sizeof(incoming));
	incoming.native_handle = owned;
	incoming.release_native = release_dmabuf_frame;
	incoming.frame_kind = KIKI_VIDEO_FRAME_DMABUF_NV12;
	incoming.storage_bytes = (uint32_t)storage_bytes;
	incoming.width = owned->width;
	incoming.height = owned->height;
	incoming.stream_cookie = stream_cookie;
	incoming.token = token;
	incoming.timestamp_ns = timestamp_ns;
	return publish_owned_frame(manager, &incoming);
#else
	(void)manager;
	(void)stream_cookie;
	(void)token;
	(void)timestamp_ns;
	(void)frame;
	return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
#endif
}
