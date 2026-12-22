#include "games/spike2/FOO_FIGHTERS_PRO/1.06.0/machine_profile.h"
#include "games/spike2/FOO_FIGHTERS_PRO/1.05.0/machine_profile.h"

/* Catalog only. ARM32 game SHA-256
 * 8fc118482cb9af4cf20a0f9adf0f981dbcc597834c5d1786fb79c6b17483024b
 * The 522 devices at 0x3bdd6b8 match 1.05.0 by class, board, channel,
 * label and coordinates. The callouts, switch order and board assignments
 * at 0x3bd93f8 also match. Share only the physical inventory.
 * The card supplies netbridge 0.5.0 and node applications 1.44.0.
 * TODO(PROPAGATE startup): runtime bindings and per-slot responses remain
 * unverified. Leave all guest addresses and launch patches unset. */
static const machine_nodebus_profile_t foo_fighters_pro_1_06_0_nodebus = {
    .firmware_v1 = 1,
    .firmware_v2 = 44,
    .populated_slots = foo_fighters_pro_1_05_0_nodebus_slots,
    .populated_slot_count = sizeof(foo_fighters_pro_1_05_0_nodebus_slots) / sizeof(foo_fighters_pro_1_05_0_nodebus_slots[0]),
    .optional_slots = foo_fighters_pro_1_05_0_optional_slots,
    .optional_slot_count = sizeof(foo_fighters_pro_1_05_0_optional_slots) / sizeof(foo_fighters_pro_1_05_0_optional_slots[0]),
};

const machine_profile_t foo_fighters_pro_1_06_0_profile = {
    .profile_id = "FOO_FIGHTERS_PRO/1.06.0",
    .game_id = "FOO_FIGHTERS_PRO",
    .game_version = "1.06.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "FOO_FIGHTERS_PRO 1.06.0",
    .game_dir_name = "foo_fighters_pro",
    .stern_model_code = "U5",
    .stern_game_number = "500-55U5-01",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.44.0",
    .switches = foo_fighters_pro_1_05_0_switches,
    .switch_count = sizeof(foo_fighters_pro_1_05_0_switches) / sizeof(foo_fighters_pro_1_05_0_switches[0]),
    .rest_closed_switch_ids = foo_fighters_pro_1_05_0_rest_closed,
    .drivers = foo_fighters_pro_1_05_0_drivers,
    .driver_count = sizeof(foo_fighters_pro_1_05_0_drivers) / sizeof(foo_fighters_pro_1_05_0_drivers[0]),
    .lamps = foo_fighters_pro_1_05_0_lamps,
    .lamp_count = sizeof(foo_fighters_pro_1_05_0_lamps) / sizeof(foo_fighters_pro_1_05_0_lamps[0]),
    .topper_lamp_slot = 13,
    .nodebus = &foo_fighters_pro_1_06_0_nodebus,
};
