#ifndef KIKI_AUDIO_RING_H
#define KIKI_AUDIO_RING_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_AUDIO_RING_SAMPLE_RATE 44100u
#define KIKI_AUDIO_RING_CHANNELS 2u
#define KIKI_AUDIO_RING_FRAME_BYTES 4u
#define KIKI_AUDIO_RING_CAPACITY 16384u

#if (KIKI_AUDIO_RING_CAPACITY & (KIKI_AUDIO_RING_CAPACITY - 1u)) != 0
#error "KIKI_AUDIO_RING_CAPACITY must be a power of two"
#endif

/*
 * A fixed-capacity SPSC ring for interleaved stereo S16_LE PCM frames.
 *
 * One producer and one consumer may call write/read concurrently. Neither
 * operation allocates, takes an OS lock, sleeps, or waits for its peer. When
 * incoming PCM would exceed capacity, write advances the read cursor and the
 * oldest frames are discarded. A write_begin/write_end seqlock fence pair and
 * bounded retry loop prevent the consumer from returning frames while the
 * producer is overwriting them, without per-frame atomic RMWs.
 *
 * Reset may run concurrently from one control thread. It gates new operations
 * and waits only for operations already in flight; producer and consumer calls
 * encountering a reset return zero rather than wait. The caller owns the ring
 * storage and must call init once before any other operation.
 */

typedef struct {
	uint32_t sample_rate;
	uint32_t channels;
	uint32_t frame_bytes;
	uint32_t capacity_frames;
	uint32_t queued_frames;
	uint32_t high_water_frames;
	uint64_t write_calls;
	uint64_t read_calls;
	uint64_t produced_frames;
	uint64_t consumed_frames;
	uint64_t overrun_frames;
	uint64_t underrun_frames;
} kiki_audio_ring_stats_t;

typedef struct {
	/* Control / reset gate on its own cache line. */
	atomic_uint_least64_t generation;
	uint8_t pad_control[56];

	/* Producer-owned hot state on its own cache line. */
	atomic_uint_least64_t write_begin;
	atomic_uint_least64_t write_end;
	atomic_uint_least32_t active_producers;
	atomic_uint_least32_t high_water_frames;
	atomic_uint_least64_t write_calls;
	atomic_uint_least64_t produced_frames;
	atomic_uint_least64_t overrun_frames;
	uint8_t pad_producer[16];

	/* Consumer-owned hot state (read_index may also be CAS-advanced by
	 * producer on drop-oldest overflow) on its own cache line. */
	atomic_uint_least64_t read_index;
	atomic_uint_least32_t active_consumers;
	atomic_uint_least64_t read_calls;
	atomic_uint_least64_t consumed_frames;
	atomic_uint_least64_t underrun_frames;
	uint8_t pad_consumer[24];

	/* Contiguous packed stereo S16_LE frames (64 KiB). */
	atomic_uint_least32_t frames[KIKI_AUDIO_RING_CAPACITY];
} kiki_audio_ring_t;

void kiki_audio_ring_init(kiki_audio_ring_t *ring);
void kiki_audio_ring_reset(kiki_audio_ring_t *ring);

/* Returns frame_count on success. A zero return means invalid input or reset. */
size_t kiki_audio_ring_write(
	kiki_audio_ring_t *ring, const int16_t *interleaved, size_t frame_count);

/* Returns available frames up to frame_capacity; the caller zero-fills shortfall. */
size_t kiki_audio_ring_read(
	kiki_audio_ring_t *ring, int16_t *interleaved, size_t frame_capacity);

size_t kiki_audio_ring_pending(kiki_audio_ring_t *ring);
void kiki_audio_ring_get_stats(
	kiki_audio_ring_t *ring, kiki_audio_ring_stats_t *stats);

/* True when this target implements every atomic used on the hot path lock-free. */
int kiki_audio_ring_is_lock_free(kiki_audio_ring_t *ring);

#ifdef __cplusplus
}
#endif

#endif
