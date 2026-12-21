/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

/* TMNT_LE/1.59.0 — Spike-2 new-family bring-up (fail-closed).
 *
 * Every runtime VA here is an RVA (image base 0x0; runtime adds game_base).
 * Every derivation reproduced Godzilla LE 1.15.0's committed values as a
 * positive control before it was trusted on this binary.
 *
 * DERIVED STATICALLY (this is the complete static-analysis set for this title):
 *   switch_anchors, factory-key BL sites, SD-validation word patches, nodebus
 *   lpc_chip_vtable + node_status_ok_patch, EEPROM guided-setup done-marker.
 * DEFERRED TO A RUNTIME SESSION (not statically derivable):
 *   frame_timer (KIKI_ARM32_TIMER_TRACE ground truth), nodebus populated_slots /
 *   topology (.bss, runtime/manual), machine_configuration_code (PROVISIONAL
 *   "ZZ"; the --debug machine_configuration_number broadcast),
 *   inventory board->node reconciliation, layout, start_diag. The runtime needs
 *   frame_timer before it boots, so this title is static-complete but awaits a
 *   run for the timer and identity code. */
#include "games/spike2/TMNT_LE/1.59.0/machine_profile.h"

#include <stdint.h>

/* switch_anchors: read_switch_state/translate_switch are unique full-body twins
 * of Godzilla 0x432880/0x43341c; switch_array_ptr is the movw+movt address
 * formed in both, switch_count_ptr the one formed in read_switch_state only,
 * channel_idle_base = array + 0x24, stride 0xa0 / entry 0x20 / state +0x18. */
static const machine_switch_anchors_t tmnt_le_1_59_0_switch_anchors = {
    .switch_array_ptr_va = 0x6a3da4ULL,
    .switch_count_ptr_va = 0x69bfd0ULL,
    .channel_idle_base_va = 0x6a3dc8ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x396234ULL,
    .translate_switch_va = 0x396dd0ULL,
    .switch_ok_gate_va = 0,
};

/* frame_timer: the guest's own timer_create request, captured live via
 * KIKI_ARM32_TIMER_TRACE (ground truth; not statically derivable). The ARM32
 * timer emulation refuses any SIGEV_THREAD whose callback/argument do not match. */
static const machine_frame_timer_profile_t tmnt_le_1_59_0_frame_timer = {
    .callback_va = 0x3c3804ULL,
    .callback_argument_va = 0x655f58ULL,
    .verified = 1,
};

/* nodebus: lpc_chip_vtable located by scanning for Godzilla's HW-constant chip-id
 * column (stride 0x1c); node_status_ok_patch is the classifier's version-mismatch
 * `mov r3,#7` (str r3,[rN,#0x18] then a branch, guarded by a reg-reg cmp), the byte
 * the runtime rewrites 0x07->0x02. firmware_v = 01/21/00/00 (node fw 1.33.0).
 * Version-walk anchors stay fail-closed (runtime/.bss). */

/* populated_slots: probed node set (KIKI_LOG_NODEBUS census) intersected
 * with the Spike-2 baseline {0,1,4,8,9,10}, then verified by a re-run where
 * the nodes commission (no reflash/locating loop). Slots this game probes but
 * that sit outside the baseline (topper 12, LCD-insert 24, pass-through 2/7,
 * ...) are held out pending a manual or a per-slot version record. */
static const machine_nodebus_slot_t tmnt_le_1_59_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* TODO(PROPAGATE nodebus.factory_blocks): added 2026-09-01 (d3ed5606);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t tmnt_le_1_59_0_nodebus = {
    .node_status_ok_patch_va = 0x1a16f0ULL,
    .lpc_chip_vtable_va = 0x59e160ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = tmnt_le_1_59_0_nodebus_slots,
    .populated_slot_count = sizeof(tmnt_le_1_59_0_nodebus_slots) /
                            sizeof(tmnt_le_1_59_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-key DRM bypass. query twin of Godzilla 0x2d7ab8 = 0x433cc4;
 * these are its BL callers with the live instruction word (bl_expected makes the
 * applier fail closed on any mismatch). Each is patched -> mov r0,#1. */
static const machine_bl_patch_t tmnt_le_1_59_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x333ffcULL, 0xeb03ff30u},
    {"factory_key_site_2", 0x3b9f84ULL, 0xeb01e74eu},
    {"factory_key_site_3", 0x3fa674ULL, 0xeb00e592u},
    {"factory_key_site_4", 0x3fc174ULL, 0xeb00ded2u},
    {"factory_key_site_5", 0x45260cULL, 0xebff85acu},
};

/* SD game-validation bypass. The error-latch accessor was pinned by boot-gate
 * chunkfind + its `ldr r0,[r0,#imm]; bx lr` shape, with 2-3 independent callers
 * agreeing; repair-seq sits at latch+0x9f4 (a push entry) and the game-start
 * setter at latch+0x10c0 (a `mov r3,#1`), matching the Godzilla/Beatles offsets.
 * expected words are read live from this binary; the applier fail-closes. */
static const machine_word_patch_t tmnt_le_1_59_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x3225e8ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x322fdcULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x322fe0ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x3236a8ULL, 0xe3a03001u, 0xe3a03000u},
};

/* TODO(PROPAGATE patches.local_ic_word_patches): added 2026-08-31 (spike2-insider-connected);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
static const machine_patch_profile_t tmnt_le_1_59_0_patch_profile = {
    .factory_config_bl_sites = tmnt_le_1_59_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(tmnt_le_1_59_0_factory_config_bl_sites) /
                                    sizeof(tmnt_le_1_59_0_factory_config_bl_sites[0]),
    .runtime_word_patches = tmnt_le_1_59_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(tmnt_le_1_59_0_runtime_word_patches) /
                                sizeof(tmnt_le_1_59_0_runtime_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided-setup completion marker. The writer is a full-body twin of Godzilla's
 * (0x3ffcb4), so its slave 0x50 / offset 0x140 / {state,2,cksum16} shape carries
 * over verbatim. Repairs an existing incomplete marker only; a no-op on a virgin
 * 0xff EEPROM, so it never skips a genuinely-needed Guided Setup. */
static const machine_eeprom_marker_repair_t tmnt_le_1_59_0_eeprom_marker_repairs[] = {
    {
        .tag = "guided_setup_done",
        .slave = 0x50,
        .offset = 0x0140,
        .payload_len = 2,
        .state_index = 1,
        .checksum_index = 2,
        .incomplete_state = 1,
        .complete_state = 2,
        .checksum_kind = MACHINE_EEPROM_MARKER_CHECKSUM16_LE_ONES_COMPLEMENT_BYTES,
    },
};

/* Exact queue allocation/insert/remove/worker proof: STARTUP_READINESS.md. */
static const machine_event_queue_profile_t tmnt_le_1_59_0_event_queue = {
    .queue_state_va = 0x69baf8ULL,
    .queue_state_size = 0xd8, /* Minimum span through the free pointer. */
    .head_ptr_off = 0x0,
    .current_ptr_off = 0x4,
    .tail_ptr_off = 0xd0,
    .free_ptr_off = 0xd4,
    .entry_size = 0xf0,
    .entry_id_off = 0x0,
    .entry_flags_off = 0x2,
    .entry_previous_off = 0x80,
    .entry_next_off = 0x84,
    .entry_ticks_off = 0x88,
    .verified = 0x1,
};

/* Exact-image static startup witnesses; qualification is recorded in STARTUP_READINESS.md.
 * See STARTUP_READINESS.md. Completion requires witnessed normal return. */
static const machine_startup_profile_t tmnt_le_1_59_0_startup = {
    .game_sha256 = "5704cf8863893fe22f8f2d956aee9d0bcf8f6e9bd6f21206217bd1a1add65e1b",
    .initialization_entry_va = 0x3343c0ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x1a3280ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x3276fcULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x327934ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x43b648ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x65343cULL,
    .node_state_va = 0x653520ULL,
    .boot_complete_va = 0x6a28ccULL,
    .factory_bitmap_pointer_va = 0x69bfe8ULL,
    .bitmap_size = 6,
    .verified = 1,
};

const machine_profile_t tmnt_le_1_59_0_profile = {
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .profile_id = "TMNT_LE/1.59.0",
    .startup = &tmnt_le_1_59_0_startup,
    .event_queue = &tmnt_le_1_59_0_event_queue,
    .game_id = "TMNT_LE",
    .game_version = "1.59.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Teenage Mutant Ninja Turtles LE",
    .game_dir_name = "turtles_le",
    .stern_model_code = "ZZ",           /* PROVISIONAL */
    .stern_game_number = "500-55ZZ-01", /* PROVISIONAL */
    .machine_configuration_code = "ZZ", /* PROVISIONAL */
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switch_anchors = &tmnt_le_1_59_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &tmnt_le_1_59_0_frame_timer,
    .nodebus = &tmnt_le_1_59_0_nodebus,
    .patches = &tmnt_le_1_59_0_patch_profile,
    .eeprom_marker_repairs = tmnt_le_1_59_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(tmnt_le_1_59_0_eeprom_marker_repairs) /
                                  sizeof(tmnt_le_1_59_0_eeprom_marker_repairs[0]),
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
