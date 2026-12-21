#ifndef KIKI_SPIKE_AUDIO_GAIN_H
#define KIKI_SPIKE_AUDIO_GAIN_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include "platforms/spike/guest/audio_control.h"

typedef struct {
	atomic_uint_least32_t codec[2][4];
} spike_audio_gain_t;

typedef struct {
	uint32_t codec[2][4];
} spike_audio_gain_snapshot_t;

/* Checkpoint callers quiesce guest writers before saving/restoring. */
void spike_audio_gain_save(const spike_audio_gain_t *gain, spike_audio_gain_snapshot_t *snapshot);
void spike_audio_gain_restore(spike_audio_gain_t *gain, const spike_audio_gain_snapshot_t *snapshot);

void spike_audio_gain_init(spike_audio_gain_t *gain);
/* Call only with producers stopped. Does not reinitialize atomic objects. */
void spike_audio_gain_reset(spike_audio_gain_t *gain);
int spike_audio_gain_mixer(void *user, const kiki_audio_mixer_command_t *command);
void spike_audio_gain_i2c(void *user, uint8_t slave,
	const uint8_t *bytes, size_t length);
/* Applies speaker L/R gain, saturating signed 16-bit samples.
 * The current ABI has no headphone output stream; see the Spike 2 cabinet
 * mix below for the second SGTL5000. */
void spike_audio_gain_apply(const spike_audio_gain_t *gain,
	const int16_t *input, int16_t *output, size_t frames);
float spike_audio_half_db_gain(int steps);
void spike_audio_apply_levels(float left_level, float right_level,
	const int16_t *input, int16_t *output, size_t frames);

float spike_audio_gain_sgtl_level(const spike_audio_gain_t *gain, unsigned card);

static inline int16_t spike_audio_saturate(float value)
{
	return value >= 32767.0f ? INT16_MAX :
		value <= -32768.0f ? INT16_MIN : (int16_t)value;
}

#endif
