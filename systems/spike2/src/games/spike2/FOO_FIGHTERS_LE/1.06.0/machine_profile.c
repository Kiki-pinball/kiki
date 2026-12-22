#include "games/spike2/FOO_FIGHTERS_LE/1.06.0/machine_profile.h"
#include "games/spike2/FOO_FIGHTERS_LE/1.05.0/machine_profile.h"

/* Catalog only. ARM32 game SHA-256
 * 1967febc151f6064ef4b1f5544d7c3717d2e5d96f60626e69af935aaea5111dd
 * The 848 devices at 0x3be81cc match 1.05.0 by class, board, channel,
 * label and coordinates. The callouts, switch order and board assignments
 * at 0x3be1f4c also match. Share only the physical inventory.
 * The card supplies netbridge 0.5.0 and node applications 1.44.0.
 * TODO(PROPAGATE startup): runtime bindings and per-slot responses remain
 * unverified. Leave all guest addresses and launch patches unset. */
static const machine_nodebus_profile_t foo_fighters_le_1_06_0_nodebus = {
    .firmware_v1 = 1,
    .firmware_v2 = 44,
    .populated_slots = foo_fighters_le_1_05_0_nodebus_slots,
    .populated_slot_count = sizeof(foo_fighters_le_1_05_0_nodebus_slots) / sizeof(foo_fighters_le_1_05_0_nodebus_slots[0]),
    .optional_slots = foo_fighters_le_1_05_0_optional_slots,
    .optional_slot_count = sizeof(foo_fighters_le_1_05_0_optional_slots) / sizeof(foo_fighters_le_1_05_0_optional_slots[0]),
};

const machine_profile_t foo_fighters_le_1_06_0_profile = {
    .profile_id = "FOO_FIGHTERS_LE/1.06.0",
    .game_id = "FOO_FIGHTERS_LE",
    .game_version = "1.06.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "FOO_FIGHTERS_LE 1.06.0",
    .game_dir_name = "foo_fighters_le",
    .stern_model_code = "U6",
    .stern_game_number = "500-55U6-01",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.44.0",
    .switches = foo_fighters_le_1_05_0_switches,
    .switch_count = sizeof(foo_fighters_le_1_05_0_switches) / sizeof(foo_fighters_le_1_05_0_switches[0]),
    .rest_closed_switch_ids = foo_fighters_le_1_05_0_rest_closed_switch_ids,
    .drivers = foo_fighters_le_1_05_0_drivers,
    .driver_count = sizeof(foo_fighters_le_1_05_0_drivers) / sizeof(foo_fighters_le_1_05_0_drivers[0]),
    .lamps = foo_fighters_le_1_05_0_lamps,
    .lamp_count = sizeof(foo_fighters_le_1_05_0_lamps) / sizeof(foo_fighters_le_1_05_0_lamps[0]),
    .topper_lamp_slot = 13,
    .nodebus = &foo_fighters_le_1_06_0_nodebus,
};
