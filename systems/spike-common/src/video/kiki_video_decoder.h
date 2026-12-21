#ifndef KIKI_VIDEO_DECODER_H
#define KIKI_VIDEO_DECODER_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "host/host_fs.h"
#include "video/kiki_video_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_VIDEO_MANAGER_CONFIG_VERSION UINT32_C(1)
#define KIKI_VIDEO_DMABUF_MAX_PLANES UINT32_C(4)
#define KIKI_VIDEO_DMABUF_MODIFIER_INVALID UINT64_C(0x00ffffffffffffff)

typedef struct kiki_video_manager kiki_video_manager_t;

typedef enum kiki_video_status {
	KIKI_VIDEO_STATUS_OK = 0,
	KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE = 1,
	KIKI_VIDEO_STATUS_INVALID_ARGUMENT = -1,
	KIKI_VIDEO_STATUS_OUT_OF_MEMORY = -2,
	KIKI_VIDEO_STATUS_INVALID_STATE = -3,
	KIKI_VIDEO_STATUS_QUEUE_FULL = -4,
	KIKI_VIDEO_STATUS_PROTOCOL_ERROR = -5,
	KIKI_VIDEO_STATUS_NOT_FOUND = -6,
	KIKI_VIDEO_STATUS_DECODE_ERROR = -7
} kiki_video_status_t;

typedef enum kiki_video_backend {
	KIKI_VIDEO_BACKEND_NONE = 0,
	KIKI_VIDEO_BACKEND_OPENH264 = 1,
	KIKI_VIDEO_BACKEND_MEDIA_FOUNDATION_D3D11 = 2,
	KIKI_VIDEO_BACKEND_FFMPEG_VAAPI = 4,
	KIKI_VIDEO_BACKEND_VIDEOTOOLBOX = 8,
	/* Explicit KIKI_VIDEO_FF=1 selection of the FFmpeg packet decoder. */
	KIKI_VIDEO_BACKEND_FFMPEG_SOFTWARE = 16,
	/* Explicit diagnostic HEVC path; requires the renderer's D3D11 device. */
	KIKI_VIDEO_BACKEND_FFMPEG_D3D11 = 32
} kiki_video_backend_t;

typedef enum kiki_video_frame_kind {
	KIKI_VIDEO_FRAME_RGBA8 = 0,
	KIKI_VIDEO_FRAME_D3D11_BGRA8 = 1,
	KIKI_VIDEO_FRAME_DMABUF_NV12 = 2,
	KIKI_VIDEO_FRAME_IOSURFACE_BGRA8 = 3
} kiki_video_frame_kind_t;

typedef enum kiki_video_graphics_device_kind {
	KIKI_VIDEO_GRAPHICS_DEVICE_NONE = 0,
	KIKI_VIDEO_GRAPHICS_DEVICE_D3D11 = 1,
	KIKI_VIDEO_GRAPHICS_DEVICE_DRM_RENDER_NODE = 2,
	/* macOS: the renderer can import IOSurfaces, so VideoToolbox may decode.
	 * It carries no device pointer of its own. */
	KIKI_VIDEO_GRAPHICS_DEVICE_IOSURFACE = 3
} kiki_video_graphics_device_kind_t;

typedef enum kiki_video_yuv_color_space {
	KIKI_VIDEO_YUV_COLOR_SPACE_BT601 = 0,
	KIKI_VIDEO_YUV_COLOR_SPACE_BT709 = 1,
	KIKI_VIDEO_YUV_COLOR_SPACE_BT2020 = 2
} kiki_video_yuv_color_space_t;

typedef enum kiki_video_yuv_range {
	KIKI_VIDEO_YUV_RANGE_LIMITED = 0,
	KIKI_VIDEO_YUV_RANGE_FULL = 1
} kiki_video_yuv_range_t;

typedef enum kiki_video_chroma_siting {
	KIKI_VIDEO_CHROMA_SITING_ZERO = 0,
	KIKI_VIDEO_CHROMA_SITING_HALF = 1
} kiki_video_chroma_siting_t;

typedef struct kiki_video_dmabuf_plane {
	int fd;
	uint32_t offset;
	uint32_t pitch;
	uint64_t modifier;
} kiki_video_dmabuf_plane_t;

/* Each plane owns its fd. The frame-store release callback closes all of them. */
typedef struct kiki_video_dmabuf_frame {
	uint32_t width;
	uint32_t height;
	uint32_t fourcc;
	uint32_t plane_count;
	uint32_t color_space;
	uint32_t sample_range;
	uint32_t horizontal_siting;
	uint32_t vertical_siting;
	kiki_video_dmabuf_plane_t planes[KIKI_VIDEO_DMABUF_MAX_PLANES];
} kiki_video_dmabuf_frame_t;

/* VideoToolbox output. The surface is BGRA8 so the renderer binds it through
 * EGL_ANGLE_iosurface_client_buffer and samples it like any other BGRA texture.
 * The frame-store release callback drops the retained pixel buffer. */
typedef struct kiki_video_iosurface_frame {
	void *surface;
	uint32_t width;
	uint32_t height;
} kiki_video_iosurface_frame_t;

typedef struct kiki_video_manager_config {
	uint32_t struct_size;
	uint32_t version;
	/* Reserved in production. Comparison-only builds use this exact external
	 * OpenH264 filename; a reference load failure never selects another file. */
	const char *module_path;
	uint32_t max_queue_jobs;
	uint32_t max_queue_bytes;
	uint32_t max_sessions;
	uint32_t max_frame_slots;
	uint32_t max_frame_store_bytes;
	/* Wire formats an adapter adds for its sessions; NULL for the standard
	 * protocol only. Must outlive the manager. */
	const struct kiki_video_extension *extension;
} kiki_video_manager_config_t;

typedef struct kiki_video_frame_view {
	const uint8_t *rgba;
	void *native_handle;
	uint64_t native_surface_id;
	void *native_owner;
	void (*retain_native)(void *owner);
	void (*release_native)(void *owner);
	uint32_t frame_kind;
	uint32_t width;
	uint32_t height;
	uint32_t stride_bytes;
	uint32_t rgba_bytes;
	uint32_t stream_cookie;
	uint32_t token;
	uint64_t timestamp_ns;
	uint64_t sequence;
	const void *_slot;
} kiki_video_frame_view_t;

typedef struct kiki_video_manager_stats {
	uint32_t struct_size;
	uint32_t started;
	uint32_t backend_available;
	uint32_t queued_jobs;
	uint32_t queue_bytes;
	uint32_t session_count;
	uint64_t submitted_jobs;
	uint64_t submitted_configs;
	uint64_t submitted_packets;
	uint64_t submitted_resets;
	uint64_t processed_jobs;
	uint64_t decoded_frames;
	uint64_t dropped_queue;
	uint64_t dropped_backend;
	uint64_t dropped_tokens;
	uint64_t decode_errors;
	uint64_t protocol_errors;
	uint64_t frame_lookups;
	uint64_t frame_hits;
	uint64_t frame_misses;
	uint64_t latest_sequence;
	uint32_t backend_mask;
	uint32_t preferred_backend;
	uint64_t hardware_decoded_frames;
	uint64_t software_decoded_frames;
	uint64_t hardware_fallbacks;
	/* Capacity eviction only: stream reset/close and token replacement are
	 * excluded. Unread means never acquired through the guest frame protocol. */
	uint64_t slot_evictions;
	uint64_t budget_evictions;
	uint64_t unread_evictions;
	uint64_t frame_store_bytes;
	uint32_t frame_slots_used;
	uint32_t unread_frames;
	uint32_t max_frame_slots;
	uint32_t max_frame_store_bytes;
} kiki_video_manager_stats_t;

/* Largest decoded frame width or height. */
#define KIKI_VIDEO_MAX_DIMENSION UINT32_C(4096)

/* A stream configuration parsed from a config message. */
typedef struct kiki_video_stream_config {
	uint32_t stream_cookie;
	uint32_t codec_id;
	uint32_t hevc_profile_idc;
	uint32_t frame_width;
	uint32_t frame_height;
	uint8_t *annexb;
	size_t annexb_bytes;
	uint8_t nal_length_bytes;
} kiki_video_stream_config_t;

/* A packet parsed from a packet message. */
typedef struct kiki_video_decoded_packet {
	uint32_t stream_cookie;
	uint32_t token;
	uint64_t timestamp_ns;
	int64_t pts;
	int64_t dts;
	uint32_t av_packet_flags;
	uint32_t flags;
	uint32_t encoded_bytes;
	uint32_t time_base_num;
	uint32_t time_base_den;
	size_t header_bytes;
} kiki_video_decoded_packet_t;

/* Additional wire formats, attached to one manager when it is created and
 * selected by the session's adapter. The decoder keeps every policy; these
 * callbacks only map and parse messages. Each pointer may be NULL. */
typedef struct kiki_video_extension {
	/* Map an added operation to KIKI_VIDEO_OP_CONFIG or _PACKET. */
	uint16_t (*operation)(uint16_t op);
	/* Validate a whole message with an operation the standard protocol lacks. */
	kiki_video_status_t (*validate)(kiki_video_message_header_t header,
		const uint8_t *message, kiki_video_packet_payload_t *out_packet);
	/* Parse an added config operation; the stream is then codec-configured. */
	kiki_video_status_t (*config)(uint16_t op, const uint8_t *payload,
		size_t payload_bytes, kiki_video_stream_config_t *out);
	/* Parse an added packet operation; return 0 for a standard packet. */
	int (*packet)(uint16_t op, const uint8_t *payload, kiki_video_decoded_packet_t *packet);
	/* Presentation clock of an added packet; the state belongs to the stream. */
	uint64_t (*clock_ns)(uint64_t *next_correlation_ns, int64_t pts, int64_t dts);
	/* A queued message that restarts its stream's timeline. */
	int (*recovery)(kiki_video_message_header_t header, const uint8_t *payload);
	/* Stream cookie of a packet submitted without waiting, or 0. */
	uint32_t (*async_cookie)(kiki_video_message_header_t header, const uint8_t *payload);
	uint32_t async_high_water;
	/* Codec-configured streams drain delayed frames on an empty packet. */
	uint8_t drain_empty_packets;
	/* Decoders of closed codec-configured streams kept for reuse; 0 keeps none. */
	uint8_t decoder_pool_capacity;
} kiki_video_extension_t;

void kiki_video_manager_config_init(kiki_video_manager_config_t *config);

kiki_video_status_t kiki_video_manager_create(
	const kiki_video_manager_config_t *config,
	kiki_video_manager_t **out_manager);
kiki_video_status_t kiki_video_manager_start(kiki_video_manager_t *manager);
/* Discard queued/decoded media from an abandoned timeline while preserving
 * configured stream descriptions. The call is synchronous: when it returns,
 * every decoder is waiting for a fresh keyframe and observation counters
 * describe only work submitted after the reset request. */
kiki_video_status_t kiki_video_manager_reset(kiki_video_manager_t *manager);
void kiki_video_manager_stop(kiki_video_manager_t *manager);
void kiki_video_manager_destroy(kiki_video_manager_t *manager);

/* The renderer provides its native device before manager_start. D3D11 devices
 * are retained; DRM render-node paths are copied. */
kiki_video_status_t kiki_video_manager_set_graphics_device(
	kiki_video_manager_t *manager,
	kiki_video_graphics_device_kind_t kind,
	void *device);
void kiki_video_manager_report_native_frame_failure(
	kiki_video_manager_t *manager,
	uint32_t stream_cookie);

/* Observe an existing packet session after synchronizing its submitted work.
 * This reports the decoder actually owned by that stream, not availability or
 * preference. Missing, stopped and abandoned sessions report NONE. */
kiki_video_backend_t kiki_video_manager_get_stream_backend(
	kiki_video_manager_t *manager, uint32_t stream_cookie);

kiki_video_status_t kiki_video_manager_submit(
	kiki_video_manager_t *manager,
	const void *message,
	size_t message_bytes);

/* Submit an ordinary async message or synchronously acquire/release a decoded
 * frame sentinel. Any response is malloc-compatible and transfers to caller. */
kiki_video_status_t kiki_video_manager_exchange(
	kiki_video_manager_t *manager,
	const void *message, size_t message_bytes,
	uint8_t **out_response, size_t *out_response_bytes);

/* Whether this build includes the optional direct media reader. */
int kiki_video_direct_media_available(void);
/* Internal host entry point: consumes the authorized file on every outcome. */
kiki_video_status_t kiki_video_manager_open_media_file(
	kiki_video_manager_t *manager, uint32_t cookie, FILE *file,
	uint8_t **out_response, size_t *out_response_bytes);
/* The same for a clip that is one member of a ROM-set archive: `extent`
 * bounds every read. NULL or an unbounded extent means the whole file. */
kiki_video_status_t kiki_video_manager_open_media_file_extent(
	kiki_video_manager_t *manager, uint32_t cookie, FILE *file,
	const kiki_host_fs_extent_t *extent,
	uint8_t **out_response, size_t *out_response_bytes);

/* A successful lookup pins its frame slot until unlock_frame. The frame data
 * remains stable without holding the manager-wide lock across GPU uploads.
 * An existing sentinel can look up its retained frame after stream close;
 * ordinary lookups exclude retired frames. Released sentinels never fall back
 * to a newer frame. */
kiki_video_status_t kiki_video_manager_lock_frame(
	kiki_video_manager_t *manager,
	uint32_t stream_cookie,
	uint32_t token,
	uint32_t width,
	uint32_t height,
	kiki_video_frame_view_t *out_view);
/* Stream-owned presentation (Spike 2): select by decoded PTS against a
 * monotonic host clock in nanoseconds. Streams have independent clocks, reset
 * with their frames on discontinuity/close/rewind. Does not sleep or decode.
 * Exact-token/sentinel callers continue to use lock_frame above. */
kiki_video_status_t kiki_video_manager_lock_present_frame(
	kiki_video_manager_t *manager, uint32_t stream_cookie, uint64_t now_ns,
	uint32_t width, uint32_t height, kiki_video_frame_view_t *out_view);
void kiki_video_manager_unlock_frame(
	kiki_video_manager_t *manager,
	kiki_video_frame_view_t *view);

void kiki_video_manager_get_stats(
	kiki_video_manager_t *manager,
	kiki_video_manager_stats_t *out_stats);
size_t kiki_video_manager_copy_last_error(
	kiki_video_manager_t *manager,
	char *destination,
	size_t destination_bytes);

/* Conversion helpers are exposed for deterministic protocol tests. */
kiki_video_status_t kiki_video_avcc_config_to_annexb(
	const uint8_t *avcc,
	size_t avcc_bytes,
	uint8_t **out_annexb,
	size_t *out_annexb_bytes,
	uint8_t *out_nal_length_bytes);
/* Validate a codec configuration record without converting it. */
kiki_video_status_t kiki_video_avcc_config_check(const uint8_t *avcc, size_t avcc_bytes);
kiki_video_status_t kiki_video_hvcc_config_check(const uint8_t *hvcc, size_t hvcc_bytes);
kiki_video_status_t kiki_video_hvcc_config_to_annexb(
	const uint8_t *hvcc,
	size_t hvcc_bytes,
	uint8_t **out_annexb,
	size_t *out_annexb_bytes,
	uint8_t *out_nal_length_bytes);
kiki_video_status_t kiki_video_hevc_profile_idc_from_hvcc(
	const uint8_t *hvcc,
	size_t hvcc_bytes,
	uint32_t *out_profile_idc);
kiki_video_status_t kiki_video_hevc_sequence_header_from_annexb(
	const uint8_t *annexb,
	size_t annexb_bytes,
	uint8_t **out_sequence_header,
	size_t *out_sequence_header_bytes);
kiki_video_status_t kiki_video_avcc_packet_to_annexb(
	const uint8_t *packet,
	size_t packet_bytes,
	uint8_t nal_length_bytes,
	uint8_t **out_annexb,
	size_t *out_annexb_bytes);
void kiki_video_free(void *allocation);

/* Test-only producer hook; it follows the same owned frame-store path. */
kiki_video_status_t kiki_video_manager_test_publish_rgba(
	kiki_video_manager_t *manager,
	uint32_t stream_cookie,
	uint32_t token,
	uint64_t timestamp_ns,
	uint32_t width,
	uint32_t height,
	const uint8_t *rgba,
	size_t rgba_bytes);
/* Test-only strided RGBA producer hook for padded-row upload/scale coverage. */
kiki_video_status_t kiki_video_manager_test_publish_strided_rgba(
	kiki_video_manager_t *manager,
	uint32_t stream_cookie,
	uint32_t token,
	uint64_t timestamp_ns,
	uint32_t width,
	uint32_t height,
	uint32_t stride_bytes,
	const uint8_t *rgba,
	size_t rgba_bytes);
void kiki_video_manager_test_set_stream_eof(
	kiki_video_manager_t *manager, uint32_t stream_cookie, int eof);
/* Test-only queue gate. Reset and stop remain serviceable while paused. */
void kiki_video_manager_test_pause_worker(
	kiki_video_manager_t *manager, int paused);
/* Test-only gate after dequeue, before the worker consumes borrowed input. */
void kiki_video_manager_test_pause_active_worker(
	kiki_video_manager_t *manager, int paused);
/* Test-only direct-media gate, entered with the stream lock held. Cookie zero
 * releases it. State bits: 1 waiting at gate, 2 closing, 4 lifecycle draining. */
void kiki_video_manager_test_pause_media(
	kiki_video_manager_t *manager, uint32_t cookie);
unsigned kiki_video_manager_test_media_state(
	kiki_video_manager_t *manager, uint32_t cookie, uint32_t *users);
int kiki_video_test_packet_timestamp_routing(void);

/* Test-only native producer hook. Input uses BGRA byte order to match DXGI. */
kiki_video_status_t kiki_video_manager_test_publish_d3d11_bgra(
	kiki_video_manager_t *manager,
	uint32_t stream_cookie,
	uint32_t token,
	uint64_t timestamp_ns,
	uint32_t width,
	uint32_t height,
	const uint8_t *bgra,
	size_t bgra_bytes);

/* Test-only DMA-BUF producer hook. The input fds remain caller-owned. */
kiki_video_status_t kiki_video_manager_test_publish_dmabuf_nv12(
	kiki_video_manager_t *manager,
	uint32_t stream_cookie,
	uint32_t token,
	uint64_t timestamp_ns,
	const kiki_video_dmabuf_frame_t *frame);

#ifdef __cplusplus
}
#endif

#endif /* KIKI_VIDEO_DECODER_H */
