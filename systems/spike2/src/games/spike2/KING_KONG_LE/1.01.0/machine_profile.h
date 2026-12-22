#ifndef KIKI_GAMES_KING_KONG_LE_1_01_0_MACHINE_PROFILE_H
#define KIKI_GAMES_KING_KONG_LE_1_01_0_MACHINE_PROFILE_H

#include "games/game_profile.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Cabinet wiring shared with 1.03.0. */
extern const machine_switch_t king_kong_le_1_01_0_switches[88];
extern const machine_driver_t king_kong_le_1_01_0_drivers[25];
extern const machine_lamp_t king_kong_le_1_01_0_lamps[496];
extern const machine_nodebus_slot_t king_kong_le_1_01_0_nodebus_slots[8];

extern const machine_profile_t king_kong_le_1_01_0_profile;

#ifdef __cplusplus
}
#endif

#endif
