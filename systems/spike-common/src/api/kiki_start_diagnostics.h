#ifndef KIKI_START_DIAGNOSTICS_H
#define KIKI_START_DIAGNOSTICS_H

#include "api/kiki_runtime.h"
#include "api/kiki_runtime_profile.h"
#include "games/game_profile.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*kiki_start_diagnostics_read_fn)(
	void *user, uint32_t address, void *destination, size_t length);
typedef int (*kiki_start_diagnostics_write_fn)(
	void *user, uint32_t address, const void *source, size_t length);

/* Copy an ARM32 profile while resolving only its image-base-0 RVAs. Structural
 * offsets, bounds, names, and pointers read later from guest memory are kept
 * unchanged. */
int kiki_start_diagnostics_resolve_profile(
	const machine_start_diag_profile_t *profile,
	kiki_runtime_platform_t platform, uint32_t image_base,
	machine_start_diag_profile_t *resolved_profile);

/* Build one bounded semantic snapshot from a compiled machine profile. The
 * reader is deliberately one-way and receives only addresses selected by the
 * profile. Semantic validation failures are returned in diagnostics->status;
 * the function itself returns nonzero only for invalid host arguments. */
int kiki_start_diagnostics_snapshot(
	const machine_start_diag_profile_t *profile,
	kiki_start_diagnostics_read_fn read_memory,
	void *read_user,
	kiki_runtime_start_diagnostics_t *diagnostics);

/* Development-only bounded repair for one semantic ball-device count. Exact
 * verified profile metadata supplies the target address; arbitrary guest
 * addresses are never accepted. */
int kiki_start_diagnostics_set_device_count(
	const machine_start_diag_profile_t *profile,
	kiki_start_diagnostics_read_fn read_memory,
	kiki_start_diagnostics_write_fn write_memory,
	void *memory_user, uint32_t device_index, uint8_t ball_count,
	uint8_t *previous_count);

#ifdef __cplusplus
}
#endif

#endif
