/* Shared freestanding ALSA mixer adapter. Include after open/close/ioctl
 * declarations. Mixer handles retain card identity; elements retain both card
 * and control identity so cabinet/headphone writes cannot change the backbox. */
#include "platforms/spike/guest/audio_control.h"

struct kiki_mixer_element { unsigned card; unsigned control; unsigned owner; };
struct kiki_mixer_handle {
	unsigned used;
	unsigned card;
	int fd;
	struct kiki_mixer_element elements[4];
};
struct kiki_mixer_id { unsigned index; char name[60]; };
static struct kiki_mixer_handle kiki_mixers[8];

static int mixer_name_is(const char *a, const char *b)
{
	if (!a || !b) return 0;
	while (*a && *a == *b) { ++a; ++b; }
	return *a == *b;
}

static struct kiki_mixer_handle *mixer_handle(void *pointer)
{
	for (unsigned i = 0; i < 8; ++i)
		if (pointer == &kiki_mixers[i] &&
		    __atomic_load_n(&kiki_mixers[i].used, __ATOMIC_ACQUIRE))
			return &kiki_mixers[i];
	return (void *)0;
}

static const struct kiki_mixer_element *mixer_element(void *pointer)
{
	for (unsigned c = 0; c < 8; ++c)
		for (unsigned e = 0; e < 4; ++e)
			if (pointer == &kiki_mixers[c].elements[e] &&
			    __atomic_load_n(&kiki_mixers[c].used, __ATOMIC_ACQUIRE) &&
			    kiki_mixers[c].card < 2)
				return &kiki_mixers[c].elements[e];
	return (void *)0;
}

__attribute__((visibility("default")))
int snd_mixer_open(void **mixer, int mode)
{
	(void)mode;
	if (!mixer) return -22;
	for (unsigned i = 0; i < 8; ++i) {
		unsigned unused = 0;
		if (!__atomic_compare_exchange_n(&kiki_mixers[i].used, &unused,
		        1, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) continue;
		kiki_mixers[i].card = 2;
		kiki_mixers[i].fd = -1;
		for (unsigned e = 0; e < 4; ++e) {
			kiki_mixers[i].elements[e].owner = i;
			kiki_mixers[i].elements[e].control = e;
		}
		*mixer = &kiki_mixers[i];
		return 0;
	}
	return -24;
}

__attribute__((visibility("default")))
int snd_mixer_close(void *mixer)
{
	struct kiki_mixer_handle *handle = mixer_handle(mixer);
	if (!handle) return -22;
	if (handle->fd >= 0) (void)close(handle->fd);
	handle->fd = -1;
	__atomic_store_n(&handle->used, 0, __ATOMIC_RELEASE);
	return 0;
}

__attribute__((visibility("default")))
int snd_mixer_attach(void *mixer, const char *name)
{
	struct kiki_mixer_handle *handle = mixer_handle(mixer);
	if (!handle) return -22;
	unsigned card;
	if (mixer_name_is(name, "backbox") || mixer_name_is(name, "default") ||
	    mixer_name_is(name, "hw:0") ||
	    mixer_name_is(name, "sysdefault:CARD=sgtl5000main")) card = 0;
	else if (mixer_name_is(name, "cabinet") || mixer_name_is(name, "hw:1") ||
	    mixer_name_is(name, "sysdefault:CARD=sgtl5000center")) card = 1;
	else return -2;
	if (handle->fd < 0) handle->fd = open("/dev/kiki-audio", 1);
	if (handle->fd < 0) return -19;
	handle->card = card;
	for (unsigned e = 0; e < 4; ++e) handle->elements[e].card = card;
	return 0;
}

__attribute__((visibility("default")))
int snd_mixer_selem_register(void *mixer, void *options, void **cls)
{
	(void)options;
	if (cls) *cls = (void *)0;
	return mixer_handle(mixer) ? 0 : -22;
}
__attribute__((visibility("default")))
int snd_mixer_load(void *mixer) { return mixer_handle(mixer) ? 0 : -22; }
__attribute__((visibility("default")))
size_t snd_mixer_selem_id_sizeof(void) { return sizeof(struct kiki_mixer_id); }
__attribute__((visibility("default")))
void snd_mixer_selem_id_set_index(void *id, unsigned index)
{ if (id) ((struct kiki_mixer_id *)id)->index = index; }
__attribute__((visibility("default")))
void snd_mixer_selem_id_set_name(void *id, const char *name)
{
	if (!id) return;
	struct kiki_mixer_id *value = id;
	unsigned n = 0;
	if (name) while (n < sizeof(value->name) - 1 && name[n]) {
		value->name[n] = name[n]; ++n;
	}
	value->name[n] = 0;
}
__attribute__((visibility("default")))
void *snd_mixer_find_selem(void *mixer, const void *id)
{
	struct kiki_mixer_handle *handle = mixer_handle(mixer);
	const struct kiki_mixer_id *value = id;
	if (!handle || handle->card > 1 || !value || value->index) return (void *)0;
	unsigned control;
	if (mixer_name_is(value->name, "PCM")) control = KIKI_AUDIO_PCM_VOLUME;
	else if (mixer_name_is(value->name, "Line Out Mute") ||
	         mixer_name_is(value->name, "Lineout")) control = KIKI_AUDIO_LINE_SWITCH;
	else if (mixer_name_is(value->name, "Headphone")) control = KIKI_AUDIO_HEADPHONE_VOLUME;
	else return (void *)0;
	return &handle->elements[control];
}
__attribute__((visibility("default")))
int snd_mixer_selem_get_playback_volume_range(void *element, long *min, long *max)
{
	const struct kiki_mixer_element *value = mixer_element(element);
	if (!value || !min || !max) return -22;
	if (value->control != KIKI_AUDIO_PCM_VOLUME &&
	    value->control != KIKI_AUDIO_HEADPHONE_VOLUME) return -22;
	*min = 0;
	*max = value->control == KIKI_AUDIO_PCM_VOLUME ? KIKI_AUDIO_PCM_MAX : 127;
	return 0;
}

static int mixer_submit(const struct kiki_mixer_element *element, unsigned control, int value)
{
	struct kiki_mixer_handle *handle = &kiki_mixers[element->owner];
	if (handle->fd < 0) return -19;
	kiki_audio_mixer_command_t command = {element->card, control, value};
	return ioctl(handle->fd, KIKI_AUDIO_MIXER_SET, &command) < 0 ? -5 : 0;
}
__attribute__((visibility("default")))
int snd_mixer_selem_set_playback_volume_all(void *element, long volume)
{
	const struct kiki_mixer_element *value = mixer_element(element);
	long min, max;
	if (!value || snd_mixer_selem_get_playback_volume_range(element, &min, &max)) return -22;
	if (volume < min || volume > max) return -22;
	return mixer_submit(value, value->control, (int)volume);
}
__attribute__((visibility("default")))
int snd_mixer_selem_set_playback_switch_all(void *element, int enabled)
{
	const struct kiki_mixer_element *value = mixer_element(element);
	if (!value || (enabled != 0 && enabled != 1)) return -22;
	unsigned control = value->control == KIKI_AUDIO_HEADPHONE_VOLUME
		? KIKI_AUDIO_HEADPHONE_SWITCH : KIKI_AUDIO_LINE_SWITCH;
	return mixer_submit(value, control, enabled);
}
