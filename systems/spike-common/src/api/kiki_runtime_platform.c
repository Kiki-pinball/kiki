#include "api/kiki_runtime_platform.h"
#include "include/kiki/kiki_game_formats.h"
#include <string.h>

static const kiki_linked_platform_t platforms[] = {
#include "kiki_platforms.inc"
};

#define PLATFORM_COUNT (sizeof(platforms) / sizeof(platforms[0]))

const kiki_linked_platform_t *kiki_platform_by_id(uint32_t id)
{
	for (size_t i = 0; i < PLATFORM_COUNT; ++i)
		if (platforms[i].id == id)
			return &platforms[i];
	return NULL;
}

const kiki_linked_platform_t *kiki_platform_by_name(const char *name, const char *abi)
{
	if (!name || !abi) return NULL;
	for (size_t i = 0; i < PLATFORM_COUNT; ++i)
		if (!strcmp(platforms[i].name, name) && !strcmp(platforms[i].guest_abi, abi))
			return &platforms[i];
	return NULL;
}

const kiki_linked_platform_t *kiki_platform_by_elf(unsigned elf_class, unsigned machine)
{
	for (size_t i = 0; i < PLATFORM_COUNT; ++i)
		if (platforms[i].elf_class == elf_class && platforms[i].machine == machine)
			return &platforms[i];
	return NULL;
}
