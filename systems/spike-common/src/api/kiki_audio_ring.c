#include "api/kiki_audio_ring.h"

#include <limits.h>

#define KIKI_AUDIO_RING_READ_ATTEMPTS 8u

static int begin_operation(
	kiki_audio_ring_t *ring, atomic_uint_least32_t *active)
{
	uint_least64_t generation =
		atomic_load_explicit(&ring->generation, memory_order_acquire);
	if ((generation & 1u) != 0)
		return 0;

	/* Pair with reset's seq_cst generation CAS and active-count polls.
	 * Both the recheck here and the drain polls in reset must be seq_cst
	 * so weak-memory hosts (including ARMv8.3 RCpc LDAPR) cannot let a
	 * worker observe the pre-reset even generation while reset observes
	 * zero active workers. */
	atomic_fetch_add_explicit(active, 1, memory_order_seq_cst);
	if (atomic_load_explicit(&ring->generation, memory_order_seq_cst) !=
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

static uint_least32_t pack_frame(const int16_t *frame)
{
	return (uint_least32_t)(uint16_t)frame[0] |
	       ((uint_least32_t)(uint16_t)frame[1] << 16);
}

static void unpack_frame(uint_least32_t packed, int16_t *frame)
{
	frame[0] = (int16_t)(uint16_t)(packed & UINT32_C(0xffff));
	frame[1] = (int16_t)(uint16_t)(packed >> 16);
}

static void store_frames_span(
	atomic_uint_least32_t *dst, const int16_t *src, size_t count)
{
	for (size_t i = 0; i < count; ++i) {
		atomic_store_explicit(
			&dst[i], pack_frame(&src[i * KIKI_AUDIO_RING_CHANNELS]),
			memory_order_relaxed);
	}
}

static void load_frames_span(
	int16_t *dst, atomic_uint_least32_t *src, size_t count)
{
	for (size_t i = 0; i < count; ++i) {
		uint_least32_t packed =
			atomic_load_explicit(&src[i], memory_order_relaxed);
		unpack_frame(packed, &dst[i * KIKI_AUDIO_RING_CHANNELS]);
	}
}

static void add_single_writer_u64(
	atomic_uint_least64_t *counter, uint_least64_t delta)
{
	uint_least64_t current =
		atomic_load_explicit(counter, memory_order_relaxed);
	atomic_store_explicit(counter, current + delta, memory_order_relaxed);
}

static void update_high_water(
	kiki_audio_ring_t *ring, uint_least32_t queued)
{
	uint_least32_t current = atomic_load_explicit(
		&ring->high_water_frames, memory_order_relaxed);
	if (queued > current) {
		atomic_store_explicit(
			&ring->high_water_frames, queued, memory_order_relaxed);
	}
}

static void discard_oldest_before(
	kiki_audio_ring_t *ring, uint_least64_t minimum_read)
{
	uint_least64_t read =
		atomic_load_explicit(&ring->read_index, memory_order_acquire);
	while (read < minimum_read) {
		uint_least64_t previous = read;
		if (atomic_compare_exchange_weak_explicit(
		    &ring->read_index, &read, minimum_read,
		    memory_order_acq_rel, memory_order_acquire)) {
			add_single_writer_u64(
				&ring->overrun_frames, minimum_read - previous);
			return;
		}
	}
}

void kiki_audio_ring_init(kiki_audio_ring_t *ring)
{
	if (!ring)
		return;
	atomic_init(&ring->generation, 0);
	atomic_init(&ring->write_begin, 0);
	atomic_init(&ring->write_end, 0);
	atomic_init(&ring->active_producers, 0);
	atomic_init(&ring->high_water_frames, 0);
	atomic_init(&ring->write_calls, 0);
	atomic_init(&ring->produced_frames, 0);
	atomic_init(&ring->overrun_frames, 0);
	atomic_init(&ring->read_index, 0);
	atomic_init(&ring->active_consumers, 0);
	atomic_init(&ring->read_calls, 0);
	atomic_init(&ring->consumed_frames, 0);
	atomic_init(&ring->underrun_frames, 0);
	for (size_t index = 0; index < KIKI_AUDIO_RING_CAPACITY; ++index)
		atomic_init(&ring->frames[index], 0);
}

void kiki_audio_ring_reset(kiki_audio_ring_t *ring)
{
	if (!ring)
		return;

	uint_least64_t generation =
		atomic_load_explicit(&ring->generation, memory_order_acquire);
	for (;;) {
		if ((generation & 1u) != 0) {
			atomic_signal_fence(memory_order_seq_cst);
			generation = atomic_load_explicit(
				&ring->generation, memory_order_acquire);
			continue;
		}
		if (atomic_compare_exchange_weak_explicit(
		    &ring->generation, &generation, generation + 1,
		    memory_order_seq_cst, memory_order_acquire))
			break;
	}

	while (atomic_load_explicit(
		       &ring->active_producers, memory_order_seq_cst) != 0 ||
	       atomic_load_explicit(
		       &ring->active_consumers, memory_order_seq_cst) != 0)
		atomic_signal_fence(memory_order_seq_cst);

	atomic_store_explicit(&ring->write_begin, 0, memory_order_relaxed);
	atomic_store_explicit(&ring->write_end, 0, memory_order_relaxed);
	atomic_store_explicit(&ring->read_index, 0, memory_order_relaxed);
	atomic_store_explicit(&ring->write_calls, 0, memory_order_relaxed);
	atomic_store_explicit(&ring->read_calls, 0, memory_order_relaxed);
	atomic_store_explicit(&ring->produced_frames, 0, memory_order_relaxed);
	atomic_store_explicit(&ring->consumed_frames, 0, memory_order_relaxed);
	atomic_store_explicit(&ring->overrun_frames, 0, memory_order_relaxed);
	atomic_store_explicit(&ring->underrun_frames, 0, memory_order_relaxed);
	atomic_store_explicit(&ring->high_water_frames, 0, memory_order_relaxed);
	atomic_store_explicit(
		&ring->generation, generation + 2, memory_order_release);
}

size_t kiki_audio_ring_write(
	kiki_audio_ring_t *ring, const int16_t *interleaved, size_t frame_count)
{
	if (!ring || !interleaved || frame_count == 0)
		return 0;
	if (!begin_operation(ring, &ring->active_producers))
		return 0;

	uint_least64_t write =
		atomic_load_explicit(&ring->write_end, memory_order_relaxed);
	if ((uint_least64_t)frame_count > UINT64_MAX - write) {
		end_operation(&ring->active_producers);
		return 0;
	}
	uint_least64_t end = write + (uint_least64_t)frame_count;
	uint_least64_t kept = frame_count;
	if (kept > KIKI_AUDIO_RING_CAPACITY)
		kept = KIKI_AUDIO_RING_CAPACITY;
	uint_least64_t first = end - kept;
	if (end > KIKI_AUDIO_RING_CAPACITY)
		discard_oldest_before(ring, end - KIKI_AUDIO_RING_CAPACITY);

	/* Advance write_begin before writing any frame slots, separated by a
	 * release fence (C11 7.17.4p2). If a concurrent consumer's relaxed load
	 * reads any overwritten slot, its post-read acquire fence synchronizes
	 * with this release fence and guarantees it sees write_begin >= end. */
	atomic_store_explicit(&ring->write_begin, end, memory_order_relaxed);
	atomic_thread_fence(memory_order_release);

	size_t source_offset = frame_count - (size_t)kept;
	size_t start_slot = (size_t)(first & (KIKI_AUDIO_RING_CAPACITY - 1u));
	size_t first_span = KIKI_AUDIO_RING_CAPACITY - start_slot;
	if (first_span > (size_t)kept)
		first_span = (size_t)kept;
	store_frames_span(
		&ring->frames[start_slot],
		&interleaved[source_offset * KIKI_AUDIO_RING_CHANNELS],
		first_span);
	size_t second_span = (size_t)kept - first_span;
	if (second_span > 0) {
		store_frames_span(
			&ring->frames[0],
			&interleaved[(source_offset + first_span) * KIKI_AUDIO_RING_CHANNELS],
			second_span);
	}

	atomic_store_explicit(&ring->write_end, end, memory_order_release);
	add_single_writer_u64(&ring->write_calls, 1);
	add_single_writer_u64(&ring->produced_frames, frame_count);

	uint_least64_t read =
		atomic_load_explicit(&ring->read_index, memory_order_acquire);
	uint_least64_t queued = read < end ? end - read : 0;
	if (queued > KIKI_AUDIO_RING_CAPACITY)
		queued = KIKI_AUDIO_RING_CAPACITY;
	update_high_water(ring, (uint_least32_t)queued);
	end_operation(&ring->active_producers);
	return frame_count;
}

size_t kiki_audio_ring_read(
	kiki_audio_ring_t *ring, int16_t *interleaved, size_t frame_capacity)
{
	if (!ring || !interleaved || frame_capacity == 0)
		return 0;
	if (!begin_operation(ring, &ring->active_consumers))
		return 0;

	add_single_writer_u64(&ring->read_calls, 1);
	for (uint32_t attempt = 0; attempt < KIKI_AUDIO_RING_READ_ATTEMPTS;
	     ++attempt) {
		uint_least64_t read =
			atomic_load_explicit(&ring->read_index, memory_order_acquire);
		uint_least64_t write =
			atomic_load_explicit(&ring->write_end, memory_order_acquire);
		if (read >= write) {
			add_single_writer_u64(&ring->underrun_frames, frame_capacity);
			end_operation(&ring->active_consumers);
			return 0;
		}

		uint_least64_t available = write - read;
		if (available > KIKI_AUDIO_RING_CAPACITY)
			continue;
		size_t count = available < frame_capacity ?
			(size_t)available : frame_capacity;

		size_t start_slot = (size_t)(read & (KIKI_AUDIO_RING_CAPACITY - 1u));
		size_t first_span = KIKI_AUDIO_RING_CAPACITY - start_slot;
		if (first_span > count)
			first_span = count;
		load_frames_span(interleaved, &ring->frames[start_slot], first_span);
		size_t second_span = count - first_span;
		if (second_span > 0) {
			load_frames_span(
				&interleaved[first_span * KIKI_AUDIO_RING_CHANNELS],
				&ring->frames[0], second_span);
		}

		/* Validate that the producer did not start overwriting any slot
		 * in [read, read + count) while we copied it. */
		atomic_thread_fence(memory_order_acquire);
		uint_least64_t write_begin =
			atomic_load_explicit(&ring->write_begin, memory_order_relaxed);
		if (write_begin < write ||
		    write_begin - read > KIKI_AUDIO_RING_CAPACITY)
			continue;

		uint_least64_t desired = read + count;
		if (!atomic_compare_exchange_strong_explicit(
		    &ring->read_index, &read, desired,
		    memory_order_acq_rel, memory_order_acquire))
			continue;

		add_single_writer_u64(&ring->consumed_frames, count);
		if (count < frame_capacity)
			add_single_writer_u64(
				&ring->underrun_frames, frame_capacity - count);
		end_operation(&ring->active_consumers);
		return count;
	}

	add_single_writer_u64(&ring->underrun_frames, frame_capacity);
	end_operation(&ring->active_consumers);
	return 0;
}

size_t kiki_audio_ring_pending(kiki_audio_ring_t *ring)
{
	if (!ring)
		return 0;
	uint_least64_t read =
		atomic_load_explicit(&ring->read_index, memory_order_acquire);
	uint_least64_t write =
		atomic_load_explicit(&ring->write_end, memory_order_acquire);
	if (read >= write)
		return 0;
	uint_least64_t pending = write - read;
	if (pending > KIKI_AUDIO_RING_CAPACITY)
		pending = KIKI_AUDIO_RING_CAPACITY;
	return (size_t)pending;
}

void kiki_audio_ring_get_stats(
	kiki_audio_ring_t *ring, kiki_audio_ring_stats_t *stats)
{
	if (!ring || !stats)
		return;
	stats->sample_rate = KIKI_AUDIO_RING_SAMPLE_RATE;
	stats->channels = KIKI_AUDIO_RING_CHANNELS;
	stats->frame_bytes = KIKI_AUDIO_RING_FRAME_BYTES;
	stats->capacity_frames = KIKI_AUDIO_RING_CAPACITY;
	stats->queued_frames = (uint32_t)kiki_audio_ring_pending(ring);
	stats->high_water_frames = (uint32_t)atomic_load_explicit(
		&ring->high_water_frames, memory_order_relaxed);
	stats->write_calls = (uint64_t)atomic_load_explicit(
		&ring->write_calls, memory_order_relaxed);
	stats->read_calls = (uint64_t)atomic_load_explicit(
		&ring->read_calls, memory_order_relaxed);
	stats->produced_frames = (uint64_t)atomic_load_explicit(
		&ring->produced_frames, memory_order_relaxed);
	stats->consumed_frames = (uint64_t)atomic_load_explicit(
		&ring->consumed_frames, memory_order_relaxed);
	stats->overrun_frames = (uint64_t)atomic_load_explicit(
		&ring->overrun_frames, memory_order_relaxed);
	stats->underrun_frames = (uint64_t)atomic_load_explicit(
		&ring->underrun_frames, memory_order_relaxed);
}

int kiki_audio_ring_is_lock_free(kiki_audio_ring_t *ring)
{
	if (!ring)
		return 0;
	return atomic_is_lock_free(&ring->write_begin) &&
	       atomic_is_lock_free(&ring->write_end) &&
	       atomic_is_lock_free(&ring->read_index) &&
	       atomic_is_lock_free(&ring->generation) &&
	       atomic_is_lock_free(&ring->active_producers) &&
	       atomic_is_lock_free(&ring->active_consumers) &&
	       atomic_is_lock_free(&ring->frames[0]);
}
