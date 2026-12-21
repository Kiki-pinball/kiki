#ifndef KIKI_RUNTIME_DISCOVERY_H
#define KIKI_RUNTIME_DISCOVERY_H

#include <stdio.h>
#include "games/game_profile.h"

/* Session-owned, deliberately incomplete machine description. No registry
 * lookup, learned target labels, or guessed guest addresses. */
typedef struct {
	machine_profile_t machine;
	machine_nodebus_profile_t nodebus;
	machine_nodebus_slot_t slots[64];
	machine_nodebus_slot_version_t versions[64];
	machine_switch_t switches[512];
	char switch_names[512][128];
	uint64_t board_table_rva, family_table_rva, master_table_rva;
	unsigned declared_boards, omitted_boards;
	unsigned software_country_dip_bank;
	char directory[96];
	char identity[128];
} kiki_runtime_discovery_t;

/* Bounded structural tables only; no code patches or target-profile lookup. */
void kiki_runtime_discover_hardware(FILE *file, const char *game_path,
	kiki_runtime_discovery_t *discovery);

/* Requires /games/<directory>/game and a dynamic little-endian ELF with
 * the linked platform's interpreter and ABI. Full loading/verification
 * remains the loader's responsibility. Restores the stream position. */
int kiki_runtime_discover(FILE *file, const char *game_path,
	kiki_runtime_discovery_t *discovery);

#endif
