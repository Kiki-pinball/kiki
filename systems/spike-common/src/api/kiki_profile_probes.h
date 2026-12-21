#ifndef KIKI_PROFILE_PROBES_H
#define KIKI_PROFILE_PROBES_H

#include "api/kiki_runtime.h"
#include "api/kiki_runtime_profile.h"
#include "games/game_profile.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*kiki_profile_probe_read_fn)(
	void *user, uint32_t address, void *destination, size_t length);

/* Resolve the compiled root RVA for every bounded probe. Pointer-chain
 * offsets and pointers read from guest memory remain untouched. */
int kiki_profile_probes_resolve_profile(
	const machine_profile_probe_profile_t *profile,
	kiki_runtime_platform_t platform, uint32_t image_base,
	machine_profile_probe_profile_t *resolved_profile,
	machine_profile_probe_t *resolved_probes, size_t resolved_capacity);

int kiki_profile_probes_snapshot(
	const machine_profile_probe_profile_t *profile,
	kiki_profile_probe_read_fn read_memory,
	void *read_user,
	kiki_runtime_profile_probe_diagnostics_t *diagnostics);

#ifdef __cplusplus
}
#endif

#endif
