#include "platforms/spike2/cabinet_audio.h"
#include <string.h>

void spike_audio_gain_apply_spike2_cabinet(const spike_audio_gain_t *gain,
	const int16_t *backbox, const int16_t *cabinet, size_t cabinet_frames,
	int16_t *output, size_t frames)
{
	/* On the machine two amplifiers drive their own speakers. Summed into one
	 * stereo pair at full level each, two loud cards clip, so each takes half. */
	float main_level = spike_audio_gain_sgtl_level(gain, 0u) * 0.5f;
	float cabinet_level = spike_audio_gain_sgtl_level(gain, 1u) * 0.5f;
	if (!cabinet)
		cabinet_frames = 0;
	size_t mix_frames = cabinet_frames < frames ? cabinet_frames : frames;
	float cab_diff_level = 0.5f * cabinet_level;
	for (size_t i = 0; i < mix_frames; ++i) {
		float left = (float)backbox[2u * i] * main_level;
		float right = (float)backbox[2u * i + 1u] * main_level;
		float speaker = ((float)cabinet[2u * i] -
			(float)cabinet[2u * i + 1u]) * cab_diff_level;
		output[2u * i] = spike_audio_saturate(left + speaker);
		output[2u * i + 1u] = spike_audio_saturate(right + speaker);
	}
	for (size_t i = mix_frames; i < frames; ++i) {
		output[2u * i] = spike_audio_saturate((float)backbox[2u * i] * main_level);
		output[2u * i + 1u] = spike_audio_saturate((float)backbox[2u * i + 1u] * main_level);
	}
}

void spike_cabinet_audio_init(spike_cabinet_audio_t *queue)
{
	atomic_init(&queue->head, 0u);
	atomic_init(&queue->tail, 0u);
	atomic_init(&queue->active, 0);
	atomic_init(&queue->dropped_frames, 0u);
}

void spike_cabinet_audio_reset(spike_cabinet_audio_t *queue)
{
	atomic_store(&queue->head, 0u);
	atomic_store(&queue->tail, 0u);
	atomic_store(&queue->active, 0);
	atomic_store(&queue->dropped_frames, 0u);
}

int spike_cabinet_audio_active(const spike_cabinet_audio_t *queue)
{
	return queue && atomic_load_explicit(
		&((spike_cabinet_audio_t *)queue)->active, memory_order_acquire);
}

size_t spike_cabinet_audio_push(spike_cabinet_audio_t *queue,
	const int16_t *interleaved_samples, size_t frames)
{
	if (!queue || !interleaved_samples)
		return 0;
	atomic_store_explicit(&queue->active, 1, memory_order_release);
	uint32_t head = (uint32_t)atomic_load_explicit(
		&queue->head, memory_order_relaxed);
	uint32_t tail = (uint32_t)atomic_load_explicit(
		&queue->tail, memory_order_acquire);
	uint32_t space = SPIKE_CABINET_RING_FRAMES - (head - tail);
	size_t stored = frames < space ? frames : space;
	if (stored > 0) {
		uint32_t start = head & (SPIKE_CABINET_RING_FRAMES - 1u);
		size_t first = SPIKE_CABINET_RING_FRAMES - start;
		if (first > stored)
			first = stored;
		memcpy(&queue->samples[2u * start], interleaved_samples,
			first * 2u * sizeof(int16_t));
		size_t second = stored - first;
		if (second > 0) {
			memcpy(&queue->samples[0], &interleaved_samples[2u * first],
				second * 2u * sizeof(int16_t));
		}
	}
	atomic_store_explicit(
		&queue->head, head + (uint32_t)stored, memory_order_release);
	if (stored < frames)
		atomic_fetch_add_explicit(&queue->dropped_frames,
			(uint32_t)(frames - stored), memory_order_relaxed);
	return frames;
}

size_t spike_cabinet_audio_pop(spike_cabinet_audio_t *queue,
	int16_t *interleaved_samples, size_t frames)
{
	if (!queue || !interleaved_samples)
		return 0;
	uint32_t tail = (uint32_t)atomic_load_explicit(
		&queue->tail, memory_order_relaxed);
	uint32_t head = (uint32_t)atomic_load_explicit(
		&queue->head, memory_order_acquire);
	uint32_t available = head - tail;
	if (available > SPIKE_CABINET_MAX_LEAD_FRAMES) {
		uint32_t skip = available - SPIKE_CABINET_TRIM_LEAD_FRAMES;
		atomic_fetch_add_explicit(&queue->dropped_frames, skip,
			memory_order_relaxed);
		tail += skip;
		available = SPIKE_CABINET_TRIM_LEAD_FRAMES;
	}
	size_t taken = frames < available ? frames : available;
	if (taken > 0) {
		uint32_t start = tail & (SPIKE_CABINET_RING_FRAMES - 1u);
		size_t first = SPIKE_CABINET_RING_FRAMES - start;
		if (first > taken)
			first = taken;
		memcpy(interleaved_samples, &queue->samples[2u * start],
			first * 2u * sizeof(int16_t));
		size_t second = taken - first;
		if (second > 0) {
			memcpy(&interleaved_samples[2u * first], &queue->samples[0],
				second * 2u * sizeof(int16_t));
		}
	}
	atomic_store_explicit(
		&queue->tail, tail + (uint32_t)taken, memory_order_release);
	return taken;
}
