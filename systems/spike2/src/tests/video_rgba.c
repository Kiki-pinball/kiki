#include "video/kiki_video_rgba.h"
#include <stdio.h>
#include <stdlib.h>
#include <libavutil/mem.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static int convert_size(int width, int height, enum AVPixelFormat format,
	AVFrame **scratch)
{
	AVFrame *source = av_frame_alloc();
	CHECK(source);
	source->format = format;
	source->width = width;
	source->height = height;
	CHECK(av_frame_get_buffer(source, 0) == 0);
	for (int row = 0; row < height; ++row) {
		uint8_t *pixels = source->data[0] + (size_t)row * source->linesize[0];
		if (format == AV_PIX_FMT_RGB24) {
			for (int column = 0; column < width; ++column) {
				pixels[column * 3] = (uint8_t)(row % 128 + 32);
				pixels[column * 3 + 1] = 91;
				pixels[column * 3 + 2] = 211;
			}
		} else {
			memset(pixels, row % 128 + 32, (size_t)width);
		}
	}
	if (format == AV_PIX_FMT_YUV420P) {
		for (int row = 0; row < (height + 1) / 2; ++row) {
			memset(source->data[1] + (size_t)row * source->linesize[1], 90, (width + 1) / 2);
			memset(source->data[2] + (size_t)row * source->linesize[2], 240, (width + 1) / 2);
		}
	}
	struct SwsContext *conversion = sws_getContext(width, height, format,
		width, height, AV_PIX_FMT_RGBA, SWS_BILINEAR, NULL, NULL, NULL);
	CHECK(conversion);
	size_t bytes = (size_t)width * height * 4u;
	/* Deliberately unaligned compact destination, with guards on both ends. */
	const size_t guard = 37;
	uint8_t *allocation = malloc(bytes + 2 * guard);
	CHECK(allocation);
	memset(allocation, 0xA5, bytes + 2 * guard);
	uint8_t *output = allocation + guard;
	if (width == 520 && height == 294 && format == AV_PIX_FMT_YUV420P) {
		AVFrame *failed_scratch = NULL;
		av_max_alloc(1);
		int failed = kiki_video_scale_rgba(conversion, source, &failed_scratch, output, bytes);
		av_max_alloc(INT_MAX);
		CHECK(failed == -1 && !failed_scratch);
		/* Permit the frame object but refuse its pixel allocation. A retry
		 * must recover a partially initialized scratch frame safely. */
		av_max_alloc(sizeof(AVFrame) + 256);
		failed = kiki_video_scale_rgba(conversion, source, &failed_scratch, output, bytes);
		av_max_alloc(INT_MAX);
		CHECK(failed == -1 && failed_scratch);
		for (size_t i = 0; i < bytes + 2 * guard; ++i) CHECK(allocation[i] == 0xA5);
		CHECK(kiki_video_scale_rgba(conversion, source, &failed_scratch, output, bytes) == 0);
		av_frame_free(&failed_scratch);
		memset(allocation, 0xA5, bytes + 2 * guard);
	}
	CHECK(kiki_video_scale_rgba(conversion, source, scratch, output, bytes - 1) == -1);
	for (size_t index = 0; index < bytes + 2 * guard; ++index)
		CHECK(allocation[index] == 0xA5);
	for (unsigned repeat = 0; repeat < 3; ++repeat) {
		CHECK(kiki_video_scale_rgba(conversion, source, scratch, output, bytes) == 0);
		for (size_t index = 0; index < guard; ++index) {
			CHECK(allocation[index] == 0xA5);
			CHECK(output[bytes + index] == 0xA5);
		}
		for (int row = 0; row < height; ++row) {
			const uint8_t *pixels = output + (size_t)row * width * 4u;
			for (int column = 0; column < width; ++column) {
				CHECK(memcmp(pixels, pixels + (size_t)column * 4, 4) == 0);
				CHECK(pixels[(size_t)column * 4 + 3] == 255);
			}
			if (format == AV_PIX_FMT_RGB24) {
				CHECK(pixels[0] == row % 128 + 32);
				CHECK(pixels[1] == 91 && pixels[2] == 211);
			}
		}
	}
	free(allocation);
	sws_freeContext(conversion);
	av_frame_free(&source);
	return 0;
}

int main(void)
{
	/* Include the real failing shape, odd edges, vector boundaries, a large
	 * frame followed by shrinking shapes, and scratch reuse across formats. */
	const int sizes[][2] = {
		{520, 294}, {1920, 1080}, {1, 1}, {7, 3}, {8, 2}, {15, 17},
		{16, 16}, {31, 33}, {32, 32}, {63, 5}, {64, 48}, {519, 293},
		{521, 295}, {520, 294}
	};
	AVFrame *scratch = NULL;
	for (size_t index = 0; index < sizeof(sizes) / sizeof(sizes[0]); ++index) {
		CHECK(convert_size(sizes[index][0], sizes[index][1], AV_PIX_FMT_YUV420P, &scratch) == 0);
		CHECK(convert_size(sizes[index][0], sizes[index][1], AV_PIX_FMT_RGB24, &scratch) == 0);
	}
	av_frame_free(&scratch);
	puts("PASS RGBA bounds, row layout, changing dimensions and reusable scratch");
	return 0;
}
