#include "video/kiki_video_ff.h"
#include "host/diagnostic_env.h"
#include "video/kiki_video_protocol.h"
#include "video/kiki_video_pixels.h"
#include "video/kiki_video_rgba.h"

#include <libavcodec/avcodec.h>
#include <libavcodec/version.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>
#include <libswscale/swscale.h>

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KIKI_FF_MAX_DIMENSION 4096

struct kiki_video_ff_session {
	AVCodecContext *codec_context;
	AVPacket *packet;
	AVFrame *frame;
	AVFrame *conversion_frame;
	struct SwsContext *conversion;
	int sws_configured;
	int sws_width;
	int sws_height;
	int sws_format;
	int sws_matrix;
	int sws_full_range;
	int report_color_on_next_frame;
};

static void set_error(char *error, size_t error_bytes,
	const char *format, ...)
{
	if (error && error_bytes) {
		va_list arguments;
		va_start(arguments, format);
		(void)vsnprintf(error, error_bytes, format, arguments);
		va_end(arguments);
		error[error_bytes - 1] = '\0';
	}
}

static void set_ffmpeg_error(char *error, size_t error_bytes,
	const char *operation, int result)
{
	char detail[AV_ERROR_MAX_STRING_SIZE];
	if (av_strerror(result, detail, sizeof(detail)) != 0) {
		(void)snprintf(detail, sizeof(detail), "error %d", result);
	}
	set_error(error, error_bytes, "%s (%s)", operation, detail);
}

static void clear_error(char *error, size_t error_bytes)
{
	if (error && error_bytes) {
		error[0] = '\0';
	}
}

static enum AVCodecID codec_from_wire_id(uint32_t codec_id)
{
	switch (codec_id) {
	case KIKI_VIDEO_CODEC_H264:
		return AV_CODEC_ID_H264;
	case KIKI_VIDEO_CODEC_HEVC:
		return AV_CODEC_ID_HEVC;
	default:
		return AV_CODEC_ID_NONE;
	}
}

int kiki_video_ff_load(char *error, size_t error_bytes)
{
	/* The build links the pinned static libraries and their matching headers.
	 * This retained entry point checks that contract; it loads no DLLs. */
	if ((avcodec_version() >> 16) != LIBAVCODEC_VERSION_MAJOR) {
		set_error(error, error_bytes,
			"FFmpeg library and header versions do not match");
		return -1;
	}
	clear_error(error, error_bytes);
	return 0;
}

int kiki_video_ff_probe_decoder(uint32_t codec_id)
{
	enum AVCodecID codec = codec_from_wire_id(codec_id);
	return codec != AV_CODEC_ID_NONE && avcodec_find_decoder(codec) != NULL;
}

int kiki_video_ff_session_create(uint32_t codec_id,
	const uint8_t *config_annexb, size_t config_annexb_bytes,
	kiki_video_ff_session_t **out_session, char *error, size_t error_bytes)
{
	enum AVCodecID codec = codec_from_wire_id(codec_id);
	const AVCodec *decoder;
	kiki_video_ff_session_t *session;
	int result;

	if (out_session) {
		*out_session = NULL;
	}
	/* Empty extradata is valid: an Annex B stream may carry its parameter
	 * sets in-band. FFmpeg owns a padded copy when configuration is present. */
	if (!out_session || codec == AV_CODEC_ID_NONE ||
		(config_annexb_bytes && (!config_annexb || config_annexb_bytes < 4)) ||
		config_annexb_bytes > INT_MAX ||
		config_annexb_bytes > SIZE_MAX - AV_INPUT_BUFFER_PADDING_SIZE) {
		set_error(error, error_bytes, "invalid FFmpeg session arguments");
		return -1;
	}
	if (kiki_video_ff_load(error, error_bytes) != 0) {
		return -1;
	}
	decoder = avcodec_find_decoder(codec);
	if (!decoder) {
		set_error(error, error_bytes, "FFmpeg has no decoder for codec %u",
			codec_id);
		return -1;
	}
	session = (kiki_video_ff_session_t *)calloc(1, sizeof(*session));
	if (!session) {
		set_error(error, error_bytes, "out of memory creating FFmpeg session");
		return -1;
	}
	const char *timing = kiki_diagnostic_getenv("KIKI_VIDEO_TIMING");
	session->report_color_on_next_frame = timing && strcmp(timing, "1") == 0;
	session->codec_context = avcodec_alloc_context3(decoder);
	session->packet = av_packet_alloc();
	session->frame = av_frame_alloc();
	if (!session->codec_context || !session->packet || !session->frame) {
		set_error(error, error_bytes,
			"out of memory allocating FFmpeg decoder objects");
		goto fail;
	}
	if (config_annexb_bytes) {
		session->codec_context->extradata = (uint8_t *)av_mallocz(
			config_annexb_bytes + AV_INPUT_BUFFER_PADDING_SIZE);
		if (!session->codec_context->extradata) {
			set_error(error, error_bytes,
				"out of memory copying FFmpeg configuration");
			goto fail;
		}
		memcpy(session->codec_context->extradata, config_annexb,
			config_annexb_bytes);
		session->codec_context->extradata_size = (int)config_annexb_bytes;
	}
	/* Frame threading waits for future packets before presenting a complete
	 * frame. Keep workers automatic, but parallelize within each frame so a
	 * ready frame does not wait for the next clip's input. */
	session->codec_context->thread_count = 0;
	session->codec_context->thread_type = FF_THREAD_SLICE;
	result = avcodec_open2(session->codec_context, decoder, NULL);
	if (result < 0) {
		set_ffmpeg_error(error, error_bytes, "could not open FFmpeg decoder",
			result);
		goto fail;
	}
	*out_session = session;
	clear_error(error, error_bytes);
	return 0;

fail:
	kiki_video_ff_session_destroy(session);
	return -1;
}

void kiki_video_ff_session_destroy(kiki_video_ff_session_t *session)
{
	if (!session) {
		return;
	}
	sws_freeContext(session->conversion);
	av_frame_free(&session->frame);
	av_frame_free(&session->conversion_frame);
	av_packet_free(&session->packet);
	avcodec_free_context(&session->codec_context);
	free(session);
}

void kiki_video_ff_session_flush(kiki_video_ff_session_t *session)
{
	if (!session) {
		return;
	}
	avcodec_flush_buffers(session->codec_context);
	av_packet_unref(session->packet);
	av_frame_unref(session->frame);
}

void kiki_video_ff_frame_release(kiki_video_ff_frame_t *frame)
{
	if (frame) {
		free(frame->rgba);
		memset(frame, 0, sizeof(*frame));
	}
}

static int frame_color_matrix(const AVFrame *frame)
{
	switch (frame->colorspace) {
	case AVCOL_SPC_BT709:
		return SWS_CS_ITU709;
	case AVCOL_SPC_FCC:
		return SWS_CS_FCC;
	case AVCOL_SPC_SMPTE240M:
		return SWS_CS_SMPTE240M;
	case AVCOL_SPC_BT2020_NCL:
		return SWS_CS_BT2020;
	default:
		return SWS_CS_DEFAULT;
	}
}

static int export_frame(kiki_video_ff_session_t *session,
	const AVFrame *frame, uint64_t submitted_timestamp,
	kiki_video_ff_frame_t *output, char *error, size_t error_bytes)
{
	const int *coefficients;
	size_t rgba_bytes;
	uint8_t *rgba;
	int result;

	memset(output, 0, sizeof(*output));
	/* Keep the existing packet-backend frame-store dimensions. The decoder
	 * applies its supported cropping before returning the display frame. */
	if (frame->width <= 0 || frame->height <= 0 ||
		frame->width > KIKI_FF_MAX_DIMENSION ||
		frame->height > KIKI_FF_MAX_DIMENSION || !frame->data[0]) {
		set_error(error, error_bytes, "FFmpeg returned an unusable frame");
		return -1;
	}
	if (session->report_color_on_next_frame) {
		session->report_color_on_next_frame = 0;
		fprintf(stderr, "[video-timing] FFmpeg first-frame color "
			"codec=%s matrix=%d range=%d chroma_location=%d pixel_format=%d\n",
			avcodec_get_name(session->codec_context->codec_id),
			(int)frame->colorspace, (int)frame->color_range,
			(int)frame->chroma_location, (int)frame->format);
	}
	/* Match the established OpenH264 presentation contract for 8-bit H.264.
	 * Its limited-range BT.601 rounding and chroma sampling are intentional
	 * compatibility here, including streams with different color metadata.
	 * A color-policy correction must change both paths with separate tests. */
	if (session->codec_context->codec_id == AV_CODEC_ID_H264 &&
		(frame->format == AV_PIX_FMT_YUV420P || frame->format == AV_PIX_FMT_YUVJ420P)) {
		rgba_bytes = (size_t)frame->width * (size_t)frame->height * 4u;
		rgba = (uint8_t *)malloc(rgba_bytes);
		if (!rgba) {
			set_error(error, error_bytes, "out of memory converting a frame");
			return -1;
		}
		if (kiki_video_convert_i420_to_rgba((const uint8_t *const *)frame->data,
			frame->linesize, (uint32_t)frame->width, (uint32_t)frame->height,
			rgba, rgba_bytes) != 0) {
			free(rgba);
			set_error(error, error_bytes, "FFmpeg returned unusable H.264 planes");
			return -1;
		}
		goto converted;
	}
	{
		int matrix = frame_color_matrix(frame);
		int full_range = frame->color_range == AVCOL_RANGE_JPEG ? 1 : 0;
		if (!session->conversion || !session->sws_configured ||
			session->sws_width != frame->width ||
			session->sws_height != frame->height ||
			session->sws_format != frame->format ||
			session->sws_matrix != matrix ||
			session->sws_full_range != full_range) {
			session->sws_configured = 0;
			session->conversion = sws_getCachedContext(session->conversion,
				frame->width, frame->height, (enum AVPixelFormat)frame->format,
				frame->width, frame->height, AV_PIX_FMT_RGBA, SWS_BILINEAR,
				NULL, NULL, NULL);
			if (!session->conversion) {
				set_error(error, error_bytes,
					"no RGBA conversion for FFmpeg pixel format %d", frame->format);
				return -1;
			}
			/* Reconfigure matrix and range whenever dimensions, pixel format,
			 * or source color metadata change. */
			coefficients = sws_getCoefficients(matrix);
			result = sws_setColorspaceDetails(session->conversion, coefficients,
				full_range, coefficients, 1,
				0, 1 << 16, 1 << 16);
			if (result < 0) {
				set_ffmpeg_error(error, error_bytes,
					"could not configure FFmpeg frame colors", result);
				return -1;
			}
			session->sws_width = frame->width;
			session->sws_height = frame->height;
			session->sws_format = frame->format;
			session->sws_matrix = matrix;
			session->sws_full_range = full_range;
			session->sws_configured = 1;
		}
	}
	rgba_bytes = (size_t)frame->width * (size_t)frame->height * 4u;
	rgba = (uint8_t *)malloc(rgba_bytes);
	if (!rgba) {
		set_error(error, error_bytes, "out of memory converting a frame");
		return -1;
	}
	result = kiki_video_scale_rgba(session->conversion, frame,
		&session->conversion_frame, rgba, rgba_bytes);
	if (result != 0) {
		free(rgba);
		set_error(error, error_bytes, "FFmpeg RGBA conversion failed (%d)",
			result);
		return -1;
	}
converted:
	output->rgba = rgba;
	output->rgba_bytes = (uint32_t)rgba_bytes;
	output->width = (uint32_t)frame->width;
	output->height = (uint32_t)frame->height;
	output->timestamp_ns = submitted_timestamp;
	/* Preserve packet units for the manager's reorder-aware token lookup. */
	output->packet_timestamp = frame->pts;
	return 0;
}

static int receive_frames(kiki_video_ff_session_t *session,
	uint64_t submitted_timestamp, kiki_video_ff_frame_t *frames,
	uint32_t frame_capacity, uint32_t *frame_count,
	char *error, size_t error_bytes)
{
	for (;;) {
		int result = avcodec_receive_frame(session->codec_context,
			session->frame);
		if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
			return 0;
		}
		if (result < 0) {
			set_ffmpeg_error(error, error_bytes,
				"FFmpeg video receive failed", result);
			return -1;
		}
		if (*frame_count == frame_capacity) {
			av_frame_unref(session->frame);
			set_error(error, error_bytes,
				"FFmpeg produced too many frames for the output buffer");
			return -1;
		}
		result = export_frame(session, session->frame, submitted_timestamp,
			&frames[*frame_count], error, error_bytes);
		av_frame_unref(session->frame);
		if (result != 0) {
			return -1;
		}
		++*frame_count;
	}
}

static void release_output_frames(kiki_video_ff_frame_t *frames,
	uint32_t frame_count)
{
	for (uint32_t frame_index = 0; frame_index < frame_count; ++frame_index) {
		kiki_video_ff_frame_release(&frames[frame_index]);
	}
}

static int output_arguments_valid(kiki_video_ff_frame_t *frames,
	uint32_t frame_capacity, uint32_t *out_frame_count)
{
	return frames && out_frame_count && frame_capacity != 0 &&
		SIZE_MAX / frame_capacity >= sizeof(*frames);
}

int kiki_video_ff_session_decode(kiki_video_ff_session_t *session,
	const uint8_t *annexb, size_t annexb_bytes, uint64_t correlation_ns,
	int64_t pts, int64_t dts, uint32_t av_packet_flags,
	uint32_t time_base_num, uint32_t time_base_den,
	kiki_video_ff_frame_t *frames, uint32_t frame_capacity,
	uint32_t *out_frame_count, char *error, size_t error_bytes)
{
	uint32_t frame_count = 0;
	int result;

	if (out_frame_count) {
		*out_frame_count = 0;
	}
	if (!session || !annexb || annexb_bytes == 0 ||
		annexb_bytes > INT_MAX - AV_INPUT_BUFFER_PADDING_SIZE ||
		!output_arguments_valid(frames, frame_capacity, out_frame_count) ||
		time_base_num == 0 || time_base_num > INT_MAX ||
		time_base_den == 0 || time_base_den > INT_MAX ||
		av_packet_flags > INT_MAX) {
		set_error(error, error_bytes, "invalid FFmpeg decode arguments");
		return -1;
	}
	memset(frames, 0, (size_t)frame_capacity * sizeof(*frames));
	/* The caller may release or reuse its bytes as soon as this call returns.
	 * av_new_packet supplies reference-counted storage with zero padding for
	 * FFmpeg's bitstream readers and asynchronous decoder workers. */
	av_packet_unref(session->packet);
	result = av_new_packet(session->packet, (int)annexb_bytes);
	if (result < 0) {
		set_ffmpeg_error(error, error_bytes,
			"could not allocate FFmpeg input packet", result);
		return -1;
	}
	memcpy(session->packet->data, annexb, annexb_bytes);
	session->packet->pts = pts;
	session->packet->dts = dts;
	session->packet->flags = (int)av_packet_flags;
	session->packet->time_base = (AVRational) {
		(int)time_base_num, (int)time_base_den
	};
	session->codec_context->pkt_timebase = session->packet->time_base;
	result = avcodec_send_packet(session->codec_context, session->packet);
	if (result == AVERROR(EAGAIN)) {
		if (receive_frames(session, correlation_ns, frames, frame_capacity,
			&frame_count, error, error_bytes) != 0) {
			goto fail;
		}
		result = avcodec_send_packet(session->codec_context, session->packet);
	}
	av_packet_unref(session->packet);
	if (result < 0) {
		set_ffmpeg_error(error, error_bytes, "FFmpeg video send failed",
			result);
		goto fail;
	}
	if (receive_frames(session, correlation_ns, frames, frame_capacity,
		&frame_count, error, error_bytes) != 0) {
		goto fail;
	}
	*out_frame_count = frame_count;
	clear_error(error, error_bytes);
	return 0;

fail:
	av_packet_unref(session->packet);
	av_frame_unref(session->frame);
	release_output_frames(frames, frame_count);
	return -1;
}

int kiki_video_ff_session_drain(kiki_video_ff_session_t *session,
	kiki_video_ff_frame_t *frames, uint32_t frame_capacity,
	uint32_t *out_frame_count, char *error, size_t error_bytes)
{
	uint32_t frame_count = 0;
	int result;

	if (out_frame_count) {
		*out_frame_count = 0;
	}
	if (!session ||
		!output_arguments_valid(frames, frame_capacity, out_frame_count)) {
		set_error(error, error_bytes, "invalid FFmpeg drain arguments");
		return -1;
	}
	memset(frames, 0, (size_t)frame_capacity * sizeof(*frames));
	result = avcodec_send_packet(session->codec_context, NULL);
	if (result == AVERROR(EAGAIN)) {
		if (receive_frames(session, 0, frames, frame_capacity,
			&frame_count, error, error_bytes) != 0) {
			goto fail;
		}
		result = avcodec_send_packet(session->codec_context, NULL);
	}
	if (result < 0 && result != AVERROR_EOF) {
		set_ffmpeg_error(error, error_bytes, "FFmpeg video drain send failed",
			result);
		goto fail;
	}
	if (receive_frames(session, 0, frames, frame_capacity,
		&frame_count, error, error_bytes) != 0) {
		goto fail;
	}
	/* Keep the session reusable for the next clip, including repeated empty
	 * drains. Returned RGBA buffers no longer depend on decoder storage. */
	kiki_video_ff_session_flush(session);
	*out_frame_count = frame_count;
	clear_error(error, error_bytes);
	return 0;

fail:
	kiki_video_ff_session_flush(session);
	release_output_frames(frames, frame_count);
	return -1;
}
