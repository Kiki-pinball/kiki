#include "video/kiki_video_vt.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreMedia/CoreMedia.h>
#include <CoreVideo/CoreVideo.h>
#include <IOSurface/IOSurface.h>
#include <VideoToolbox/VideoToolbox.h>

#define KIKI_VIDEO_VT_MAX_PARAMETER_SETS 3
/* Bad data is recoverable: the decoder resynchronises at the next keyframe.
 * Only give up on the session if it never recovers. */
#define KIKI_VIDEO_VT_MAX_CONSECUTIVE_BAD_DATA 120

struct kiki_video_vt_context {
	int reserved;
};

typedef struct kiki_video_vt_output {
	CVPixelBufferRef pixel_buffer;
	uint64_t timestamp_ns;
} kiki_video_vt_output_t;

struct kiki_video_vt_session {
	VTDecompressionSessionRef session;
	CMVideoFormatDescriptionRef format;
	uint32_t capacity;
	uint32_t count;
	kiki_video_vt_output_t outputs[KIKI_VIDEO_VT_MAX_OUTPUT_FRAMES];
	OSStatus callback_status;
	uint32_t consecutive_bad_data;
	uint32_t codec_id;
};

static void discard_pending_outputs(kiki_video_vt_session_t *session)
{
	uint32_t index;

	for (index = 0; index < session->count; ++index) {
		if (session->outputs[index].pixel_buffer) {
			CVBufferRelease(session->outputs[index].pixel_buffer);
			session->outputs[index].pixel_buffer = NULL;
		}
	}
	session->count = 0;
}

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

/* Annex-B start codes are 3 or 4 bytes. Returns the payload span that follows
 * the code at offset, or 0 when no further NAL unit exists. */
static int next_annexb_nal(const uint8_t *data, size_t data_bytes,
	size_t offset, size_t *out_start, size_t *out_end)
{
	size_t cursor = offset;
	size_t start;

	while (cursor + 3 <= data_bytes) {
		if (data[cursor] == 0 && data[cursor + 1] == 0) {
			if (data[cursor + 2] == 1) {
				start = cursor + 3;
				break;
			}
			if (cursor + 4 <= data_bytes && data[cursor + 2] == 0 &&
				data[cursor + 3] == 1) {
				start = cursor + 4;
				break;
			}
		}
		++cursor;
	}
	if (cursor + 3 > data_bytes) {
		return 0;
	}
	cursor = start;
	while (cursor + 3 <= data_bytes) {
		if (data[cursor] == 0 && data[cursor + 1] == 0 &&
			(data[cursor + 2] == 1 ||
				(cursor + 4 <= data_bytes && data[cursor + 2] == 0 &&
					data[cursor + 3] == 1))) {
			break;
		}
		++cursor;
	}
	if (cursor + 3 > data_bytes) {
		cursor = data_bytes;
	}
	*out_start = start;
	*out_end = cursor;
	return start < cursor;
}

/* VideoToolbox wants AVCC: 4-byte big-endian lengths instead of start codes. */
static uint8_t *annexb_to_avcc(const uint8_t *annexb, size_t annexb_bytes,
	size_t *out_bytes)
{
	uint8_t *avcc;
	size_t offset = 0;
	size_t start = 0;
	size_t end = 0;
	size_t written = 0;
	size_t required = 0;

	while (next_annexb_nal(annexb, annexb_bytes, offset, &start, &end)) {
		required += 4 + (end - start);
		offset = end;
	}
	if (required == 0) {
		return NULL;
	}
	avcc = (uint8_t *)malloc(required);
	if (!avcc) {
		return NULL;
	}
	offset = 0;
	while (next_annexb_nal(annexb, annexb_bytes, offset, &start, &end)) {
		size_t length = end - start;

		avcc[written] = (uint8_t)((length >> 24) & 0xff);
		avcc[written + 1] = (uint8_t)((length >> 16) & 0xff);
		avcc[written + 2] = (uint8_t)((length >> 8) & 0xff);
		avcc[written + 3] = (uint8_t)(length & 0xff);
		memcpy(avcc + written + 4, annexb + start, length);
		written += 4 + length;
		offset = end;
	}
	*out_bytes = written;
	return avcc;
}

static CMVideoFormatDescriptionRef create_format_description(
	uint32_t codec_id, const uint8_t *config_annexb,
	size_t config_annexb_bytes,
	char *error, size_t error_bytes)
{
	const uint8_t *parameter_sets[KIKI_VIDEO_VT_MAX_PARAMETER_SETS];
	size_t parameter_set_sizes[KIKI_VIDEO_VT_MAX_PARAMETER_SETS];
	CMVideoFormatDescriptionRef format = NULL;
	size_t parameter_set_count = 0;
	size_t offset = 0;
	size_t start = 0;
	size_t end = 0;
	OSStatus status;

	const size_t required_sets =
		codec_id == KIKI_VIDEO_CODEC_HEVC ? 3u : 2u;
	while (parameter_set_count < required_sets &&
		next_annexb_nal(config_annexb, config_annexb_bytes, offset,
			&start, &end)) {
		uint8_t nal_type = codec_id == KIKI_VIDEO_CODEC_HEVC
			? (uint8_t)((config_annexb[start] >> 1) & 0x3f)
			: (uint8_t)(config_annexb[start] & 0x1f);

		offset = end;
		const uint8_t expected_type = codec_id == KIKI_VIDEO_CODEC_HEVC
			? (uint8_t)(32u + parameter_set_count)
			: (uint8_t)(7u + parameter_set_count);
		if (nal_type == expected_type) {
			parameter_sets[parameter_set_count] = config_annexb + start;
			parameter_set_sizes[parameter_set_count] = end - start;
			++parameter_set_count;
		}
	}
	if (parameter_set_count != required_sets) {
		set_error(error, error_bytes,
			"stream configuration is missing %s parameter sets",
			codec_id == KIKI_VIDEO_CODEC_HEVC
				? "VPS/SPS/PPS" : "SPS/PPS");
		return NULL;
	}
	if (codec_id == KIKI_VIDEO_CODEC_HEVC) {
		status = CMVideoFormatDescriptionCreateFromHEVCParameterSets(
			kCFAllocatorDefault, parameter_set_count, parameter_sets,
			parameter_set_sizes, 4, NULL, &format);
	} else {
		status = CMVideoFormatDescriptionCreateFromH264ParameterSets(
			kCFAllocatorDefault, parameter_set_count, parameter_sets,
			parameter_set_sizes, 4, &format);
	}
	if (status != noErr) {
		set_error(error, error_bytes,
			"CMVideoFormatDescriptionCreateFrom%sParameterSets failed (%d)",
			codec_id == KIKI_VIDEO_CODEC_HEVC ? "HEVC" : "H264",
			(int)status);
		return NULL;
	}
	return format;
}

static void decompression_output(void *decompression_output_ref_con,
	void *source_frame_ref_con, OSStatus status, VTDecodeInfoFlags info_flags,
	CVImageBufferRef image_buffer, CMTime presentation_time_stamp,
	CMTime presentation_duration)
{
	kiki_video_vt_session_t *session =
		(kiki_video_vt_session_t *)decompression_output_ref_con;
	uint64_t timestamp_ns = (uint64_t)(uintptr_t)source_frame_ref_con;

	(void)info_flags;
	(void)presentation_time_stamp;
	(void)presentation_duration;
	if (!session) {
		return;
	}
	if (status != noErr || !image_buffer) {
		if (status != noErr) {
			session->callback_status = status;
		}
		return;
	}
	if (session->count >= KIKI_VIDEO_VT_MAX_OUTPUT_FRAMES ||
		session->count >= session->capacity) {
		return;
	}
	session->outputs[session->count].pixel_buffer =
		(CVPixelBufferRef)CVBufferRetain(image_buffer);
	session->outputs[session->count].timestamp_ns = timestamp_ns;
	++session->count;
}

int kiki_video_vt_context_create(kiki_video_vt_context_t **out_context,
	char *error, size_t error_bytes)
{
	kiki_video_vt_context_t *context;

	if (!out_context) {
		set_error(error, error_bytes, "invalid VideoToolbox context arguments");
		return -1;
	}
	*out_context = NULL;
	context = (kiki_video_vt_context_t *)calloc(1, sizeof(*context));
	if (!context) {
		set_error(error, error_bytes,
			"out of memory creating VideoToolbox context");
		return -1;
	}
	*out_context = context;
	return 0;
}

void kiki_video_vt_context_destroy(kiki_video_vt_context_t *context)
{
	free(context);
}

int kiki_video_vt_session_create(kiki_video_vt_context_t *context,
	uint32_t codec_id, const uint8_t *config_annexb,
	size_t config_annexb_bytes,
	uint32_t retained_frame_capacity, kiki_video_vt_session_t **out_session,
	char *error, size_t error_bytes)
{
	kiki_video_vt_session_t *session;
	VTDecompressionOutputCallbackRecord callback;
	CFMutableDictionaryRef decoder_specification;
	CFMutableDictionaryRef attributes;
	CFMutableDictionaryRef io_surface_properties;
	CFNumberRef pixel_format;
	SInt32 format_value = kCVPixelFormatType_32BGRA;
	OSStatus status;

	if (!context || !config_annexb || config_annexb_bytes == 0 ||
		!out_session || (codec_id != KIKI_VIDEO_CODEC_H264 &&
			codec_id != KIKI_VIDEO_CODEC_HEVC)) {
		set_error(error, error_bytes, "invalid VideoToolbox session arguments");
		return -1;
	}
	*out_session = NULL;
	session = (kiki_video_vt_session_t *)calloc(1, sizeof(*session));
	if (!session) {
		set_error(error, error_bytes,
			"out of memory creating VideoToolbox session");
		return -1;
	}
	session->codec_id = codec_id;
	session->capacity = retained_frame_capacity
		? retained_frame_capacity : KIKI_VIDEO_VT_MAX_OUTPUT_FRAMES;
	session->format = create_format_description(codec_id, config_annexb,
		config_annexb_bytes, error, error_bytes);
	if (!session->format) {
		free(session);
		return -1;
	}
	decoder_specification = CFDictionaryCreateMutable(kCFAllocatorDefault, 1,
		&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	attributes = CFDictionaryCreateMutable(kCFAllocatorDefault, 2,
		&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	io_surface_properties = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
		&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	pixel_format = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type,
		&format_value);
	if (!decoder_specification || !attributes || !io_surface_properties ||
		!pixel_format) {
		if (decoder_specification) {
			CFRelease(decoder_specification);
		}
		if (attributes) {
			CFRelease(attributes);
		}
		if (io_surface_properties) {
			CFRelease(io_surface_properties);
		}
		if (pixel_format) {
			CFRelease(pixel_format);
		}
		CFRelease(session->format);
		free(session);
		set_error(error, error_bytes,
			"out of memory creating VideoToolbox buffer attributes");
		return -1;
	}
	/* An empty IOSurface dictionary still forces IOSurface-backed output,
	 * which is what the renderer imports through ANGLE. */
	CFDictionarySetValue(attributes, kCVPixelBufferIOSurfacePropertiesKey,
		io_surface_properties);
	CFDictionarySetValue(attributes, kCVPixelBufferPixelFormatTypeKey,
		pixel_format);
	/* This backend is reported as hardware accelerated. If VideoToolbox cannot
	 * allocate a hardware decoder, let the manager fall back to OpenH264. */
	CFDictionarySetValue(decoder_specification,
		kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder,
		kCFBooleanTrue);

	callback.decompressionOutputCallback = decompression_output;
	callback.decompressionOutputRefCon = session;
	status = VTDecompressionSessionCreate(kCFAllocatorDefault, session->format,
		decoder_specification, attributes, &callback, &session->session);
	CFRelease(decoder_specification);
	CFRelease(io_surface_properties);
	CFRelease(pixel_format);
	CFRelease(attributes);
	if (status != noErr) {
		set_error(error, error_bytes,
			"VTDecompressionSessionCreate failed (%d)", (int)status);
		CFRelease(session->format);
		free(session);
		return -1;
	}
	*out_session = session;
	return 0;
}

void kiki_video_vt_session_destroy(kiki_video_vt_session_t *session)
{
	uint32_t index;

	if (!session) {
		return;
	}
	if (session->session) {
		VTDecompressionSessionWaitForAsynchronousFrames(session->session);
		VTDecompressionSessionInvalidate(session->session);
		CFRelease(session->session);
	}
	for (index = 0; index < session->count; ++index) {
		if (session->outputs[index].pixel_buffer) {
			CVBufferRelease(session->outputs[index].pixel_buffer);
		}
	}
	if (session->format) {
		CFRelease(session->format);
	}
	free(session);
}

int kiki_video_vt_session_decode(kiki_video_vt_session_t *session,
	const uint8_t *annexb, size_t annexb_bytes, uint64_t timestamp_ns,
	kiki_video_vt_frame_t *frames, uint32_t frame_capacity,
	uint32_t *out_frame_count, char *error, size_t error_bytes)
{
	CMBlockBufferRef block_buffer = NULL;
	CMSampleBufferRef sample_buffer = NULL;
	CMSampleTimingInfo timing;
	uint8_t *avcc = NULL;
	size_t avcc_bytes = 0;
	size_t sample_size;
	uint32_t index;
	uint32_t produced;
	OSStatus status;

	if (!session || !annexb || annexb_bytes == 0 || !frames ||
		frame_capacity == 0 || !out_frame_count) {
		set_error(error, error_bytes, "invalid VideoToolbox decode arguments");
		return -1;
	}
	*out_frame_count = 0;
	discard_pending_outputs(session);
	session->callback_status = noErr;

	avcc = annexb_to_avcc(annexb, annexb_bytes, &avcc_bytes);
	if (!avcc || avcc_bytes == 0) {
		free(avcc);
		set_error(error, error_bytes,
			"could not convert Annex-B packet to AVCC");
		return -1;
	}
	status = CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, avcc,
		avcc_bytes, kCFAllocatorNull, NULL, 0, avcc_bytes, 0, &block_buffer);
	if (status != noErr) {
		free(avcc);
		set_error(error, error_bytes,
			"CMBlockBufferCreateWithMemoryBlock failed (%d)", (int)status);
		return -1;
	}
	timing.duration = kCMTimeInvalid;
	timing.presentationTimeStamp =
		CMTimeMake((int64_t)(timestamp_ns / 1000), 1000000);
	timing.decodeTimeStamp = kCMTimeInvalid;
	sample_size = avcc_bytes;
	status = CMSampleBufferCreateReady(kCFAllocatorDefault, block_buffer,
		session->format, 1, 1, &timing, 1, &sample_size, &sample_buffer);
	if (status != noErr) {
		CFRelease(block_buffer);
		free(avcc);
		set_error(error, error_bytes,
			"CMSampleBufferCreateReady failed (%d)", (int)status);
		return -1;
	}
	status = VTDecompressionSessionDecodeFrame(session->session, sample_buffer,
		kVTDecodeFrame_EnableAsynchronousDecompression,
		(void *)(uintptr_t)timestamp_ns, NULL);
	if (status == noErr) {
		status = VTDecompressionSessionWaitForAsynchronousFrames(
			session->session);
	}
	CFRelease(sample_buffer);
	CFRelease(block_buffer);
	free(avcc);
	if (status == noErr) {
		status = session->callback_status;
	}
	if (status != noErr) {
		/* A malformed or non-keyframe-leading packet is transient: drop it and
		 * let the decoder pick up at the next keyframe rather than tearing the
		 * hardware session down for the whole stream. */
		if (status == kVTVideoDecoderBadDataErr &&
			++session->consecutive_bad_data <=
				KIKI_VIDEO_VT_MAX_CONSECUTIVE_BAD_DATA) {
			discard_pending_outputs(session);
			return 0;
		}
		discard_pending_outputs(session);
		set_error(error, error_bytes, "VideoToolbox decode failed (%d)",
			(int)status);
		return -1;
	}
	session->consecutive_bad_data = 0;

	produced = session->count;
	if (produced > frame_capacity) {
		produced = frame_capacity;
	}
	for (index = 0; index < session->count; ++index) {
		CVPixelBufferRef pixel_buffer = session->outputs[index].pixel_buffer;
		IOSurfaceRef surface;

		if (index >= produced) {
			CVBufferRelease(pixel_buffer);
			session->outputs[index].pixel_buffer = NULL;
			continue;
		}
		surface = CVPixelBufferGetIOSurface(pixel_buffer);
		if (!surface) {
			CVBufferRelease(pixel_buffer);
			session->outputs[index].pixel_buffer = NULL;
			set_error(error, error_bytes,
				"VideoToolbox returned a frame without an IOSurface");
			for (produced = 0; produced < index; ++produced) {
				kiki_video_vt_frame_release(&frames[produced]);
			}
			discard_pending_outputs(session);
			return -1;
		}
		memset(&frames[index], 0, sizeof(frames[index]));
		frames[index].iosurface.surface = surface;
		frames[index].iosurface.width =
			(uint32_t)CVPixelBufferGetWidth(pixel_buffer);
		frames[index].iosurface.height =
			(uint32_t)CVPixelBufferGetHeight(pixel_buffer);
		frames[index].storage_bytes =
			(uint32_t)(CVPixelBufferGetBytesPerRow(pixel_buffer) *
				CVPixelBufferGetHeight(pixel_buffer));
		frames[index].timestamp_ns = session->outputs[index].timestamp_ns;
		frames[index].retained_surface = pixel_buffer;
		session->outputs[index].pixel_buffer = NULL;
	}
	session->count = 0;
	*out_frame_count = produced;
	return 0;
}

int kiki_video_vt_session_drain(kiki_video_vt_session_t *session,
	kiki_video_vt_frame_t *frames, uint32_t frame_capacity,
	uint32_t *out_frame_count, char *error, size_t error_bytes)
{
	uint32_t index;
	uint32_t produced;
	OSStatus status;

	if (!session || !frames || frame_capacity == 0 || !out_frame_count) {
		set_error(error, error_bytes, "invalid VideoToolbox drain arguments");
		return -1;
	}
	*out_frame_count = 0;
	session->callback_status = noErr;
	status = VTDecompressionSessionFinishDelayedFrames(session->session);
	if (status == noErr)
		status = VTDecompressionSessionWaitForAsynchronousFrames(
			session->session);
	if (status == noErr)
		status = session->callback_status;
	if (status != noErr) {
		discard_pending_outputs(session);
		set_error(error, error_bytes,
			"VideoToolbox drain failed (%d)", (int)status);
		return -1;
	}
	produced = session->count;
	if (produced > frame_capacity)
		produced = frame_capacity;
	for (index = 0; index < session->count; ++index) {
		CVPixelBufferRef pixel_buffer = session->outputs[index].pixel_buffer;
		IOSurfaceRef surface;
		if (index >= produced) {
			CVBufferRelease(pixel_buffer);
			session->outputs[index].pixel_buffer = NULL;
			continue;
		}
		surface = CVPixelBufferGetIOSurface(pixel_buffer);
		if (!surface) {
			CVBufferRelease(pixel_buffer);
			session->outputs[index].pixel_buffer = NULL;
			set_error(error, error_bytes,
				"VideoToolbox drain returned a frame without an IOSurface");
			for (uint32_t released = 0; released < index; ++released)
				kiki_video_vt_frame_release(&frames[released]);
			discard_pending_outputs(session);
			return -1;
		}
		memset(&frames[index], 0, sizeof(frames[index]));
		frames[index].iosurface.surface = surface;
		frames[index].iosurface.width =
			(uint32_t)CVPixelBufferGetWidth(pixel_buffer);
		frames[index].iosurface.height =
			(uint32_t)CVPixelBufferGetHeight(pixel_buffer);
		frames[index].storage_bytes =
			(uint32_t)(CVPixelBufferGetBytesPerRow(pixel_buffer) *
				CVPixelBufferGetHeight(pixel_buffer));
		frames[index].timestamp_ns = session->outputs[index].timestamp_ns;
		frames[index].retained_surface = pixel_buffer;
		session->outputs[index].pixel_buffer = NULL;
	}
	session->count = 0;
	*out_frame_count = produced;
	if (error && error_bytes)
		error[0] = '\0';
	return 0;
}

void kiki_video_vt_frame_release(kiki_video_vt_frame_t *frame)
{
	if (!frame) {
		return;
	}
	if (frame->retained_surface) {
		CVBufferRelease((CVPixelBufferRef)frame->retained_surface);
		frame->retained_surface = NULL;
	}
	frame->iosurface.surface = NULL;
}
