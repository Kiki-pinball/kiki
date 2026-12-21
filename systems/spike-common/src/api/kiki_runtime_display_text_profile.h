#ifndef KIKI_RUNTIME_DISPLAY_TEXT_PROFILE_H
#define KIKI_RUNTIME_DISPLAY_TEXT_PROFILE_H

#include <stdint.h>
#include <string.h>

#include "api/kiki_runtime.h"
#include "api/kiki_runtime_profile.h"
#include "api/kiki_runtime_platform.h"

static inline uint32_t kiki_runtime_display_text_profile_source_mask(
	const machine_radium_text_profile_t *radium)
{
	if (!radium)
		return 0;
	if (radium->layout == MACHINE_RADIUM_TEXT_LAYOUT_RADIUM_OBJECT)
		return KIKI_DISPLAY_TEXT_SOURCE_MASK_RADIUM;
	return 0;
}

/* Pure fail-closed validation shared by runtime plumbing and focused tests.
 * Signature bytes are authenticated later, after the guest image is mapped. */
static inline int kiki_runtime_display_text_profile_valid(
	const machine_radium_text_profile_t *radium,
	kiki_runtime_platform_t platform, uintptr_t frame_boundary)
{
	if (!radium || !radium->verified || !radium->render_va ||
	    !frame_boundary ||
	    radium->layout != MACHINE_RADIUM_TEXT_LAYOUT_RADIUM_OBJECT ||
	    !radium->vtable_address_point_va || !radium->name_string_offset ||
	    !radium->text_string_offset || !radium->render_enabled_offset)
		return 0;
	return kiki_platform_by_id(platform) != NULL;
}

typedef struct {
	uint32_t render_address;
	uint32_t vtable_address_point;
	uint32_t frame_boundary_address;
} kiki_runtime_display_text_arm32_addresses_t;

static inline int kiki_runtime_display_text_profile_resolve_arm32(
	const machine_radium_text_profile_t *radium,
	kiki_runtime_platform_t platform, uint32_t image_base,
	uintptr_t frame_boundary,
	kiki_runtime_display_text_arm32_addresses_t *addresses)
{
	if (!addresses ||
	    !kiki_runtime_display_text_profile_valid(
	        radium, platform, frame_boundary))
		return -1;
	memset(addresses, 0, sizeof(*addresses));
	if (kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, radium->render_va,
	        &addresses->render_address) != 0 ||
	    kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, radium->vtable_address_point_va,
	        &addresses->vtable_address_point) != 0 ||
	    kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, frame_boundary,
	        &addresses->frame_boundary_address) != 0)
		return -1;
	return 0;
}

#endif
