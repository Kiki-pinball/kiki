#ifndef KIKI_GAMES_FOO_FIGHTERS_PRO_1_05_0_MACHINE_PROFILE_H
#define KIKI_GAMES_FOO_FIGHTERS_PRO_1_05_0_MACHINE_PROFILE_H

#include "games/game_profile.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Cabinet wiring shared with 1.06.0. */
extern const machine_switch_t foo_fighters_pro_1_05_0_switches[80];
extern const machine_driver_t foo_fighters_pro_1_05_0_drivers[17];
extern const machine_lamp_t foo_fighters_pro_1_05_0_lamps[409];
extern const machine_nodebus_slot_t foo_fighters_pro_1_05_0_nodebus_slots[6];
extern const machine_nodebus_optional_slot_t foo_fighters_pro_1_05_0_optional_slots[2];
extern const char *const foo_fighters_pro_1_05_0_rest_closed[];

extern const machine_profile_t foo_fighters_pro_1_05_0_profile;

#ifdef __cplusplus
}
#endif

#endif
