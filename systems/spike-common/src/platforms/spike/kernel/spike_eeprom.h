#pragma once
#include "games/game_profile.h"

struct spike2_i2c;

/* Repair only a profile-declared, checksum-valid EEPROM marker that is in its
 * known incomplete state. Blank or corrupt state is left untouched. The
 * caller owns persistence and may flush when the returned count is nonzero. */
size_t spike_repair_eeprom_markers(
	const machine_profile_t *profile,
	struct spike2_i2c *i2c);
