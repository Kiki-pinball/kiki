#ifndef KIKI_RGB24_H
#define KIKI_RGB24_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Convert a width x height RGBA8 image to tightly packed, top-down RGB24,
 * dropping alpha. `bottom_up` says the source's first row is the image's
 * bottom row, as in a GL readback. Neither buffer needs any alignment; they
 * must not overlap. Uses SSSE3 when the host CPU has it. */
void kiki_rgba_to_rgb24(
	const uint8_t *rgba, uint8_t *rgb, uint32_t width, uint32_t height,
	int bottom_up);

/* The portable implementation, exposed so tests can check it on hosts where
 * kiki_rgba_to_rgb24 selects a vector path. */
void kiki_rgba_to_rgb24_portable(
	const uint8_t *rgba, uint8_t *rgb, uint32_t width, uint32_t height,
	int bottom_up);

/* Convert RGBA8 to tightly packed, top-down RGB24 rotated 180 degrees in a
 * single pass (reversing both axes relative to kiki_rgba_to_rgb24). */
void kiki_rgba_to_rgb24_rotated_180(
	const uint8_t *rgba, uint8_t *rgb, uint32_t width, uint32_t height,
	int bottom_up);

void kiki_rgba_to_rgb24_rotated_180_portable(
	const uint8_t *rgba, uint8_t *rgb, uint32_t width, uint32_t height,
	int bottom_up);

/* Copy a width x height RGBA8 image to tightly packed opaque RGBA32 (forcing
 * alpha to 0xff). `flip_y` reverses row order when source and destination
 * origins differ. Neither buffer needs alignment; they must not overlap. */
void kiki_rgba_to_rgba32_opaque(
	const uint8_t *rgba, uint8_t *dst, uint32_t width, uint32_t height,
	int flip_y);

void kiki_rgba_to_rgba32_opaque_portable(
	const uint8_t *rgba, uint8_t *dst, uint32_t width, uint32_t height,
	int flip_y);

void kiki_rgba_to_rgba32_opaque_rotated_180(
	const uint8_t *rgba, uint8_t *dst, uint32_t width, uint32_t height,
	int flip_y);

void kiki_rgba_to_rgba32_opaque_rotated_180_portable(
	const uint8_t *rgba, uint8_t *dst, uint32_t width, uint32_t height,
	int flip_y);

#ifdef __cplusplus
}
#endif

#endif
