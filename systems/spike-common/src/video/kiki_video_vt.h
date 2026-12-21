#ifndef KIKI_VIDEO_VT_H
#define KIKI_VIDEO_VT_H

#include <stddef.h>
#include <stdint.h>

#include "video/kiki_video_decoder.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_VIDEO_VT_MAX_OUTPUT_FRAMES UINT32_C(64)

typedef struct kiki_video_vt_context kiki_video_vt_context_t;
typedef struct kiki_video_vt_session kiki_video_vt_session_t;

typedef struct kiki_video_vt_frame {
	kiki_video_iosurface_frame_t iosurface;
	uint32_t storage_bytes;
	uint64_t timestamp_ns;
	/* Private retained CVPixelBufferRef. The IOSurface stays live with it. */
	void *retained_surface;
} kiki_video_vt_frame_t;

int kiki_video_vt_context_create(
	kiki_video_vt_context_t **out_context,
	char *error,
	size_t error_bytes);
void kiki_video_vt_context_destroy(kiki_video_vt_context_t *context);

int kiki_video_vt_session_create(
	kiki_video_vt_context_t *context,
	uint32_t codec_id,
	const uint8_t *config_annexb,
	size_t config_annexb_bytes,
	uint32_t retained_frame_capacity,
	kiki_video_vt_session_t **out_session,
	char *error,
	size_t error_bytes);
void kiki_video_vt_session_destroy(kiki_video_vt_session_t *session);

int kiki_video_vt_session_decode(
	kiki_video_vt_session_t *session,
	const uint8_t *annexb,
	size_t annexb_bytes,
	uint64_t timestamp_ns,
	kiki_video_vt_frame_t *frames,
	uint32_t frame_capacity,
	uint32_t *out_frame_count,
	char *error,
	size_t error_bytes);
int kiki_video_vt_session_drain(
	kiki_video_vt_session_t *session,
	kiki_video_vt_frame_t *frames,
	uint32_t frame_capacity,
	uint32_t *out_frame_count,
	char *error,
	size_t error_bytes);
void kiki_video_vt_frame_release(kiki_video_vt_frame_t *frame);

#ifdef __cplusplus
}
#endif

#endif /* KIKI_VIDEO_VT_H */
