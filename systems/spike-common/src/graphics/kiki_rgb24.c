/* RGBA8 -> RGB24 conversion for published display frames. The renderer
 * converts every captured frame (two million pixels, 60 times a second for a
 * 1920x1080 LCD), and a byte-at-a-time loop was a measurable share of its
 * thread; see kiki_rgb24.h. */
#include "graphics/kiki_rgb24.h"

#include <stddef.h>
#include <string.h>

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "kiki_rgb24.c packs pixels as little-endian words"
#endif

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define KIKI_RGB24_X86 1
#include <tmmintrin.h>
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#define KIKI_RGB24_SSSE3_TARGET
#else
#define KIKI_RGB24_SSSE3_TARGET __attribute__((target("ssse3")))
#endif
#endif

/* Four pixels become three little-endian words. memcpy keeps the unaligned
 * accesses defined; compilers emit plain loads and stores for it. */
static void row_portable(const uint8_t *rgba, uint8_t *rgb, uint32_t pixels)
{
	uint32_t x = 0;
	for (; pixels - x >= 4u; x += 4u, rgba += 16, rgb += 12) {
		uint32_t p0, p1, p2, p3;
		memcpy(&p0, rgba, 4);
		memcpy(&p1, rgba + 4, 4);
		memcpy(&p2, rgba + 8, 4);
		memcpy(&p3, rgba + 12, 4);
		uint32_t w0 = (p0 & 0x00ffffffu) | (p1 << 24);
		uint32_t w1 = ((p1 >> 8) & 0x0000ffffu) | (p2 << 16);
		uint32_t w2 = ((p2 >> 16) & 0x000000ffu) | (p3 << 8);
		memcpy(rgb, &w0, 4);
		memcpy(rgb + 4, &w1, 4);
		memcpy(rgb + 8, &w2, 4);
	}
	for (; x < pixels; x++, rgba += 4, rgb += 3) {
		rgb[0] = rgba[0];
		rgb[1] = rgba[1];
		rgb[2] = rgba[2];
	}
}

static void row_portable_reverse(
	const uint8_t *rgba, uint8_t *rgb, uint32_t pixels)
{
	const uint8_t *src = rgba + (size_t)pixels * 4u;
	while (pixels >= 4u) {
		src -= 16;
		uint32_t p0, p1, p2, p3;
		memcpy(&p3, src, 4);
		memcpy(&p2, src + 4, 4);
		memcpy(&p1, src + 8, 4);
		memcpy(&p0, src + 12, 4);
		uint32_t w0 = (p0 & 0x00ffffffu) | (p1 << 24);
		uint32_t w1 = ((p1 >> 8) & 0x0000ffffu) | (p2 << 16);
		uint32_t w2 = ((p2 >> 16) & 0x000000ffu) | (p3 << 8);
		memcpy(rgb, &w0, 4);
		memcpy(rgb + 4, &w1, 4);
		memcpy(rgb + 8, &w2, 4);
		rgb += 12;
		pixels -= 4u;
	}
	while (pixels > 0u) {
		src -= 4;
		rgb[0] = src[0];
		rgb[1] = src[1];
		rgb[2] = src[2];
		rgb += 3;
		pixels--;
	}
}

#if defined(KIKI_RGB24_X86)
/* Each shuffle moves four pixels' colour bytes into the low 12 bytes of a
 * register; three stores then pack sixteen pixels into 48 bytes. */
KIKI_RGB24_SSSE3_TARGET static void row_ssse3(
	const uint8_t *rgba, uint8_t *rgb, uint32_t pixels)
{
	const __m128i keep_rgb = _mm_setr_epi8(
		0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14, -1, -1, -1, -1);
	uint32_t x = 0;
	for (; pixels - x >= 16u; x += 16u, rgba += 64, rgb += 48) {
		__m128i a = _mm_shuffle_epi8(
			_mm_loadu_si128((const __m128i *)(const void *)rgba), keep_rgb);
		__m128i b = _mm_shuffle_epi8(
			_mm_loadu_si128((const __m128i *)(const void *)(rgba + 16)), keep_rgb);
		__m128i c = _mm_shuffle_epi8(
			_mm_loadu_si128((const __m128i *)(const void *)(rgba + 32)), keep_rgb);
		__m128i d = _mm_shuffle_epi8(
			_mm_loadu_si128((const __m128i *)(const void *)(rgba + 48)), keep_rgb);
		_mm_storeu_si128((__m128i *)(void *)rgb,
			_mm_or_si128(a, _mm_slli_si128(b, 12)));
		_mm_storeu_si128((__m128i *)(void *)(rgb + 16),
			_mm_or_si128(_mm_srli_si128(b, 4), _mm_slli_si128(c, 8)));
		_mm_storeu_si128((__m128i *)(void *)(rgb + 32),
			_mm_or_si128(_mm_srli_si128(c, 8), _mm_slli_si128(d, 4)));
	}
	row_portable(rgba, rgb, pixels - x);
}

KIKI_RGB24_SSSE3_TARGET static void row_ssse3_reverse(
	const uint8_t *rgba, uint8_t *rgb, uint32_t pixels)
{
	const __m128i keep_rgb_rev = _mm_setr_epi8(
		12, 13, 14, 8, 9, 10, 4, 5, 6, 0, 1, 2, -1, -1, -1, -1);
	const uint8_t *src = rgba + (size_t)pixels * 4u;
	while (pixels >= 16u) {
		src -= 64;
		__m128i a = _mm_shuffle_epi8(
			_mm_loadu_si128((const __m128i *)(const void *)(src + 48)),
			keep_rgb_rev);
		__m128i b = _mm_shuffle_epi8(
			_mm_loadu_si128((const __m128i *)(const void *)(src + 32)),
			keep_rgb_rev);
		__m128i c = _mm_shuffle_epi8(
			_mm_loadu_si128((const __m128i *)(const void *)(src + 16)),
			keep_rgb_rev);
		__m128i d = _mm_shuffle_epi8(
			_mm_loadu_si128((const __m128i *)(const void *)src),
			keep_rgb_rev);
		_mm_storeu_si128((__m128i *)(void *)rgb,
			_mm_or_si128(a, _mm_slli_si128(b, 12)));
		_mm_storeu_si128((__m128i *)(void *)(rgb + 16),
			_mm_or_si128(_mm_srli_si128(b, 4), _mm_slli_si128(c, 8)));
		_mm_storeu_si128((__m128i *)(void *)(rgb + 32),
			_mm_or_si128(_mm_srli_si128(c, 8), _mm_slli_si128(d, 4)));
		rgb += 48;
		pixels -= 16u;
	}
	row_portable_reverse(rgba, rgb, pixels);
}

static int host_has_ssse3(void)
{
	/* 0 = uninitialized, 1 = probing, 2 = unsupported, 3 = supported. */
#if defined(_MSC_VER) && !defined(__clang__)
	static volatile long state = 0;
	for (;;) {
		long current = _InterlockedCompareExchange(&state, 0, 0);
		if (current >= 2)
			return current == 3;
		if (current == 0 && _InterlockedCompareExchange(&state, 1, 0) == 0) {
			int registers[4];
			__cpuid(registers, 1);
			int supported = (registers[2] & (1 << 9)) != 0;
			_InterlockedExchange(&state, supported ? 3 : 2);
			return supported;
		}
		_mm_pause();
	}
#else
	static int state = 0;
	for (;;) {
		int current = __atomic_load_n(&state, __ATOMIC_ACQUIRE);
		if (current >= 2)
			return current == 3;
		int expected = 0;
		if (current == 0 && __atomic_compare_exchange_n(
		        &state, &expected, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
			int supported = __builtin_cpu_supports("ssse3") != 0;
			__atomic_store_n(&state, supported ? 3 : 2, __ATOMIC_RELEASE);
			return supported;
		}
		_mm_pause();
	}
#endif
}
#endif

typedef void (*row_converter_t)(const uint8_t *, uint8_t *, uint32_t);

static void convert_rows(
	row_converter_t convert_row, const uint8_t *rgba, uint8_t *rgb,
	uint32_t width, uint32_t height, int bottom_up)
{
	for (uint32_t y = 0; y < height; y++) {
		uint32_t source_row = bottom_up ? height - y - 1u : y;
		convert_row(rgba + (size_t)source_row * width * 4u,
			rgb + (size_t)y * width * 3u, width);
	}
}

void kiki_rgba_to_rgb24_portable(
	const uint8_t *rgba, uint8_t *rgb, uint32_t width, uint32_t height,
	int bottom_up)
{
	convert_rows(row_portable, rgba, rgb, width, height, bottom_up);
}

void kiki_rgba_to_rgb24(
	const uint8_t *rgba, uint8_t *rgb, uint32_t width, uint32_t height,
	int bottom_up)
{
	row_converter_t convert_row = row_portable;
#if defined(KIKI_RGB24_X86)
	if (host_has_ssse3())
		convert_row = row_ssse3;
#endif
	convert_rows(convert_row, rgba, rgb, width, height, bottom_up);
}

void kiki_rgba_to_rgb24_rotated_180_portable(
	const uint8_t *rgba, uint8_t *rgb, uint32_t width, uint32_t height,
	int bottom_up)
{
	convert_rows(row_portable_reverse, rgba, rgb, width, height, !bottom_up);
}

void kiki_rgba_to_rgb24_rotated_180(
	const uint8_t *rgba, uint8_t *rgb, uint32_t width, uint32_t height,
	int bottom_up)
{
	row_converter_t convert_row = row_portable_reverse;
#if defined(KIKI_RGB24_X86)
	if (host_has_ssse3())
		convert_row = row_ssse3_reverse;
#endif
	convert_rows(convert_row, rgba, rgb, width, height, !bottom_up);
}

static void row_rgba32_opaque_portable(
	const uint8_t *rgba, uint8_t *dst, uint32_t pixels)
{
	for (uint32_t x = 0; x < pixels; x++, rgba += 4, dst += 4) {
		uint32_t pixel;
		memcpy(&pixel, rgba, 4);
		pixel |= UINT32_C(0xff000000);
		memcpy(dst, &pixel, 4);
	}
}

static void row_rgba32_opaque_reverse_portable(
	const uint8_t *rgba, uint8_t *dst, uint32_t pixels)
{
	const uint8_t *src = rgba + (size_t)pixels * 4u;
	for (uint32_t x = 0; x < pixels; x++, dst += 4) {
		src -= 4;
		uint32_t pixel;
		memcpy(&pixel, src, 4);
		pixel |= UINT32_C(0xff000000);
		memcpy(dst, &pixel, 4);
	}
}

#if defined(__x86_64__) || defined(_M_X64)
static void row_rgba32_opaque_sse2(
	const uint8_t *rgba, uint8_t *dst, uint32_t pixels)
{
	const __m128i alpha_ff = _mm_set1_epi32((int)0xff000000u);
	uint32_t x = 0;
	for (; pixels - x >= 16u; x += 16u, rgba += 64, dst += 64) {
		__m128i a = _mm_or_si128(
			_mm_loadu_si128((const __m128i *)(const void *)rgba), alpha_ff);
		__m128i b = _mm_or_si128(
			_mm_loadu_si128((const __m128i *)(const void *)(rgba + 16)), alpha_ff);
		__m128i c = _mm_or_si128(
			_mm_loadu_si128((const __m128i *)(const void *)(rgba + 32)), alpha_ff);
		__m128i d = _mm_or_si128(
			_mm_loadu_si128((const __m128i *)(const void *)(rgba + 48)), alpha_ff);
		_mm_storeu_si128((__m128i *)(void *)dst, a);
		_mm_storeu_si128((__m128i *)(void *)(dst + 16), b);
		_mm_storeu_si128((__m128i *)(void *)(dst + 32), c);
		_mm_storeu_si128((__m128i *)(void *)(dst + 48), d);
	}
	for (; pixels - x >= 4u; x += 4u, rgba += 16, dst += 16) {
		__m128i a = _mm_or_si128(
			_mm_loadu_si128((const __m128i *)(const void *)rgba), alpha_ff);
		_mm_storeu_si128((__m128i *)(void *)dst, a);
	}
	row_rgba32_opaque_portable(rgba, dst, pixels - x);
}

static void row_rgba32_opaque_reverse_sse2(
	const uint8_t *rgba, uint8_t *dst, uint32_t pixels)
{
	const __m128i alpha_ff = _mm_set1_epi32((int)0xff000000u);
	const uint8_t *src = rgba + (size_t)pixels * 4u;
	uint32_t x = 0;
	for (; pixels - x >= 4u; x += 4u, dst += 16) {
		src -= 16;
		__m128i a = _mm_loadu_si128((const __m128i *)(const void *)src);
		a = _mm_shuffle_epi32(a, _MM_SHUFFLE(0, 1, 2, 3));
		a = _mm_or_si128(a, alpha_ff);
		_mm_storeu_si128((__m128i *)(void *)dst, a);
	}
	row_rgba32_opaque_reverse_portable(rgba, dst, pixels - x);
}
#endif

static void convert_rgba32_rows(
	row_converter_t convert_row, const uint8_t *rgba, uint8_t *dst,
	uint32_t width, uint32_t height, int flip_y, int allow_flat)
{
	if (allow_flat && !flip_y && width > 0 && height > 0 &&
	    width <= UINT32_MAX / height) {
		convert_row(rgba, dst, width * height);
		return;
	}
	for (uint32_t y = 0; y < height; y++) {
		uint32_t source_row = flip_y ? height - y - 1u : y;
		convert_row(rgba + (size_t)source_row * width * 4u,
			dst + (size_t)y * width * 4u, width);
	}
}

void kiki_rgba_to_rgba32_opaque_portable(
	const uint8_t *rgba, uint8_t *dst, uint32_t width, uint32_t height,
	int flip_y)
{
	convert_rgba32_rows(row_rgba32_opaque_portable, rgba, dst,
		width, height, flip_y, 1);
}

void kiki_rgba_to_rgba32_opaque(
	const uint8_t *rgba, uint8_t *dst, uint32_t width, uint32_t height,
	int flip_y)
{
#if defined(__x86_64__) || defined(_M_X64)
	convert_rgba32_rows(row_rgba32_opaque_sse2, rgba, dst,
		width, height, flip_y, 1);
#else
	convert_rgba32_rows(row_rgba32_opaque_portable, rgba, dst,
		width, height, flip_y, 1);
#endif
}

void kiki_rgba_to_rgba32_opaque_rotated_180_portable(
	const uint8_t *rgba, uint8_t *dst, uint32_t width, uint32_t height,
	int flip_y)
{
	convert_rgba32_rows(row_rgba32_opaque_reverse_portable, rgba, dst,
		width, height, !flip_y, 0);
}

void kiki_rgba_to_rgba32_opaque_rotated_180(
	const uint8_t *rgba, uint8_t *dst, uint32_t width, uint32_t height,
	int flip_y)
{
#if defined(__x86_64__) || defined(_M_X64)
	convert_rgba32_rows(row_rgba32_opaque_reverse_sse2, rgba, dst,
		width, height, !flip_y, 0);
#else
	convert_rgba32_rows(row_rgba32_opaque_reverse_portable, rgba, dst,
		width, height, !flip_y, 0);
#endif
}
