#ifndef KIKI_VIDEO_FF_H
#define KIKI_VIDEO_FF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES UINT32_C(64)

typedef struct kiki_video_ff_session kiki_video_ff_session_t;

/* CPU frame: tightly packed RGBA rows (stride = width * 4). */
typedef struct kiki_video_ff_frame {
	uint8_t *rgba;
	uint32_t rgba_bytes;
	uint32_t width;
	uint32_t height;
	uint64_t timestamp_ns;
	int64_t packet_timestamp;
} kiki_video_ff_frame_t;

/* Checks the linked FFmpeg libraries against their build-time headers. The
 * pinned static backend needs no external decoder DLLs; calls are idempotent. */
int kiki_video_ff_load(char *error, size_t error_bytes);
/* codec_id is the wire codec id. Unsupported or absent decoders return zero. */
int kiki_video_ff_probe_decoder(uint32_t codec_id);

int kiki_video_ff_session_create(
	uint32_t codec_id,
	const uint8_t *config_annexb,
	size_t config_annexb_bytes,
	kiki_video_ff_session_t **out_session,
	char *error,
	size_t error_bytes);
void kiki_video_ff_session_destroy(kiki_video_ff_session_t *session);
void kiki_video_ff_session_flush(kiki_video_ff_session_t *session);
int kiki_video_ff_session_decode(
	kiki_video_ff_session_t *session,
	const uint8_t *annexb,
	size_t annexb_bytes,
	uint64_t correlation_ns,
	int64_t pts,
	int64_t dts,
	uint32_t av_packet_flags,
	uint32_t time_base_num,
	uint32_t time_base_den,
	kiki_video_ff_frame_t *frames,
	uint32_t frame_capacity,
	uint32_t *out_frame_count,
	char *error,
	size_t error_bytes);
int kiki_video_ff_session_drain(
	kiki_video_ff_session_t *session,
	kiki_video_ff_frame_t *frames,
	uint32_t frame_capacity,
	uint32_t *out_frame_count,
	char *error,
	size_t error_bytes);
void kiki_video_ff_frame_release(kiki_video_ff_frame_t *frame);

#ifdef __cplusplus
}
#endif

#endif /* KIKI_VIDEO_FF_H */
