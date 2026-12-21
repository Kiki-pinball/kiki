#ifndef KIKI_SPIKE2_PATCHES_H
#define KIKI_SPIKE2_PATCHES_H

#include <stddef.h>
#include <stdint.h>

#include "games/game_profile.h"
#include "guest/guest_mem_cpu.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	KIKI_SPIKE2_PATCH_OK = 0,
	KIKI_SPIKE2_PATCH_INVALID_ARGUMENT = -1,
	KIKI_SPIKE2_PATCH_UNSUPPORTED_PROFILE = -2,
	KIKI_SPIKE2_PATCH_ADDRESS_OUT_OF_RANGE = -3,
	KIKI_SPIKE2_PATCH_EXPECTED_MISMATCH = -4,
} kiki_spike2_patch_status_t;

typedef enum {
	/* The default emulator path reports the verified factory configuration as
	 * valid. FORCED_INVALID selects the same guarded call sites but returns
	 * false. */
	KIKI_SPIKE2_FACTORY_CONFIG_EMULATED_VALID = 0,
	KIKI_SPIKE2_FACTORY_CONFIG_FORCED_INVALID = 1,
} kiki_spike2_factory_config_mode_t;

typedef enum {
	KIKI_SPIKE2_IC_LOCAL_SERVICE = 0,
	KIKI_SPIKE2_IC_FORCED_OFFLINE = 1,
} kiki_spike2_ic_mode_t;

typedef struct {
	kiki_spike2_patch_status_t status;
	const char *tag;
	uint32_t address;
	uint32_t expected;
	uint32_t actual;
	size_t applied_count;
	size_t already_applied_count;
} kiki_spike2_patch_result_t;

/* Apply the guarded ARM32 patches described by a Spike 2 machine profile.
 *
 * Validation is deliberately all-or-nothing: every address and expected word
 * is checked before any guest byte is changed. Calling the function again is
 * safe; replacement values are accepted and reported as already applied.
 * factory_config_mode changes only the verified factory-query return values;
 * ic_mode selects whether guarded local-IC presentation patches participate;
 * runtime-word and node-status patches retain their profile replacements.
 * The caller must invoke this before guest execution starts so Unicorn cannot
 * have cached translated blocks containing the original instructions. */
kiki_spike2_patch_status_t kiki_spike2_apply_profile_patches(
	const machine_profile_t *profile, uint32_t image_base,
	guest_mem_t *game_memory,
	kiki_spike2_factory_config_mode_t factory_config_mode,
	kiki_spike2_ic_mode_t ic_mode,
	kiki_spike2_patch_result_t *result);

#ifdef __cplusplus
}
#endif

#endif
