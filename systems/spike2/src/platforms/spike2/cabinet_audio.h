#pragma once
#include "platforms/spike/audio_gain.h"

/* Spike 2's second SGTL5000 ("sgtl5000center", ALSA ctl "cabinet") drives the
 * cabinet speaker as a differential pair: its right channel is its left
 * inverted, so the speaker signal is (L - R) / 2. Returns that card's PCM
 * volume and line-out switch as a linear gain (0 dB at 192). */
/* Mixes the backbox stream with up to `cabinet_frames` cabinet frames, each
 * card at its own level and at half share so two full-scale cards do not
 * clip; the cabinet signal goes to both sides. `cabinet` may be NULL. */
void spike_audio_gain_apply_spike2_cabinet(const spike_audio_gain_t *gain,
	const int16_t *backbox, const int16_t *cabinet, size_t cabinet_frames,
	int16_t *output, size_t frames);

/* Single-producer (cabinet PCM writer) / single-consumer (backbox PCM writer)
 * frame queue. Both guest streams are paced to the same 44.1 kHz clock, so the
 * consumer takes cabinet frames one for one. A producer that runs ahead is
 * trimmed by the consumer to bound the delay between the two speakers. */
#define SPIKE_CABINET_RING_FRAMES 16384u
#define SPIKE_CABINET_MAX_LEAD_FRAMES 8192u
#define SPIKE_CABINET_TRIM_LEAD_FRAMES 2048u
typedef struct {
	int16_t samples[SPIKE_CABINET_RING_FRAMES * 2u];
	atomic_uint_least32_t head;
	atomic_uint_least32_t tail;
	/* Set by the first cabinet write after a reset; selects the two-card mix. */
	atomic_int active;
	atomic_uint_least32_t dropped_frames;
} spike_cabinet_audio_t;

void spike_cabinet_audio_init(spike_cabinet_audio_t *queue);
/* Call only with both guest writers stopped or parked. */
void spike_cabinet_audio_reset(spike_cabinet_audio_t *queue);
int spike_cabinet_audio_active(const spike_cabinet_audio_t *queue);
/* Accepts every frame; frames that do not fit are dropped and counted. */
size_t spike_cabinet_audio_push(spike_cabinet_audio_t *queue,
	const int16_t *interleaved_samples, size_t frames);
size_t spike_cabinet_audio_pop(spike_cabinet_audio_t *queue,
	int16_t *interleaved_samples, size_t frames);
