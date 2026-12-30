#ifndef KIKI_RUNTIME_PLATFORM_H
#define KIKI_RUNTIME_PLATFORM_H
#include "api/kiki_runtime.h"

typedef struct {
	kiki_runtime_platform_t id;
	const char *name, *guest_abi;
	uint32_t formats;
	unsigned elf_class, machine;
	uint32_t flags_mask, flags;
	const char *interpreter, *legacy_interpreter;
	int connected_players;
} kiki_linked_platform_t;

const kiki_linked_platform_t *kiki_platform_by_id(uint32_t id);
const kiki_linked_platform_t *kiki_platform_by_name(const char *name, const char *abi);
const kiki_linked_platform_t *kiki_platform_by_elf(unsigned elf_class, unsigned machine);

#endif
