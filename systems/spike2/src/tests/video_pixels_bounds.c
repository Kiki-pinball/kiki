#include "video/kiki_video_pixels.h"
#include "media_guard.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static int shape(uint32_t width, uint32_t height, unsigned padding)
{
	media_guard_t input[3], output;
	const uint8_t *planes[3];
	int strides[3];
	size_t bytes = (size_t)width * height * 4;
	for (unsigned p = 0; p < 3; ++p) {
		uint32_t columns = p ? (width + 1) / 2 : width;
		uint32_t rows = p ? (height + 1) / 2 : height;
		strides[p] = (int)(columns + padding);
		CHECK(media_guard_create(&input[p], (size_t)(rows - 1) * strides[p] + columns) == 0);
		planes[p] = input[p].data;
		memset(input[p].data, p ? 128 : 235, input[p].bytes);
	}
	CHECK(media_guard_create(&output, bytes + 17) == 0);
	memset(output.data, 0xA5, output.bytes);
	uint8_t *pixels = output.data + 17;
	CHECK(kiki_video_convert_i420_to_rgba(planes, strides, width, height, pixels, bytes - 1) == -1);
	for (size_t i = 0; i < output.bytes; ++i) CHECK(output.data[i] == 0xA5);
	CHECK(kiki_video_convert_i420_to_rgba(planes, strides, width, height, pixels, bytes) == 0);
	for (size_t i = 0; i < bytes; ++i) CHECK(pixels[i] == 255);
	for (size_t i = 0; i < 17; ++i) CHECK(output.data[i] == 0xA5);
	for (unsigned p = 0; p < 3; ++p) {
		int saved = strides[p];
		strides[p] = p ? (int)((width + 1) / 2) - 1 : (int)width - 1;
		CHECK(kiki_video_convert_i420_to_rgba(planes, strides, width, height, pixels, bytes) == -1);
		strides[p] = -saved;
		CHECK(kiki_video_convert_i420_to_rgba(planes, strides, width, height, pixels, bytes) == -1);
		strides[p] = saved;
		const uint8_t *saved_plane = planes[p]; planes[p] = NULL;
		CHECK(kiki_video_convert_i420_to_rgba(planes, strides, width, height, pixels, bytes) == -1);
		planes[p] = saved_plane;
	}
	CHECK(kiki_video_convert_i420_to_rgba(planes, strides, UINT32_MAX, UINT32_MAX, pixels, SIZE_MAX) == -1);
	CHECK(kiki_video_convert_i420_to_rgba(planes, strides, 0, height, pixels, bytes) == -1);
	for (size_t i = 0; i < bytes; ++i) CHECK(pixels[i] == 255);
	for (unsigned p = 0; p < 3; ++p) media_guard_destroy(&input[p]);
	media_guard_destroy(&output);
	return 0;
}

static uint8_t ref_clamp(int value)
{
	if (value < 0) return 0;
	if (value > 255) return 255;
	return (uint8_t)value;
}

static int simd_scalar_parity(void)
{
	static const uint8_t samples[] = { 0, 1, 15, 16, 17, 64, 127, 128, 129, 200, 235, 254, 255 };
	const size_t n = sizeof(samples) / sizeof(samples[0]);
	for (uint32_t width = 1; width <= 33; ++width) {
		for (uint32_t height = 1; height <= 17; ++height) {
			uint32_t cw = (width + 1u) / 2u;
			uint32_t ch = (height + 1u) / 2u;
			int sy = (int)width + 3;
			int sc = (int)cw + 5;
			uint8_t *y = malloc((size_t)sy * height);
			uint8_t *u = malloc((size_t)sc * ch);
			uint8_t *v = malloc((size_t)sc * ch);
			uint8_t *out = calloc((size_t)width * height, 4u);
			CHECK(y && u && v && out);
			for (uint32_t r = 0; r < height; ++r)
				for (uint32_t c = 0; c < width; ++c)
					y[(size_t)r * sy + c] = samples[(r * 7u + c * 3u + width) % n];
			for (uint32_t r = 0; r < ch; ++r)
				for (uint32_t c = 0; c < cw; ++c) {
					u[(size_t)r * sc + c] = samples[(r * 5u + c * 11u + height) % n];
					v[(size_t)r * sc + c] = samples[(r * 13u + c * 2u + width + height) % n];
				}
			const uint8_t *planes[3] = { y, u, v };
			int strides[3] = { sy, sc, sc };
			CHECK(kiki_video_convert_i420_to_rgba(
				planes, strides, width, height, out, (size_t)width * height * 4u) == 0);
			for (uint32_t r = 0; r < height; ++r) {
				for (uint32_t c = 0; c < width; ++c) {
					int luma = (int)y[(size_t)r * sy + c] - 16;
					if (luma < 0) luma = 0;
					int cb = (int)u[(size_t)(r >> 1) * sc + (c >> 1)] - 128;
					int cr = (int)v[(size_t)(r >> 1) * sc + (c >> 1)] - 128;
					const uint8_t *px = out + ((size_t)r * width + c) * 4u;
					CHECK(px[0] == ref_clamp((298 * luma + 409 * cr + 128) >> 8));
					CHECK(px[1] == ref_clamp((298 * luma - 100 * cb - 208 * cr + 128) >> 8));
					CHECK(px[2] == ref_clamp((298 * luma + 516 * cb + 128) >> 8));
					CHECK(px[3] == 255);
				}
			}
			free(y); free(u); free(v); free(out);
		}
	}
	return 0;
}

int main(void)
{
	const uint32_t sizes[][2] = {{1,1}, {7,3}, {17,33}, {31,15}, {520,294}, {519,293}};
	for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i)
		for (unsigned padding = 0; padding <= 7; padding += 7)
			CHECK(shape(sizes[i][0], sizes[i][1], padding) == 0);
	CHECK(simd_scalar_parity() == 0);
	puts("PASS I420 protected plane/output boundaries, odd sizes, SIMD parity, stride and overflow rejection");
	return 0;
}
