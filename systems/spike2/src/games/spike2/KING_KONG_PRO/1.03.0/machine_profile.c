#include "games/spike2/KING_KONG_PRO/1.03.0/machine_profile.h"
#include "games/spike2/KING_KONG_PRO/1.01.0/machine_profile.h"

/* Catalog only. ARM32 game SHA-256
 * c6a98583da252a45cbb641ba2ef1f244b29d1a0e6910eabf2b93a4e2801ddf46
 * The 848 devices at 0x86e35c match 1.01.0 by class, board, channel,
 * label and coordinates. The callouts, switch order and board assignments
 * at 0x86812c also match. Share only the physical inventory.
 * The card supplies netbridge 0.5.0 and node applications 1.44.0.
 * TODO(PROPAGATE startup): runtime bindings and per-slot responses remain
 * unverified. Leave all guest addresses and launch patches unset. */
static const machine_nodebus_profile_t king_kong_pro_1_03_0_nodebus = {
    .firmware_v1 = 1,
    .firmware_v2 = 44,
    .populated_slots = king_kong_pro_1_01_0_nodebus_slots,
    .populated_slot_count = sizeof(king_kong_pro_1_01_0_nodebus_slots) / sizeof(king_kong_pro_1_01_0_nodebus_slots[0]),
};

const machine_profile_t king_kong_pro_1_03_0_profile = {
    .profile_id = "KING_KONG_PRO/1.03.0",
    .game_id = "KING_KONG_PRO",
    .game_version = "1.03.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "KING_KONG_PRO 1.03.0",
    .game_dir_name = "king_kong_pro",
    .stern_model_code = "Z5",
    .stern_game_number = "500-55Z5-01",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.44.0",
    .switches = king_kong_pro_1_01_0_switches,
    .switch_count = sizeof(king_kong_pro_1_01_0_switches) /
                    sizeof(king_kong_pro_1_01_0_switches[0]),
    .drivers = king_kong_pro_1_01_0_drivers,
    .driver_count = sizeof(king_kong_pro_1_01_0_drivers) /
                    sizeof(king_kong_pro_1_01_0_drivers[0]),
    .lamps = king_kong_pro_1_01_0_lamps,
    .lamp_count = sizeof(king_kong_pro_1_01_0_lamps) /
                  sizeof(king_kong_pro_1_01_0_lamps[0]),
    .nodebus = &king_kong_pro_1_03_0_nodebus,
};
