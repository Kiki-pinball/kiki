#ifndef KIKI_RUNTIME_PROFILE_H
#define KIKI_RUNTIME_PROFILE_H

#include "api/kiki_runtime.h"
#include "games/game_profile.h"
#include "loader/profile_rva.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Resolve one image-base-0 ARM32 profile RVA from the loader's observed base.
 * Current Spike 2 images normally report base zero; callers must still pass
 * the loader value rather than assuming that layout. Zero is an absent
 * optional anchor and must remain zero. */
static inline int kiki_runtime_profile_resolve_arm32_rva(
	kiki_runtime_platform_t platform, uint32_t image_base, uintptr_t rva,
	uint32_t *address)
{
	if (platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		return -1;
	return kiki_arm32_profile_rva_resolve(image_base, rva, address);
}

static inline int kiki_runtime_profile_resolve_frame_timer(
	const machine_frame_timer_profile_t *profile,
	kiki_runtime_platform_t platform, uint32_t image_base,
	machine_frame_timer_profile_t *resolved_profile)
{
	if (!profile || !resolved_profile)
		return -1;
	machine_frame_timer_profile_t resolved = *profile;
	uint32_t address;
	if (kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, profile->callback_va, &address) != 0)
		return -1;
	resolved.callback_va = (uintptr_t)address;
	if (kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, profile->callback_argument_va,
	        &address) != 0)
		return -1;
	resolved.callback_argument_va = (uintptr_t)address;
	if (kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, profile->proc_dispatch_va,
	        &address) != 0)
		return -1;
	resolved.proc_dispatch_va = (uintptr_t)address;
	*resolved_profile = resolved;
	return 0;
}

static inline int kiki_runtime_profile_resolve_switch_anchors(
	const machine_switch_anchors_t *profile,
	kiki_runtime_platform_t platform, uint32_t image_base,
	machine_switch_anchors_t *resolved_profile)
{
	if (!profile || !resolved_profile ||
	    profile->channel_idle_stride > UINT32_MAX)
		return -1;
	machine_switch_anchors_t resolved = *profile;
	uint32_t address;
	if (kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, profile->translate_switch_va,
	        &address) != 0)
		return -1;
	resolved.translate_switch_va = (uintptr_t)address;
	if (kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, profile->channel_idle_base_va,
	        &address) != 0)
		return -1;
	resolved.channel_idle_base_va = (uintptr_t)address;
	if (kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, profile->switch_event_enqueue_va,
	        &address) != 0)
		return -1;
	resolved.switch_event_enqueue_va = (uintptr_t)address;
	if (kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, profile->switch_event_dispatch_va,
	        &address) != 0)
		return -1;
	resolved.switch_event_dispatch_va = (uintptr_t)address;
	if (kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, profile->switch_event_schedule_va,
	        &address) != 0)
		return -1;
	resolved.switch_event_schedule_va = (uintptr_t)address;
	*resolved_profile = resolved;
	return 0;
}

kiki_runtime_platform_t kiki_runtime_profile_platform(
	const machine_profile_t *profile);

/* Any-platform lookup: the portable runtime dispatches its per-architecture
 * backend on the returned profile's platform. */
const machine_profile_t *kiki_runtime_profile_lookup(const char *game_path);

/* Resolve the profile the runtime should load. An explicit, non-empty
 * profile_id (e.g. "GODZILLA_LE/1.14.0") is authoritative: it must equal one
 * registered id literally and NEVER falls back to aliases or path inference,
 * so a supplied-but-unknown or non-canonical id resolves to NULL rather than
 * silently binding a different version. NULL/empty retains the internal legacy
 * inference used by focused profile-resolution tests; the public runtime create
 * contract rejects that mode. */
const machine_profile_t *kiki_runtime_profile_resolve(
	const char *profile_id, const char *game_path);

/* Compatibility lookup limited to spike2/armhf profiles. */
const machine_profile_t *kiki_runtime_profile_for_game_path(
	const char *game_path);

#ifdef __cplusplus
}
#endif

#endif
