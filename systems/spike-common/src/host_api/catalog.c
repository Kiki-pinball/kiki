/* Statically linked catalog. This target links machine data directly.
 * Neither the public header nor the managed caller depends on the Spike ABI. */
#include "kiki_host_catalog.h"
#include "api/kiki_runtime_platform.h"
#include "api/kiki_runtime_profile.h"
#include "include/kiki/kiki_game_formats.h"
#include <string.h>

static int32_t validate(const kiki_host_profile *out)
{
	if (!out) return KIKI_HOST_INVALID;
	if (out->size < sizeof(*out) || out->abi != KIKI_HOST_ABI)
		return KIKI_HOST_INCOMPATIBLE;
	return KIKI_HOST_OK;
}

static int32_t describe(uint32_t index, const machine_profile_t *machine, kiki_host_profile *out)
{
	if (!machine || !machine->profile_id || !machine->game_id || !machine->game_version)
		return KIKI_HOST_INTERNAL;
	const kiki_linked_platform_t *platform =
		kiki_platform_by_name(machine->platform, machine->guest_abi);
	if (!platform) return KIKI_HOST_INTERNAL;
	kiki_host_profile profile = {0};
	profile.size = out->size;
	profile.abi = KIKI_HOST_ABI;
	profile.index = index;
	profile.capabilities = KIKI_HOST_CAP_SWITCH | KIKI_HOST_CAP_REALTIME_SWITCH |
		KIKI_HOST_CAP_SIGNALS | KIKI_HOST_CAP_AUDIO_S16 |
		KIKI_HOST_CAP_CPU_FRAME | KIKI_HOST_CAP_MULTI_DISPLAY | KIKI_HOST_CAP_SWITCH_RULES;
    if (platform->id == KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
        profile.capabilities |= KIKI_HOST_CAP_PAUSE;
    else
        profile.capabilities |= KIKI_HOST_CAP_LOW_LATENCY_AUDIO;
#ifdef _WIN32
	/* Device and renderer compatibility are negotiated after start. */
	profile.capabilities |= KIKI_HOST_CAP_GPU_NEGOTIATION;
#endif
	if (platform->connected_players)
		profile.capabilities |= KIKI_HOST_CAP_CONNECTED_PLAYERS;
	if (platform->formats & KIKI_GAME_FORMAT_EXTRACTED)
		profile.formats |= KIKI_HOST_EXTRACTED;
	if (platform->formats & KIKI_GAME_FORMAT_ROM_SET)
		profile.formats |= KIKI_HOST_ROM_SET;
	profile.system_id = platform->name;
	profile.profile_id = machine->profile_id;
	profile.game_id = machine->game_id;
	profile.game_version = machine->game_version;
	profile.title = machine->display_title ? machine->display_title : machine->game_id;
	*out = profile;
	return KIKI_HOST_OK;
}


int kiki_spike_matches(const char *name, uint32_t id)
{
    const kiki_linked_platform_t *p = kiki_platform_by_id(id);
    return p && name && !strcmp(p->name, name);
}

int32_t kiki_spike_describe(uint32_t index, kiki_host_profile *out, kiki_host_inventory *inv)
{
    const machine_profile_t *m = shim_machine_profile_at(index);
    if (!m) return KIKI_HOST_END;
    if (inv) {
        kiki_machine_profile_info_t info = {0};
        info.struct_size = sizeof(info);
        if (kiki_machine_profile_get_info(index, &info) != KIKI_STATUS_OK) return KIKI_HOST_INTERNAL;
        inv->directory = info.game_dir_name_utf8;
        inv->switches = info.switch_count;
        inv->drivers = info.driver_count;
        inv->lamps = info.lamp_count;
        inv->nodes = info.node_count;
        return KIKI_HOST_OK;
    }
    int32_t rc = validate(out);
    return rc == KIKI_HOST_OK ? describe(index, m, out) : rc;
}
