#include "platforms/spike/audio_gain.h"
#include "host/run_log.h"
#include <math.h>
#include <string.h>

#define HALF_DB_MIN (-412)
#define HALF_DB_MAX 96
#define HALF_DB_COUNT (HALF_DB_MAX - HALF_DB_MIN + 1)

static float half_db_table[HALF_DB_COUNT];
static atomic_int half_db_state; /* 0 = uninit, 1 = building, 2 = ready */

float spike_audio_half_db_gain(int steps)
{
	if (steps == 0)
		return 1.0f;
	if (steps < HALF_DB_MIN || steps > HALF_DB_MAX)
		return powf(10.0f, (float)steps / 40.0f);
	if (atomic_load_explicit(&half_db_state, memory_order_acquire) != 2) {
		int expected = 0;
		if (atomic_compare_exchange_strong_explicit(
		    &half_db_state, &expected, 1,
		    memory_order_acq_rel, memory_order_acquire)) {
			for (int s = HALF_DB_MIN; s <= HALF_DB_MAX; ++s)
				half_db_table[s - HALF_DB_MIN] = powf(10.0f, (float)s / 40.0f);
			atomic_store_explicit(&half_db_state, 2, memory_order_release);
		} else {
			return powf(10.0f, (float)steps / 40.0f);
		}
	}
	return half_db_table[steps - HALF_DB_MIN];
}

void spike_audio_gain_save(const spike_audio_gain_t *gain, spike_audio_gain_snapshot_t *snapshot)
{
	for (unsigned c = 0; c < 2; ++c)
		for (unsigned e = 0; e < 4; ++e)
			snapshot->codec[c][e] = (uint32_t)atomic_load(&gain->codec[c][e]);
}

void spike_audio_gain_restore(spike_audio_gain_t *gain, const spike_audio_gain_snapshot_t *snapshot)
{
	for (unsigned c = 0; c < 2; ++c)
		for (unsigned e = 0; e < 4; ++e)
			atomic_store(&gain->codec[c][e], snapshot->codec[c][e]);
}

void spike_audio_gain_init(spike_audio_gain_t *gain)
{
	for (unsigned c = 0; c < 2; ++c)
		for (unsigned e = 0; e < 4; ++e)
			atomic_init(&gain->codec[c][e], e == 0 ? 192u : 1u);
}

void spike_audio_gain_reset(spike_audio_gain_t *gain)
{
	for (unsigned c = 0; c < 2; ++c)
		for (unsigned e = 0; e < 4; ++e)
			atomic_store(&gain->codec[c][e], e == 0 ? 192u : 1u);
}

int spike_audio_gain_mixer(void *user, const kiki_audio_mixer_command_t *command)
{
	spike_audio_gain_t *gain = user;
	if (!gain || !command || command->card > 1 || command->control > 3)
		return -22;
	unsigned max = command->control == KIKI_AUDIO_PCM_VOLUME ? 192u :
		command->control == KIKI_AUDIO_HEADPHONE_VOLUME ? 127u : 1u;
	if (command->value < 0 || (unsigned)command->value > max) return -22;
	uint32_t old = (uint32_t)atomic_exchange(
		&gain->codec[command->card][command->control], (unsigned)command->value);
	float level = spike_audio_gain_sgtl_level(gain, 0);
	kiki_run_log_printf("audio_control.log",
		"[audio-control] ALSA card=%s control=%u value=%d previous=%u "
		"speaker_gain=%.7f,%.7f\n",
		command->card ? "cabinet" : "backbox", command->control,
		command->value, old, level, level);
	return 0;
}

void spike_audio_gain_i2c(void *user, uint8_t slave,
	const uint8_t *bytes, size_t length)
{
	if (!user || !bytes || length < 2) return;
	unsigned reg = bytes[0], value = bytes[1];
	if (slave == 0x10 && reg == 2 && length == 2) {
		kiki_run_log_printf("audio_control.log",
			"[audio-control] MAX9850 slave=0x10 reg=0x02 value=0x%02x "
			"route=headphone (not in stereo speaker output)\n", value);
		return;
	}
}

void spike_audio_gain_apply(const spike_audio_gain_t *gain,
	const int16_t *input, int16_t *output, size_t frames)
{
	float level = spike_audio_gain_sgtl_level(gain, 0);
	spike_audio_apply_levels(level, level, input, output, frames);
}

void spike_audio_apply_levels(float left_level, float right_level,
	const int16_t *input, int16_t *output, size_t frames)
{
	if (left_level == 1.0f && right_level == 1.0f) {
		if (output != input)
			memcpy(output, input, frames * 2u * sizeof(int16_t));
		return;
	}
	if (left_level == 0.0f && right_level == 0.0f) {
		memset(output, 0, frames * 2u * sizeof(int16_t));
		return;
	}
	for (size_t i = 0; i < frames; ++i) {
		output[2u * i] = spike_audio_saturate((float)input[2u * i] * left_level);
		output[2u * i + 1u] = spike_audio_saturate((float)input[2u * i + 1u] * right_level);
	}
}

float spike_audio_gain_sgtl_level(const spike_audio_gain_t *gain, unsigned card)
{
	if (!gain || card > 1u)
		return 0.0f;
	unsigned volume = atomic_load_explicit(
		&gain->codec[card][KIKI_AUDIO_PCM_VOLUME], memory_order_relaxed);
	unsigned on = atomic_load_explicit(
		&gain->codec[card][KIKI_AUDIO_LINE_SWITCH], memory_order_relaxed);
	/* SGTL5000 userspace 192 = 0 dB, 0 = mute; 0.5 dB steps. */
	return volume && on ? spike_audio_half_db_gain((int)volume - 192) : 0.0f;
}
