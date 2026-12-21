#ifndef KIKI_EMU_GUEST_MEM_INTERNAL_H
#define KIKI_EMU_GUEST_MEM_INTERNAL_H

#include "guest/guest_mem_cpu.h"

/* Shared backing allocation only. Callers retain their existing validation and
 * status policy: legacy reserve does not use the stricter neutral CPU API.
 * Returns zero on success, -1 on allocation failure; ownership stays with gm. */
int guest_mem_reserve_backing(guest_mem_t *gm, uint64_t base, size_t size);

#endif
