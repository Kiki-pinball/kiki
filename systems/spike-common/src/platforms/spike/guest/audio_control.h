#ifndef KIKI_GUEST_AUDIO_CONTROL_H
#define KIKI_GUEST_AUDIO_CONTROL_H

#include <stdint.h>

/* Private guest/runtime protocol, not part of the public runtime ABI.
 * _IOW('K', 1, 12): identical layout on ARM32 and AArch64. */
#define KIKI_AUDIO_MIXER_SET UINT32_C(0x400c4b01)
#define KIKI_AUDIO_BACKBOX 0u
#define KIKI_AUDIO_CABINET 1u
#define KIKI_AUDIO_PCM_VOLUME 0u
#define KIKI_AUDIO_LINE_SWITCH 1u
#define KIKI_AUDIO_HEADPHONE_VOLUME 2u
#define KIKI_AUDIO_HEADPHONE_SWITCH 3u
#define KIKI_AUDIO_PCM_MAX 192u

typedef struct {
	uint32_t card;
	uint32_t control;
	int32_t value;
} kiki_audio_mixer_command_t;

typedef int (*kiki_audio_mixer_write_fn)(
	void *user, const kiki_audio_mixer_command_t *command);

#endif
