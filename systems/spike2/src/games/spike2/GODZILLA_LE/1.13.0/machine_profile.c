/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

#include "games/spike2/GODZILLA_LE/1.13.0/machine_profile.h"

/* TODO(PROPAGATE radium_text.render): added 2026-07-22 (semantic display API);
 * derived for GODZILLA_LE/1.14.0; derive here when this binary is next open. */
/* TODO(PROPAGATE patches.local_ic_word_patches): added 2026-08-31 (spike2-insider-connected);
 * derived for GODZILLA_LE/1.15.0; derive here when this binary is next open. */
/* TODO(PROPAGATE nodebus.factory_blocks): added 2026-09-01 (d3ed5606);
 * derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
const machine_profile_t godzilla_le_1_13_0_profile = {
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .profile_id = "GODZILLA_LE/1.13.0",
    /* TODO(PROPAGATE startup): added 2026-12-08 (startup-readiness);
     * derived for GODZILLA_LE/1.16.0 and BATMAN_66/1.14.0; verify exact
     * lifecycle hooks and scalar/queue gates before enabling here. */
    .startup = NULL,
    .game_id = "GODZILLA_LE",
    .game_version = "1.13.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "GODZILLA_LE 1.13.0",
    .game_dir_name = "godzilla_le",
    .stern_model_code = "T6",
    .stern_game_number = "500-55T6-01",
    .machine_configuration_code = "T6",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.25.0",
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
