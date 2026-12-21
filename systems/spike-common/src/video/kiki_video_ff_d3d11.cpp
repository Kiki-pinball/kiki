#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "host/diagnostic_env.h"

#include "video/kiki_video_ff_d3d11.h"
#include "video/kiki_video_d3d11.h"
#include "video/kiki_video_protocol.h"

#include <d3d10_1.h>
#include <d3d11.h>
#include <wrl/client.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>
#include <libavutil/mem.h>
}

#include <cerrno>
#include <climits>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>

using Microsoft::WRL::ComPtr;

struct kiki_video_ff_d3d11_session {
	AVCodecContext *codec_context = nullptr;
	AVBufferRef *hardware_device = nullptr;
	AVPacket *packet = nullptr;
	AVFrame *frame = nullptr;
	ComPtr<ID3D10Multithread> device_lock;
	kiki_video_d3d11_converter_t *converter = nullptr;
	bool hardware_format_rejected = false;
	bool report_first_frame = false;
};

static void set_error(char *error, size_t error_bytes, const char *format, ...)
{
	if (!error || !error_bytes)
		return;
	va_list arguments;
	va_start(arguments, format);
	(void)std::vsnprintf(error, error_bytes, format, arguments);
	va_end(arguments);
	error[error_bytes - 1] = '\0';
}

static void clear_error(char *error, size_t error_bytes)
{
	if (error && error_bytes)
		error[0] = '\0';
}

static void set_ffmpeg_error(kiki_video_ff_d3d11_session_t *session,
	char *error, size_t error_bytes, const char *operation, int result)
{
	if (session->hardware_format_rejected) {
		set_error(error, error_bytes,
			"FFmpeg D3D11 hardware format unavailable; software decoding is not selected");
		return;
	}
	char detail[AV_ERROR_MAX_STRING_SIZE];
	if (av_strerror(result, detail, sizeof(detail)) != 0)
		(void)std::snprintf(detail, sizeof(detail), "error %d", result);
	set_error(error, error_bytes, "%s (%s)", operation, detail);
}

static const AVCodec *hardware_decoder(uint32_t codec_id)
{
	/* Only the qualified 8-bit output path is accepted below. Build capability
	 * is not evidence that a particular stream decoded on the supplied GPU. */
	if (codec_id != KIKI_VIDEO_CODEC_H264 && codec_id != KIKI_VIDEO_CODEC_HEVC)
		return nullptr;
	const AVCodec *decoder = avcodec_find_decoder(
		codec_id == KIKI_VIDEO_CODEC_H264 ? AV_CODEC_ID_H264 : AV_CODEC_ID_HEVC);
	if (!decoder)
		return nullptr;
	for (int configuration_index = 0;; ++configuration_index) {
		const AVCodecHWConfig *configuration = avcodec_get_hw_config(decoder, configuration_index);
		if (!configuration)
			return nullptr;
		if (configuration->pix_fmt == AV_PIX_FMT_D3D11 &&
			configuration->device_type == AV_HWDEVICE_TYPE_D3D11VA &&
			(configuration->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX))
			return decoder;
	}
}

extern "C" int kiki_video_ff_d3d11_probe_decoder(uint32_t codec_id)
{
	return hardware_decoder(codec_id) != nullptr;
}

static AVPixelFormat require_hardware_format(AVCodecContext *context,
	const AVPixelFormat *offered_formats)
{
	auto *session = static_cast<kiki_video_ff_d3d11_session_t *>(context->opaque);
	for (const AVPixelFormat *format = offered_formats; *format != AV_PIX_FMT_NONE; ++format)
		if (*format == AV_PIX_FMT_D3D11)
			return *format;
	/* FFmpeg may retry negotiation after a hardware initialization failure.
	 * Returning NONE prevents that retry from silently selecting CPU pixels. */
	session->hardware_format_rejected = true;
	return AV_PIX_FMT_NONE;
}

static void lock_device(void *lock_context)
{
	static_cast<ID3D10Multithread *>(lock_context)->Enter();
}

static void unlock_device(void *lock_context)
{
	static_cast<ID3D10Multithread *>(lock_context)->Leave();
}

extern "C" int kiki_video_ff_d3d11_session_create(void *d3d11_device,
	uint32_t codec_id, const uint8_t *config_annexb, size_t config_annexb_bytes,
	kiki_video_ff_d3d11_session_t **out_session, char *error, size_t error_bytes)
{
	if (out_session)
		*out_session = nullptr;
	if (!out_session || !d3d11_device ||
		(codec_id != KIKI_VIDEO_CODEC_H264 && codec_id != KIKI_VIDEO_CODEC_HEVC) ||
		(config_annexb_bytes && (!config_annexb || config_annexb_bytes < 4)) ||
		config_annexb_bytes > INT_MAX ||
		config_annexb_bytes > SIZE_MAX - AV_INPUT_BUFFER_PADDING_SIZE) {
		set_error(error, error_bytes, "invalid FFmpeg D3D11 session arguments");
		return -1;
	}
	const AVCodec *decoder = hardware_decoder(codec_id);
	if (!decoder) {
		set_error(error, error_bytes, "this FFmpeg build has no D3D11 %s decoder",
			codec_id == KIKI_VIDEO_CODEC_H264 ? "H.264" : "HEVC");
		return -1;
	}
	std::unique_ptr<kiki_video_ff_d3d11_session_t,
		decltype(&kiki_video_ff_d3d11_session_destroy)> session(
		new (std::nothrow) kiki_video_ff_d3d11_session_t(), kiki_video_ff_d3d11_session_destroy);
	if (!session) {
		set_error(error, error_bytes, "out of memory creating FFmpeg D3D11 session");
		return -1;
	}
	auto *device = static_cast<ID3D11Device *>(d3d11_device);
	HRESULT device_result = device->QueryInterface(IID_PPV_ARGS(&session->device_lock));
	if (FAILED(device_result)) {
		set_error(error, error_bytes, "D3D11 multithread interface unavailable (0x%08lx)",
			static_cast<unsigned long>(device_result));
		return -1;
	}
	(void)session->device_lock->SetMultithreadProtected(TRUE);
	if (!session->device_lock->GetMultithreadProtected()) {
		set_error(error, error_bytes, "D3D11 multithread protection could not be enabled");
		return -1;
	}
	session->hardware_device = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_D3D11VA);
	if (!session->hardware_device) {
		set_error(error, error_bytes, "could not allocate FFmpeg D3D11 device context");
		return -1;
	}
	auto *device_context = reinterpret_cast<AVHWDeviceContext *>(session->hardware_device->data);
	auto *hardware = static_cast<AVD3D11VADeviceContext *>(device_context->hwctx);
	/* av_hwdevice_ctx_init fills the immediate/video interfaces; its destructor
	 * releases every interface, including this retained caller-owned device. */
	device->AddRef();
	hardware->device = device;
	hardware->lock = lock_device;
	hardware->unlock = unlock_device;
	hardware->lock_ctx = session->device_lock.Get();
	int result = av_hwdevice_ctx_init(session->hardware_device);
	if (result < 0) {
		set_ffmpeg_error(session.get(), error, error_bytes, "could not initialize FFmpeg D3D11 device", result);
		return -1;
	}
	if (kiki_video_d3d11_converter_create(device, &session->converter, error, error_bytes) < 0)
		return -1;
	session->codec_context = avcodec_alloc_context3(decoder);
	session->packet = av_packet_alloc();
	session->frame = av_frame_alloc();
	if (!session->codec_context || !session->packet || !session->frame) {
		set_error(error, error_bytes, "out of memory allocating FFmpeg D3D11 decoder objects");
		return -1;
	}
	session->codec_context->hw_device_ctx = av_buffer_ref(session->hardware_device);
	if (!session->codec_context->hw_device_ctx) {
		set_error(error, error_bytes, "could not retain FFmpeg D3D11 device context");
		return -1;
	}
	if (config_annexb_bytes) {
		session->codec_context->extradata = static_cast<uint8_t *>(
			av_mallocz(config_annexb_bytes + AV_INPUT_BUFFER_PADDING_SIZE));
		if (!session->codec_context->extradata) {
			set_error(error, error_bytes, "out of memory copying video configuration");
			return -1;
		}
		std::memcpy(session->codec_context->extradata, config_annexb, config_annexb_bytes);
		session->codec_context->extradata_size = static_cast<int>(config_annexb_bytes);
	}
	session->codec_context->opaque = session.get();
	session->codec_context->get_format = require_hardware_format;
	/* Hardware decode bypasses the H.264/HEVC software slice-worker paths.
	 * Avoid creating idle CPU workers or adding a frame-thread pipeline;
	 * this does not limit GPU execution or independent decoder sessions. */
	session->codec_context->thread_count = 1;
	session->codec_context->thread_type = FF_THREAD_SLICE;
	result = avcodec_open2(session->codec_context, decoder, nullptr);
	if (result < 0) {
		set_ffmpeg_error(session.get(), error, error_bytes, "could not open FFmpeg D3D11 decoder", result);
		return -1;
	}
	const char *timing = kiki_diagnostic_getenv("KIKI_VIDEO_TIMING");
	session->report_first_frame = timing && std::strcmp(timing, "1") == 0;
	*out_session = session.release();
	clear_error(error, error_bytes);
	return 0;
}

extern "C" void kiki_video_ff_d3d11_session_destroy(kiki_video_ff_d3d11_session_t *session)
{
	if (!session)
		return;
	/* Codec buffers can retain the hardware context. Release cached input
	 * views and codec buffers while the shared D3D11 lock callback and caller
	 * device are still alive. */
	kiki_video_d3d11_converter_reset_input_cache(session->converter);
	av_frame_free(&session->frame);
	av_packet_free(&session->packet);
	avcodec_free_context(&session->codec_context);
	av_buffer_unref(&session->hardware_device);
	kiki_video_d3d11_converter_destroy(session->converter);
	delete session;
}

extern "C" int kiki_video_ff_d3d11_session_flush(kiki_video_ff_d3d11_session_t *session,
	char *error, size_t error_bytes)
{
	if (!session) {
		set_error(error, error_bytes, "invalid FFmpeg D3D11 flush session");
		return -1;
	}
	kiki_video_d3d11_converter_reset_input_cache(session->converter);
	avcodec_flush_buffers(session->codec_context);
	av_packet_unref(session->packet);
	av_frame_unref(session->frame);
	clear_error(error, error_bytes);
	return 0;
}

extern "C" void kiki_video_ff_d3d11_frame_release(kiki_video_ff_d3d11_frame_t *frame)
{
	if (!frame)
		return;
	if (frame->pooled_surface)
		kiki_video_d3d11_surface_release(frame->pooled_surface);
	else if (frame->texture)
		static_cast<ID3D11Texture2D *>(frame->texture)->Release();
	std::memset(frame, 0, sizeof(*frame));
}

static int export_frame(kiki_video_ff_d3d11_session_t *session,
	uint64_t correlation_ns, kiki_video_ff_d3d11_frame_t *output,
	char *error, size_t error_bytes)
{
	const AVFrame *frame = session->frame;
	const auto *frames_context = frame->hw_frames_ctx
		? reinterpret_cast<const AVHWFramesContext *>(frame->hw_frames_ctx->data) : nullptr;
	const intptr_t array_index = reinterpret_cast<intptr_t>(frame->data[1]);
	if (frame->format != AV_PIX_FMT_D3D11 || !frames_context ||
		frames_context->format != AV_PIX_FMT_D3D11 || frames_context->sw_format != AV_PIX_FMT_NV12 ||
		!frame->data[0] || array_index < 0 || static_cast<uint64_t>(array_index) > UINT32_MAX ||
		frame->width <= 0 || frame->height <= 0 || frame->width > 4096 || frame->height > 2304 ||
		frame->crop_left || frame->crop_top) {
		set_error(error, error_bytes, "FFmpeg D3D11 requires an uncropped-origin NV12 hardware frame");
		return -1;
	}
	kiki_video_d3d11_surface_t *surface = nullptr;
	/* Preserve the observed Windows native presentation for the qualified
	 * HEVC and H.264 reference clips: their missing MFT matrix selects
	 * limited-range BT.601. Use the same GPU converter, including chroma
	 * sampling and rounding. This explicit compatibility policy does not
	 * reinterpret or dispute the stream's color metadata. */
	if (kiki_video_d3d11_convert_nv12_pooled(session->converter, frame->data[0],
		static_cast<uint32_t>(array_index), static_cast<uint32_t>(frame->width),
		static_cast<uint32_t>(frame->height), KIKI_VIDEO_D3D11_MATRIX_BT601,
		KIKI_VIDEO_D3D11_RANGE_LIMITED, &surface, error, error_bytes) < 0)
		return -1;
	output->texture = kiki_video_d3d11_surface_texture(surface);
	output->pooled_surface = surface;
	output->retain_surface = kiki_video_d3d11_surface_retain;
	output->release_surface = kiki_video_d3d11_surface_release;
	output->discard_surface = kiki_video_d3d11_surface_discard;
	output->surface_id = kiki_video_d3d11_surface_id(surface);
	output->width = static_cast<uint32_t>(frame->width);
	output->height = static_cast<uint32_t>(frame->height);
	output->storage_bytes = output->width * output->height * 4u;
	output->timestamp_ns = correlation_ns;
	output->packet_timestamp = frame->pts;
	if (session->report_first_frame) {
		session->report_first_frame = false;
		std::fprintf(stderr, "[video-timing] FFmpeg D3D11 %s hardware frame "
			"size=%ux%u source_matrix=%d source_range=%d presentation=BT601-limited\n",
			avcodec_get_name(session->codec_context->codec_id), output->width, output->height,
			static_cast<int>(frame->colorspace), static_cast<int>(frame->color_range));
	}
	return 0;
}

static int receive_frames(kiki_video_ff_d3d11_session_t *session,
	uint64_t correlation_ns, kiki_video_ff_d3d11_frame_t *frames,
	uint32_t capacity, uint32_t *frame_count, char *error, size_t error_bytes)
{
	for (;;) {
		int result = avcodec_receive_frame(session->codec_context, session->frame);
		if (result == AVERROR(EAGAIN) || result == AVERROR_EOF)
			return 0;
		if (result < 0) {
			set_ffmpeg_error(session, error, error_bytes, "FFmpeg D3D11 receive failed", result);
			return -1;
		}
		if (*frame_count == capacity) {
			av_frame_unref(session->frame);
			set_error(error, error_bytes, "FFmpeg D3D11 output exceeds the caller's frame capacity");
			return -1;
		}
		result = export_frame(session, correlation_ns, &frames[*frame_count], error, error_bytes);
		av_frame_unref(session->frame);
		if (result != 0)
			return -1;
		++*frame_count;
	}
}

static void release_frames(kiki_video_ff_d3d11_frame_t *frames, uint32_t frame_count)
{
	for (uint32_t frame_index = 0; frame_index < frame_count; ++frame_index)
		kiki_video_ff_d3d11_frame_release(&frames[frame_index]);
}

static int output_arguments_valid(kiki_video_ff_d3d11_frame_t *frames,
	uint32_t capacity, uint32_t *out_frame_count)
{
	return frames && out_frame_count && capacity &&
		capacity <= KIKI_VIDEO_FF_D3D11_MAX_OUTPUT_FRAMES &&
		SIZE_MAX / capacity >= sizeof(*frames);
}

extern "C" int kiki_video_ff_d3d11_session_decode(kiki_video_ff_d3d11_session_t *session,
	const uint8_t *annexb, size_t annexb_bytes, uint64_t correlation_ns,
	int64_t pts, int64_t dts, uint32_t av_packet_flags, uint32_t time_base_num, uint32_t time_base_den,
	kiki_video_ff_d3d11_frame_t *frames, uint32_t frame_capacity, uint32_t *out_frame_count,
	char *error, size_t error_bytes)
{
	if (out_frame_count)
		*out_frame_count = 0;
	if (!session || !annexb || !annexb_bytes || annexb_bytes > INT_MAX - AV_INPUT_BUFFER_PADDING_SIZE ||
		!output_arguments_valid(frames, frame_capacity, out_frame_count) ||
		!time_base_num || time_base_num > INT_MAX || !time_base_den || time_base_den > INT_MAX ||
		av_packet_flags > INT_MAX) {
		set_error(error, error_bytes, "invalid FFmpeg D3D11 packet arguments");
		return -1;
	}
	std::memset(frames, 0, static_cast<size_t>(frame_capacity) * sizeof(*frames));
	av_packet_unref(session->packet);
	int result = av_new_packet(session->packet, static_cast<int>(annexb_bytes));
	if (result < 0) {
		set_ffmpeg_error(session, error, error_bytes, "could not allocate FFmpeg D3D11 packet", result);
		return -1;
	}
	/* The caller may revoke its unpadded input immediately after this call. */
	std::memcpy(session->packet->data, annexb, annexb_bytes);
	session->packet->pts = pts;
	session->packet->dts = dts;
	session->packet->flags = static_cast<int>(av_packet_flags);
	session->packet->time_base = {static_cast<int>(time_base_num), static_cast<int>(time_base_den)};
	session->codec_context->pkt_timebase = session->packet->time_base;
	uint32_t frame_count = 0;
	result = avcodec_send_packet(session->codec_context, session->packet);
	if (result == AVERROR(EAGAIN)) {
		if (receive_frames(session, correlation_ns, frames, frame_capacity, &frame_count, error, error_bytes) != 0)
			goto fail;
		result = avcodec_send_packet(session->codec_context, session->packet);
	}
	av_packet_unref(session->packet);
	if (result < 0) {
		set_ffmpeg_error(session, error, error_bytes, "FFmpeg D3D11 send failed", result);
		goto fail;
	}
	if (receive_frames(session, correlation_ns, frames, frame_capacity, &frame_count, error, error_bytes) != 0)
		goto fail;
	*out_frame_count = frame_count;
	clear_error(error, error_bytes);
	return 0;
fail:
	av_packet_unref(session->packet);
	av_frame_unref(session->frame);
	release_frames(frames, frame_count);
	return -1;
}

extern "C" int kiki_video_ff_d3d11_session_drain(kiki_video_ff_d3d11_session_t *session,
	kiki_video_ff_d3d11_frame_t *frames, uint32_t frame_capacity, uint32_t *out_frame_count,
	char *error, size_t error_bytes)
{
	if (out_frame_count)
		*out_frame_count = 0;
	if (!session || !output_arguments_valid(frames, frame_capacity, out_frame_count)) {
		set_error(error, error_bytes, "invalid FFmpeg D3D11 drain arguments");
		return -1;
	}
	std::memset(frames, 0, static_cast<size_t>(frame_capacity) * sizeof(*frames));
	uint32_t frame_count = 0;
	int result = avcodec_send_packet(session->codec_context, nullptr);
	if (result == AVERROR(EAGAIN)) {
		if (receive_frames(session, 0, frames, frame_capacity, &frame_count, error, error_bytes) != 0)
			goto fail;
		result = avcodec_send_packet(session->codec_context, nullptr);
	}
	if (result < 0 && result != AVERROR_EOF) {
		set_ffmpeg_error(session, error, error_bytes, "FFmpeg D3D11 drain send failed", result);
		goto fail;
	}
	if (receive_frames(session, 0, frames, frame_capacity, &frame_count, error, error_bytes) != 0)
		goto fail;
	(void)kiki_video_ff_d3d11_session_flush(session, nullptr, 0);
	*out_frame_count = frame_count;
	clear_error(error, error_bytes);
	return 0;
fail:
	(void)kiki_video_ff_d3d11_session_flush(session, nullptr, 0);
	release_frames(frames, frame_count);
	return -1;
}
