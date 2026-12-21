#ifndef KIKI_VIDEO_PIXELS_H
#define KIKI_VIDEO_PIXELS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Preserve Kiki's legacy H.264 presentation exactly: limited-range BT.601
 * integer conversion, nearest 2x2 chroma samples and opaque RGBA output.
 * This is a compatibility transform, not a color-metadata-aware converter:
 * it deliberately does not select BT.709 or full-range math from the stream.
 *
 * All planes must have positive strides large enough for their visible rows.
 * The caller owns readable plane storage and a separate writable output buffer.
 * Returns 0 on success, or -1 for invalid dimensions, strides or output size;
 * invalid arguments leave the output untouched. */
int kiki_video_convert_i420_to_rgba(const uint8_t *const planes[3],
	const int strides[3], uint32_t width, uint32_t height,
	uint8_t *rgba, size_t rgba_bytes);

#ifdef __cplusplus
}
#endif

#endif
