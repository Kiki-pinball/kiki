#ifndef KIKI_DISPLAY_FRAME_H
#define KIKI_DISPLAY_FRAME_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_DISPLAY_FRAME_DEFAULT_WIDTH 1920u
#define KIKI_DISPLAY_FRAME_DEFAULT_HEIGHT 1080u
#define KIKI_DISPLAY_FRAME_BYTES_PER_PIXEL 3u
#define KIKI_DISPLAY_FRAME_SLOT_COUNT 3u

/*
 * A three-slot latest-frame store for tightly packed, top-left-origin pixels
 * of a fixed size (three bytes for RGB24, one for a DMD shade).
 *
 * One producer may call publish while one serialized consumer calls read.
 * Publish has a fixed three-slot search and never waits for the consumer. If
 * every slot is occupied, publish replaces the oldest unread frame. Read
 * snapshots the newest published sequence and either copies that complete
 * frame or copies nothing. Older unread frames are released after a successful
 * read. A dropped frame therefore indicates use outside the documented single
 * producer/single consumer contract rather than ordinary consumer cadence.
 *
 * Reset may run concurrently from one control thread. It gates new operations
 * and waits for operations already in flight. Destroy requires producer,
 * consumer, and reset callers to have stopped because it releases storage.
 */

typedef struct {
	uint32_t width;
	uint32_t height;
	uint32_t bytes_per_pixel;
	uint32_t stride_bytes;
	size_t frame_bytes;
} kiki_display_frame_info_t;

typedef struct {
	uint64_t published_frames;
	uint64_t read_frames;
	uint64_t dropped_frames;
	uint64_t superseded_frames;
	uint64_t latest_sequence;
	uint32_t ready_frames;
} kiki_display_frame_stats_t;

typedef struct {
	atomic_uint_least32_t state;
	atomic_uint_least64_t sequence;
	uint64_t presented_us;
	uint8_t *pixels;
} kiki_display_frame_slot_t;

typedef struct {
	kiki_display_frame_info_t info;
	atomic_uint_least64_t generation;
	atomic_uint_least32_t active_producers;
	atomic_uint_least32_t active_consumers;
	atomic_uint_least32_t write_in_progress;
	atomic_uint_least64_t next_sequence;
	atomic_uint_least64_t latest_sequence;
	atomic_uint_least64_t published_frames;
	atomic_uint_least64_t read_frames;
	atomic_uint_least64_t dropped_frames;
	atomic_uint_least64_t superseded_frames;
	kiki_display_frame_slot_t slots[KIKI_DISPLAY_FRAME_SLOT_COUNT];
	int initialized;
} kiki_display_frame_store_t;

typedef struct {
	kiki_display_frame_store_t *store;
	kiki_display_frame_slot_t *slot;
	uint8_t *pixels;
	size_t frame_bytes;
	int replaced;
} kiki_display_frame_write_t;

/* Returns non-zero after initializing metadata; slot buffers allocate lazily on first write. */
int kiki_display_frame_init(
	kiki_display_frame_store_t *store, uint32_t width, uint32_t height,
	uint32_t bytes_per_pixel);

/* Safe against concurrent publish/read; clears sequences and statistics. */
void kiki_display_frame_reset(kiki_display_frame_store_t *store);

/* Requires all concurrent users to have stopped. */
void kiki_display_frame_destroy(kiki_display_frame_store_t *store);

/*
 * Claims a write slot so the single producer can write pixels directly into
 * the triple-buffer without an intermediate copy. At most one write claim may
 * be outstanding at a time (the returned handle is non-copyable). Returns one
 * on success (caller must finish with commit_write or abort_write), or zero
 * when invalid, resetting, already claimed, or dropped; on zero return,
 * *out_write is left untouched so an active handle is never clobbered.
 */
int kiki_display_frame_begin_write(
	kiki_display_frame_store_t *store, size_t frame_bytes,
	kiki_display_frame_write_t *out_write);

/* Publishes a claimed write slot with presented_us and clears *write. */
void kiki_display_frame_commit_write(
	kiki_display_frame_write_t *write, uint64_t presented_us);

/* Releases a claimed write slot without publishing and clears *write. */
void kiki_display_frame_abort_write(kiki_display_frame_write_t *write);

/* Returns one when published, or zero when invalid, resetting, or dropped. */
int kiki_display_frame_publish(
	kiki_display_frame_store_t *store, const uint8_t *pixels, size_t frame_bytes,
	uint64_t presented_us);

/*
 * Returns one and copies a complete frame on success, zero when no newer frame
 * is available, or -1 when capacity is too small. A -1 return does not modify
 * pixels, sequence_out, or presented_us_out and leaves the frame available for
 * a retry.
 */
int kiki_display_frame_read(
	kiki_display_frame_store_t *store, uint64_t after_sequence, uint8_t *pixels,
	size_t capacity, uint64_t *sequence_out,
	uint64_t *presented_us_out);

void kiki_display_frame_get_info(
	const kiki_display_frame_store_t *store, kiki_display_frame_info_t *info);
void kiki_display_frame_get_stats(
	kiki_display_frame_store_t *store, kiki_display_frame_stats_t *stats);

/* True when every atomic used by publish/read is lock-free on this target. */
int kiki_display_frame_is_lock_free(kiki_display_frame_store_t *store);

/* Rotate a tightly packed RGB24 frame by 180 degrees: source pixel i lands at
 * destination pixel n-1-i, which reverses both axes at once, so the frame's
 * width and height are not needed. The buffers must not overlap. */
void kiki_display_frame_rotate_180_rgb24(
	uint8_t *destination, const uint8_t *source, size_t pixel_count);

/* Rotate a tightly packed RGBA32 frame by 180 degrees. Buffers must not overlap. */
void kiki_display_frame_rotate_180_rgba32(
	uint8_t *destination, const uint8_t *source, size_t pixel_count);

#ifdef __cplusplus
}
#endif

#endif
