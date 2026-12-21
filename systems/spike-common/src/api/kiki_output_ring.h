#ifndef KIKI_OUTPUT_RING_H
#define KIKI_OUTPUT_RING_H

#include "api/kiki_runtime.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * A fixed-capacity, single-producer/single-consumer queue for transferring
 * hardware outputs from the emulation worker to the host polling thread.
 *
 * The producer owns the de-duplication table. The consumer only reads queued
 * events, so neither operation allocates or takes an OS lock. When the queue is
 * full the new event is dropped and its de-duplication state is not committed;
 * retrying that value after the consumer makes room will therefore enqueue it.
 */
/*
 * A single SPIKE-2 lamp refresh can publish more than 256 distinct transitions
 * before the host polling thread runs. Keep enough headroom for several complete
 * machine-output frames so a presentation burst cannot overflow between polls.
 */
#define KIKI_OUTPUT_RING_CAPACITY 1024u
#define KIKI_OUTPUT_RING_DEDUP_CAPACITY 512u
#define KIKI_OUTPUT_LEVEL_LAMPS 1024u
#define KIKI_OUTPUT_LEVEL_GI 1024u

typedef enum {
	KIKI_OUTPUT_RING_FULL = -1,
	KIKI_OUTPUT_RING_INVALID = -2,
	KIKI_OUTPUT_RING_DEDUPLICATED = 0,
	KIKI_OUTPUT_RING_PUSHED = 1,
	KIKI_OUTPUT_RING_COALESCED = 2,
} kiki_output_ring_result_t;

typedef struct {
	uint32_t kind;
	uint32_t manual_id;
	uint32_t value;
	/* Part of the dedup key, not decoration: the same level reached by ramping
	 * and by snapping are different events to a renderer, and comparing only
	 * `value` would drop the second one silently. */
	uint32_t fade;
	uint32_t fade_time;
	uint8_t occupied;
	/* Lamps, GI and motors are absolute states, so a push that meets a full
	 * ring parks the newest value here instead of losing it; the producer's
	 * next push enqueues it once the consumer has made room. Coils are pulses
	 * and are never parked. */
	uint8_t pending;
	uint32_t pending_value;
	uint32_t pending_fade;
	uint32_t pending_fade_time;
} kiki_output_ring_state_t;

/* Lamps and GI are absolute states: the ring keeps their current level here
 * instead of queueing events, interpolating the fade the node board would
 * render. `start_ms` anchors the fade to the producer's clock. */
typedef struct {
	uint8_t start; /* Presentation anchor: rounding must not jump on retarget. */
	uint8_t target;
	uint8_t masked; /* Output gate only; the underlying fade keeps running. */
	uint32_t start_q16; /* Preserve sub-byte progress across fade restarts. */
	uint32_t fade_ms;
	uint64_t start_ms;
} kiki_output_level_t;

typedef struct {
	atomic_uint_least32_t head;
	atomic_uint_least32_t tail;
	atomic_uint_least64_t next_sequence;
	atomic_uint_least64_t dropped_count;
	atomic_uint_least64_t dropped_lamp_count;
	atomic_uint_least64_t dropped_gi_count;
	atomic_uint_least64_t coalesced_count;
	atomic_uint_least32_t lamp_level_bound;
	atomic_uint_least32_t gi_level_bound;
	uint32_t pending_count;
	kiki_output_level_t lamp_levels[KIKI_OUTPUT_LEVEL_LAMPS];
	kiki_output_level_t gi_levels[KIKI_OUTPUT_LEVEL_GI];
	kiki_output_event_t events[KIKI_OUTPUT_RING_CAPACITY];
	kiki_output_ring_state_t states[KIKI_OUTPUT_RING_DEDUP_CAPACITY];
} kiki_output_ring_t;

void kiki_output_ring_init(kiki_output_ring_t *ring);
/* Re-anchor copied lamp/GI fades after a same-session checkpoint restore.
 * Caller excludes both producers and consumers; levels/masks stay unchanged. */
void kiki_output_ring_rebase_clock(
	kiki_output_ring_t *ring, uint64_t captured_ms, uint64_t restored_ms);
/* Forget the last motor value the dedup table recorded, so the next push of
 * each motor is enqueued even when it repeats that value. A checkpoint restore
 * rewinds this table to the capture, but not what the host last received, so
 * a re-published motor state would otherwise be dropped as a duplicate.
 * Occupancy is kept so probe chains stay intact. Caller excludes producers. */
void kiki_output_ring_forget_motors(kiki_output_ring_t *ring);
kiki_output_ring_result_t kiki_output_ring_push(
	kiki_output_ring_t *ring, uint32_t kind, uint32_t manual_id, uint32_t value,
	uint32_t fade, uint32_t fade_time, uint64_t now_ms);

/* Set an independent lamp/GI output gate without replacing or retiming its fade.
 * Returns PUSHED on change, DEDUPLICATED on repeat, INVALID for other kinds/IDs. */
kiki_output_ring_result_t kiki_output_ring_set_lamp_mask(
	kiki_output_ring_t *ring, uint32_t kind, uint32_t manual_id, uint8_t masked);

/* Interpolated lamp and GI levels at `now_ms`. Fills up to lamp_capacity /
 * gi_capacity entries indexed by manual id, reports the write sequence and how
 * many fades are still running. Safe beside the producer: entries are small
 * plain fields, read approximately like the io stats. */
void kiki_output_ring_read_levels(
	kiki_output_ring_t *ring, uint64_t now_ms,
	uint8_t *lamps, size_t lamp_capacity,
	uint8_t *gi, size_t gi_capacity,
	uint64_t *sequence, uint32_t *active_fades);
size_t kiki_output_ring_poll(
	kiki_output_ring_t *ring, kiki_output_event_t *events, size_t capacity);
size_t kiki_output_ring_pending(kiki_output_ring_t *ring);
uint64_t kiki_output_ring_dropped(kiki_output_ring_t *ring);
uint64_t kiki_output_ring_dropped_kind(
	kiki_output_ring_t *ring, uint32_t kind);

uint64_t kiki_output_ring_coalesced(kiki_output_ring_t *ring);

#ifdef __cplusplus
}
#endif

#endif
