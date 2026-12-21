#ifndef KIKI_VIDEO_RGBA_H
#define KIKI_VIDEO_RGBA_H

#include <libavutil/cpu.h>
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

/* libswscale's vector stores need aligned rows and tail padding. A compact
 * width*height*4 allocation is not a conversion surface (520x294 exposed the
 * overrun). Let FFmpeg own that layout, then copy only visible pixels into
 * the host's tightly packed, malloc-owned presentation buffer. Each serialized
 * decoder owns its scratch frame and frees it with av_frame_free at teardown. */
static inline int kiki_video_scale_rgba(struct SwsContext *conversion,
	const AVFrame *source, AVFrame **scratch, uint8_t *rgba, size_t rgba_bytes)
{
	if (!conversion || !source || !scratch || !rgba || source->width <= 0 ||
	    source->height <= 0 || source->width > INT_MAX / 4)
		return -1;
	size_t row_bytes = (size_t)source->width * 4u;
	if ((size_t)source->height > SIZE_MAX / row_bytes ||
	    rgba_bytes < row_bytes * (size_t)source->height)
		return -1;
	if (!*scratch && !(*scratch = av_frame_alloc())) return -1;
	AVFrame *destination = *scratch;
	if (!destination->buf[0] || destination->width != source->width ||
	    destination->height != source->height) {
		av_frame_unref(destination);
		destination->format = AV_PIX_FMT_RGBA;
		destination->width = source->width;
		destination->height = source->height;
		if (av_frame_get_buffer(destination, 0) < 0) return -1;
	}
	if (av_frame_make_writable(destination) < 0) return -1;
	int rows = sws_scale(conversion, (const uint8_t *const *)source->data,
		source->linesize, 0, source->height, destination->data,
		destination->linesize);
	if (rows != source->height) return -1;
	if (destination->linesize[0] == (int)row_bytes) {
		memcpy(rgba, destination->data[0], row_bytes * (size_t)source->height);
	} else {
		for (int row = 0; row < source->height; ++row)
			memcpy(rgba + (size_t)row * row_bytes,
				destination->data[0] + (size_t)row * destination->linesize[0], row_bytes);
	}
	return 0;
}

/* Compute SIMD-aligned row stride and total allocation size (including tail
 * padding) for direct sws_scale output into a caller-managed aligned buffer. */
static inline int kiki_video_rgba_aligned_layout(int width, int height,
	uint32_t *out_stride_bytes, uint32_t *out_frame_bytes, size_t *out_alloc_bytes)
{
	if (!out_stride_bytes || !out_frame_bytes || !out_alloc_bytes ||
	    width <= 0 || height <= 0 || width > INT_MAX / 4)
		return -1;
	size_t align = av_cpu_max_align();
	if (align < 64u)
		align = 64u;
	size_t row_bytes = (size_t)width * 4u;
	if (row_bytes > (size_t)INT_MAX - (align - 1u))
		return -1;
	size_t stride_bytes = (row_bytes + align - 1u) & ~(align - 1u);
	if (stride_bytes > (size_t)INT_MAX || stride_bytes > UINT32_MAX)
		return -1;
	const size_t tail_padding = 64u;
	if ((size_t)height > (SIZE_MAX - tail_padding) / stride_bytes)
		return -1;
	size_t frame_bytes = stride_bytes * (size_t)height;
	if (frame_bytes > UINT32_MAX)
		return -1;
	size_t alloc_bytes = frame_bytes + tail_padding;
	if (alloc_bytes > (size_t)INT_MAX)
		return -1;
	*out_stride_bytes = (uint32_t)stride_bytes;
	*out_frame_bytes = (uint32_t)frame_bytes;
	*out_alloc_bytes = alloc_bytes;
	return 0;
}

/* Convert directly into a caller-supplied, av_malloc-aligned RGBA buffer with
 * aligned row stride and tail padding (zero intermediate scratch copy). */
static inline int kiki_video_scale_rgba_aligned(struct SwsContext *conversion,
	const AVFrame *source, uint8_t *aligned_rgba, size_t alloc_bytes,
	uint32_t stride_bytes)
{
	if (!conversion || !source || !aligned_rgba || source->width <= 0 ||
	    source->height <= 0 || stride_bytes > (uint32_t)INT_MAX)
		return -1;
	size_t align = av_cpu_max_align();
	if (align < 16u)
		align = 16u;
	if (((uintptr_t)aligned_rgba & (align - 1u)) != 0)
		return -1;
	if (stride_bytes < (size_t)source->width * 4u ||
	    (size_t)source->height > (SIZE_MAX - 64u) / stride_bytes ||
	    alloc_bytes < (size_t)stride_bytes * (size_t)source->height + 64u)
		return -1;
	uint8_t *dst_data[4] = { aligned_rgba, NULL, NULL, NULL };
	int dst_linesize[4] = { (int)stride_bytes, 0, 0, 0 };
	int rows = sws_scale(conversion, (const uint8_t *const *)source->data,
		source->linesize, 0, source->height, dst_data, dst_linesize);
	return rows == source->height ? 0 : -1;
}

#endif
