#include "video/kiki_video_pixels.h"

#include <string.h>

#if defined(__SSE2__) || defined(_M_X64) || \
	(defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define KIKI_VIDEO_PIXELS_SSE2 1
#include <emmintrin.h>
#elif defined(__aarch64__) || defined(__ARM_NEON)
#define KIKI_VIDEO_PIXELS_NEON 1
#include <arm_neon.h>
#endif

static uint8_t clamp_component(int value)
{
	if (value < 0)
		return 0;
	if (value > 255)
		return 255;
	return (uint8_t)value;
}

static void convert_i420_row_scalar(const uint8_t *luma_row,
	const uint8_t *blue_chroma_row, const uint8_t *red_chroma_row,
	uint32_t start_column, uint32_t width, uint8_t *destination)
{
	for (uint32_t column_index = start_column; column_index < width; ++column_index) {
		int luma = (int)luma_row[column_index] - 16;
		int blue_chroma = (int)blue_chroma_row[column_index >> 1] - 128;
		int red_chroma = (int)red_chroma_row[column_index >> 1] - 128;
		if (luma < 0)
			luma = 0;
		size_t pixel_offset = (size_t)column_index * 4u;
		destination[pixel_offset] =
			clamp_component((298 * luma + 409 * red_chroma + 128) >> 8);
		destination[pixel_offset + 1u] = clamp_component(
			(298 * luma - 100 * blue_chroma - 208 * red_chroma + 128) >> 8);
		destination[pixel_offset + 2u] =
			clamp_component((298 * luma + 516 * blue_chroma + 128) >> 8);
		destination[pixel_offset + 3u] = 255;
	}
}

#if defined(KIKI_VIDEO_PIXELS_SSE2)
static inline void store_i420_8px_sse2(const uint8_t *luma_ptr, uint8_t *dst_ptr,
	__m128i r_uv_lo, __m128i r_uv_hi, __m128i g_uv_lo, __m128i g_uv_hi,
	__m128i b_uv_lo, __m128i b_uv_hi, __m128i zero, __m128i c16_u8,
	__m128i c1_i16, __m128i c_y298_128, __m128i c_alpha)
{
	__m128i y8 = _mm_loadl_epi64((const __m128i *)luma_ptr);
	__m128i y_sat = _mm_subs_epu8(y8, c16_u8);
	__m128i y16 = _mm_unpacklo_epi8(y_sat, zero);
	__m128i y_lo = _mm_madd_epi16(_mm_unpacklo_epi16(y16, c1_i16), c_y298_128);
	__m128i y_hi = _mm_madd_epi16(_mm_unpackhi_epi16(y16, c1_i16), c_y298_128);

	__m128i r_lo = _mm_srai_epi32(_mm_add_epi32(y_lo, r_uv_lo), 8);
	__m128i r_hi = _mm_srai_epi32(_mm_add_epi32(y_hi, r_uv_hi), 8);
	__m128i g_lo = _mm_srai_epi32(_mm_add_epi32(y_lo, g_uv_lo), 8);
	__m128i g_hi = _mm_srai_epi32(_mm_add_epi32(y_hi, g_uv_hi), 8);
	__m128i b_lo = _mm_srai_epi32(_mm_add_epi32(y_lo, b_uv_lo), 8);
	__m128i b_hi = _mm_srai_epi32(_mm_add_epi32(y_hi, b_uv_hi), 8);

	__m128i r8 = _mm_packus_epi16(_mm_packs_epi32(r_lo, r_hi), zero);
	__m128i g8 = _mm_packus_epi16(_mm_packs_epi32(g_lo, g_hi), zero);
	__m128i b8 = _mm_packus_epi16(_mm_packs_epi32(b_lo, b_hi), zero);

	__m128i rg = _mm_unpacklo_epi8(r8, g8);
	__m128i ba = _mm_unpacklo_epi8(b8, c_alpha);
	_mm_storeu_si128((__m128i *)dst_ptr, _mm_unpacklo_epi16(rg, ba));
	_mm_storeu_si128((__m128i *)(dst_ptr + 16), _mm_unpackhi_epi16(rg, ba));
}

static void convert_i420_rows_sse2(const uint8_t *const planes[3],
	const int strides[3], uint32_t width, uint32_t height, uint8_t *rgba,
	size_t row_bytes)
{
	const __m128i zero = _mm_setzero_si128();
	const __m128i c16_u8 = _mm_set1_epi8(16);
	const __m128i c128_i16 = _mm_set1_epi16(128);
	const __m128i c1_i16 = _mm_set1_epi16(1);
	const __m128i c_y298_128 = _mm_setr_epi16(298, 128, 298, 128, 298, 128, 298, 128);
	const __m128i c_r_uv = _mm_setr_epi16(0, 409, 0, 409, 0, 409, 0, 409);
	const __m128i c_g_uv = _mm_setr_epi16(-100, -208, -100, -208, -100, -208, -100, -208);
	const __m128i c_b_uv = _mm_setr_epi16(516, 0, 516, 0, 516, 0, 516, 0);
	const __m128i c_alpha = _mm_set1_epi8((char)0xff);
	const uint32_t simd_width = width & ~UINT32_C(7);

	uint32_t row_index = 0;
	for (; row_index + 1u < height; row_index += 2u) {
		const uint8_t *luma_row0 = planes[0] +
			(size_t)row_index * (size_t)strides[0];
		const uint8_t *luma_row1 = luma_row0 + (size_t)strides[0];
		const uint8_t *blue_chroma_row = planes[1] +
			(size_t)(row_index >> 1) * (size_t)strides[1];
		const uint8_t *red_chroma_row = planes[2] +
			(size_t)(row_index >> 1) * (size_t)strides[2];
		uint8_t *dst_row0 = rgba + (size_t)row_index * row_bytes;
		uint8_t *dst_row1 = dst_row0 + row_bytes;

		for (uint32_t col = 0; col < simd_width; col += 8u) {
			uint32_t u32, v32;
			memcpy(&u32, blue_chroma_row + (col >> 1), 4u);
			memcpy(&v32, red_chroma_row + (col >> 1), 4u);
			__m128i u16 = _mm_sub_epi16(
				_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)u32), zero), c128_i16);
			__m128i v16 = _mm_sub_epi16(
				_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)v32), zero), c128_i16);
			__m128i uv = _mm_unpacklo_epi16(u16, v16);

			__m128i r_uv4 = _mm_madd_epi16(uv, c_r_uv);
			__m128i g_uv4 = _mm_madd_epi16(uv, c_g_uv);
			__m128i b_uv4 = _mm_madd_epi16(uv, c_b_uv);

			__m128i r_uv_lo = _mm_unpacklo_epi32(r_uv4, r_uv4);
			__m128i r_uv_hi = _mm_unpackhi_epi32(r_uv4, r_uv4);
			__m128i g_uv_lo = _mm_unpacklo_epi32(g_uv4, g_uv4);
			__m128i g_uv_hi = _mm_unpackhi_epi32(g_uv4, g_uv4);
			__m128i b_uv_lo = _mm_unpacklo_epi32(b_uv4, b_uv4);
			__m128i b_uv_hi = _mm_unpackhi_epi32(b_uv4, b_uv4);

			size_t dst_off = (size_t)col * 4u;
			store_i420_8px_sse2(luma_row0 + col, dst_row0 + dst_off,
				r_uv_lo, r_uv_hi, g_uv_lo, g_uv_hi, b_uv_lo, b_uv_hi,
				zero, c16_u8, c1_i16, c_y298_128, c_alpha);
			store_i420_8px_sse2(luma_row1 + col, dst_row1 + dst_off,
				r_uv_lo, r_uv_hi, g_uv_lo, g_uv_hi, b_uv_lo, b_uv_hi,
				zero, c16_u8, c1_i16, c_y298_128, c_alpha);
		}
		if (simd_width < width) {
			convert_i420_row_scalar(luma_row0, blue_chroma_row, red_chroma_row,
				simd_width, width, dst_row0);
			convert_i420_row_scalar(luma_row1, blue_chroma_row, red_chroma_row,
				simd_width, width, dst_row1);
		}
	}
	if (row_index < height) {
		const uint8_t *luma_row = planes[0] +
			(size_t)row_index * (size_t)strides[0];
		const uint8_t *blue_chroma_row = planes[1] +
			(size_t)(row_index >> 1) * (size_t)strides[1];
		const uint8_t *red_chroma_row = planes[2] +
			(size_t)(row_index >> 1) * (size_t)strides[2];
		uint8_t *dst_row = rgba + (size_t)row_index * row_bytes;

		for (uint32_t col = 0; col < simd_width; col += 8u) {
			uint32_t u32, v32;
			memcpy(&u32, blue_chroma_row + (col >> 1), 4u);
			memcpy(&v32, red_chroma_row + (col >> 1), 4u);
			__m128i u16 = _mm_sub_epi16(
				_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)u32), zero), c128_i16);
			__m128i v16 = _mm_sub_epi16(
				_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)v32), zero), c128_i16);
			__m128i uv = _mm_unpacklo_epi16(u16, v16);

			__m128i r_uv4 = _mm_madd_epi16(uv, c_r_uv);
			__m128i g_uv4 = _mm_madd_epi16(uv, c_g_uv);
			__m128i b_uv4 = _mm_madd_epi16(uv, c_b_uv);

			store_i420_8px_sse2(luma_row + col, dst_row + (size_t)col * 4u,
				_mm_unpacklo_epi32(r_uv4, r_uv4), _mm_unpackhi_epi32(r_uv4, r_uv4),
				_mm_unpacklo_epi32(g_uv4, g_uv4), _mm_unpackhi_epi32(g_uv4, g_uv4),
				_mm_unpacklo_epi32(b_uv4, b_uv4), _mm_unpackhi_epi32(b_uv4, b_uv4),
				zero, c16_u8, c1_i16, c_y298_128, c_alpha);
		}
		if (simd_width < width) {
			convert_i420_row_scalar(luma_row, blue_chroma_row, red_chroma_row,
				simd_width, width, dst_row);
		}
	}
}
#elif defined(KIKI_VIDEO_PIXELS_NEON)
static inline void store_i420_8px_neon(const uint8_t *luma_ptr, uint8_t *dst_ptr,
	int32x4_t r_uv_lo, int32x4_t r_uv_hi, int32x4_t g_uv_lo, int32x4_t g_uv_hi,
	int32x4_t b_uv_lo, int32x4_t b_uv_hi, uint8x8_t c16_u8, int32x4_t c128_s32,
	uint8x8_t c_alpha)
{
	uint8x8_t y_sat = vqsub_u8(vld1_u8(luma_ptr), c16_u8);
	int16x8_t y16 = vreinterpretq_s16_u16(vmovl_u8(y_sat));
	int32x4_t y_lo = vmlal_n_s16(c128_s32, vget_low_s16(y16), 298);
	int32x4_t y_hi = vmlal_n_s16(c128_s32, vget_high_s16(y16), 298);

	int16x8_t r16 = vcombine_s16(
		vshrn_n_s32(vaddq_s32(y_lo, r_uv_lo), 8),
		vshrn_n_s32(vaddq_s32(y_hi, r_uv_hi), 8));
	int16x8_t g16 = vcombine_s16(
		vshrn_n_s32(vaddq_s32(y_lo, g_uv_lo), 8),
		vshrn_n_s32(vaddq_s32(y_hi, g_uv_hi), 8));
	int16x8_t b16 = vcombine_s16(
		vshrn_n_s32(vaddq_s32(y_lo, b_uv_lo), 8),
		vshrn_n_s32(vaddq_s32(y_hi, b_uv_hi), 8));

	uint8x8x4_t rgba;
	rgba.val[0] = vqmovun_s16(r16);
	rgba.val[1] = vqmovun_s16(g16);
	rgba.val[2] = vqmovun_s16(b16);
	rgba.val[3] = c_alpha;
	vst4_u8(dst_ptr, rgba);
}

static void convert_i420_rows_neon(const uint8_t *const planes[3],
	const int strides[3], uint32_t width, uint32_t height, uint8_t *rgba,
	size_t row_bytes)
{
	const uint8x8_t c16_u8 = vdup_n_u8(16);
	const int16x4_t c128_s16 = vdup_n_s16(128);
	const int32x4_t c128_s32 = vdupq_n_s32(128);
	const uint8x8_t c_alpha = vdup_n_u8(255);
	const uint32_t simd_width = width & ~UINT32_C(7);

	uint32_t row_index = 0;
	for (; row_index + 1u < height; row_index += 2u) {
		const uint8_t *luma_row0 = planes[0] +
			(size_t)row_index * (size_t)strides[0];
		const uint8_t *luma_row1 = luma_row0 + (size_t)strides[0];
		const uint8_t *blue_chroma_row = planes[1] +
			(size_t)(row_index >> 1) * (size_t)strides[1];
		const uint8_t *red_chroma_row = planes[2] +
			(size_t)(row_index >> 1) * (size_t)strides[2];
		uint8_t *dst_row0 = rgba + (size_t)row_index * row_bytes;
		uint8_t *dst_row1 = dst_row0 + row_bytes;

		for (uint32_t col = 0; col < simd_width; col += 8u) {
			uint32_t u32, v32;
			memcpy(&u32, blue_chroma_row + (col >> 1), 4u);
			memcpy(&v32, red_chroma_row + (col >> 1), 4u);
			int16x4_t u4 = vsub_s16(vget_low_s16(vreinterpretq_s16_u16(
				vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(u32))))), c128_s16);
			int16x4_t v4 = vsub_s16(vget_low_s16(vreinterpretq_s16_u16(
				vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(v32))))), c128_s16);

			int32x4_t r_uv4 = vmull_n_s16(v4, 409);
			int32x4_t g_uv4 = vmlal_n_s16(vmull_n_s16(u4, -100), v4, -208);
			int32x4_t b_uv4 = vmull_n_s16(u4, 516);
			int32x4x2_t r_dup = vzipq_s32(r_uv4, r_uv4);
			int32x4x2_t g_dup = vzipq_s32(g_uv4, g_uv4);
			int32x4x2_t b_dup = vzipq_s32(b_uv4, b_uv4);

			size_t dst_off = (size_t)col * 4u;
			store_i420_8px_neon(luma_row0 + col, dst_row0 + dst_off,
				r_dup.val[0], r_dup.val[1], g_dup.val[0], g_dup.val[1],
				b_dup.val[0], b_dup.val[1], c16_u8, c128_s32, c_alpha);
			store_i420_8px_neon(luma_row1 + col, dst_row1 + dst_off,
				r_dup.val[0], r_dup.val[1], g_dup.val[0], g_dup.val[1],
				b_dup.val[0], b_dup.val[1], c16_u8, c128_s32, c_alpha);
		}
		if (simd_width < width) {
			convert_i420_row_scalar(luma_row0, blue_chroma_row, red_chroma_row,
				simd_width, width, dst_row0);
			convert_i420_row_scalar(luma_row1, blue_chroma_row, red_chroma_row,
				simd_width, width, dst_row1);
		}
	}
	if (row_index < height) {
		const uint8_t *luma_row = planes[0] +
			(size_t)row_index * (size_t)strides[0];
		const uint8_t *blue_chroma_row = planes[1] +
			(size_t)(row_index >> 1) * (size_t)strides[1];
		const uint8_t *red_chroma_row = planes[2] +
			(size_t)(row_index >> 1) * (size_t)strides[2];
		uint8_t *dst_row = rgba + (size_t)row_index * row_bytes;

		for (uint32_t col = 0; col < simd_width; col += 8u) {
			uint32_t u32, v32;
			memcpy(&u32, blue_chroma_row + (col >> 1), 4u);
			memcpy(&v32, red_chroma_row + (col >> 1), 4u);
			int16x4_t u4 = vsub_s16(vget_low_s16(vreinterpretq_s16_u16(
				vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(u32))))), c128_s16);
			int16x4_t v4 = vsub_s16(vget_low_s16(vreinterpretq_s16_u16(
				vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(v32))))), c128_s16);

			int32x4_t r_uv4 = vmull_n_s16(v4, 409);
			int32x4_t g_uv4 = vmlal_n_s16(vmull_n_s16(u4, -100), v4, -208);
			int32x4_t b_uv4 = vmull_n_s16(u4, 516);
			int32x4x2_t r_dup = vzipq_s32(r_uv4, r_uv4);
			int32x4x2_t g_dup = vzipq_s32(g_uv4, g_uv4);
			int32x4x2_t b_dup = vzipq_s32(b_uv4, b_uv4);

			store_i420_8px_neon(luma_row + col, dst_row + (size_t)col * 4u,
				r_dup.val[0], r_dup.val[1], g_dup.val[0], g_dup.val[1],
				b_dup.val[0], b_dup.val[1], c16_u8, c128_s32, c_alpha);
		}
		if (simd_width < width) {
			convert_i420_row_scalar(luma_row, blue_chroma_row, red_chroma_row,
				simd_width, width, dst_row);
		}
	}
}
#endif

int kiki_video_convert_i420_to_rgba(const uint8_t *const planes[3],
	const int strides[3], uint32_t width, uint32_t height,
	uint8_t *rgba, size_t rgba_bytes)
{
	if (!planes || !strides || !rgba || !width || !height)
		return -1;

	size_t row_pixels = width;
	if (row_pixels > SIZE_MAX / 4u)
		return -1;
	size_t row_bytes = row_pixels * 4u;
	if ((size_t)height > SIZE_MAX / row_bytes ||
	    rgba_bytes < (size_t)height * row_bytes)
		return -1;

	uint32_t chroma_width = width / 2u + width % 2u;
	uint32_t chroma_height = height / 2u + height % 2u;
	for (unsigned plane_index = 0; plane_index < 3; ++plane_index) {
		size_t visible_width = plane_index == 0 ? width : chroma_width;
		size_t visible_height = plane_index == 0 ? height : chroma_height;
		if (!planes[plane_index] || strides[plane_index] <= 0 ||
		    (size_t)strides[plane_index] < visible_width)
			return -1;
		/* Validate the final visible row before computing any plane offset. */
		if (visible_height - 1u >
		    (SIZE_MAX - visible_width) / (size_t)strides[plane_index])
			return -1;
	}

#if defined(KIKI_VIDEO_PIXELS_SSE2)
	convert_i420_rows_sse2(planes, strides, width, height, rgba, row_bytes);
#elif defined(KIKI_VIDEO_PIXELS_NEON)
	convert_i420_rows_neon(planes, strides, width, height, rgba, row_bytes);
#else
	for (uint32_t row_index = 0; row_index < height; ++row_index) {
		const uint8_t *luma_row = planes[0] +
			(size_t)row_index * (size_t)strides[0];
		const uint8_t *blue_chroma_row = planes[1] +
			(size_t)(row_index >> 1) * (size_t)strides[1];
		const uint8_t *red_chroma_row = planes[2] +
			(size_t)(row_index >> 1) * (size_t)strides[2];
		uint8_t *destination = rgba + (size_t)row_index * row_bytes;
		convert_i420_row_scalar(luma_row, blue_chroma_row, red_chroma_row,
			0, width, destination);
	}
#endif
	return 0;
}
