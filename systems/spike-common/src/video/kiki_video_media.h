#ifndef KIKI_VIDEO_MEDIA_H
#define KIKI_VIDEO_MEDIA_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "host/host_fs.h"

typedef struct kiki_video_media kiki_video_media_t;
typedef struct kiki_video_media_frame {
	uint8_t *rgba;
	uint32_t width, height;
	int64_t pts_ns;
} kiki_video_media_frame_t;

/* Caller-provided SIMD-aligned RGBA allocator (used by kiki_video_decoder to
 * share bounded idle buffers under the frame-store memory budget). */
typedef struct kiki_video_media_rgba_allocator {
	void *context;
	uint8_t *(*acquire)(void *context, size_t alloc_bytes);
} kiki_video_media_rgba_allocator_t;

/* Extended decoded frame for host consumers (e.g. kiki_video_decoder) that can
 * accept a zero-copy native surface (D3D11 BGRA8 on Windows, DRM PRIME NV12
 * DMA-BUF on Linux, BGRA8 IOSurface on macOS) or a stride-aligned, caller-owned
 * RGBA8 buffer without an extra full-frame copy. */
typedef struct kiki_video_media_decoded_frame {
	uint8_t *rgba;
	uint32_t stride_bytes;
	uint32_t rgba_bytes;
	size_t rgba_alloc_bytes;
	void *d3d11_texture;
	void *d3d11_owner;
	void (*retain_d3d11)(void *owner);
	void (*release_d3d11)(void *owner_or_texture);
	void (*discard_d3d11)(void *owner_or_texture);
	uint64_t d3d11_surface_id;
	void *native_frame;
	void (*release_native_frame)(void *native_frame);
	uint32_t native_frame_kind;
	uint32_t storage_bytes;
	uint32_t width, height;
	int64_t pts_ns;
} kiki_video_media_decoded_frame_t;

/* The caller retains immutable input bytes until close. Calls on one media
 * object must be serialized; independent objects may decode concurrently. */
kiki_video_media_t *kiki_video_media_open(const uint8_t *bytes, size_t length);
kiki_video_media_t *kiki_video_media_open_with_device(
	const uint8_t *bytes, size_t length, void *hw_device);
void kiki_video_media_dimensions(const kiki_video_media_t *media,
	uint16_t *width, uint16_t *height);
/* Takes ownership of an already-authorized seekable file, including on failure.
 * Input buffering is bounded independently of the file length. */
kiki_video_media_t *kiki_video_media_open_file(FILE *file);
/* The same for a clip that is one member of a ROM-set archive: only the
 * extent's bytes are read. NULL or an unbounded extent means the whole file. */
kiki_video_media_t *kiki_video_media_open_file_extent(
	FILE *file, const kiki_host_fs_extent_t *extent);
/* Same as kiki_video_media_open_file_extent, optionally enabling hardware
 * decode (D3D11VA on Windows with an ID3D11Device*, VA-API on Linux with a DRM
 * render node path string, or VideoToolbox on macOS with a non-NULL sentinel).
 * Falls back to software decoding cleanly when unavailable or unsupported. */
kiki_video_media_t *kiki_video_media_open_file_extent_with_device(
	FILE *file, const kiki_host_fs_extent_t *extent, void *hw_device);
/* Non-zero while hardware D3D11 decoding is active on this clip. */
int kiki_video_media_using_d3d11(const kiki_video_media_t *media);
/* Non-zero while any hardware backend (D3D11, VA-API, or VideoToolbox) is active. */
int kiki_video_media_using_hardware(const kiki_video_media_t *media);
/* Switch an active hardware-decoded clip to software decoding and resume from
 * the current playback position. Safe to call repeatedly (no-op if already SW). */
int kiki_video_media_disable_hardware(kiki_video_media_t *media);
/* Same as kiki_video_media_disable_hardware, but replays the most recently
 * committed frame in software (used when the renderer rejected a native frame
 * after it was published, so even a 1-frame clip displays in software). */
int kiki_video_media_disable_hardware_replay_last(kiki_video_media_t *media);
/* SIMD-aligned RGBA allocation helpers matching FFmpeg's swscale alignment. */
uint8_t *kiki_video_media_aligned_alloc(size_t bytes);
void kiki_video_media_aligned_free(void *ptr);
void kiki_video_media_io_stats(const kiki_video_media_t *media,
	uint64_t *bytes_read, uint32_t *largest_read);
void kiki_video_media_close(kiki_video_media_t *media);
int64_t kiki_video_media_duration(const kiki_video_media_t *media);
int kiki_video_media_seek(kiki_video_media_t *media, int64_t position_ns);
/* 1 = frame, 0 = EOF, -1 = error. The caller frees frame.rgba. */
int kiki_video_media_next(kiki_video_media_t *media, kiki_video_media_frame_t *frame);
/* 1 = frame, 0 = EOF, -1 = error. Caller releases d3d11_owner (or
 * d3d11_texture when d3d11_owner is NULL) via release_d3d11, or aligned rgba
 * via kiki_video_media_aligned_free (or its allocator cache). allocator may be
 * NULL to allocate directly with kiki_video_media_aligned_alloc. Call
 * kiki_video_media_commit_pts() only after the frame is published/delivered so
 * hardware fallback never skips an undelivered frame. */
int kiki_video_media_next_frame(kiki_video_media_t *media,
	const kiki_video_media_rgba_allocator_t *allocator,
	kiki_video_media_decoded_frame_t *frame);
void kiki_video_media_commit_pts(kiki_video_media_t *media, int64_t pts_ns);

#endif
