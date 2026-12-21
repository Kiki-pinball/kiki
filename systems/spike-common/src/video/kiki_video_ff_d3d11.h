#ifndef KIKI_VIDEO_FF_D3D11_H
#define KIKI_VIDEO_FF_D3D11_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_VIDEO_FF_D3D11_MAX_OUTPUT_FRAMES UINT32_C(64)

typedef struct kiki_video_ff_d3d11_session kiki_video_ff_d3d11_session_t;

/* Each successful output owns an ID3D11Texture2D reference. The BGRA texture
 * stays valid after decoder flush or destruction; no CPU pixels are copied. */
typedef struct kiki_video_ff_d3d11_frame {
	void *texture;
	void *pooled_surface;
	void (*retain_surface)(void *surface);
	void (*release_surface)(void *surface);
	void (*discard_surface)(void *surface);
	uint64_t surface_id;
	uint32_t width;
	uint32_t height;
	uint32_t storage_bytes;
	uint64_t timestamp_ns;
	int64_t packet_timestamp;
} kiki_video_ff_d3d11_frame_t;

/* Build capability only. The configured session must still produce D3D11
 * frames on the supplied device; unsupported hardware never selects software. */
int kiki_video_ff_d3d11_probe_decoder(uint32_t codec_id);
/* This candidate accepts 8-bit H.264/HEVC NV12 output. Limited-range BT.601
 * presentation matches the qualified native references;
 * other stream color policies remain unqualified. The caller retains its
 * device reference. */
int kiki_video_ff_d3d11_session_create(
	void *d3d11_device,
	uint32_t codec_id,
	const uint8_t *config_annexb,
	size_t config_annexb_bytes,
	kiki_video_ff_d3d11_session_t **out_session,
	char *error,
	size_t error_bytes);
void kiki_video_ff_d3d11_session_destroy(kiki_video_ff_d3d11_session_t *session);
int kiki_video_ff_d3d11_session_flush(
	kiki_video_ff_d3d11_session_t *session,
	char *error,
	size_t error_bytes);
/* Callers release returned textures before reusing the output array. Capacity
 * is 1..MAX_OUTPUT_FRAMES. Failure returns no frames and an output count of zero.
 * timestamp_ns identifies the submission; packet_timestamp identifies the
 * decoded frame's PTS, including reordered output and drain output. */
int kiki_video_ff_d3d11_session_decode(
	kiki_video_ff_d3d11_session_t *session,
	const uint8_t *annexb,
	size_t annexb_bytes,
	uint64_t correlation_ns,
	int64_t pts,
	int64_t dts,
	uint32_t av_packet_flags,
	uint32_t time_base_num,
	uint32_t time_base_den,
	kiki_video_ff_d3d11_frame_t *frames,
	uint32_t frame_capacity,
	uint32_t *out_frame_count,
	char *error,
	size_t error_bytes);
int kiki_video_ff_d3d11_session_drain(
	kiki_video_ff_d3d11_session_t *session,
	kiki_video_ff_d3d11_frame_t *frames,
	uint32_t frame_capacity,
	uint32_t *out_frame_count,
	char *error,
	size_t error_bytes);
void kiki_video_ff_d3d11_frame_release(kiki_video_ff_d3d11_frame_t *frame);

#ifdef __cplusplus
}
#endif

#endif
