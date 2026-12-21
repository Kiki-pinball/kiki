#include "platforms/spike2/kernel/spike2_patches.h"
#include "loader/profile_rva.h"

#include <string.h>

#define ARM_MOV_R0_1 0xe3a00001u
#define ARM_MOV_R0_0 0xe3a00000u
#define ARM_MOV_R3_7 0xe3a03007u
#define ARM_MOV_R3_2 0xe3a03002u

typedef struct {
	const char *tag;
	uint32_t address;
	uint32_t expected;
	uint32_t replacement;
} patch_word_t;

static void clear_result(kiki_spike2_patch_result_t *result)
{
	if (result)
		memset(result, 0, sizeof(*result));
}

static kiki_spike2_patch_status_t fail(
	kiki_spike2_patch_result_t *result,
	kiki_spike2_patch_status_t status,
	const patch_word_t *patch,
	uint32_t actual)
{
	if (result) {
		result->status = status;
		if (patch) {
			result->tag = patch->tag;
			result->address = patch->address;
			result->expected = patch->expected;
			result->actual = actual;
		}
	}
	return status;
}

static uint32_t *resolve_word(guest_mem_t *memory, uint32_t address)
{
	if (!memory || !memory->host || address < memory->base)
		return NULL;
	uint64_t offset = (uint64_t)address - memory->base;
	if (offset > memory->size || memory->size - (size_t)offset < sizeof(uint32_t))
		return NULL;
	return (uint32_t *)((uint8_t *)memory->host + (size_t)offset);
}

static int build_plan(
	const machine_profile_t *profile, uint32_t image_base,
	kiki_spike2_factory_config_mode_t factory_config_mode,
	kiki_spike2_ic_mode_t ic_mode,
	patch_word_t *plan,
	size_t capacity)
{
	const machine_patch_profile_t *patches = profile->patches;
	size_t count = 0;
	for (size_t i = 0; i < patches->factory_config_bl_site_count; ++i) {
		if (count >= capacity)
			return 0;
		uint32_t address;
		if (kiki_arm32_profile_rva_resolve(
		        image_base, patches->factory_config_bl_sites[i].bl_va,
		        &address) != 0)
			return -1;
		plan[count++] = (patch_word_t) {
			patches->factory_config_bl_sites[i].tag,
			address,
			patches->factory_config_bl_sites[i].bl_expected,
			factory_config_mode ==
				KIKI_SPIKE2_FACTORY_CONFIG_FORCED_INVALID
				? ARM_MOV_R0_0 : ARM_MOV_R0_1,
		};
	}
	for (size_t i = 0; i < patches->runtime_word_patch_count; ++i) {
		if (count >= capacity)
			return 0;
		uint32_t address;
		if (kiki_arm32_profile_rva_resolve(
		        image_base, patches->runtime_word_patches[i].va,
		        &address) != 0)
			return -1;
		plan[count++] = (patch_word_t) {
			patches->runtime_word_patches[i].tag,
			address,
			patches->runtime_word_patches[i].expected,
			patches->runtime_word_patches[i].replacement,
		};
	}
	if (ic_mode == KIKI_SPIKE2_IC_LOCAL_SERVICE) {
		for (size_t i = 0; i < patches->local_ic_word_patch_count; ++i) {
			if (count >= capacity)
				return 0;
			uint32_t address;
			if (kiki_arm32_profile_rva_resolve(
			        image_base, patches->local_ic_word_patches[i].va,
			        &address) != 0)
				return -1;
			plan[count++] = (patch_word_t) {
				patches->local_ic_word_patches[i].tag,
				address,
				patches->local_ic_word_patches[i].expected,
				patches->local_ic_word_patches[i].replacement,
			};
		}
	}
	if (profile->nodebus && profile->nodebus->node_status_ok_patch_va) {
		if (count >= capacity)
			return 0;
		uint32_t address;
		if (kiki_arm32_profile_rva_resolve(
		        image_base, profile->nodebus->node_status_ok_patch_va,
		        &address) != 0)
			return -1;
		plan[count++] = (patch_word_t) {
			"node_status_ok",
			address,
			ARM_MOV_R3_7,
			ARM_MOV_R3_2,
		};
	}
	return (int)count;
}

kiki_spike2_patch_status_t kiki_spike2_apply_profile_patches(
	const machine_profile_t *profile, uint32_t image_base,
	guest_mem_t *game_memory,
	kiki_spike2_factory_config_mode_t factory_config_mode,
	kiki_spike2_ic_mode_t ic_mode,
	kiki_spike2_patch_result_t *result)
{
	patch_word_t plan[64];
	clear_result(result);
	if (!profile || !game_memory || !game_memory->host ||
	    (factory_config_mode !=
	         KIKI_SPIKE2_FACTORY_CONFIG_EMULATED_VALID &&
	     factory_config_mode !=
	         KIKI_SPIKE2_FACTORY_CONFIG_FORCED_INVALID) ||
	    (ic_mode != KIKI_SPIKE2_IC_LOCAL_SERVICE &&
	     ic_mode != KIKI_SPIKE2_IC_FORCED_OFFLINE))
		return fail(result, KIKI_SPIKE2_PATCH_INVALID_ARGUMENT, NULL, 0);
	if (!profile->platform || strcmp(profile->platform, "spike2") != 0 ||
	    !profile->guest_abi || strcmp(profile->guest_abi, "armhf") != 0 ||
	    !profile->patches || !profile->patches->runtime_patches_verified ||
	    (profile->patches->factory_config_bl_site_count != 0 &&
	     !profile->patches->factory_config_bl_sites) ||
	    (profile->patches->runtime_word_patch_count != 0 &&
	     !profile->patches->runtime_word_patches) ||
	    (profile->patches->local_ic_word_patch_count != 0 &&
	     !profile->patches->local_ic_word_patches))
		return fail(result, KIKI_SPIKE2_PATCH_UNSUPPORTED_PROFILE, NULL, 0);
	size_t remaining = sizeof(plan) / sizeof(plan[0]);
	if (profile->patches->factory_config_bl_site_count > remaining)
		return fail(result, KIKI_SPIKE2_PATCH_UNSUPPORTED_PROFILE, NULL, 0);
	remaining -= profile->patches->factory_config_bl_site_count;
	if (profile->patches->runtime_word_patch_count > remaining)
		return fail(result, KIKI_SPIKE2_PATCH_UNSUPPORTED_PROFILE, NULL, 0);
	remaining -= profile->patches->runtime_word_patch_count;
	if (ic_mode == KIKI_SPIKE2_IC_LOCAL_SERVICE) {
		if (profile->patches->local_ic_word_patch_count > remaining)
			return fail(
				result, KIKI_SPIKE2_PATCH_UNSUPPORTED_PROFILE, NULL, 0);
		remaining -= profile->patches->local_ic_word_patch_count;
	}
	if (profile->nodebus && profile->nodebus->node_status_ok_patch_va &&
	    remaining == 0)
		return fail(result, KIKI_SPIKE2_PATCH_UNSUPPORTED_PROFILE, NULL, 0);

	int plan_count = build_plan(
		profile, image_base, factory_config_mode, ic_mode,
		plan, sizeof(plan) / sizeof(plan[0]));
	if (plan_count < 0)
		return fail(
			result, KIKI_SPIKE2_PATCH_ADDRESS_OUT_OF_RANGE, NULL, 0);
	size_t count = (size_t)plan_count;
	if (count == 0)
		return fail(result, KIKI_SPIKE2_PATCH_UNSUPPORTED_PROFILE, NULL, 0);

	/* First pass: refuse the complete patch set if any version guard fails. */
	for (size_t i = 0; i < count; ++i) {
		uint32_t *word = resolve_word(game_memory, plan[i].address);
		if (!word)
			return fail(result, KIKI_SPIKE2_PATCH_ADDRESS_OUT_OF_RANGE, &plan[i], 0);
		uint32_t actual;
		memcpy(&actual, word, sizeof(actual));
		if (actual != plan[i].expected && actual != plan[i].replacement)
			return fail(result, KIKI_SPIKE2_PATCH_EXPECTED_MISMATCH, &plan[i], actual);
	}

	/* Second pass: all guards matched, so changing the set cannot leave a
	 * half-patched executable because of a later version mismatch. */
	for (size_t i = 0; i < count; ++i) {
		uint32_t *word = resolve_word(game_memory, plan[i].address);
		uint32_t actual;
		memcpy(&actual, word, sizeof(actual));
		if (actual == plan[i].replacement) {
			if (result)
				result->already_applied_count++;
			continue;
		}
		memcpy(word, &plan[i].replacement, sizeof(plan[i].replacement));
		if (result)
			result->applied_count++;
	}
	if (result)
		result->status = KIKI_SPIKE2_PATCH_OK;
	return KIKI_SPIKE2_PATCH_OK;
}
