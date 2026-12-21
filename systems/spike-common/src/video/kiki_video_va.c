#if !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "video/kiki_video_va.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <dlfcn.h>

#include <libavcodec/avcodec.h>
#include <libavcodec/version.h>
#include <libavutil/buffer.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_drm.h>
#include <libavutil/pixfmt.h>
#include <libavutil/version.h>

/*
 * AVPacket.time_base landed in lavc 59.4.100 (FFmpeg a1a0fddfd05,
 * 2021-08-02); Ubuntu 22.04 still builds against lavc 58.134.100. The
 * field is informational for decoding — libavcodec consumes
 * AVCodecContext.pkt_timebase, which is always set alongside it — so on
 * older lavc only the packet mirror is skipped. load_runtime binds
 * libavcodec.so.<build major> and rejects any other runtime major, so
 * build headers and the loaded library always agree on struct layout.
 */
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(59, 4, 100)
#define KIKI_HAVE_AVPACKET_TIME_BASE 1
#else
#define KIKI_HAVE_AVPACKET_TIME_BASE 0
#endif

#define KIKI_STRINGIFY_INNER(value) #value
#define KIKI_STRINGIFY(value) KIKI_STRINGIFY_INNER(value)
#define KIKI_DRM_FORMAT_NV12 UINT32_C(0x3231564e)
#define KIKI_DRM_FORMAT_R8 UINT32_C(0x20203852)
#define KIKI_DRM_FORMAT_GR88 UINT32_C(0x38385247)

typedef void *kiki_va_display_t;
typedef unsigned int kiki_va_surface_id_t;
typedef int (*kiki_va_sync_surface_fn)(
	kiki_va_display_t display, kiki_va_surface_id_t surface);

typedef struct kiki_ffmpeg_api {
	unsigned int (*avcodec_version)(void);
	const AVCodec *(*avcodec_find_decoder)(enum AVCodecID id);
	AVCodecContext *(*avcodec_alloc_context3)(const AVCodec *codec);
	int (*avcodec_open2)(
		AVCodecContext *context, const AVCodec *codec,
		AVDictionary **options);
	void (*avcodec_free_context)(AVCodecContext **context);
	int (*avcodec_send_packet)(AVCodecContext *context, const AVPacket *packet);
	int (*avcodec_receive_frame)(AVCodecContext *context, AVFrame *frame);
	void (*avcodec_flush_buffers)(AVCodecContext *context);
	AVPacket *(*av_packet_alloc)(void);
	void (*av_packet_free)(AVPacket **packet);
	int (*av_new_packet)(AVPacket *packet, int size);
	void (*av_packet_unref)(AVPacket *packet);
	AVFrame *(*av_frame_alloc)(void);
	AVFrame *(*av_frame_clone)(const AVFrame *source);
	void (*av_frame_free)(AVFrame **frame);
	void (*av_frame_unref)(AVFrame *frame);
	unsigned int (*avutil_version)(void);
	int (*av_hwdevice_ctx_create)(
		AVBufferRef **device_context, enum AVHWDeviceType type,
		const char *device, AVDictionary *options, int flags);
	int (*av_hwframe_map)(AVFrame *destination, const AVFrame *source, int flags);
	AVBufferRef *(*av_buffer_ref)(const AVBufferRef *buffer);
	void (*av_buffer_unref)(AVBufferRef **buffer);
	void *(*av_mallocz)(size_t size);
	int (*av_strerror)(int error_number, char *error, size_t error_bytes);
} kiki_ffmpeg_api_t;

struct kiki_video_va_context {
	void *libavcodec;
	void *libavutil;
	void *libva;
	kiki_ffmpeg_api_t api;
	AVBufferRef *device_ref;
	kiki_va_display_t display;
	kiki_va_sync_surface_fn va_sync_surface;
};

struct kiki_video_va_session {
	kiki_video_va_context_t *context;
	uint32_t codec_id;
	AVCodecContext *codec_context;
	AVPacket *packet;
	AVFrame *decoded_frame;
	AVFrame *mapped_frame;
};

typedef struct kiki_vaapi_device_context_prefix {
	/* AVVAAPIDeviceContext has exposed VADisplay as its first public member
	 * across supported FFmpeg versions. Keeping the prefix local avoids a
	 * build-time libva-dev dependency; runtime majors are checked before use. */
	kiki_va_display_t display;
} kiki_vaapi_device_context_prefix_t;

static void set_error(char *error, size_t error_bytes, const char *format, ...)
{
	va_list arguments;

	if (!error || error_bytes == 0) {
		return;
	}
	va_start(arguments, format);
	(void)vsnprintf(error, error_bytes, format, arguments);
	va_end(arguments);
	error[error_bytes - 1] = '\0';
}

static const char *ffmpeg_error(kiki_video_va_context_t *context, int code,
	char *buffer, size_t buffer_bytes)
{
	if (!buffer || buffer_bytes == 0) {
		return "unknown error";
	}
	if (!context || !context->api.av_strerror ||
		context->api.av_strerror(code, buffer, buffer_bytes) < 0) {
		(void)snprintf(buffer, buffer_bytes, "error %d", code);
	}
	buffer[buffer_bytes - 1] = '\0';
	return buffer;
}

static void *load_symbol(void *module, const char *name)
{
	return module ? dlsym(module, name) : NULL;
}

#define LOAD_SYMBOL(module, field) do { \
	context->api.field = (void *)load_symbol((module), #field); \
	if (!context->api.field) { \
		set_error(error, error_bytes, "FFmpeg is missing %s", #field); \
		goto fail; \
	} \
} while (0)

static int load_runtime(kiki_video_va_context_t *context, char *error,
	size_t error_bytes)
{
	const char *codec_name =
		"libavcodec.so." KIKI_STRINGIFY(LIBAVCODEC_VERSION_MAJOR);
	const char *util_name =
		"libavutil.so." KIKI_STRINGIFY(LIBAVUTIL_VERSION_MAJOR);

	context->libavutil = dlopen(util_name, RTLD_NOW | RTLD_LOCAL);
	context->libavcodec = dlopen(codec_name, RTLD_NOW | RTLD_LOCAL);
	context->libva = dlopen("libva.so.2", RTLD_NOW | RTLD_LOCAL);
	if (!context->libavutil || !context->libavcodec || !context->libva) {
		set_error(error, error_bytes,
			"could not load %s, %s, and libva.so.2", codec_name, util_name);
		goto fail;
	}
	LOAD_SYMBOL(context->libavcodec, avcodec_version);
	LOAD_SYMBOL(context->libavcodec, avcodec_find_decoder);
	LOAD_SYMBOL(context->libavcodec, avcodec_alloc_context3);
	LOAD_SYMBOL(context->libavcodec, avcodec_open2);
	LOAD_SYMBOL(context->libavcodec, avcodec_free_context);
	LOAD_SYMBOL(context->libavcodec, avcodec_send_packet);
	LOAD_SYMBOL(context->libavcodec, avcodec_receive_frame);
	LOAD_SYMBOL(context->libavcodec, avcodec_flush_buffers);
	LOAD_SYMBOL(context->libavcodec, av_packet_alloc);
	LOAD_SYMBOL(context->libavcodec, av_packet_free);
	LOAD_SYMBOL(context->libavcodec, av_new_packet);
	LOAD_SYMBOL(context->libavcodec, av_packet_unref);
	LOAD_SYMBOL(context->libavutil, av_frame_alloc);
	LOAD_SYMBOL(context->libavutil, av_frame_clone);
	LOAD_SYMBOL(context->libavutil, av_frame_free);
	LOAD_SYMBOL(context->libavutil, av_frame_unref);
	LOAD_SYMBOL(context->libavutil, avutil_version);
	LOAD_SYMBOL(context->libavutil, av_hwdevice_ctx_create);
	LOAD_SYMBOL(context->libavutil, av_hwframe_map);
	LOAD_SYMBOL(context->libavutil, av_buffer_ref);
	LOAD_SYMBOL(context->libavutil, av_buffer_unref);
	LOAD_SYMBOL(context->libavutil, av_mallocz);
	LOAD_SYMBOL(context->libavutil, av_strerror);
	context->va_sync_surface = (kiki_va_sync_surface_fn)load_symbol(
		context->libva, "vaSyncSurface");
	if (!context->va_sync_surface) {
		set_error(error, error_bytes, "libva is missing vaSyncSurface");
		goto fail;
	}
	if ((context->api.avcodec_version() >> 16) !=
			LIBAVCODEC_VERSION_MAJOR ||
		(context->api.avutil_version() >> 16) != LIBAVUTIL_VERSION_MAJOR) {
		set_error(error, error_bytes,
			"FFmpeg runtime major version does not match its build headers");
		goto fail;
	}
	return 0;

fail:
	return -1;
}

#undef LOAD_SYMBOL

static void unload_runtime(kiki_video_va_context_t *context)
{
	if (!context) {
		return;
	}
	if (context->libavcodec) {
		dlclose(context->libavcodec);
	}
	if (context->libavutil) {
		dlclose(context->libavutil);
	}
	if (context->libva) {
		dlclose(context->libva);
	}
	context->libavcodec = NULL;
	context->libavutil = NULL;
	context->libva = NULL;
}

static enum AVPixelFormat choose_vaapi_format(AVCodecContext *codec_context,
	const enum AVPixelFormat *formats)
{
	const enum AVPixelFormat *format = formats;
	(void)codec_context;

	while (format && *format != AV_PIX_FMT_NONE) {
		if (*format == AV_PIX_FMT_VAAPI) {
			return *format;
		}
		++format;
	}
	return AV_PIX_FMT_NONE;
}

static uint32_t map_color_space(enum AVColorSpace color_space)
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

static void map_chroma_siting(enum AVChromaLocation location,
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

void kiki_video_va_frame_release(kiki_video_va_frame_t *frame)
{
	kiki_video_va_context_t *context;
	AVFrame *retained_surface;
	uint32_t index;

	if (!frame) {
		return;
	}
	for (index = 0; index < frame->dmabuf.plane_count &&
		index < KIKI_VIDEO_DMABUF_MAX_PLANES; ++index) {
		if (frame->dmabuf.planes[index].fd >= 0) {
			(void)close(frame->dmabuf.planes[index].fd);
		}
	}
	context = (kiki_video_va_context_t *)frame->release_context;
	retained_surface = (AVFrame *)frame->retained_surface;
	if (context && retained_surface && context->api.av_frame_free) {
		context->api.av_frame_free(&retained_surface);
	}
	memset(frame, 0, sizeof(*frame));
}

static int export_frame(kiki_video_va_session_t *session,
	const AVFrame *source, uint64_t submitted_timestamp,
	kiki_video_va_frame_t *output, char *error, size_t error_bytes)
{
	kiki_video_va_context_t *context = session->context;
	const AVDRMFrameDescriptor *descriptor;
	const AVDRMPlaneDescriptor *source_planes[2];
	kiki_va_surface_id_t surface;
	uint64_t storage_bytes;
	uint32_t plane_index;
	int result;

	memset(output, 0, sizeof(*output));
	for (plane_index = 0; plane_index < KIKI_VIDEO_DMABUF_MAX_PLANES;
		++plane_index) {
		output->dmabuf.planes[plane_index].fd = -1;
	}
	if (source->format != AV_PIX_FMT_VAAPI || source->width <= 0 ||
		source->height <= 0 || source->width > 4096 || source->height > 2304) {
		set_error(error, error_bytes, "FFmpeg returned a non-VAAPI frame");
		return -1;
	}
	surface = (kiki_va_surface_id_t)(uintptr_t)source->data[3];
	result = context->va_sync_surface(context->display, surface);
	if (result != 0) {
		set_error(error, error_bytes, "vaSyncSurface failed (%d)", result);
		return -1;
	}
	context->api.av_frame_unref(session->mapped_frame);
	session->mapped_frame->format = AV_PIX_FMT_DRM_PRIME;
	result = context->api.av_hwframe_map(
		session->mapped_frame, source, AV_HWFRAME_MAP_READ);
	if (result < 0) {
		char detail[128];
		set_error(error, error_bytes, "could not export a VAAPI surface (%s)",
			ffmpeg_error(context, result, detail, sizeof(detail)));
		return -1;
	}
	descriptor = (const AVDRMFrameDescriptor *)session->mapped_frame->data[0];
	if (!descriptor || descriptor->nb_layers <= 0 ||
		descriptor->nb_objects <= 0 ||
		descriptor->nb_objects > AV_DRM_MAX_PLANES) {
		set_error(error, error_bytes,
			"VAAPI exported an unsupported DRM PRIME layout");
		goto fail;
	}
	/* FFmpeg requests VA_EXPORT_SURFACE_SEPARATE_LAYERS. Most drivers expose
	 * NV12 as R8 (Y) plus GR88 (UV), while some return one composed NV12 layer.
	 * Normalize both public DRM PRIME layouts to the renderer's two-plane NV12
	 * contract without changing either plane's object, offset, or modifier. */
	if (descriptor->nb_layers == 1 &&
		descriptor->layers[0].format == KIKI_DRM_FORMAT_NV12 &&
		descriptor->layers[0].nb_planes == 2) {
		source_planes[0] = &descriptor->layers[0].planes[0];
		source_planes[1] = &descriptor->layers[0].planes[1];
	} else if (descriptor->nb_layers == 2 &&
		descriptor->layers[0].format == KIKI_DRM_FORMAT_R8 &&
		descriptor->layers[0].nb_planes == 1 &&
		descriptor->layers[1].format == KIKI_DRM_FORMAT_GR88 &&
		descriptor->layers[1].nb_planes == 1) {
		source_planes[0] = &descriptor->layers[0].planes[0];
		source_planes[1] = &descriptor->layers[1].planes[0];
	} else {
		set_error(error, error_bytes,
			"VAAPI did not export a supported NV12 DRM PRIME layout");
		goto fail;
	}
	output->dmabuf.width = (uint32_t)source->width;
	output->dmabuf.height = (uint32_t)source->height;
	output->dmabuf.fourcc = KIKI_DRM_FORMAT_NV12;
	output->dmabuf.plane_count = 2;
	output->dmabuf.color_space = map_color_space(source->colorspace);
	output->dmabuf.sample_range = source->color_range == AVCOL_RANGE_JPEG
		? KIKI_VIDEO_YUV_RANGE_FULL : KIKI_VIDEO_YUV_RANGE_LIMITED;
	map_chroma_siting(source->chroma_location,
		&output->dmabuf.horizontal_siting,
		&output->dmabuf.vertical_siting);
	for (plane_index = 0; plane_index < output->dmabuf.plane_count;
		++plane_index) {
		const AVDRMPlaneDescriptor *plane = source_planes[plane_index];
		const AVDRMObjectDescriptor *object;
		uint64_t plane_height = plane_index == 0
			? output->dmabuf.height : (output->dmabuf.height + 1u) / 2u;
		uint64_t required;
		int duplicate;

		if (plane->object_index < 0 ||
			plane->object_index >= descriptor->nb_objects ||
			plane->offset < 0 || plane->pitch <= 0 ||
			(uint64_t)plane->offset > UINT32_MAX ||
			(uint64_t)plane->pitch > UINT32_MAX ||
			(uint64_t)plane->pitch < output->dmabuf.width) {
			set_error(error, error_bytes,
				"VAAPI exported invalid DMA-BUF plane metadata");
			goto fail;
		}
		object = &descriptor->objects[plane->object_index];
		required = (uint64_t)plane->offset +
			(uint64_t)plane->pitch * plane_height;
		if (object->fd < 0 || object->size == 0 || required > object->size) {
			set_error(error, error_bytes,
				"VAAPI exported an out-of-bounds DMA-BUF plane");
			goto fail;
		}
		duplicate = fcntl(object->fd, F_DUPFD_CLOEXEC, 0);
		if (duplicate < 0) {
			set_error(error, error_bytes,
				"could not duplicate a DMA-BUF plane fd: %s",
				strerror(errno));
			goto fail;
		}
		output->dmabuf.planes[plane_index].fd = duplicate;
		output->dmabuf.planes[plane_index].offset =
			(uint32_t)plane->offset;
		output->dmabuf.planes[plane_index].pitch =
			(uint32_t)plane->pitch;
		output->dmabuf.planes[plane_index].modifier =
			object->format_modifier;
	}
	storage_bytes = (uint64_t)output->dmabuf.width *
		output->dmabuf.height * 4u;
	if (storage_bytes == 0 || storage_bytes > UINT32_MAX) {
		set_error(error, error_bytes, "VAAPI frame dimensions overflow");
		goto fail;
	}
	output->storage_bytes = (uint32_t)storage_bytes;
	if (source->best_effort_timestamp != AV_NOPTS_VALUE) {
		output->packet_timestamp = source->best_effort_timestamp;
	} else if (source->pts != AV_NOPTS_VALUE) {
		output->packet_timestamp = source->pts;
	} else {
		output->packet_timestamp = AV_NOPTS_VALUE;
	}
	output->timestamp_ns = submitted_timestamp;
	output->retained_surface = context->api.av_frame_clone(source);
	if (!output->retained_surface) {
		set_error(error, error_bytes,
			"could not retain a VAAPI surface");
		goto fail;
	}
	output->release_context = context;
	context->api.av_frame_unref(session->mapped_frame);
	return 0;

fail:
	context->api.av_frame_unref(session->mapped_frame);
	kiki_video_va_frame_release(output);
	return -1;
}

int kiki_video_va_context_create(const char *render_node,
	kiki_video_va_context_t **out_context, char *error, size_t error_bytes)
{
	kiki_video_va_context_t *context;
	AVHWDeviceContext *device_context;
	kiki_vaapi_device_context_prefix_t *device_hw_context;
	int result;

	if (!render_node || !render_node[0] || !out_context) {
		set_error(error, error_bytes, "invalid VAAPI context arguments");
		return -1;
	}
	*out_context = NULL;
	context = (kiki_video_va_context_t *)calloc(1, sizeof(*context));
	if (!context) {
		set_error(error, error_bytes, "out of memory creating VAAPI context");
		return -1;
	}
	if (load_runtime(context, error, error_bytes) != 0) {
		goto fail;
	}
	result = context->api.av_hwdevice_ctx_create(&context->device_ref,
		AV_HWDEVICE_TYPE_VAAPI, render_node, NULL, 0);
	if (result < 0 || !context->device_ref) {
		char detail[128];
		set_error(error, error_bytes,
			"could not open VAAPI render node %s (%s)", render_node,
			ffmpeg_error(context, result, detail, sizeof(detail)));
		goto fail;
	}
	device_context = (AVHWDeviceContext *)context->device_ref->data;
	device_hw_context = device_context
		? (kiki_vaapi_device_context_prefix_t *)device_context->hwctx : NULL;
	context->display = device_hw_context ? device_hw_context->display : NULL;
	if (!context->display) {
		set_error(error, error_bytes,
			"FFmpeg VAAPI context did not expose a VADisplay");
		goto fail;
	}
	*out_context = context;
	if (error && error_bytes) {
		error[0] = '\0';
	}
	return 0;

fail:
	kiki_video_va_context_destroy(context);
	return -1;
}

void kiki_video_va_context_destroy(kiki_video_va_context_t *context)
{
	if (!context) {
		return;
	}
	if (context->device_ref && context->api.av_buffer_unref) {
		context->api.av_buffer_unref(&context->device_ref);
	}
	unload_runtime(context);
	free(context);
}

int kiki_video_va_session_create(kiki_video_va_context_t *context,
	uint32_t codec_id, const uint8_t *config_annexb,
	size_t config_annexb_bytes,
	uint32_t retained_frame_capacity,
	kiki_video_va_session_t **out_session, char *error, size_t error_bytes)
{
	const AVCodec *codec;
	kiki_video_va_session_t *session;
	int result;

	if (!context || !config_annexb || config_annexb_bytes == 0 ||
		config_annexb_bytes > INT_MAX || !out_session ||
		retained_frame_capacity == 0 || retained_frame_capacity > INT_MAX ||
		config_annexb_bytes > SIZE_MAX - AV_INPUT_BUFFER_PADDING_SIZE ||
		(codec_id != KIKI_VIDEO_CODEC_H264 &&
		 codec_id != KIKI_VIDEO_CODEC_HEVC)) {
		set_error(error, error_bytes, "invalid VAAPI session arguments");
		return -1;
	}
	*out_session = NULL;
	const enum AVCodecID ffmpeg_codec = codec_id == KIKI_VIDEO_CODEC_HEVC
		? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264;
	const char *codec_name = codec_id == KIKI_VIDEO_CODEC_HEVC
		? "HEVC" : "H.264";
	codec = context->api.avcodec_find_decoder(ffmpeg_codec);
	if (!codec) {
		set_error(error, error_bytes, "FFmpeg has no %s decoder", codec_name);
		return -1;
	}
	session = (kiki_video_va_session_t *)calloc(1, sizeof(*session));
	if (!session) {
		set_error(error, error_bytes, "out of memory creating VAAPI session");
		return -1;
	}
	session->context = context;
	session->codec_id = codec_id;
	session->codec_context = context->api.avcodec_alloc_context3(codec);
	session->packet = context->api.av_packet_alloc();
	session->decoded_frame = context->api.av_frame_alloc();
	session->mapped_frame = context->api.av_frame_alloc();
	if (!session->codec_context || !session->packet ||
		!session->decoded_frame || !session->mapped_frame) {
		set_error(error, error_bytes,
			"out of memory allocating FFmpeg decoder objects");
		goto fail;
	}
	session->codec_context->get_format = choose_vaapi_format;
	session->codec_context->flags |= AV_CODEC_FLAG_LOW_DELAY;
	session->codec_context->extra_hw_frames = (int)retained_frame_capacity;
	session->codec_context->pkt_timebase = (AVRational){ 1, 90000 };
	session->codec_context->hw_device_ctx =
		context->api.av_buffer_ref(context->device_ref);
	if (!session->codec_context->hw_device_ctx) {
		set_error(error, error_bytes, "could not retain VAAPI device context");
		goto fail;
	}
	session->codec_context->extradata = context->api.av_mallocz(
		config_annexb_bytes + AV_INPUT_BUFFER_PADDING_SIZE);
	if (!session->codec_context->extradata) {
		set_error(error, error_bytes, "out of memory copying %s config",
			codec_name);
		goto fail;
	}
	memcpy(session->codec_context->extradata, config_annexb,
		config_annexb_bytes);
	session->codec_context->extradata_size = (int)config_annexb_bytes;
	result = context->api.avcodec_open2(
		session->codec_context, codec, NULL);
	if (result < 0) {
		char detail[128];
		set_error(error, error_bytes, "could not open VAAPI %s decoder (%s)",
			codec_name,
			ffmpeg_error(context, result, detail, sizeof(detail)));
		goto fail;
	}
	*out_session = session;
	if (error && error_bytes) {
		error[0] = '\0';
	}
	return 0;

fail:
	kiki_video_va_session_destroy(session);
	return -1;
}

void kiki_video_va_session_destroy(kiki_video_va_session_t *session)
{
	kiki_video_va_context_t *context;

	if (!session) {
		return;
	}
	context = session->context;
	if (context) {
		if (session->mapped_frame) {
			context->api.av_frame_free(&session->mapped_frame);
		}
		if (session->decoded_frame) {
			context->api.av_frame_free(&session->decoded_frame);
		}
		if (session->packet) {
			context->api.av_packet_free(&session->packet);
		}
		if (session->codec_context) {
			context->api.avcodec_free_context(&session->codec_context);
		}
	}
	free(session);
}

void kiki_video_va_session_flush(kiki_video_va_session_t *session)
{
	kiki_video_va_context_t *context;

	if (!session) {
		return;
	}
	context = session->context;
	/* Drop the decoder's reference-frame buffer (DPB) without tearing down the
	 * codec context or its VAAPI device — far cheaper than a rebuild, and the
	 * caller follows this by dropping packets until the next IDR. */
	if (context && context->api.avcodec_flush_buffers &&
		session->codec_context) {
		context->api.avcodec_flush_buffers(session->codec_context);
	}
}

static int receive_frames(kiki_video_va_session_t *session,
	uint64_t submitted_timestamp, kiki_video_va_frame_t *frames,
	uint32_t frame_capacity, uint32_t *frame_count,
	char *error, size_t error_bytes)
{
	kiki_video_va_context_t *context = session->context;

	while (*frame_count < frame_capacity) {
		int result = context->api.avcodec_receive_frame(
			session->codec_context, session->decoded_frame);
		if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
			return 0;
		}
		if (result < 0) {
			char detail[128];
			set_error(error, error_bytes, "VAAPI video receive failed (%s)",
				ffmpeg_error(context, result, detail, sizeof(detail)));
			return -1;
		}
		if (export_frame(session, session->decoded_frame,
			submitted_timestamp, &frames[*frame_count],
			error, error_bytes) != 0) {
			context->api.av_frame_unref(session->decoded_frame);
			return -1;
		}
		context->api.av_frame_unref(session->decoded_frame);
		++*frame_count;
	}
	{
		int result = context->api.avcodec_receive_frame(
			session->codec_context, session->decoded_frame);
		if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
			return 0;
		}
		if (result < 0) {
			char detail[128];
			set_error(error, error_bytes, "VAAPI video receive failed (%s)",
				ffmpeg_error(context, result, detail, sizeof(detail)));
			return -1;
		}
		context->api.av_frame_unref(session->decoded_frame);
	}
	set_error(error, error_bytes, "VAAPI produced too many frames for one packet");
	return -1;
}

int kiki_video_va_session_decode(kiki_video_va_session_t *session,
	const uint8_t *annexb, size_t annexb_bytes, uint64_t correlation_ns,
	int64_t pts, int64_t dts, uint32_t av_packet_flags,
	uint32_t time_base_num, uint32_t time_base_den,
	kiki_video_va_frame_t *frames, uint32_t frame_capacity,
	uint32_t *out_frame_count, char *error, size_t error_bytes)
{
	kiki_video_va_context_t *context;
	uint32_t frame_count = 0;
	uint32_t index;
	int result;

	if (out_frame_count) *out_frame_count = 0;
	if (!session || !annexb || annexb_bytes == 0 ||
		annexb_bytes > INT_MAX - AV_INPUT_BUFFER_PADDING_SIZE ||
		!frames || frame_capacity == 0 || !out_frame_count ||
		SIZE_MAX / frame_capacity < sizeof(*frames) || av_packet_flags > INT_MAX ||
		time_base_num == 0 || time_base_num > INT_MAX ||
		time_base_den == 0 || time_base_den > INT_MAX) {
		set_error(error, error_bytes, "invalid VAAPI decode arguments");
		return -1;
	}
	*out_frame_count = 0;
	context = session->context;
	memset(frames, 0, (size_t)frame_capacity * sizeof(*frames));
	for (index = 0; index < frame_capacity; ++index) {
		uint32_t plane;
		for (plane = 0; plane < KIKI_VIDEO_DMABUF_MAX_PLANES; ++plane) {
			frames[index].dmabuf.planes[plane].fd = -1;
		}
	}
	/* Callers provide exact-sized packets and may release them on return.
	 * FFmpeg bitstream readers also require zeroed trailing padding. */
	context->api.av_packet_unref(session->packet);
	result = context->api.av_new_packet(session->packet, (int)annexb_bytes);
	if (result < 0) {
		set_error(error, error_bytes, "out of memory copying VAAPI input packet");
		goto fail;
	}
	memcpy(session->packet->data, annexb, annexb_bytes);
	session->packet->pts = pts;
	session->packet->dts = dts;
	session->packet->flags = (int)av_packet_flags;
	session->codec_context->pkt_timebase = (AVRational){
		(int)time_base_num, (int)time_base_den
	};
#if KIKI_HAVE_AVPACKET_TIME_BASE
	session->packet->time_base = session->codec_context->pkt_timebase;
#endif
	result = context->api.avcodec_send_packet(
		session->codec_context, session->packet);
	if (result == AVERROR(EAGAIN)) {
		if (receive_frames(session, correlation_ns, frames, frame_capacity,
			&frame_count, error, error_bytes) != 0) {
			goto fail;
		}
		result = context->api.avcodec_send_packet(
			session->codec_context, session->packet);
	}
	context->api.av_packet_unref(session->packet);
	if (result < 0) {
		char detail[128];
		set_error(error, error_bytes, "VAAPI video send failed (%s)",
			ffmpeg_error(context, result, detail, sizeof(detail)));
		goto fail;
	}
	if (receive_frames(session, correlation_ns, frames, frame_capacity,
		&frame_count, error, error_bytes) != 0) {
		goto fail;
	}
	*out_frame_count = frame_count;
	if (error && error_bytes) {
		error[0] = '\0';
	}
	return 0;

fail:
	context->api.av_packet_unref(session->packet);
	context->api.av_frame_unref(session->decoded_frame);
	context->api.av_frame_unref(session->mapped_frame);
	for (index = 0; index < frame_count; ++index) {
		kiki_video_va_frame_release(&frames[index]);
	}
	return -1;
}

int kiki_video_va_session_drain(kiki_video_va_session_t *session,
	kiki_video_va_frame_t *frames, uint32_t frame_capacity,
	uint32_t *out_frame_count, char *error, size_t error_bytes)
{
	kiki_video_va_context_t *context;
	uint32_t frame_count = 0;
	uint32_t index;
	int result;

	if (!session || !frames || frame_capacity == 0 || !out_frame_count) {
		set_error(error, error_bytes, "invalid VAAPI drain arguments");
		return -1;
	}
	*out_frame_count = 0;
	context = session->context;
	memset(frames, 0, (size_t)frame_capacity * sizeof(*frames));
	for (index = 0; index < frame_capacity; ++index) {
		uint32_t plane;
		for (plane = 0; plane < KIKI_VIDEO_DMABUF_MAX_PLANES; ++plane)
			frames[index].dmabuf.planes[plane].fd = -1;
	}
	result = context->api.avcodec_send_packet(
		session->codec_context, NULL);
	if (result == AVERROR(EAGAIN)) {
		if (receive_frames(session, 0, frames, frame_capacity,
			&frame_count, error, error_bytes) != 0)
			goto fail;
		result = context->api.avcodec_send_packet(
			session->codec_context, NULL);
	}
	if (result < 0 && result != AVERROR_EOF) {
		char detail[128];
		set_error(error, error_bytes, "VAAPI video drain send failed (%s)",
			ffmpeg_error(context, result, detail, sizeof(detail)));
		goto fail;
	}
	if (receive_frames(session, 0, frames, frame_capacity,
		&frame_count, error, error_bytes) != 0)
		goto fail;
	/* The decoder parks at EOF after a drain; flush so the session can decode
	 * the stream's next clip without a rebuild (reference daemon FLUSH
	 * semantics: buffers flushed, decoder kept warm). Without this the next
	 * data packet gets AVERROR_EOF and the stream drops to software decode. */
	context->api.avcodec_flush_buffers(session->codec_context);
	*out_frame_count = frame_count;
	if (error && error_bytes)
		error[0] = '\0';
	return 0;

fail:
	context->api.av_frame_unref(session->decoded_frame);
	context->api.av_frame_unref(session->mapped_frame);
	context->api.avcodec_flush_buffers(session->codec_context);
	for (index = 0; index < frame_count; ++index)
		kiki_video_va_frame_release(&frames[index]);
	return -1;
}
