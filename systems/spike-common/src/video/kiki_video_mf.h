#ifndef KIKI_VIDEO_MF_H
#define KIKI_VIDEO_MF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_VIDEO_MF_MAX_OUTPUT_FRAMES UINT32_C(64)

typedef struct kiki_video_mf_context kiki_video_mf_context_t;
typedef struct kiki_video_mf_session kiki_video_mf_session_t;

typedef struct kiki_video_mf_frame {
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
} kiki_video_mf_frame_t;

void kiki_video_mf_device_retain(void *d3d11_device);
void kiki_video_mf_device_release(void *d3d11_device);

int kiki_video_mf_context_create(
	void *d3d11_device,
	kiki_video_mf_context_t **out_context,
	char *error,
	size_t error_bytes);
void kiki_video_mf_context_destroy(kiki_video_mf_context_t *context);

int kiki_video_mf_worker_enter(void);
void kiki_video_mf_worker_leave(void);

int kiki_video_mf_session_create(
	kiki_video_mf_context_t *context,
	uint32_t codec_id,
	uint32_t hevc_profile_idc,
	uint32_t frame_width,
	uint32_t frame_height,
	const uint8_t *config_annexb,
	size_t config_annexb_bytes,
	kiki_video_mf_session_t **out_session,
	char *error,
	size_t error_bytes);
int kiki_video_mf_session_flush(
	kiki_video_mf_session_t *session,
	char *error,
	size_t error_bytes);
void kiki_video_mf_session_destroy(kiki_video_mf_session_t *session);
int kiki_video_mf_session_decode(
	kiki_video_mf_session_t *session,
	const uint8_t *annexb,
	size_t annexb_bytes,
	uint64_t timestamp_ns,
	kiki_video_mf_frame_t *frames,
	uint32_t frame_capacity,
	uint32_t *out_frame_count,
	char *error,
	size_t error_bytes);
int kiki_video_mf_session_drain(
	kiki_video_mf_session_t *session,
	kiki_video_mf_frame_t *frames,
	uint32_t frame_capacity,
	uint32_t *out_frame_count,
	char *error,
	size_t error_bytes);
void kiki_video_mf_frame_release(kiki_video_mf_frame_t *frame);
int kiki_video_mf_fit_bgra_texture(
	void *d3d11_device,
	void *source_texture,
	uint32_t source_width,
	uint32_t source_height,
	uint32_t target_width,
	uint32_t target_height,
	kiki_video_mf_frame_t *out_frame);
int kiki_video_mf_create_bgra_texture(
	void *d3d11_device,
	uint32_t width,
	uint32_t height,
	const uint8_t *bgra,
	size_t bgra_bytes,
	kiki_video_mf_frame_t *out_frame);

#ifdef __cplusplus
}
#endif

#endif /* KIKI_VIDEO_MF_H */
