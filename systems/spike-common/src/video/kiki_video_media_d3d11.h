#ifndef KIKI_VIDEO_MEDIA_D3D11_H
#define KIKI_VIDEO_MEDIA_D3D11_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#include <libavcodec/avcodec.h>
#include <libavutil/buffer.h>
#include <libavutil/frame.h>

typedef struct kiki_video_media_d3d11 kiki_video_media_d3d11_t;

int kiki_video_media_d3d11_codec_supported(const AVCodec *codec);
int kiki_video_media_d3d11_create(void *d3d11_device,
	kiki_video_media_d3d11_t **out_hw);
void kiki_video_media_d3d11_destroy(kiki_video_media_d3d11_t *hw);
AVBufferRef *kiki_video_media_d3d11_device_ref(kiki_video_media_d3d11_t *hw);
int kiki_video_media_d3d11_convert_frame(kiki_video_media_d3d11_t *hw,
	const AVFrame *frame, void **out_bgra_texture, void **out_surface_owner,
	void (**out_retain_surface)(void *), void (**out_release_surface)(void *),
	void (**out_discard_surface)(void *), uint64_t *out_surface_id,
	uint32_t *out_width, uint32_t *out_height, uint32_t *out_storage_bytes);
/* Lock-safe staging readback from AV_PIX_FMT_D3D11 into a CPU AV_PIX_FMT_NV12
 * AVFrame, preserving color metadata and applying full frame cropping. Avoids
 * FFmpeg 8.1.1 av_hwframe_transfer_data()'s leaked multithread lock on staging
 * allocation failure. */
int kiki_video_media_d3d11_download_frame(kiki_video_media_d3d11_t *hw,
	const AVFrame *hw_frame, AVFrame *sw_frame);
void kiki_video_media_d3d11_release_texture(void *texture);

#ifdef __cplusplus
}
#endif

#endif /* KIKI_VIDEO_MEDIA_D3D11_H */
