#ifndef KIKI_VIDEO_VA_H
#define KIKI_VIDEO_VA_H

#include <stddef.h>
#include <stdint.h>

#include "video/kiki_video_decoder.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_VIDEO_VA_MAX_OUTPUT_FRAMES UINT32_C(64)

typedef struct kiki_video_va_context kiki_video_va_context_t;
typedef struct kiki_video_va_session kiki_video_va_session_t;

typedef struct kiki_video_va_frame {
	kiki_video_dmabuf_frame_t dmabuf;
	uint32_t storage_bytes;
	uint64_t timestamp_ns;
	int64_t packet_timestamp;
	/* Private retained AVFrame state. Ownership follows the DMA-BUF fds. */
	void *retained_surface;
	void *release_context;
} kiki_video_va_frame_t;

int kiki_video_va_context_create(
	const char *render_node,
	kiki_video_va_context_t **out_context,
	char *error,
	size_t error_bytes);
void kiki_video_va_context_destroy(kiki_video_va_context_t *context);

int kiki_video_va_session_create(
	kiki_video_va_context_t *context,
	uint32_t codec_id,
	const uint8_t *config_annexb,
	size_t config_annexb_bytes,
	uint32_t retained_frame_capacity,
	kiki_video_va_session_t **out_session,
	char *error,
	size_t error_bytes);
void kiki_video_va_session_destroy(kiki_video_va_session_t *session);
/* Reset decoder state (flush the DPB) while keeping the session and its VAAPI
 * device. Used on a stream discontinuity, paired with a wait-for-keyframe gate
 * in the caller so no reference-less packet reaches the decoder. */
void kiki_video_va_session_flush(kiki_video_va_session_t *session);

int kiki_video_va_session_decode(
	kiki_video_va_session_t *session,
	const uint8_t *annexb,
	size_t annexb_bytes,
	uint64_t correlation_ns,
	int64_t pts,
	int64_t dts,
	uint32_t av_packet_flags,
	uint32_t time_base_num,
	uint32_t time_base_den,
	kiki_video_va_frame_t *frames,
	uint32_t frame_capacity,
	uint32_t *out_frame_count,
	char *error,
	size_t error_bytes);
int kiki_video_va_session_drain(
	kiki_video_va_session_t *session,
	kiki_video_va_frame_t *frames,
	uint32_t frame_capacity,
	uint32_t *out_frame_count,
	char *error,
	size_t error_bytes);
void kiki_video_va_frame_release(kiki_video_va_frame_t *frame);

#ifdef __cplusplus
}
#endif

#endif /* KIKI_VIDEO_VA_H */
