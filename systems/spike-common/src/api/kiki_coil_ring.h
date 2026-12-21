#ifndef KIKI_COIL_RING_H
#define KIKI_COIL_RING_H

#include "api/kiki_runtime.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_COIL_RING_CAPACITY 256u

typedef enum {
	KIKI_COIL_RING_FULL = -1,
	KIKI_COIL_RING_INVALID = -2,
	KIKI_COIL_RING_PUSHED = 1,
} kiki_coil_ring_result_t;

/* Single designated producer, single designated consumer. The guest UART ring
 * and the host-reflex ring have different producers but never share one ring.
 * Coil fires are intentionally never de-duplicated: repeated equal pulses are
 * separate physical impulses and must reach the 1 kHz physics loop. */
typedef struct {
	atomic_uint_least32_t head;
	atomic_uint_least32_t tail;
	atomic_uint_least64_t next_sequence;
	atomic_uint_least64_t dropped_count;
	kiki_coil_event_t events[KIKI_COIL_RING_CAPACITY];
} kiki_coil_ring_t;

void kiki_coil_ring_init(kiki_coil_ring_t *ring);
kiki_coil_ring_result_t kiki_coil_ring_push(
	kiki_coil_ring_t *ring,
	uint32_t manual_id,
	uint32_t value,
	uint32_t duration_ms);
size_t kiki_coil_ring_poll(
	kiki_coil_ring_t *ring, kiki_coil_event_t *events, size_t capacity);
size_t kiki_coil_ring_pending(kiki_coil_ring_t *ring);
uint64_t kiki_coil_ring_dropped(kiki_coil_ring_t *ring);

#ifdef __cplusplus
}
#endif

#endif
