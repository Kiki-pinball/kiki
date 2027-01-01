#include "video/kiki_video_media.h"
#include "video/kiki_video_rgba.h"
#if defined(KIKI_HAVE_MEDIA_D3D11)
#include "video/kiki_video_media_d3d11.h"
#endif
#if defined(KIKI_HAVE_MEDIA_VAAPI) || defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
#include "video/kiki_video_decoder.h"
#endif
#if defined(KIKI_HAVE_MEDIA_D3D11) || defined(KIKI_HAVE_MEDIA_VAAPI) || \
	defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
#define KIKI_HAVE_MEDIA_HW 1
#endif

#include <errno.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#if defined(KIKI_HAVE_MEDIA_VAAPI)
#include <fcntl.h>
#include <unistd.h>
#include <va/va.h>
#endif
#if defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CoreVideo.h>
#include <IOSurface/IOSurface.h>
#include <VideoToolbox/VideoToolbox.h>
#endif
#include <libavcodec/avcodec.h>
#if defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
#include <libavcodec/videotoolbox.h>
#endif
#include <libavformat/avformat.h>
#if defined(KIKI_HAVE_MEDIA_VAAPI)
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_drm.h>
#include <libavutil/hwcontext_vaapi.h>
#endif
#include <libavutil/log.h>
#include <libavutil/mem.h>
#include <libswscale/swscale.h>

struct kiki_video_media {
	const uint8_t *bytes;
	FILE *file;
#ifndef _WIN32
	int positioned;
#endif
	/* The clip's first byte in `file`: 0, or an archive member's offset. */
	int64_t file_base;
	int64_t length, offset;
	uint64_t bytes_read;
	uint32_t largest_read;
	AVFormatContext *format;
	AVIOContext *io;
	const AVCodec *codec;
	AVCodecContext *decoder;
	AVPacket *packet;
	AVFrame *frame;
	AVFrame *sw_transfer_frame;
	AVFrame *conversion_frame;
	struct SwsContext *convert;
	int sws_configured;
	int sws_width;
	int sws_height;
	int sws_format;
	int sws_matrix;
	int sws_full_range;
#if defined(KIKI_HAVE_MEDIA_D3D11)
	kiki_video_media_d3d11_t *hw_d3d11;
#endif
#if defined(KIKI_HAVE_MEDIA_VAAPI)
	AVBufferRef *hw_vaapi_device;
	AVFrame *vaapi_mapped_frame;
#endif
#if defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
	AVVideotoolboxContext *hw_vt_ctx;
#endif
#if defined(KIKI_HAVE_MEDIA_HW)
	int hw_rejected;
#endif
	int stream, draining, packet_pending;
	int64_t seek_ns;
	int64_t last_presented_pts_ns;
	uint32_t last_pts_presented_count;
	int has_presented_frame;
	int64_t resume_skip_pts_ns;
	uint32_t resume_skip_remaining;
};

uint8_t *kiki_video_media_aligned_alloc(size_t bytes)
{
	if (!bytes)
		return NULL;
	return (uint8_t *)av_malloc(bytes);
}

void kiki_video_media_aligned_free(void *ptr)
{
	av_free(ptr);
}

static int media_has_hw_context(const kiki_video_media_t *m)
{
	if (!m)
		return 0;
#if defined(KIKI_HAVE_MEDIA_D3D11)
	if (m->hw_d3d11 != NULL)
		return 1;
#endif
#if defined(KIKI_HAVE_MEDIA_VAAPI)
	if (m->hw_vaapi_device != NULL)
		return 1;
#endif
#if defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
	if (m->hw_vt_ctx != NULL)
		return 1;
#endif
	return 0;
}

int kiki_video_media_using_d3d11(const kiki_video_media_t *m)
{
#if defined(KIKI_HAVE_MEDIA_D3D11)
	return m && m->hw_d3d11 != NULL && !m->hw_rejected ? 1 : 0;
#else
	(void)m;
	return 0;
#endif
}

int kiki_video_media_using_hardware(const kiki_video_media_t *m)
{
#if defined(KIKI_HAVE_MEDIA_HW)
	return m && media_has_hw_context(m) && !m->hw_rejected ? 1 : 0;
#else
	(void)m;
	return 0;
#endif
}

static int media_read(void *opaque, uint8_t *buffer, int capacity)
{
	kiki_video_media_t *m = opaque;
	if (capacity <= 0) return AVERROR(EINVAL);
	size_t count = (size_t)((m->length - m->offset) > 65536
		? 65536 : m->length - m->offset);
	if (!count) return AVERROR_EOF;
	if (count > (size_t)capacity) count = (size_t)capacity;
#ifndef _WIN32
	if (m->positioned) {
		ssize_t n;
		do {
			n = pread(fileno(m->file), buffer, count, m->file_base + m->offset);
		} while (n < 0 && errno == EINTR);
		if (n <= 0) return n ? AVERROR(EIO) : AVERROR_EOF;
		count = (size_t)n;
	} else
#endif
	if (m->file) {
		count = fread(buffer, 1, count, m->file);
		if (!count) return ferror(m->file) ? AVERROR(EIO) : AVERROR_EOF;
	} else memcpy(buffer, m->bytes + m->offset, count);
	m->offset += (int64_t)count;
	m->bytes_read += count;
	if (count > m->largest_read) m->largest_read = (uint32_t)count;
	return (int)count;
}

static int file_seek(FILE *file, int64_t offset, int whence)
{
#ifdef _WIN32
	return _fseeki64(file, offset, whence);
#else
	return fseeko(file, (off_t)offset, whence);
#endif
}

static int64_t file_tell(FILE *file)
{
#ifdef _WIN32
	return _ftelli64(file);
#else
	return (int64_t)ftello(file);
#endif
}

static int64_t media_seek(void *opaque, int64_t offset, int whence)
{
	kiki_video_media_t *m = opaque;
	if (whence == AVSEEK_SIZE) return (int64_t)m->length;
	whence &= ~AVSEEK_FORCE;
	int64_t base = whence == SEEK_SET ? 0 : whence == SEEK_CUR
		? (int64_t)m->offset : whence == SEEK_END ? (int64_t)m->length : -1;
	if (base < 0 || offset < -base || offset > (int64_t)m->length - base)
		return AVERROR(EINVAL);
#ifndef _WIN32
	if (!m->positioned)
#endif
	if (m->file && file_seek(m->file, m->file_base + base + offset, SEEK_SET) != 0)
		return AVERROR(EIO);
	m->offset = base + offset;
	return (int64_t)m->offset;
}

#if defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
static void media_vt_reset_session(AVVideotoolboxContext *vt)
{
	if (!vt)
		return;
	if (vt->session) {
		VTDecompressionSessionWaitForAsynchronousFrames(vt->session);
		VTDecompressionSessionInvalidate(vt->session);
		CFRelease(vt->session);
		vt->session = NULL;
	}
	if (vt->cm_fmt_desc) {
		CFRelease(vt->cm_fmt_desc);
		vt->cm_fmt_desc = NULL;
	}
}
#endif

static void media_teardown_hw(kiki_video_media_t *m)
{
	if (!m)
		return;
#if defined(KIKI_HAVE_MEDIA_D3D11)
	kiki_video_media_d3d11_destroy(m->hw_d3d11);
	m->hw_d3d11 = NULL;
#endif
#if defined(KIKI_HAVE_MEDIA_VAAPI)
	av_frame_free(&m->vaapi_mapped_frame);
	av_buffer_unref(&m->hw_vaapi_device);
#endif
#if defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
	if (m->hw_vt_ctx) {
		media_vt_reset_session(m->hw_vt_ctx);
		av_freep(&m->hw_vt_ctx);
	}
#endif
}

void kiki_video_media_close(kiki_video_media_t *m)
{
	if (!m) return;
	sws_freeContext(m->convert);
	av_frame_free(&m->frame);
	av_frame_free(&m->sw_transfer_frame);
	av_frame_free(&m->conversion_frame);
	av_packet_free(&m->packet);
	avcodec_free_context(&m->decoder);
	media_teardown_hw(m);
	avformat_close_input(&m->format);
	if (m->io) av_freep(&m->io->buffer);
	avio_context_free(&m->io);
	if (m->file) fclose(m->file);
	free(m);
}

#if defined(KIKI_HAVE_MEDIA_D3D11)
static enum AVPixelFormat media_d3d11_get_format(AVCodecContext *context,
	const enum AVPixelFormat *offered_formats)
{
	kiki_video_media_t *m = (kiki_video_media_t *)context->opaque;
	for (const enum AVPixelFormat *fmt = offered_formats; *fmt != AV_PIX_FMT_NONE; ++fmt) {
		if (*fmt == AV_PIX_FMT_D3D11) {
			if (m)
				m->hw_rejected = 0;
			return *fmt;
		}
	}
	if (m)
		m->hw_rejected = 1;
	return avcodec_default_get_format(context, offered_formats);
}
#endif

#if defined(KIKI_HAVE_MEDIA_VAAPI)
#define KIKI_MEDIA_DRM_FORMAT_NV12 UINT32_C(0x3231564e)
#define KIKI_MEDIA_DRM_FORMAT_R8 UINT32_C(0x20203852)
#define KIKI_MEDIA_DRM_FORMAT_GR88 UINT32_C(0x38385247)

typedef struct kiki_media_dmabuf_frame {
	/* dmabuf MUST remain the first member so consumers can view the native
	 * handle directly as kiki_video_dmabuf_frame_t while release frees the
	 * retained VAAPI AVFrame as well. */
	kiki_video_dmabuf_frame_t dmabuf;
	AVFrame *retained_surface;
} kiki_media_dmabuf_frame_t;

static void media_dmabuf_frame_release(void *handle)
{
	kiki_media_dmabuf_frame_t *owned = (kiki_media_dmabuf_frame_t *)handle;
	if (!owned)
		return;
	for (uint32_t i = 0; i < owned->dmabuf.plane_count &&
		i < KIKI_VIDEO_DMABUF_MAX_PLANES; ++i) {
		if (owned->dmabuf.planes[i].fd >= 0)
			(void)close(owned->dmabuf.planes[i].fd);
	}
	av_frame_free(&owned->retained_surface);
	free(owned);
}

static enum AVPixelFormat media_vaapi_get_format(AVCodecContext *context,
	const enum AVPixelFormat *offered_formats)
{
	kiki_video_media_t *m = (kiki_video_media_t *)context->opaque;
	for (const enum AVPixelFormat *fmt = offered_formats; *fmt != AV_PIX_FMT_NONE; ++fmt) {
		if (*fmt == AV_PIX_FMT_VAAPI) {
			if (m)
				m->hw_rejected = 0;
			return *fmt;
		}
	}
	if (m)
		m->hw_rejected = 1;
	return avcodec_default_get_format(context, offered_formats);
}

static uint32_t media_vaapi_map_color_space(enum AVColorSpace color_space)
{
	switch (color_space) {
	case AVCOL_SPC_BT709:
		return KIKI_VIDEO_YUV_COLOR_SPACE_BT709;
	case AVCOL_SPC_BT2020_NCL:
	case AVCOL_SPC_BT2020_CL:
		return KIKI_VIDEO_YUV_COLOR_SPACE_BT2020;
	default:
		return KIKI_VIDEO_YUV_COLOR_SPACE_BT601;
	}
}

static void media_vaapi_map_chroma_siting(enum AVChromaLocation location,
	uint32_t *horizontal, uint32_t *vertical)
{
	*horizontal = KIKI_VIDEO_CHROMA_SITING_ZERO;
	*vertical = KIKI_VIDEO_CHROMA_SITING_HALF;
	switch (location) {
	case AVCHROMA_LOC_CENTER:
		*horizontal = KIKI_VIDEO_CHROMA_SITING_HALF;
		break;
	case AVCHROMA_LOC_TOPLEFT:
		*vertical = KIKI_VIDEO_CHROMA_SITING_ZERO;
		break;
	case AVCHROMA_LOC_TOP:
		*horizontal = KIKI_VIDEO_CHROMA_SITING_HALF;
		*vertical = KIKI_VIDEO_CHROMA_SITING_ZERO;
		break;
	default:
		break;
	}
}

static int media_vaapi_export_frame(kiki_video_media_t *m, const AVFrame *source,
	void **out_handle, uint32_t *out_width, uint32_t *out_height,
	uint32_t *out_storage_bytes)
{
	if (!m || !m->hw_vaapi_device || !source || source->format != AV_PIX_FMT_VAAPI ||
	    source->width <= 0 || source->height <= 0 ||
	    source->width > 4096 || source->height > 2304)
		return -1;
	AVHWDeviceContext *dev_ctx = (AVHWDeviceContext *)m->hw_vaapi_device->data;
	AVVAAPIDeviceContext *va_ctx = dev_ctx ? (AVVAAPIDeviceContext *)dev_ctx->hwctx : NULL;
	if (!va_ctx || !va_ctx->display)
		return -1;
	VASurfaceID surface = (VASurfaceID)(uintptr_t)source->data[3];
	if (vaSyncSurface(va_ctx->display, surface) != VA_STATUS_SUCCESS)
		return -1;
	if (!m->vaapi_mapped_frame && !(m->vaapi_mapped_frame = av_frame_alloc()))
		return -1;
	av_frame_unref(m->vaapi_mapped_frame);
	m->vaapi_mapped_frame->format = AV_PIX_FMT_DRM_PRIME;
	if (av_hwframe_map(m->vaapi_mapped_frame, source, AV_HWFRAME_MAP_READ) < 0)
		return -1;
	const AVDRMFrameDescriptor *desc =
		(const AVDRMFrameDescriptor *)m->vaapi_mapped_frame->data[0];
	const AVDRMPlaneDescriptor *src_planes[2];
	if (!desc || desc->nb_layers <= 0 || desc->nb_objects <= 0 ||
	    desc->nb_objects > AV_DRM_MAX_PLANES) {
		av_frame_unref(m->vaapi_mapped_frame);
		return -1;
	}
	if (desc->nb_layers == 1 &&
	    desc->layers[0].format == KIKI_MEDIA_DRM_FORMAT_NV12 &&
	    desc->layers[0].nb_planes == 2) {
		src_planes[0] = &desc->layers[0].planes[0];
		src_planes[1] = &desc->layers[0].planes[1];
	} else if (desc->nb_layers == 2 &&
	    desc->layers[0].format == KIKI_MEDIA_DRM_FORMAT_R8 &&
	    desc->layers[0].nb_planes == 1 &&
	    desc->layers[1].format == KIKI_MEDIA_DRM_FORMAT_GR88 &&
	    desc->layers[1].nb_planes == 1) {
		src_planes[0] = &desc->layers[0].planes[0];
		src_planes[1] = &desc->layers[1].planes[0];
	} else {
		av_frame_unref(m->vaapi_mapped_frame);
		return -1;
	}
	uint64_t storage_bytes = (uint64_t)source->width * (uint64_t)source->height * 4u;
	if (storage_bytes == 0 || storage_bytes > UINT32_MAX) {
		av_frame_unref(m->vaapi_mapped_frame);
		return -1;
	}
	kiki_media_dmabuf_frame_t *owned =
		(kiki_media_dmabuf_frame_t *)calloc(1, sizeof(*owned));
	if (!owned) {
		av_frame_unref(m->vaapi_mapped_frame);
		return -1;
	}
	for (uint32_t i = 0; i < KIKI_VIDEO_DMABUF_MAX_PLANES; ++i)
		owned->dmabuf.planes[i].fd = -1;
	owned->dmabuf.width = (uint32_t)source->width;
	owned->dmabuf.height = (uint32_t)source->height;
	owned->dmabuf.fourcc = KIKI_MEDIA_DRM_FORMAT_NV12;
	owned->dmabuf.plane_count = 2;
	owned->dmabuf.color_space = media_vaapi_map_color_space(source->colorspace);
	owned->dmabuf.sample_range = source->color_range == AVCOL_RANGE_JPEG
		? KIKI_VIDEO_YUV_RANGE_FULL : KIKI_VIDEO_YUV_RANGE_LIMITED;
	media_vaapi_map_chroma_siting(source->chroma_location,
		&owned->dmabuf.horizontal_siting, &owned->dmabuf.vertical_siting);
	for (uint32_t i = 0; i < owned->dmabuf.plane_count; ++i) {
		const AVDRMPlaneDescriptor *plane = src_planes[i];
		uint64_t plane_height = i == 0
			? owned->dmabuf.height : (owned->dmabuf.height + 1u) / 2u;
		if (plane->object_index < 0 || plane->object_index >= desc->nb_objects ||
		    plane->offset < 0 || plane->pitch <= 0 ||
		    (uint64_t)plane->offset > UINT32_MAX ||
		    (uint64_t)plane->pitch > UINT32_MAX ||
		    (uint64_t)plane->pitch < owned->dmabuf.width) {
			av_frame_unref(m->vaapi_mapped_frame);
			media_dmabuf_frame_release(owned);
			return -1;
		}
		const AVDRMObjectDescriptor *obj = &desc->objects[plane->object_index];
		uint64_t required = (uint64_t)plane->offset +
			(uint64_t)plane->pitch * plane_height;
		if (obj->fd < 0 || obj->size == 0 || required > obj->size) {
			av_frame_unref(m->vaapi_mapped_frame);
			media_dmabuf_frame_release(owned);
			return -1;
		}
		int dup_fd = fcntl(obj->fd, F_DUPFD_CLOEXEC, 0);
		if (dup_fd < 0) {
			av_frame_unref(m->vaapi_mapped_frame);
			media_dmabuf_frame_release(owned);
			return -1;
		}
		owned->dmabuf.planes[i].fd = dup_fd;
		owned->dmabuf.planes[i].offset = (uint32_t)plane->offset;
		owned->dmabuf.planes[i].pitch = (uint32_t)plane->pitch;
		owned->dmabuf.planes[i].modifier = obj->format_modifier;
	}
	owned->retained_surface = av_frame_clone(source);
	av_frame_unref(m->vaapi_mapped_frame);
	if (!owned->retained_surface) {
		media_dmabuf_frame_release(owned);
		return -1;
	}
	*out_handle = owned;
	*out_width = owned->dmabuf.width;
	*out_height = owned->dmabuf.height;
	*out_storage_bytes = (uint32_t)storage_bytes;
	return 0;
}
#endif

#if defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
typedef struct kiki_media_iosurface_frame {
	/* iosurface MUST remain the first member so consumers can view the native
	 * handle directly as kiki_video_iosurface_frame_t while release drops the
	 * retained CVPixelBufferRef. */
	kiki_video_iosurface_frame_t iosurface;
	CVPixelBufferRef retained_surface;
} kiki_media_iosurface_frame_t;

static void media_iosurface_frame_release(void *handle)
{
	kiki_media_iosurface_frame_t *owned = (kiki_media_iosurface_frame_t *)handle;
	if (!owned)
		return;
	if (owned->retained_surface) {
		CVBufferRelease(owned->retained_surface);
		owned->retained_surface = NULL;
	}
	owned->iosurface.surface = NULL;
	free(owned);
}

static enum AVPixelFormat media_vt_get_format(AVCodecContext *context,
	const enum AVPixelFormat *offered_formats)
{
	kiki_video_media_t *m = (kiki_video_media_t *)context->opaque;
	for (const enum AVPixelFormat *fmt = offered_formats; *fmt != AV_PIX_FMT_NONE; ++fmt) {
		if (*fmt == AV_PIX_FMT_VIDEOTOOLBOX) {
			if (m) {
				if (m->hw_vt_ctx)
					media_vt_reset_session(m->hw_vt_ctx);
				m->hw_rejected = 0;
			}
			return *fmt;
		}
	}
	if (m)
		m->hw_rejected = 1;
	return avcodec_default_get_format(context, offered_formats);
}

static int media_vt_export_frame(const AVFrame *source,
	void **out_handle, uint32_t *out_width, uint32_t *out_height,
	uint32_t *out_storage_bytes)
{
	if (!source || source->format != AV_PIX_FMT_VIDEOTOOLBOX || !source->data[3])
		return -1;
	CVPixelBufferRef pixbuf = (CVPixelBufferRef)source->data[3];
	if (CVPixelBufferGetPixelFormatType(pixbuf) != kCVPixelFormatType_32BGRA)
		return -1;
	IOSurfaceRef surface = CVPixelBufferGetIOSurface(pixbuf);
	if (!surface)
		return -1;
	size_t width = CVPixelBufferGetWidth(pixbuf);
	size_t height = CVPixelBufferGetHeight(pixbuf);
	size_t stride = CVPixelBufferGetBytesPerRow(pixbuf);
	if (!width || !height || width > 4096u || height > 2304u ||
	    stride < width * 4u || stride > UINT32_MAX / height)
		return -1;
	kiki_media_iosurface_frame_t *owned =
		(kiki_media_iosurface_frame_t *)calloc(1, sizeof(*owned));
	if (!owned)
		return -1;
	owned->retained_surface = (CVPixelBufferRef)CVBufferRetain(pixbuf);
	owned->iosurface.surface = surface;
	owned->iosurface.width = (uint32_t)width;
	owned->iosurface.height = (uint32_t)height;
	*out_handle = owned;
	*out_width = (uint32_t)width;
	*out_height = (uint32_t)height;
	*out_storage_bytes = (uint32_t)(stride * height);
	return 0;
}

static int media_vt_download_frame(const AVFrame *source, AVFrame *dest)
{
	if (!source || source->format != AV_PIX_FMT_VIDEOTOOLBOX || !source->data[3] || !dest)
		return -1;
	CVPixelBufferRef pixbuf = (CVPixelBufferRef)source->data[3];
	if (CVPixelBufferGetPixelFormatType(pixbuf) != kCVPixelFormatType_32BGRA)
		return -1;
	size_t width = CVPixelBufferGetWidth(pixbuf);
	size_t height = CVPixelBufferGetHeight(pixbuf);
	if (!width || !height || width > 4096u || height > 2304u)
		return -1;
	if (CVPixelBufferLockBaseAddress(pixbuf, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
		return -1;
	const uint8_t *src = (const uint8_t *)CVPixelBufferGetBaseAddress(pixbuf);
	size_t src_stride = CVPixelBufferGetBytesPerRow(pixbuf);
	if (!src || src_stride < width * 4u) {
		CVPixelBufferUnlockBaseAddress(pixbuf, kCVPixelBufferLock_ReadOnly);
		return -1;
	}
	av_frame_unref(dest);
	dest->format = AV_PIX_FMT_BGRA;
	dest->width = (int)width;
	dest->height = (int)height;
	if (av_frame_get_buffer(dest, 32) < 0) {
		CVPixelBufferUnlockBaseAddress(pixbuf, kCVPixelBufferLock_ReadOnly);
		return -1;
	}
	for (size_t row = 0; row < height; ++row) {
		memcpy(dest->data[0] + row * (size_t)dest->linesize[0],
			src + row * src_stride, width * 4u);
	}
	CVPixelBufferUnlockBaseAddress(pixbuf, kCVPixelBufferLock_ReadOnly);
	if (av_frame_copy_props(dest, source) < 0)
		return -1;
	return 0;
}
#endif

#if defined(KIKI_HAVE_MEDIA_HW)
static int media_hw_params_eligible(const AVCodecParameters *par, int allow_vpx)
{
	if (!par) return 0;
	if (par->width < 64 || par->height < 64 || par->width > 4096 || par->height > 2304)
		return 0;
	if (par->format != AV_PIX_FMT_NONE &&
	    par->format != AV_PIX_FMT_YUV420P &&
	    par->format != AV_PIX_FMT_YUVJ420P)
		return 0;
	if (par->codec_id == AV_CODEC_ID_H264) {
		if (par->profile == AV_PROFILE_H264_HIGH_10 ||
		    par->profile == AV_PROFILE_H264_HIGH_10_INTRA ||
		    par->profile == AV_PROFILE_H264_HIGH_422 ||
		    par->profile == AV_PROFILE_H264_HIGH_422_INTRA ||
		    par->profile == AV_PROFILE_H264_HIGH_444 ||
		    par->profile == AV_PROFILE_H264_HIGH_444_PREDICTIVE ||
		    par->profile == AV_PROFILE_H264_HIGH_444_INTRA)
			return 0;
	} else if (par->codec_id == AV_CODEC_ID_HEVC) {
		if (par->profile == AV_PROFILE_HEVC_MAIN_10 ||
		    par->profile == AV_PROFILE_HEVC_REXT)
			return 0;
	} else if (allow_vpx && par->codec_id == AV_CODEC_ID_VP8) {
		return 1;
	} else if (allow_vpx && par->codec_id == AV_CODEC_ID_VP9) {
		if (par->profile == AV_PROFILE_VP9_2 ||
		    par->profile == AV_PROFILE_VP9_3)
			return 0;
	} else {
		return 0;
	}
	return 1;
}

static int media_open_software_decoder(kiki_video_media_t *m)
{
	const AVCodecParameters *par = m->format->streams[m->stream]->codecpar;
	/* Permanently tear down hardware state before attempting software open so a
	 * failed recovery never retries the failed hardware path again. */
	avcodec_free_context(&m->decoder);
	media_teardown_hw(m);
	m->hw_rejected = 1;
	AVCodecContext *sw_decoder = avcodec_alloc_context3(m->codec);
	if (!sw_decoder || avcodec_parameters_to_context(sw_decoder, par) < 0) {
		avcodec_free_context(&sw_decoder);
		return -1;
	}
	sw_decoder->thread_count = (par->width > 640 || par->height > 480) ? 2 : 1;
	if (avcodec_open2(sw_decoder, m->codec, NULL) < 0) {
		avcodec_free_context(&sw_decoder);
		return -1;
	}
	m->decoder = sw_decoder;
	return 0;
}

static int media_fallback_to_software(kiki_video_media_t *m, int replay_last)
{
	if (!m || !media_has_hw_context(m) || !m->format || !m->codec)
		return -1;
	int64_t resume_ns = m->has_presented_frame ? m->last_presented_pts_ns : m->seek_ns;
	uint32_t skip_at_resume = m->has_presented_frame ? m->last_pts_presented_count : 0u;
	if (replay_last && skip_at_resume > 0u)
		--skip_at_resume;
	if (resume_ns < 0)
		resume_ns = 0;
	if (media_open_software_decoder(m) != 0)
		return -1;
	int64_t stamp = av_rescale_q(resume_ns, (AVRational){1, 1000000000},
		m->format->streams[m->stream]->time_base);
	if (av_seek_frame(m->format, m->stream, stamp, AVSEEK_FLAG_BACKWARD) < 0) {
		if (av_seek_frame(m->format, m->stream, 0, AVSEEK_FLAG_BACKWARD) < 0)
			return -1;
	}
	avcodec_flush_buffers(m->decoder);
	av_packet_unref(m->packet);
	av_frame_unref(m->frame);
	m->packet_pending = 0;
	m->draining = 0;
	m->seek_ns = resume_ns;
	m->resume_skip_pts_ns = resume_ns;
	m->resume_skip_remaining = skip_at_resume;
	return 0;
}
#endif

int kiki_video_media_disable_hardware(kiki_video_media_t *m)
{
	if (!m) return -1;
#if defined(KIKI_HAVE_MEDIA_HW)
	if (!media_has_hw_context(m))
		return 0;
	return media_fallback_to_software(m, 0);
#else
	return 0;
#endif
}

int kiki_video_media_disable_hardware_replay_last(kiki_video_media_t *m)
{
	if (!m) return -1;
#if defined(KIKI_HAVE_MEDIA_HW)
	if (!media_has_hw_context(m))
		return 0;
	return media_fallback_to_software(m, 1);
#else
	return 0;
#endif
}

static kiki_video_media_t *media_open(kiki_video_media_t *m, void *hw_device)
{
	/* Our static FFmpeg uses custom I/O with no URL protocols. Its per-clip
	 * missing-protocol notice is informational. Keep warnings and errors. */
	av_log_set_level(AV_LOG_WARNING);
	m->format = avformat_alloc_context();
	uint8_t *buffer = av_malloc(65536);
	if (!m->format || !buffer) { av_free(buffer); goto fail; }
	m->io = avio_alloc_context(buffer, 65536, 0, m, media_read, NULL, media_seek);
	if (!m->io) { av_free(buffer); goto fail; }
	m->format->pb = m->io;
	m->format->flags |= AVFMT_FLAG_CUSTOM_IO;
	/* Only local MP4 bytes are accepted. No nested URLs or network protocols. */
	const AVInputFormat *mp4 = av_find_input_format("mov");
	if (!mp4 || avformat_open_input(&m->format, NULL, mp4, NULL) < 0 ||
	    avformat_find_stream_info(m->format, NULL) < 0) goto fail;
	const AVCodec *codec = NULL;
	m->stream = av_find_best_stream(m->format, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
	if (m->stream < 0 || !codec) goto fail;
	m->codec = codec;
	const AVCodecParameters *par = m->format->streams[m->stream]->codecpar;
	if (par->width <= 0 || par->height <= 0 ||
	    par->width > UINT16_MAX || par->height > UINT16_MAX) goto fail;
	m->decoder = avcodec_alloc_context3(codec);
	if (!m->decoder || avcodec_parameters_to_context(m->decoder, par) < 0) goto fail;

	int use_hw = 0;
#if defined(KIKI_HAVE_MEDIA_D3D11)
	if (hw_device && kiki_video_media_d3d11_codec_supported(codec) &&
	    media_hw_params_eligible(par, 0)) {
		if (kiki_video_media_d3d11_create(hw_device, &m->hw_d3d11) == 0) {
			AVBufferRef *hw_ref = kiki_video_media_d3d11_device_ref(m->hw_d3d11);
			if (hw_ref) {
				m->decoder->opaque = m;
				m->decoder->hw_device_ctx = hw_ref;
				m->decoder->get_format = media_d3d11_get_format;
				m->decoder->thread_count = 1;
				use_hw = 1;
			} else {
				kiki_video_media_d3d11_destroy(m->hw_d3d11);
				m->hw_d3d11 = NULL;
			}
		}
	}
#elif defined(KIKI_HAVE_MEDIA_VAAPI)
	if (hw_device && ((const char *)hw_device)[0] != '\0' &&
	    media_hw_params_eligible(par, 1)) {
		if (av_hwdevice_ctx_create(&m->hw_vaapi_device,
		    AV_HWDEVICE_TYPE_VAAPI, (const char *)hw_device, NULL, 0) == 0 &&
		    m->hw_vaapi_device) {
			AVBufferRef *hw_ref = av_buffer_ref(m->hw_vaapi_device);
			if (hw_ref) {
				m->decoder->opaque = m;
				m->decoder->hw_device_ctx = hw_ref;
				m->decoder->get_format = media_vaapi_get_format;
				m->decoder->extra_hw_frames = 8;
				m->decoder->thread_count = 1;
				use_hw = 1;
			} else {
				av_buffer_unref(&m->hw_vaapi_device);
			}
		}
	}
#elif defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
	if (hw_device && media_hw_params_eligible(par, 0)) {
		m->hw_vt_ctx = (AVVideotoolboxContext *)av_mallocz(sizeof(*m->hw_vt_ctx));
		if (m->hw_vt_ctx) {
			/* Request BGRA8 IOSurface output directly so the renderer can bind
			 * via EGL_ANGLE_iosurface_client_buffer regardless of YUV range. */
			m->hw_vt_ctx->cv_pix_fmt_type = kCVPixelFormatType_32BGRA;
			m->decoder->opaque = m;
			m->decoder->hwaccel_context = m->hw_vt_ctx;
			m->decoder->get_format = media_vt_get_format;
			m->decoder->thread_count = 1;
			use_hw = 1;
		}
	}
#else
	(void)hw_device;
#endif
	if (!use_hw) {
		/* Small clips (e.g. 454x256) decode faster on 1 thread without
		 * spawning extra parked worker threads per open clip. */
		m->decoder->thread_count = (par->width > 640 || par->height > 480) ? 2 : 1;
	}
	m->packet = av_packet_alloc();
	m->frame = av_frame_alloc();
	if (!m->packet || !m->frame) goto fail;
	return m;
fail:
	kiki_video_media_close(m);
	return NULL;
}

void kiki_video_media_dimensions(const kiki_video_media_t *m,
	uint16_t *width, uint16_t *height)
{
	const AVCodecParameters *par = m->format->streams[m->stream]->codecpar;
	*width = (uint16_t)par->width;
	*height = (uint16_t)par->height;
}

kiki_video_media_t *kiki_video_media_open(const uint8_t *bytes, size_t length)
{
	return kiki_video_media_open_with_device(bytes, length, NULL);
}

kiki_video_media_t *kiki_video_media_open_with_device(
	const uint8_t *bytes, size_t length, void *hw_device)
{
	if (!bytes || !length || length > INT64_MAX) return NULL;
	kiki_video_media_t *m = calloc(1, sizeof(*m));
	if (!m) return NULL;
	m->bytes = bytes; m->length = (int64_t)length;
	return media_open(m, hw_device);
}

kiki_video_media_t *kiki_video_media_open_file(FILE *file)
{
	return kiki_video_media_open_file_extent(file, NULL);
}

kiki_video_media_t *kiki_video_media_open_file_extent(
	FILE *file, const kiki_host_fs_extent_t *extent)
{
	return kiki_video_media_open_file_extent_with_device(file, extent, NULL);
}

kiki_video_media_t *kiki_video_media_open_file_extent_with_device(
	FILE *file, const kiki_host_fs_extent_t *extent, void *hw_device)
{
	if (!file) return NULL;
	kiki_video_media_t *m = calloc(1, sizeof(*m));
	if (!m) { fclose(file); return NULL; }
	m->file = file;
	if (extent && extent->bounded) {
		/* media_read never passes `length`, so a neighbouring member stays
		 * unreachable. */
#ifndef _WIN32
		m->positioned = 1;
#endif
		if (extent->offset > INT64_MAX || extent->length > INT64_MAX - extent->offset ||
#ifdef _WIN32
		    file_seek(file, (int64_t)extent->offset, SEEK_SET) ||
#endif
		    !extent->length) {
			kiki_video_media_close(m);
			return NULL;
		}
		m->file_base = (int64_t)extent->offset;
		m->length = (int64_t)extent->length;
	} else if (file_seek(file, 0, SEEK_END) ||
	    (m->length = file_tell(file)) <= 0 || file_seek(file, 0, SEEK_SET)) {
		kiki_video_media_close(m);
		return NULL;
	}
	return media_open(m, hw_device);
}

void kiki_video_media_io_stats(const kiki_video_media_t *m,
	uint64_t *bytes_read, uint32_t *largest_read)
{
	*bytes_read = m ? m->bytes_read : 0;
	*largest_read = m ? m->largest_read : 0;
}

int64_t kiki_video_media_duration(const kiki_video_media_t *m)
{
	return m && m->format->duration > 0 && m->format->duration < INT64_MAX / 1000
		? m->format->duration * 1000 : 0;
}

int kiki_video_media_seek(kiki_video_media_t *m, int64_t position_ns)
{
	if (!m || position_ns < 0) return -1;
	int64_t stamp = av_rescale_q(position_ns, (AVRational){1, 1000000000},
		m->format->streams[m->stream]->time_base);
	if (av_seek_frame(m->format, m->stream, stamp, AVSEEK_FLAG_BACKWARD) < 0)
		return -1;
	if (avcodec_is_open(m->decoder)) avcodec_flush_buffers(m->decoder);
	av_packet_unref(m->packet);
	m->packet_pending = m->draining = 0;
	m->seek_ns = position_ns;
	m->has_presented_frame = 0;
	m->last_pts_presented_count = 0;
	m->resume_skip_remaining = 0;
	return 0;
}

static int ensure_media_sws(kiki_video_media_t *m, const AVFrame *f)
{
	/* The default matrix is BT.601. Honor the clip's matrix/range so HD BT.709
	 * and full-range sources retain their colours, rebuilding tables only when
	 * dimensions, pixel format, matrix, or range actually change. */
	int matrix = f->colorspace == AVCOL_SPC_BT709 ? SWS_CS_ITU709 :
		f->colorspace == AVCOL_SPC_FCC ? SWS_CS_FCC :
		f->colorspace == AVCOL_SPC_SMPTE240M ? SWS_CS_SMPTE240M :
		f->colorspace == AVCOL_SPC_BT2020_NCL ? SWS_CS_BT2020 : SWS_CS_DEFAULT;
	int full_range = f->color_range == AVCOL_RANGE_JPEG ? 1 : 0;
	if (m->convert && m->sws_configured &&
	    m->sws_width == f->width && m->sws_height == f->height &&
	    m->sws_format == f->format && m->sws_matrix == matrix &&
	    m->sws_full_range == full_range)
		return 0;

	m->sws_configured = 0;
	m->convert = sws_getCachedContext(m->convert, f->width, f->height,
		(enum AVPixelFormat)f->format, f->width, f->height, AV_PIX_FMT_RGBA,
		SWS_BILINEAR, NULL, NULL, NULL);
	if (!m->convert) return -1;
	const int *coefficients = sws_getCoefficients(matrix);
	if (sws_setColorspaceDetails(m->convert, coefficients, full_range,
	    coefficients, 1, 0, 1 << 16, 1 << 16) < 0)
		return -1;
	m->sws_width = f->width;
	m->sws_height = f->height;
	m->sws_format = f->format;
	m->sws_matrix = matrix;
	m->sws_full_range = full_range;
	m->sws_configured = 1;
	return 0;
}

void kiki_video_media_commit_pts(kiki_video_media_t *m, int64_t pts)
{
	if (!m)
		return;
	if (m->has_presented_frame && m->last_presented_pts_ns == pts) {
		if (m->last_pts_presented_count < UINT32_MAX)
			++m->last_pts_presented_count;
	} else {
		m->last_presented_pts_ns = pts;
		m->last_pts_presented_count = 1u;
		m->has_presented_frame = 1;
	}
}

static int media_receive_next_avframe(kiki_video_media_t *m, int64_t *out_pts)
{
	if (!m->decoder)
		return -1;
	/* Stream metadata is enough for OPEN. Start the codec and its internal
	 * threads with the first NEXT on the playback worker. */
	if (!avcodec_is_open(m->decoder) && avcodec_open2(m->decoder, m->codec, NULL) < 0) {
#if defined(KIKI_HAVE_MEDIA_HW)
		if (!media_has_hw_context(m) || media_open_software_decoder(m) != 0)
			return -1;
#else
		return -1;
#endif
	}
	for (;;) {
		int rc = avcodec_receive_frame(m->decoder, m->frame);
		if (rc == 0) {
			AVFrame *f = m->frame;
			int64_t pts = f->best_effort_timestamp;
			if (pts == AV_NOPTS_VALUE) pts = 0;
			pts = av_rescale_q(pts, m->format->streams[m->stream]->time_base,
				(AVRational){1, 1000000000});
			if (pts < m->seek_ns) { av_frame_unref(f); continue; }
			if (m->resume_skip_remaining > 0 && pts == m->resume_skip_pts_ns) {
				--m->resume_skip_remaining;
				av_frame_unref(f);
				continue;
			}
			m->resume_skip_remaining = 0;
			/* Conversion strides are signed ints and the frame-store byte
			 * count is uint32_t. Reject overflow, not arbitrary dimensions. */
			if (f->width <= 0 || f->height <= 0 || f->width > INT_MAX / 4 ||
			    (uint64_t)f->width * (uint64_t)f->height * 4 > UINT32_MAX ||
			    (uint64_t)f->width * (uint64_t)f->height * 4 > SIZE_MAX) {
				av_frame_unref(f);
				return -1;
			}
			*out_pts = pts;
			return 1;
		}
		if (rc == AVERROR_EOF) return 0;
		if (rc != AVERROR(EAGAIN) || m->draining) {
#if defined(KIKI_HAVE_MEDIA_HW)
			if (media_has_hw_context(m) && media_fallback_to_software(m, 0) == 0)
				continue;
#endif
			return -1;
		}
		if (!m->packet_pending) {
			do {
				av_packet_unref(m->packet);
				rc = av_read_frame(m->format, m->packet);
			} while (rc >= 0 && m->packet->stream_index != m->stream);
			if (rc < 0) {
				if (rc != AVERROR_EOF || avcodec_send_packet(m->decoder, NULL) < 0) {
#if defined(KIKI_HAVE_MEDIA_HW)
					if (rc == AVERROR_EOF && media_has_hw_context(m) &&
					    media_fallback_to_software(m, 0) == 0)
						continue;
#endif
					return -1;
				}
				m->draining = 1;
				continue;
			}
			m->packet_pending = 1;
		}
		rc = avcodec_send_packet(m->decoder, m->packet);
		if (rc == 0) {
			av_packet_unref(m->packet);
			m->packet_pending = 0;
		} else if (rc != AVERROR(EAGAIN)) {
#if defined(KIKI_HAVE_MEDIA_HW)
			if (media_has_hw_context(m) && media_fallback_to_software(m, 0) == 0)
				continue;
#endif
			return -1;
		}
	}
}

static const AVFrame *media_ensure_cpu_frame(kiki_video_media_t *m, AVFrame *f)
{
#if defined(KIKI_HAVE_MEDIA_D3D11)
	if (f->format == AV_PIX_FMT_D3D11) {
		if (!m->hw_d3d11)
			return NULL;
		if (!m->sw_transfer_frame && !(m->sw_transfer_frame = av_frame_alloc()))
			return NULL;
		if (kiki_video_media_d3d11_download_frame(
			m->hw_d3d11, f, m->sw_transfer_frame) != 0)
			return NULL;
		return m->sw_transfer_frame;
	}
#endif
#if defined(KIKI_HAVE_MEDIA_VAAPI)
	if (f->format == AV_PIX_FMT_VAAPI) {
		if (!m->hw_vaapi_device)
			return NULL;
		if (!m->sw_transfer_frame && !(m->sw_transfer_frame = av_frame_alloc()))
			return NULL;
		av_frame_unref(m->sw_transfer_frame);
		if (av_hwframe_transfer_data(m->sw_transfer_frame, f, 0) < 0 ||
		    av_frame_copy_props(m->sw_transfer_frame, f) < 0)
			return NULL;
		return m->sw_transfer_frame;
	}
#endif
#if defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
	if (f->format == AV_PIX_FMT_VIDEOTOOLBOX) {
		if (!m->hw_vt_ctx)
			return NULL;
		if (!m->sw_transfer_frame && !(m->sw_transfer_frame = av_frame_alloc()))
			return NULL;
		if (media_vt_download_frame(f, m->sw_transfer_frame) != 0)
			return NULL;
		return m->sw_transfer_frame;
	}
#endif
	(void)m;
	return f;
}

int kiki_video_media_next(kiki_video_media_t *m, kiki_video_media_frame_t *out)
{
	if (!m || !out) return -1;
	memset(out, 0, sizeof(*out));
	for (;;) {
		int64_t pts = 0;
		int rc = media_receive_next_avframe(m, &pts);
		if (rc <= 0) return rc;

		AVFrame *f = m->frame;
		const AVFrame *sw_frame = media_ensure_cpu_frame(m, f);
		if (!sw_frame) {
			av_frame_unref(f);
#if defined(KIKI_HAVE_MEDIA_HW)
			if (media_has_hw_context(m) && media_fallback_to_software(m, 0) == 0)
				continue;
#endif
			return -1;
		}
		if (sw_frame->width <= 0 || sw_frame->height <= 0 ||
		    sw_frame->width > INT_MAX / 4 ||
		    (uint64_t)sw_frame->width * (uint64_t)sw_frame->height * 4 > UINT32_MAX ||
		    (uint64_t)sw_frame->width * (uint64_t)sw_frame->height * 4 > SIZE_MAX ||
		    ensure_media_sws(m, sw_frame) != 0) {
			av_frame_unref(f);
			return -1;
		}
		size_t rgba_bytes = (size_t)sw_frame->width * sw_frame->height * 4;
		out->rgba = malloc(rgba_bytes);
		if (!out->rgba) {
			av_frame_unref(f);
			return -1;
		}
		rc = kiki_video_scale_rgba(m->convert, sw_frame, &m->conversion_frame,
			out->rgba, rgba_bytes);
		if (rc != 0) {
			free(out->rgba);
			out->rgba = NULL;
			av_frame_unref(f);
			return -1;
		}
		out->width = (uint32_t)sw_frame->width;
		out->height = (uint32_t)sw_frame->height;
		out->pts_ns = pts;
		kiki_video_media_commit_pts(m, pts);
		av_frame_unref(f);
		return 1;
	}
}

int kiki_video_media_next_frame(kiki_video_media_t *m,
	const kiki_video_media_rgba_allocator_t *allocator,
	kiki_video_media_decoded_frame_t *out)
{
	if (!m || !out) return -1;
	memset(out, 0, sizeof(*out));
	for (;;) {
		int64_t pts = 0;
		int rc = media_receive_next_avframe(m, &pts);
		if (rc <= 0) return rc;

		AVFrame *f = m->frame;
#if defined(KIKI_HAVE_MEDIA_D3D11)
		if (m->hw_d3d11 && f->format != AV_PIX_FMT_D3D11) {
			/* FFmpeg negotiated a software pixel format instead of D3D11;
			 * mark hardware inactive so diagnostics accurately report SW. */
			m->hw_rejected = 1;
		}
		if (m->hw_d3d11 && f->format == AV_PIX_FMT_D3D11) {
			void *texture = NULL;
			void *owner = NULL;
			void (*retain)(void *) = NULL;
			void (*release)(void *) = NULL;
			void (*discard)(void *) = NULL;
			uint64_t surface_id = 0;
			uint32_t width = 0, height = 0, storage_bytes = 0;
			if (kiki_video_media_d3d11_convert_frame(
				m->hw_d3d11, f, &texture, &owner, &retain, &release, &discard,
				&surface_id, &width, &height, &storage_bytes) == 0) {
				out->d3d11_texture = texture;
				out->d3d11_owner = owner;
				out->retain_d3d11 = retain;
				out->release_d3d11 = release ? release : kiki_video_media_d3d11_release_texture;
				out->discard_d3d11 = discard;
				out->d3d11_surface_id = surface_id;
				out->storage_bytes = storage_bytes;
				out->width = width;
				out->height = height;
				out->pts_ns = pts;
				av_frame_unref(f);
				return 1;
			}
		}
#endif
#if defined(KIKI_HAVE_MEDIA_VAAPI)
		if (m->hw_vaapi_device && f->format != AV_PIX_FMT_VAAPI) {
			m->hw_rejected = 1;
		}
		if (m->hw_vaapi_device && f->format == AV_PIX_FMT_VAAPI) {
			void *handle = NULL;
			uint32_t width = 0, height = 0, storage_bytes = 0;
			if (media_vaapi_export_frame(m, f, &handle, &width, &height,
				&storage_bytes) == 0) {
				out->native_frame = handle;
				out->release_native_frame = media_dmabuf_frame_release;
				out->native_frame_kind = KIKI_VIDEO_FRAME_DMABUF_NV12;
				out->storage_bytes = storage_bytes;
				out->width = width;
				out->height = height;
				out->pts_ns = pts;
				av_frame_unref(f);
				return 1;
			}
		}
#endif
#if defined(KIKI_HAVE_MEDIA_VIDEOTOOLBOX)
		if (m->hw_vt_ctx && f->format != AV_PIX_FMT_VIDEOTOOLBOX) {
			m->hw_rejected = 1;
		}
		if (m->hw_vt_ctx && f->format == AV_PIX_FMT_VIDEOTOOLBOX) {
			void *handle = NULL;
			uint32_t width = 0, height = 0, storage_bytes = 0;
			if (media_vt_export_frame(f, &handle, &width, &height,
				&storage_bytes) == 0) {
				out->native_frame = handle;
				out->release_native_frame = media_iosurface_frame_release;
				out->native_frame_kind = KIKI_VIDEO_FRAME_IOSURFACE_BGRA8;
				out->storage_bytes = storage_bytes;
				out->width = width;
				out->height = height;
				out->pts_ns = pts;
				av_frame_unref(f);
				return 1;
			}
		}
#endif
		const AVFrame *sw_frame = media_ensure_cpu_frame(m, f);
		if (!sw_frame) {
			av_frame_unref(f);
#if defined(KIKI_HAVE_MEDIA_HW)
			if (media_has_hw_context(m) && media_fallback_to_software(m, 0) == 0)
				continue;
#endif
			return -1;
		}
		uint32_t stride_bytes = 0;
		uint32_t frame_bytes = 0;
		size_t alloc_bytes = 0;
		if (kiki_video_rgba_aligned_layout(sw_frame->width, sw_frame->height,
			&stride_bytes, &frame_bytes, &alloc_bytes) != 0 ||
		    ensure_media_sws(m, sw_frame) != 0) {
			av_frame_unref(f);
			return -1;
		}
		uint8_t *rgba = (allocator && allocator->acquire)
			? allocator->acquire(allocator->context, alloc_bytes)
			: kiki_video_media_aligned_alloc(alloc_bytes);
		if (!rgba) {
			av_frame_unref(f);
			return -1;
		}
		if (kiki_video_scale_rgba_aligned(
			m->convert, sw_frame, rgba, alloc_bytes, stride_bytes) != 0) {
			kiki_video_media_aligned_free(rgba);
			av_frame_unref(f);
			return -1;
		}
		out->rgba = rgba;
		out->stride_bytes = stride_bytes;
		out->rgba_bytes = frame_bytes;
		out->rgba_alloc_bytes = alloc_bytes;
		out->storage_bytes = (uint32_t)alloc_bytes;
		out->width = (uint32_t)sw_frame->width;
		out->height = (uint32_t)sw_frame->height;
		out->pts_ns = pts;
		av_frame_unref(f);
		return 1;
	}
}
