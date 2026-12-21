#ifndef KIKI_PROFILE_RVA_H
#define KIKI_PROFILE_RVA_H

#include <stdint.h>

/* Resolve an image-base-0 ARM32 profile RVA from the loader's observed base.
 * Zero represents an absent optional anchor and remains zero. */
static inline int kiki_arm32_profile_rva_resolve(
	uint32_t image_base, uintptr_t rva, uint32_t *address)
{
	if (!address)
		return -1;
	if (!rva) {
		*address = 0;
		return 0;
	}
	if ((uint64_t)rva > UINT32_MAX - (uint64_t)image_base)
		return -1;
	*address = image_base + (uint32_t)rva;
	return 0;
}

#endif
