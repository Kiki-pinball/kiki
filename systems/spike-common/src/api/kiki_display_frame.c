#include "api/kiki_display_frame.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

enum {
	KIKI_DISPLAY_SLOT_FREE = 0,
	KIKI_DISPLAY_SLOT_WRITING = 1,
	KIKI_DISPLAY_SLOT_READY = 2,
	KIKI_DISPLAY_SLOT_READING = 3,
};

static int begin_operation(
	kiki_display_frame_store_t *store, atomic_uint_least32_t *active)
{
	uint_least64_t generation =
		atomic_load_explicit(&store->generation, memory_order_acquire);
	if ((generation & 1u) != 0)
		return 0;

	/* Pair with reset's seq_cst generation CAS. This is a two-atomic
	 * StoreLoad gate: acq_rel alone lets weak-memory hosts miss both writes. */
	atomic_fetch_add_explicit(active, 1, memory_order_seq_cst);
	if (atomic_load_explicit(&store->generation, memory_order_acquire) !=
	    generation) {
		atomic_fetch_sub_explicit(active, 1, memory_order_release);
		return 0;
	}
	return 1;
}

static void end_operation(atomic_uint_least32_t *active)
{
	atomic_fetch_sub_explicit(active, 1, memory_order_release);
}

static kiki_display_frame_slot_t *claim_publish_slot(
	kiki_display_frame_store_t *store, int *replaced)
{
	*replaced = 0;

	/* This is a latest-frame store. Prefer any FREE slot first; if all slots
	 * are occupied, reclaim the oldest unread READY slot other than the
	 * newest published frame (latest_sequence) so aborting a write can never
	 * discard the newest unread frame. Retry the FREE scan on every attempt
	 * in case the consumer just finished reading and released slots. */
	for (size_t attempt = 0; attempt < KIKI_DISPLAY_FRAME_SLOT_COUNT; ++attempt) {
		for (size_t index = 0; index < KIKI_DISPLAY_FRAME_SLOT_COUNT; ++index) {
			uint_least32_t expected = KIKI_DISPLAY_SLOT_FREE;
			if (atomic_compare_exchange_strong_explicit(
			    &store->slots[index].state, &expected,
			    KIKI_DISPLAY_SLOT_WRITING, memory_order_acquire,
			    memory_order_relaxed))
				return &store->slots[index];
		}

		uint_least64_t latest = atomic_load_explicit(
			&store->latest_sequence, memory_order_acquire);
		kiki_display_frame_slot_t *oldest = NULL;
		uint_least64_t oldest_sequence = UINT_LEAST64_MAX;
		for (size_t index = 0; index < KIKI_DISPLAY_FRAME_SLOT_COUNT; ++index) {
			kiki_display_frame_slot_t *candidate = &store->slots[index];
			if (atomic_load_explicit(
			    &candidate->state, memory_order_acquire) !=
			    KIKI_DISPLAY_SLOT_READY)
				continue;
			uint_least64_t sequence = atomic_load_explicit(
				&candidate->sequence, memory_order_relaxed);
			if (sequence == latest)
				continue;
			if (!oldest || sequence < oldest_sequence) {
				oldest = candidate;
				oldest_sequence = sequence;
			}
		}
		if (!oldest)
			continue;
		uint_least32_t expected = KIKI_DISPLAY_SLOT_READY;
		if (atomic_compare_exchange_strong_explicit(
		    &oldest->state, &expected, KIKI_DISPLAY_SLOT_WRITING,
		    memory_order_acq_rel, memory_order_acquire)) {
			*replaced = 1;
			return oldest;
		}
	}
	return NULL;
}

static kiki_display_frame_slot_t *claim_sequence(
	kiki_display_frame_store_t *store, uint_least64_t sequence)
{
	for (size_t index = 0; index < KIKI_DISPLAY_FRAME_SLOT_COUNT; ++index) {
		kiki_display_frame_slot_t *slot = &store->slots[index];
		uint_least32_t state = atomic_load_explicit(
			&slot->state, memory_order_acquire);
		if (state != KIKI_DISPLAY_SLOT_READY)
			continue;
		if (atomic_load_explicit(
		    &slot->sequence, memory_order_relaxed) != sequence)
			continue;
		uint_least32_t expected = KIKI_DISPLAY_SLOT_READY;
		if (atomic_compare_exchange_strong_explicit(
		    &slot->state, &expected, KIKI_DISPLAY_SLOT_READING,
		    memory_order_acq_rel, memory_order_acquire)) {
			/* A producer may replace this READY slot between the sequence load
			 * and CAS, returning its state to READY with a newer sequence. The
			 * state transition alone therefore has an ABA window; revalidate the
			 * sequence while READING owns the slot before exposing its bytes. */
			if (atomic_load_explicit(
			    &slot->sequence, memory_order_relaxed) == sequence)
				return slot;
			atomic_store_explicit(
				&slot->state, KIKI_DISPLAY_SLOT_READY,
				memory_order_release);
		}
	}
	return NULL;
}

static uint_least64_t release_superseded(
	kiki_display_frame_store_t *store, uint_least64_t through_sequence)
{
	uint_least64_t released = 0;
	for (size_t index = 0; index < KIKI_DISPLAY_FRAME_SLOT_COUNT; ++index) {
		kiki_display_frame_slot_t *slot = &store->slots[index];
		uint_least32_t state = atomic_load_explicit(
			&slot->state, memory_order_acquire);
		if (state != KIKI_DISPLAY_SLOT_READY)
			continue;
		if (atomic_load_explicit(
		    &slot->sequence, memory_order_relaxed) > through_sequence)
			continue;
		uint_least32_t expected = KIKI_DISPLAY_SLOT_READY;
		if (atomic_compare_exchange_strong_explicit(
		    &slot->state, &expected, KIKI_DISPLAY_SLOT_FREE,
		    memory_order_acq_rel, memory_order_acquire))
			++released;
	}
	return released;
}

int kiki_display_frame_init(
	kiki_display_frame_store_t *store, uint32_t width, uint32_t height,
	uint32_t bytes_per_pixel)
{
	if (!store || width == 0 || height == 0 || bytes_per_pixel == 0 ||
	    width > UINT32_MAX / bytes_per_pixel)
		return 0;

	uint32_t stride = width * bytes_per_pixel;
	if ((size_t)height > SIZE_MAX / (size_t)stride)
		return 0;

	store->info.width = width;
	store->info.height = height;
	store->info.bytes_per_pixel = bytes_per_pixel;
	store->info.stride_bytes = stride;
	store->info.frame_bytes = (size_t)stride * (size_t)height;
	store->initialized = 0;
	atomic_init(&store->generation, 0);
	atomic_init(&store->active_producers, 0);
	atomic_init(&store->active_consumers, 0);
	atomic_init(&store->write_in_progress, 0);
	atomic_init(&store->next_sequence, 0);
	atomic_init(&store->latest_sequence, 0);
	atomic_init(&store->published_frames, 0);
	atomic_init(&store->read_frames, 0);
	atomic_init(&store->dropped_frames, 0);
	atomic_init(&store->superseded_frames, 0);
	for (size_t index = 0; index < KIKI_DISPLAY_FRAME_SLOT_COUNT; ++index) {
		atomic_init(&store->slots[index].state, KIKI_DISPLAY_SLOT_FREE);
		atomic_init(&store->slots[index].sequence, 0);
		store->slots[index].presented_us = 0;
		store->slots[index].pixels = NULL;
	}
	store->initialized = 1;
	return 1;
}

void kiki_display_frame_reset(kiki_display_frame_store_t *store)
{
	if (!store || !store->initialized)
		return;

	uint_least64_t generation =
		atomic_load_explicit(&store->generation, memory_order_acquire);
	for (;;) {
		if ((generation & 1u) != 0) {
			atomic_signal_fence(memory_order_seq_cst);
			generation = atomic_load_explicit(
				&store->generation, memory_order_acquire);
			continue;
		}
		if (atomic_compare_exchange_weak_explicit(
		    &store->generation, &generation, generation + 1,
		    memory_order_seq_cst, memory_order_acquire))
			break;
	}

	while (atomic_load_explicit(
		       &store->active_producers, memory_order_acquire) != 0 ||
	       atomic_load_explicit(
		       &store->active_consumers, memory_order_acquire) != 0)
		atomic_signal_fence(memory_order_seq_cst);

	atomic_store_explicit(&store->write_in_progress, 0, memory_order_relaxed);
	atomic_store_explicit(&store->next_sequence, 0, memory_order_relaxed);
	atomic_store_explicit(&store->latest_sequence, 0, memory_order_relaxed);
	atomic_store_explicit(&store->published_frames, 0, memory_order_relaxed);
	atomic_store_explicit(&store->read_frames, 0, memory_order_relaxed);
	atomic_store_explicit(&store->dropped_frames, 0, memory_order_relaxed);
	atomic_store_explicit(&store->superseded_frames, 0, memory_order_relaxed);
	for (size_t index = 0; index < KIKI_DISPLAY_FRAME_SLOT_COUNT; ++index) {
		atomic_store_explicit(
			&store->slots[index].sequence, 0, memory_order_relaxed);
		store->slots[index].presented_us = 0;
		atomic_store_explicit(
			&store->slots[index].state, KIKI_DISPLAY_SLOT_FREE,
			memory_order_relaxed);
	}
	atomic_store_explicit(
		&store->generation, generation + 2, memory_order_release);
}

void kiki_display_frame_destroy(kiki_display_frame_store_t *store)
{
	if (!store || !store->initialized)
		return;
	kiki_display_frame_reset(store);
	for (size_t index = 0; index < KIKI_DISPLAY_FRAME_SLOT_COUNT; ++index) {
		free(store->slots[index].pixels);
		store->slots[index].pixels = NULL;
	}
	store->initialized = 0;
	store->info.width = 0;
	store->info.height = 0;
	store->info.stride_bytes = 0;
	store->info.frame_bytes = 0;
}

int kiki_display_frame_begin_write(
	kiki_display_frame_store_t *store, size_t frame_bytes,
	kiki_display_frame_write_t *out_write)
{
	if (!store || !store->initialized || !out_write ||
	    frame_bytes != store->info.frame_bytes)
		return 0;
	if (!begin_operation(store, &store->active_producers))
		return 0;

	uint_least32_t expected_write = 0;
	if (!atomic_compare_exchange_strong_explicit(
	        &store->write_in_progress, &expected_write, 1,
	        memory_order_acquire, memory_order_relaxed)) {
		end_operation(&store->active_producers);
		return 0;
	}

	int replaced = 0;
	kiki_display_frame_slot_t *slot = claim_publish_slot(store, &replaced);
	if (!slot) {
		atomic_fetch_add_explicit(
			&store->dropped_frames, 1, memory_order_relaxed);
		atomic_store_explicit(
			&store->write_in_progress, 0, memory_order_release);
		end_operation(&store->active_producers);
		return 0;
	}
	if (!slot->pixels) {
		slot->pixels = malloc(store->info.frame_bytes);
		if (!slot->pixels) {
			atomic_store_explicit(
				&slot->state, KIKI_DISPLAY_SLOT_FREE,
				memory_order_release);
			atomic_fetch_add_explicit(
				&store->dropped_frames, 1, memory_order_relaxed);
			atomic_store_explicit(
				&store->write_in_progress, 0, memory_order_release);
			end_operation(&store->active_producers);
			return 0;
		}
	}

	out_write->store = store;
	out_write->slot = slot;
	out_write->pixels = slot->pixels;
	out_write->frame_bytes = frame_bytes;
	out_write->replaced = replaced;
	return 1;
}

void kiki_display_frame_commit_write(
	kiki_display_frame_write_t *write, uint64_t presented_us)
{
	if (!write || !write->store || !write->slot)
		return;

	kiki_display_frame_store_t *store = write->store;
	kiki_display_frame_slot_t *slot = write->slot;
	int replaced = write->replaced;
	memset(write, 0, sizeof(*write));

	uint_least64_t sequence = atomic_fetch_add_explicit(
		&store->next_sequence, 1, memory_order_relaxed) + 1;
	slot->presented_us = presented_us;
	atomic_store_explicit(
		&slot->sequence, sequence, memory_order_relaxed);
	atomic_store_explicit(
		&slot->state, KIKI_DISPLAY_SLOT_READY, memory_order_release);
	atomic_store_explicit(
		&store->latest_sequence, sequence, memory_order_release);
	atomic_fetch_add_explicit(
		&store->published_frames, 1, memory_order_relaxed);
	if (replaced)
		atomic_fetch_add_explicit(
			&store->superseded_frames, 1, memory_order_relaxed);
	atomic_store_explicit(&store->write_in_progress, 0, memory_order_release);
	end_operation(&store->active_producers);
}

void kiki_display_frame_abort_write(kiki_display_frame_write_t *write)
{
	if (!write || !write->store || !write->slot)
		return;

	kiki_display_frame_store_t *store = write->store;
	kiki_display_frame_slot_t *slot = write->slot;
	int replaced = write->replaced;
	memset(write, 0, sizeof(*write));

	atomic_store_explicit(
		&slot->state, KIKI_DISPLAY_SLOT_FREE, memory_order_release);
	if (replaced)
		atomic_fetch_add_explicit(
			&store->superseded_frames, 1, memory_order_relaxed);
	atomic_store_explicit(&store->write_in_progress, 0, memory_order_release);
	end_operation(&store->active_producers);
}

int kiki_display_frame_publish(
	kiki_display_frame_store_t *store, const uint8_t *pixels, size_t frame_bytes,
	uint64_t presented_us)
{
	kiki_display_frame_write_t write;
	if (!pixels ||
	    !kiki_display_frame_begin_write(store, frame_bytes, &write))
		return 0;
	memcpy(write.pixels, pixels, frame_bytes);
	kiki_display_frame_commit_write(&write, presented_us);
	return 1;
}

int kiki_display_frame_read(
	kiki_display_frame_store_t *store, uint64_t after_sequence, uint8_t *pixels,
	size_t capacity, uint64_t *sequence_out,
	uint64_t *presented_us_out)
{
	if (!store || !store->initialized || !pixels || !sequence_out ||
	    !presented_us_out)
		return 0;
	if (!begin_operation(store, &store->active_consumers))
		return 0;

	uint_least64_t sequence = atomic_load_explicit(
		&store->latest_sequence, memory_order_acquire);
	if (sequence == 0 || sequence <= after_sequence) {
		end_operation(&store->active_consumers);
		return 0;
	}

	kiki_display_frame_slot_t *slot = claim_sequence(store, sequence);
	if (!slot) {
		end_operation(&store->active_consumers);
		return 0;
	}
	if (capacity < store->info.frame_bytes) {
		atomic_store_explicit(
			&slot->state, KIKI_DISPLAY_SLOT_READY, memory_order_release);
		end_operation(&store->active_consumers);
		return -1;
	}

	memcpy(pixels, slot->pixels, store->info.frame_bytes);
	*sequence_out = (uint64_t)sequence;
	*presented_us_out = slot->presented_us;
	atomic_store_explicit(
		&slot->state, KIKI_DISPLAY_SLOT_FREE, memory_order_release);
	uint_least64_t superseded = release_superseded(store, sequence);
	if (superseded != 0)
		atomic_fetch_add_explicit(
			&store->superseded_frames, superseded,
			memory_order_relaxed);
	atomic_fetch_add_explicit(
		&store->read_frames, 1, memory_order_relaxed);
	end_operation(&store->active_consumers);
	return 1;
}

void kiki_display_frame_get_info(
	const kiki_display_frame_store_t *store, kiki_display_frame_info_t *info)
{
	if (!store || !store->initialized || !info)
		return;
	*info = store->info;
}

void kiki_display_frame_get_stats(
	kiki_display_frame_store_t *store, kiki_display_frame_stats_t *stats)
{
	if (!store || !store->initialized || !stats)
		return;
	stats->published_frames = (uint64_t)atomic_load_explicit(
		&store->published_frames, memory_order_relaxed);
	stats->read_frames = (uint64_t)atomic_load_explicit(
		&store->read_frames, memory_order_relaxed);
	stats->dropped_frames = (uint64_t)atomic_load_explicit(
		&store->dropped_frames, memory_order_relaxed);
	stats->superseded_frames = (uint64_t)atomic_load_explicit(
		&store->superseded_frames, memory_order_relaxed);
	stats->latest_sequence = (uint64_t)atomic_load_explicit(
		&store->latest_sequence, memory_order_acquire);
	stats->ready_frames = 0;
	for (size_t index = 0; index < KIKI_DISPLAY_FRAME_SLOT_COUNT; ++index) {
		if (atomic_load_explicit(
		    &store->slots[index].state, memory_order_acquire) ==
		    KIKI_DISPLAY_SLOT_READY)
			++stats->ready_frames;
	}
}

int kiki_display_frame_is_lock_free(kiki_display_frame_store_t *store)
{
	if (!store || !store->initialized)
		return 0;
	return atomic_is_lock_free(&store->generation) &&
	       atomic_is_lock_free(&store->active_producers) &&
	       atomic_is_lock_free(&store->next_sequence) &&
	       atomic_is_lock_free(&store->latest_sequence) &&
	       atomic_is_lock_free(&store->published_frames) &&
	       atomic_is_lock_free(&store->slots[0].state) &&
	       atomic_is_lock_free(&store->slots[0].sequence);
}

void kiki_display_frame_rotate_180_rgb24(
	uint8_t *destination, const uint8_t *source, size_t pixel_count)
{
	if (!destination || !source)
		return;
	const uint8_t *from = source;
	uint8_t *to = destination +
		(pixel_count ? (pixel_count - 1u) * 3u : 0u);
	for (size_t index = 0; index < pixel_count; ++index) {
		to[0] = from[0];
		to[1] = from[1];
		to[2] = from[2];
		from += 3;
		if (index + 1u < pixel_count)
			to -= 3;
	}
}

void kiki_display_frame_rotate_180_rgba32(
	uint8_t *destination, const uint8_t *source, size_t pixel_count)
{
	if (!destination || !source)
		return;
	const uint8_t *from = source;
	uint8_t *to = destination +
		(pixel_count ? (pixel_count - 1u) * 4u : 0u);
	for (size_t index = 0; index < pixel_count; ++index) {
		memcpy(to, from, 4u);
		from += 4;
		if (index + 1u < pixel_count)
			to -= 4;
	}
}
