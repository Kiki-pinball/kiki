#include "api/kiki_coil_ring.h"

#include <string.h>

void kiki_coil_ring_init(kiki_coil_ring_t *ring)
{
	if (!ring)
		return;
	memset(ring, 0, sizeof(*ring));
	atomic_init(&ring->head, 0);
	atomic_init(&ring->tail, 0);
	atomic_init(&ring->next_sequence, 1);
	atomic_init(&ring->dropped_count, 0);
}

kiki_coil_ring_result_t kiki_coil_ring_push(
	kiki_coil_ring_t *ring,
	uint32_t manual_id,
	uint32_t value,
	uint32_t duration_ms)
{
	if (!ring || value > UINT8_MAX || (value == 0 && duration_ms != 0))
		return KIKI_COIL_RING_INVALID;
	uint_least32_t head = atomic_load_explicit(&ring->head, memory_order_relaxed);
	uint_least32_t tail = atomic_load_explicit(&ring->tail, memory_order_acquire);
	if ((uint_least32_t)(head - tail) >= KIKI_COIL_RING_CAPACITY) {
		atomic_fetch_add_explicit(&ring->dropped_count, 1, memory_order_relaxed);
		return KIKI_COIL_RING_FULL;
	}
	kiki_coil_event_t *event = &ring->events[head % KIKI_COIL_RING_CAPACITY];
	event->struct_size = (uint32_t)sizeof(*event);
	event->manual_id = manual_id;
	event->value = value;
	event->duration_ms = duration_ms;
	event->sequence = atomic_fetch_add_explicit(
		&ring->next_sequence, 1, memory_order_relaxed);
	atomic_store_explicit(&ring->head, head + 1, memory_order_release);
	return KIKI_COIL_RING_PUSHED;
}

size_t kiki_coil_ring_poll(
	kiki_coil_ring_t *ring, kiki_coil_event_t *events, size_t capacity)
{
	if (!ring || !events || capacity == 0)
		return 0;
	uint_least32_t tail = atomic_load_explicit(&ring->tail, memory_order_relaxed);
	uint_least32_t head = atomic_load_explicit(&ring->head, memory_order_acquire);
	size_t count = (size_t)(uint_least32_t)(head - tail);
	if (count > capacity)
		count = capacity;
	for (size_t index = 0; index < count; ++index)
		events[index] = ring->events[(tail + (uint_least32_t)index) %
		                            KIKI_COIL_RING_CAPACITY];
	atomic_store_explicit(
		&ring->tail, tail + (uint_least32_t)count, memory_order_release);
	return count;
}

size_t kiki_coil_ring_pending(kiki_coil_ring_t *ring)
{
	if (!ring)
		return 0;
	uint_least32_t head = atomic_load_explicit(&ring->head, memory_order_acquire);
	uint_least32_t tail = atomic_load_explicit(&ring->tail, memory_order_acquire);
	return (size_t)(uint_least32_t)(head - tail);
}

uint64_t kiki_coil_ring_dropped(kiki_coil_ring_t *ring)
{
	return ring ? (uint64_t)atomic_load_explicit(
		&ring->dropped_count, memory_order_relaxed) : 0;
}
