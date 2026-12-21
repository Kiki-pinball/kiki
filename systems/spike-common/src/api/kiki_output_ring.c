#include "api/kiki_output_ring.h"

#include <string.h>

static uint32_t state_hash(uint32_t kind, uint32_t manual_id)
{
	uint32_t hash = manual_id * UINT32_C(0x9e3779b1);
	hash ^= kind * UINT32_C(0x85ebca6b);
	hash ^= hash >> 16;
	return hash;
}

static kiki_output_ring_state_t *find_state(
	kiki_output_ring_t *ring, uint32_t kind, uint32_t manual_id)
{
	uint32_t start = state_hash(kind, manual_id) % KIKI_OUTPUT_RING_DEDUP_CAPACITY;
	for (uint32_t offset = 0; offset < KIKI_OUTPUT_RING_DEDUP_CAPACITY; ++offset) {
		kiki_output_ring_state_t *state =
			&ring->states[(start + offset) % KIKI_OUTPUT_RING_DEDUP_CAPACITY];
		if ((!state->occupied && !state->pending) ||
		    (state->kind == kind && state->manual_id == manual_id))
			return state;
	}
	return NULL;
}

void kiki_output_ring_init(kiki_output_ring_t *ring)
{
	if (!ring)
		return;
	memset(ring, 0, sizeof(*ring));
	atomic_init(&ring->head, 0);
	atomic_init(&ring->tail, 0);
	atomic_init(&ring->next_sequence, 1);
	atomic_init(&ring->dropped_count, 0);
	atomic_init(&ring->dropped_lamp_count, 0);
	atomic_init(&ring->dropped_gi_count, 0);
	atomic_init(&ring->coalesced_count, 0);
	atomic_init(&ring->lamp_level_bound, 0);
	atomic_init(&ring->gi_level_bound, 0);
}

static int ring_space(kiki_output_ring_t *ring, uint_least32_t *head)
{
	*head = atomic_load_explicit(&ring->head, memory_order_relaxed);
	uint_least32_t tail = atomic_load_explicit(&ring->tail, memory_order_acquire);
	return (uint_least32_t)(*head - tail) < KIKI_OUTPUT_RING_CAPACITY;
}

void kiki_output_ring_rebase_clock(
	kiki_output_ring_t *ring, uint64_t captured_ms, uint64_t restored_ms)
{
	if (!ring)
		return;
	for (size_t group = 0; group < 2u; ++group) {
		kiki_output_level_t *levels = group ? ring->gi_levels : ring->lamp_levels;
		size_t count = group ? KIKI_OUTPUT_LEVEL_GI : KIKI_OUTPUT_LEVEL_LAMPS;
		for (size_t i = 0; i < count; ++i) {
			if (!levels[i].fade_ms)
				continue;
			uint64_t age = captured_ms >= levels[i].start_ms
				? captured_ms - levels[i].start_ms : 0;
			levels[i].start_ms = restored_ms >= age ? restored_ms - age : 0;
		}
	}
}

void kiki_output_ring_forget_motors(kiki_output_ring_t *ring)
{
	if (!ring)
		return;
	/* fade_time is part of the dedup key, and a motor push carries 0 or an
	 * LP line's wire fade count, never UINT32_MAX, so the next push always
	 * differs. The value itself can't serve: stepper positions span int32. */
	for (uint32_t i = 0; i < KIKI_OUTPUT_RING_DEDUP_CAPACITY; ++i)
		if (ring->states[i].occupied &&
		    ring->states[i].kind == KIKI_OUTPUT_MOTOR)
			ring->states[i].fade_time = UINT32_MAX;
}

static void enqueue_event(
	kiki_output_ring_t *ring, uint_least32_t head, uint32_t kind,
	uint32_t manual_id, uint32_t value, uint32_t fade, uint32_t fade_time,
	kiki_output_ring_state_t *state)
{
	kiki_output_event_t *event = &ring->events[head % KIKI_OUTPUT_RING_CAPACITY];
	event->struct_size = (uint32_t)sizeof(*event);
	event->kind = kind;
	event->manual_id = manual_id;
	event->value = value;
	event->fade = fade;
	event->fade_time = fade_time;
	event->fade_ms = fade_time * KIKI_LAMP_FADE_MS_PER_COUNT;
	event->sequence = atomic_fetch_add_explicit(
		&ring->next_sequence, 1, memory_order_relaxed);
	if (state) {
		state->kind = kind;
		state->manual_id = manual_id;
		state->value = value;
		state->fade = fade;
		state->fade_time = fade_time;
		state->occupied = 1;
	}
	atomic_store_explicit(&ring->head, head + 1, memory_order_release);
}

static void flush_pending(kiki_output_ring_t *ring)
{
	if (!ring->pending_count)
		return;
	for (uint32_t i = 0;
	     i < KIKI_OUTPUT_RING_DEDUP_CAPACITY && ring->pending_count; ++i) {
		kiki_output_ring_state_t *state = &ring->states[i];
		if (!state->pending)
			continue;
		uint_least32_t head;
		if (!ring_space(ring, &head))
			return;
		state->pending = 0;
		ring->pending_count--;
		enqueue_event(ring, head, state->kind, state->manual_id,
			state->pending_value, state->pending_fade,
			state->pending_fade_time, state);
	}
}

static uint32_t level_at_q16(const kiki_output_level_t *entry, uint64_t now_ms)
{
	uint32_t target = (uint32_t)entry->target << 16;
	if (entry->fade_ms == 0)
		return target;
	if (now_ms <= entry->start_ms)
		return entry->start_q16;
	uint64_t elapsed = now_ms - entry->start_ms;
	if (elapsed >= entry->fade_ms)
		return target;
	int32_t span = (int32_t)target - (int32_t)entry->start_q16;
	return (uint32_t)((int32_t)entry->start_q16 +
		(int32_t)(span * (int64_t)elapsed / entry->fade_ms));
}

static uint8_t level_at(const kiki_output_level_t *entry, uint64_t now_ms)
{
	/* Quantize only for the host, retaining the previous rounding toward the
	 * presentation start. Reversing a fractional fade preserves its byte at
	 * the command boundary rather than jumping a level due to new rounding. */
	int32_t delta = (int32_t)level_at_q16(entry, now_ms) -
		((int32_t)entry->start << 16);
	return (uint8_t)((int32_t)entry->start + delta / 65536);
}

static kiki_output_level_t *find_level(
	kiki_output_ring_t *ring, uint32_t kind, uint32_t manual_id)
{
	if (kind == KIKI_OUTPUT_LAMP && manual_id < KIKI_OUTPUT_LEVEL_LAMPS)
		return &ring->lamp_levels[manual_id];
	if (kind == KIKI_OUTPUT_GI && manual_id < KIKI_OUTPUT_LEVEL_GI)
		return &ring->gi_levels[manual_id];
	return NULL;
}

static void note_level_bound(
	kiki_output_ring_t *ring, uint32_t kind, uint32_t manual_id)
{
	atomic_uint_least32_t *bound = kind == KIKI_OUTPUT_LAMP
		? &ring->lamp_level_bound : &ring->gi_level_bound;
	uint_least32_t needed = (uint_least32_t)(manual_id + 1u);
	if (atomic_load_explicit(bound, memory_order_relaxed) < needed)
		atomic_store_explicit(bound, needed, memory_order_release);
}

kiki_output_ring_result_t kiki_output_ring_set_lamp_mask(
	kiki_output_ring_t *ring, uint32_t kind, uint32_t manual_id, uint8_t masked)
{
	if (!ring)
		return KIKI_OUTPUT_RING_INVALID;
	kiki_output_level_t *entry = find_level(ring, kind, manual_id);
	if (!entry)
		return KIKI_OUTPUT_RING_INVALID;
	masked = masked != 0;
	if (entry->masked == masked)
		return KIKI_OUTPUT_RING_DEDUPLICATED;
	entry->masked = masked;
	note_level_bound(ring, kind, manual_id);
	atomic_fetch_add_explicit(&ring->next_sequence, 1, memory_order_release);
	return KIKI_OUTPUT_RING_PUSHED;
}

kiki_output_ring_result_t kiki_output_ring_push(
	kiki_output_ring_t *ring, uint32_t kind, uint32_t manual_id, uint32_t value,
	uint32_t fade, uint32_t fade_time, uint64_t now_ms)
{
	if (!ring || (kind != KIKI_OUTPUT_LAMP && kind != KIKI_OUTPUT_GI &&
	              kind != KIKI_OUTPUT_COIL && kind != KIKI_OUTPUT_MOTOR))
		return KIKI_OUTPUT_RING_INVALID;

	kiki_output_level_t *entry = find_level(ring, kind, manual_id);
	if (entry) {
		kiki_output_ring_state_t *state = find_state(ring, kind, manual_id);
		if (state && state->occupied && state->value == value &&
		    state->fade == fade && state->fade_time == fade_time &&
		    (!entry->fade_ms || entry->start_q16 == ((uint32_t)entry->target << 16) ||
		     (now_ms >= entry->start_ms &&
		      now_ms - entry->start_ms >= entry->fade_ms)))
			return KIKI_OUTPUT_RING_DEDUPLICATED;
		/* A repeated command during a ramp retimes its remaining distance.
		 * Verified by executing the Deadpool LE 1.16.0 LPC1313 parser and
		 * setter twice: the level is preserved, but the step is recalculated.
		 * Ghostbusters LE 1.17.0 LPC1313 0.52.0 likewise retains sub-byte
		 * progress. Never restart from the quantized host byte: small repeated
		 * fades could otherwise remain stuck. This retains our linear timing
		 * model; it does not claim exact firmware rounding or PWM. */
		uint32_t current_q16 = level_at_q16(entry, now_ms);
		entry->start = level_at(entry, now_ms);
		entry->start_q16 = current_q16;
		entry->target = (uint8_t)value;
		entry->fade_ms =
			fade ? fade_time * KIKI_LAMP_FADE_MS_PER_COUNT : 0u;
		entry->start_ms = now_ms;
		if (state) {
			state->kind = kind;
			state->manual_id = manual_id;
			state->value = value;
			state->fade = fade;
			state->fade_time = fade_time;
			state->occupied = 1;
		}
		note_level_bound(ring, kind, manual_id);
		atomic_fetch_add_explicit(
			&ring->next_sequence, 1, memory_order_release);
		return KIKI_OUTPUT_RING_PUSHED;
	}

	flush_pending(ring);

	kiki_output_ring_state_t *state = find_state(ring, kind, manual_id);
	if (state && state->pending) {
		if (state->pending_value == value && state->pending_fade == fade &&
		    state->pending_fade_time == fade_time)
			return KIKI_OUTPUT_RING_DEDUPLICATED;
		state->pending_value = value;
		state->pending_fade = fade;
		state->pending_fade_time = fade_time;
		atomic_fetch_add_explicit(&ring->coalesced_count, 1, memory_order_relaxed);
		return KIKI_OUTPUT_RING_COALESCED;
	}
	if (state && state->occupied && state->value == value &&
	    state->fade == fade && state->fade_time == fade_time)
		return KIKI_OUTPUT_RING_DEDUPLICATED;

	uint_least32_t head;
	if (!ring_space(ring, &head)) {
		if (kind != KIKI_OUTPUT_COIL && state) {
			state->kind = kind;
			state->manual_id = manual_id;
			state->pending = 1;
			state->pending_value = value;
			state->pending_fade = fade;
			state->pending_fade_time = fade_time;
			ring->pending_count++;
			atomic_fetch_add_explicit(
				&ring->coalesced_count, 1, memory_order_relaxed);
			return KIKI_OUTPUT_RING_COALESCED;
		}
		atomic_fetch_add_explicit(&ring->dropped_count, 1, memory_order_relaxed);
		atomic_uint_least64_t *kind_counter = kind == KIKI_OUTPUT_LAMP
			? &ring->dropped_lamp_count
			: kind == KIKI_OUTPUT_GI ? &ring->dropped_gi_count : NULL;
		if (kind_counter)
			atomic_fetch_add_explicit(kind_counter, 1, memory_order_relaxed);
		return KIKI_OUTPUT_RING_FULL;
	}

	enqueue_event(ring, head, kind, manual_id, value, fade, fade_time, state);
	return KIKI_OUTPUT_RING_PUSHED;
}

size_t kiki_output_ring_poll(
	kiki_output_ring_t *ring, kiki_output_event_t *events, size_t capacity)
{
	if (!ring || (!events && capacity != 0) || capacity == 0)
		return 0;

	uint_least32_t tail = atomic_load_explicit(&ring->tail, memory_order_relaxed);
	uint_least32_t head = atomic_load_explicit(&ring->head, memory_order_acquire);
	size_t count = (size_t)(uint_least32_t)(head - tail);
	if (count > capacity)
		count = capacity;
	for (size_t index = 0; index < count; ++index)
		events[index] = ring->events[(tail + (uint_least32_t)index) %
		                             KIKI_OUTPUT_RING_CAPACITY];
	atomic_store_explicit(&ring->tail, tail + (uint_least32_t)count,
	                      memory_order_release);
	return count;
}

size_t kiki_output_ring_pending(kiki_output_ring_t *ring)
{
	if (!ring)
		return 0;
	uint_least32_t head = atomic_load_explicit(&ring->head, memory_order_acquire);
	uint_least32_t tail = atomic_load_explicit(&ring->tail, memory_order_acquire);
	return (size_t)(uint_least32_t)(head - tail);
}

uint64_t kiki_output_ring_dropped(kiki_output_ring_t *ring)
{
	return ring ? (uint64_t)atomic_load_explicit(
		&ring->dropped_count, memory_order_relaxed) : 0;
}

uint64_t kiki_output_ring_dropped_kind(
	kiki_output_ring_t *ring, uint32_t kind)
{
	if (!ring)
		return 0;
	atomic_uint_least64_t *counter = kind == KIKI_OUTPUT_LAMP
		? &ring->dropped_lamp_count
		: kind == KIKI_OUTPUT_GI ? &ring->dropped_gi_count : NULL;
	return counter ? (uint64_t)atomic_load_explicit(
		counter, memory_order_relaxed) : 0;
}

static uint32_t read_level_bank(
	const kiki_output_level_t *entries, size_t bound, size_t max_entries,
	uint64_t now_ms, uint8_t *out, size_t out_capacity)
{
	uint32_t fading = 0;
	if (bound > max_entries)
		bound = max_entries;
	size_t copy_limit = out && out_capacity ? (out_capacity < max_entries ? out_capacity : max_entries) : 0;
	if (copy_limit > bound)
		memset(out + bound, 0, copy_limit - bound);
	if (!copy_limit) {
		for (size_t i = 0; i < bound; ++i) {
			const kiki_output_level_t *entry = &entries[i];
			if (!entry->fade_ms)
				continue;
			if (level_at_q16(entry, now_ms) != ((uint32_t)entry->target << 16))
				fading++;
		}
		return fading;
	}
	for (size_t i = 0; i < bound; ++i) {
		const kiki_output_level_t *entry = &entries[i];
		if (!entry->fade_ms) {
			if (i < copy_limit)
				out[i] = entry->masked ? 0 : entry->target;
			continue;
		}
		uint32_t q16 = level_at_q16(entry, now_ms);
		if (i < copy_limit) {
			if (entry->masked) {
				out[i] = 0;
			} else {
				int32_t delta = (int32_t)q16 - ((int32_t)entry->start << 16);
				out[i] = (uint8_t)((int32_t)entry->start + delta / 65536);
			}
		}
		if (q16 != ((uint32_t)entry->target << 16))
			fading++;
	}
	return fading;
}

void kiki_output_ring_read_levels(
	kiki_output_ring_t *ring, uint64_t now_ms,
	uint8_t *lamps, size_t lamp_capacity,
	uint8_t *gi, size_t gi_capacity,
	uint64_t *sequence, uint32_t *active_fades)
{
	uint32_t fading = 0;
	if (!ring) {
		if (sequence)
			*sequence = 0;
		if (active_fades)
			*active_fades = 0;
		return;
	}
	size_t lamp_bound = (size_t)atomic_load_explicit(
		&ring->lamp_level_bound, memory_order_acquire);
	size_t gi_bound = (size_t)atomic_load_explicit(
		&ring->gi_level_bound, memory_order_acquire);
	fading += read_level_bank(ring->lamp_levels, lamp_bound,
		KIKI_OUTPUT_LEVEL_LAMPS, now_ms, lamps, lamp_capacity);
	fading += read_level_bank(ring->gi_levels, gi_bound,
		KIKI_OUTPUT_LEVEL_GI, now_ms, gi, gi_capacity);
	if (sequence)
		*sequence = (uint64_t)atomic_load_explicit(
			&ring->next_sequence, memory_order_acquire);
	if (active_fades)
		*active_fades = fading;
}

uint64_t kiki_output_ring_coalesced(kiki_output_ring_t *ring)
{
	return ring ? (uint64_t)atomic_load_explicit(
		&ring->coalesced_count, memory_order_relaxed) : 0;
}
