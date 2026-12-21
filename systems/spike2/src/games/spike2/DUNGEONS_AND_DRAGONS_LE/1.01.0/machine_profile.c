/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

#include "games/spike2/DUNGEONS_AND_DRAGONS_LE/1.01.0/machine_profile.h"

/* Dungeons & Dragons LE 1.01.0 — second Spike-2 game bring-up (after Godzilla).
 * Fail-closed bring-up profile: the identity block, a live-reconciled switch
 * inventory (dump_switches ground truth; switch_anchors_verified = 1), and the
 * verified runtime patches are populated; the remaining sub-profiles stay
 * absent (NULL) / unverified, so the shim zero-checks and skips those
 * subsystems (boots bare-but-fine, never SIGSEGVs). Registering this profile keeps the
 * resolver bound to the correct ARMHF image.
 *
 * Binary: armhf ELF32 EXEC (non-PIE), image base 0x8000; code VA = file offset +
 * 0x8000, RW-data VA = file offset + 0x10000 (readelf: R-E LOAD vaddr 0x8000 file
 * 0x0; RW LOAD vaddr 0x707000 file 0x6f7000). game_base bias resolves to 0.
 * Reference/template = GODZILLA_LE/1.14.0 (the only other Spike-2 profile). VAs,
 * inventory, node topology, and the factory-key / SD-validation / EEPROM patch
 * RVAs are all Godzilla-specific and must be derived fresh from THIS binary
 * before any *_verified flag is set — see docs/platforms/spike/guides/new-game.md (Spike-2).
 *
 * machine_configuration_code "X9": read from the game's own boot broadcast on a
 * --debug run (machine_configuration_number=000000-X9-FFFFFFFFFFFF; run
 * 2026-07-08T15.03.22). D&D's code is not a static string in the binary (unlike
 * Godzilla's "T6", embedded in /data/nv/%s/boot_t6). CAVEAT: this is the FACTORY
 * 000000-serial broadcast (no network, mac all-F); the playbook warns a factory
 * code can differ from the registered model code.
 * Reconfirm against a registered-serial run if one becomes
 * available; the game ignores this field and emits its own anyway. SKU is
 * 500-55<code>-01. */

/* Switch inventory. Names + manual_ids from tools/profilegen/build_inventory.py
 * (armhf master/object tables), then channel/bit_idx/sw_id_runtime RECONCILED
 * against a live dump_switches (the runtime g_switch_state_array is ground truth):
 * all 85 rows join 1:1 to the runtime array (0 unmatched/ambiguous). The tool
 * numbered playfield boards 9/10/11, but the runtime array indexes by NODE slot
 * 8/9/10 (matching the {0,1,4,8,9,10} topology) — corrected here (cabinet 0/1
 * unchanged). channel = node slot; sw_id_runtime = live array index. The DIP bank
 * (ch4) and 2 ch12 virtuals are not test-menu switches and are intentionally
 * omitted (18 unmapped array entries, as with Godzilla's sub-coils). "Magnet
 * Virtual CB" manual_id blanked (tool emitted a spurious dup of Dragon LR Home). */
static const machine_switch_t dungeons_and_dragons_le_1_01_0_switches[] = {
    {"C1", "0-SW-0", "DIP 1", 0, 0, 17},
    {"C2", "0-SW-1", "DIP 2", 0, 1, 18},
    {"C3", "0-SW-2", "DIP 3", 0, 2, 19},
    {"C4", "0-SW-3", "DIP 4", 0, 3, 20},
    {"C5", "0-SW-4", "DIP 5", 0, 4, 21},
    {"C6", "0-SW-5", "DIP 6", 0, 5, 22},
    {"C7", "0-SW-6", "DIP 7", 0, 6, 23},
    {"C8", "0-SW-7", "DIP 8", 0, 7, 24},
    {"C9", "0-SW-8", "Service Select", 0, 8, 25, MACHINE_SWITCH_ROLE_SERVICE_SELECT},
    {"C10", "0-SW-9", "Service Plus", 0, 9, 26, MACHINE_SWITCH_ROLE_SERVICE_PLUS},
    {"C11", "0-SW-10", "Service Minus", 0, 10, 27, MACHINE_SWITCH_ROLE_SERVICE_MINUS},
    {"C12", "0-SW-11", "Service Back", 0, 11, 28, MACHINE_SWITCH_ROLE_SERVICE_BACK},
    {"C17", "0-SW-16", "Headphone Detect", 0, 16, 29},
    {"C18", "0-SW-17", "Headphone Kit Cable Detect", 0, 17, 30},
    {"C19", "0-SW-18", "Volume Encoder 1", 0, 18, 31},
    {"C20", "0-SW-19", "Volume Encoder 2", 0, 19, 32},
    {"C24", "0-SW-23", "Coin Door Power Interlock", 0, 23, 33},
    {"90", "1-SW-2", "Action Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"103", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"93", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"94", "1-SW-12", "Tournament Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"101", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"96", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"98", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"97", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"99", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"100", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"102", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"104", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"40", "8-SW-10", "Dragon Target Left", 8, 10, 46},
    {"41", "8-SW-11", "Dragon Target Center", 8, 11, 47},
    {"42", "8-SW-12", "Dragon Target Right", 8, 12, 48},
    {"37", "8-SW-13", "Left Eject", 8, 13, 49},
    {"24", "8-SW-15", "Up Right Flipper EOS", 8, 15, 50},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 51},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 52},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 53},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 54},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 55},
    {"30", "8-SW-21", "Hidden Passage", 8, 21, 56},
    {"31", "8-SW-22", "Secret Door Target", 8, 22, 57},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 58, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 59, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "Up Right Flipper Button", 8, 26, 60, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT},
    {"13", "8-SW-27", "Shooter Lane-Upper", 8, 27, 61},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 62},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 63},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 64},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 65},
    {"15", "8-SW-32", "Trough 6", 8, 32, 66},
    {"16", "8-SW-33", "Trough 5", 8, 33, 67},
    {"17", "8-SW-34", "Trough 4", 8, 34, 68},
    {"18", "8-SW-35", "Trough 3", 8, 35, 69},
    {"19", "8-SW-36", "Trough 2", 8, 36, 70},
    {"20", "8-SW-37", "Trough 1", 8, 37, 71},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 72},
    {"77", "9-SW-0", "Left Orbit", 9, 0, 73},
    {"78", "9-SW-1", "Left Loop", 9, 1, 74},
    {"79", "9-SW-2", "Right Loop", 9, 2, 75},
    {"80", "9-SW-3", "Top Right Orbit", 9, 3, 76},
    {"65", "9-SW-8", "Dungeon Left Target", 9, 8, 77},
    {"66", "9-SW-9", "Dungeon Right Target", 9, 9, 78},
    {"68", "9-SW-11", "Critical Hit Target", 9, 11, 79},
    {"70", "9-SW-13", "Spinner Opto", 9, 13, 80},
    {"71", "9-SW-14", "Top VUK", 9, 14, 81},
    {"72", "9-SW-15", "Dragon Jaw", 9, 15, 82},
    {"48", "9-SW-16", "Dragon Hold Stack", 9, 16, 83},
    {"56", "9-SW-17", "Dungeon Opto-Upper", 9, 17, 84},
    {"57", "9-SW-18", "Dungeon Opto-Lower", 9, 18, 85},
    {"58", "9-SW-19", "Cube Enter Opto", 9, 19, 86},
    {"59", "9-SW-20", "Bottom Right Orbit Opto", 9, 20, 87},
    {"60", "9-SW-21", "Center Ramp Opto", 9, 21, 88},
    {"61", "9-SW-22", "Right Ramp Opto", 9, 22, 89},
    {"62", "9-SW-23", "Left Ramp Opto", 9, 23, 90},
    {"44", "9-SW-28", "Dragon Hold 1", 9, 28, 91},
    {"45", "9-SW-29", "Dragon Hold 2", 9, 29, 92},
    {"46", "9-SW-30", "Dragon Hold 3", 9, 30, 93},
    {"47", "9-SW-31", "Dragon Hold 4", 9, 31, 94},
    {"50", "10-SW-0", "Dragon LR Away", 10, 0, 95},
    {"51", "10-SW-1", "Dragon LR Home", 10, 1, 96},
    {"52", "10-SW-2", "Dragon UD Home", 10, 2, 97},
    {"", "9-SW-32", "Magnet Virtual CB", 9, 32, 98},
    {"", "9-SW-63", "Virtual Up Post Reflex", 9, 63, 99},
    {"", "10-SW-11", "Dragon LR Reset Detected", 10, 11, 100},
    {"", "10-SW-15", "Dragon UD Reset Detected", 10, 15, 101},
};

/* Switch anchors — derived from the D&D 1.01.0 binary by full-body twin match
 * against Godzilla LE 1.14.0 (both Spike-2, same Stern SDK compiled for armhf).
 * translate_switch (0x461180) and read_switch_state (0x4605e4) were located by
 * unique relocation-free body runs; offset-from-function-start and sibling
 * ordering (read < translate) are preserved, and their decompilation is
 * structurally identical to Godzilla's — differing only in the relocated data
 * VAs below. Per-channel stride 0xa0 = (chan*5)<<5; per-switch entry stride 0x20
 * (lsl #5) with the state byte at +0x18 — same shape as Godzilla.
 * switch_count_ptr is the DIRECT u32 count cell (the Spike-2 form), not a
 * pointer-to-count. switch_ok_gate is left 0 for the same reason as Godzilla: the
 * ok-gate twin returns a fault code rather than a boolean success value, so it is
 * kept off the diagnostic-only readback. verified=1 per NEW_GAME_PLAYBOOK Step 2;
 * confirm with a 0-mismatch dump_switches on the next --debug run. */
static const machine_switch_anchors_t dungeons_and_dragons_le_1_01_0_switch_anchors = {
    .switch_array_ptr_va = 0x7fcd90ULL,
    .switch_count_ptr_va = 0x7e75b8ULL,
    .channel_idle_base_va = 0x7fcdb4ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x4605e4ULL,
    .translate_switch_va = 0x461180ULL,
    .switch_ok_gate_va = 0,
};

static const machine_frame_timer_profile_t
dungeons_and_dragons_le_1_01_0_frame_timer = {
    .callback_va = 0x4bb8e8ULL,
    .callback_argument_va = 0x7f9830ULL,
    .verified = 1,
};

static const machine_radium_text_profile_t
dungeons_and_dragons_le_1_01_0_radium_text = {
    .render_va = 0x569e94ULL,
    .vtable_address_point_va = 0x7085e8ULL,
    .name_string_offset = 0x10u,
    .text_string_offset = 0xc0u,
    .render_enabled_offset = 0xb2u,
    .render_signature = {
        0xf0, 0x47, 0x2d, 0xe9, 0xb2, 0x30, 0xd0, 0xe5,
        0x04, 0x8b, 0x2d, 0xed, 0x54, 0x44, 0x9f, 0xe5,
        0x00, 0x00, 0x53, 0xe3, 0x04, 0x40, 0x8f, 0xe0,
        0x50, 0xd0, 0x4d, 0xe2, 0x02, 0x00, 0x00, 0x1a,
    },
    .verified = 1,
};

/* Node topology — capped at {0,1,4,8,9,10} (spike-node-topology-cap: the firmware
 * polls {0,1,2,4,7,8,9,10,12,14} but polling != support; the extras are un-RE'd).
 * chip_ids VERIFIED present in D&D's lpc_chip_vtable (0x6b0590); per-slot role/chip
 * mirrors Godzilla (same node hardware / .hex families). */
static const machine_nodebus_slot_t dungeons_and_dragons_le_1_01_0_nodebus_slots[] = {
    {0,  0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4,  0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
};

/* Nodebus profile. lpc_chip_vtable (0x6b0590) is content-identical to Godzilla's
 * (28 records, verified). D&D shares Godzilla's node firmware 1.33.0, so the
 * profile-default version (01/21/00/00) matches the loaded record and nodes
 * classify Ok; node_status_ok_patch_va (0x39f968, twin of Godzilla 0x3b667c) is
 * the force-patch backstop. The version-walk data anchors (node_record_base_va,
 * firmware_list_head_va, node_send_counter_va) and slot_serials are left 0 /
 * fail-closed — they were not uniquely derivable (movw/movt xref-invisible) and a
 * wrong data VA SIGSEGVs; the default-version path + force-patch commission without
 * them. Derive them only if a run shows nodes not reaching status 2. */
/* TODO(PROPAGATE nodebus.factory_blocks): added 2026-09-01 (d3ed5606);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t dungeons_and_dragons_le_1_01_0_nodebus = {
    .node_status_ok_patch_va     = 0x39f968ULL,
    .lpc_chip_vtable_va          = 0x6b0590ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = dungeons_and_dragons_le_1_01_0_nodebus_slots,
    .populated_slot_count = sizeof(dungeons_and_dragons_le_1_01_0_nodebus_slots) /
                            sizeof(dungeons_and_dragons_le_1_01_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-Key DRM bypass — 5 BL callsites to the public factory-key query twin
 * sub_2aa484 (verifier sub_2aa2f8; reads EEPROM 0x50:0x40, 0xc0 bytes), each
 * patched -> mov r0,#1. ARM32 twin of Godzilla's factory_config bypass (its query
 * sub_3a6674). bl_expected is the exact live BL word at each site (the applier
 * refuses on mismatch). */
static const machine_bl_patch_t dungeons_and_dragons_le_1_01_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x39e46cULL, 0xebfc3004u},
    {"factory_key_gate_2", 0x2e6988ULL, 0xebff0ebdu},
    {"factory_key_gate_3", 0x25f488ULL, 0xeb012bfdu},
    {"factory_key_gate_4", 0x50ff74ULL, 0xebf66942u},
    {"factory_key_gate_5", 0x4b8f08ULL, 0xebf7c55du},
};

/* SD-validation bypass — REQUIRED, clears the "Game validation error / Update SD
 * card" fault that blocks Start. Boot gate sub_40e790 (twin of Godzilla
 * sub_22837c) spins `while (sub_4cfaa0(...) != 0)` on the error-latch accessor and
 * times out to the fault screen; forcing sub_4cfaa0 to return 0 exits the loop.
 * The repair-sequence stub (sub_4d0494, twin of Godzilla sub_383e54's 6-call
 * mount/fdisk chain) returns success. Latch twin VERIFIED by call-graph position
 * (byte-identical accessor is too generic to twin by bytes alone). */
static const machine_word_patch_t dungeons_and_dragons_le_1_01_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",    0x4cfaa0ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1",  0x4d0494ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x4d0498ULL, 0xe1a04000u, 0xe12fff1eu},
    /* This lower-level GameSD setter patch is independently required to start
     * a game. It is separate from the shared Action Button/NetLoginOverlay
     * transient. */
    {"game_sd_validation_error_setter",   0x4d0b60ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Local-IC-only notification arms, derived by a unique 42-instruction
 * full-body twin of King Kong LE 0.97.0 game_base + 0x5ec69c. Normal local-IC
 * policy suppresses these shared arms for the session; forced-offline mode
 * leaves these two arms unchanged. */
static const machine_word_patch_t dungeons_and_dragons_le_1_01_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x237a20ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x237a2cULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t dungeons_and_dragons_le_1_01_0_patch_profile = {
    .factory_config_bl_sites = dungeons_and_dragons_le_1_01_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(dungeons_and_dragons_le_1_01_0_factory_config_bl_sites) /
                                    sizeof(dungeons_and_dragons_le_1_01_0_factory_config_bl_sites[0]),
    .runtime_word_patches = dungeons_and_dragons_le_1_01_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(dungeons_and_dragons_le_1_01_0_runtime_word_patches) /
                                sizeof(dungeons_and_dragons_le_1_01_0_runtime_word_patches[0]),
    .local_ic_word_patches = dungeons_and_dragons_le_1_01_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(dungeons_and_dragons_le_1_01_0_local_ic_word_patches) /
                                 sizeof(dungeons_and_dragons_le_1_01_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided Setup completion marker — writer twin sub_48372c writes {language, 2,
 * checksum16_le} to EEPROM slave 0x50 offset 0x140 (VERIFIED same slave/offset/
 * shape as Godzilla). Repairs a stuck {language, 1, checksum16_le}. */
static const machine_eeprom_marker_repair_t dungeons_and_dragons_le_1_01_0_eeprom_marker_repairs[] = {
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

/* "Why is Start blocked" diagnostic (logged on the dump_switches request). Phase
 * mask data_863cea, personality/capability bitmap data_7f30e4, and the ball-device
 * table data_731240 (8 devices, count byte at obj+0x17). This is the tool that
 * found the D&D start blocker: installed=8 but only TROUGH reconciles (=6), so the
 * ball manager never reaches STABLE. All VAs are D&D 1.01.0. */
static const machine_start_diag_profile_t dungeons_and_dragons_le_1_01_0_start_diag = {
    .phase_mask_va = 0x863ceaULL,
    .personality_bitmap_va = 0x7f30e4ULL,
    .installed_balls_va = 0x7e6f4cULL,
    .device_table_va = 0x731240ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 8,
    /* TODO(PROPAGATE start_diag.device_tick_va): added 2026-07-20;
     * derived for GODZILLA_LE/1.14.0; derive here when this binary is next open. */
    .device_tick_va = 0,
    .verified = 1,
};

/* Power-on rest state (operator-confirmed ground truth). D&D is an 8-ball game
 * (installed=8) with a 6-position trough; at rest the 8 balls sit as 5 in the
 * trough (Trough 1-5; Trough 6 is force-OPEN, see rest_open below) + 3 in the
 * Dragon Hold lock (1/2/3). Also at rest: the Dragon is at LR Home (51), and the
 * DIP bank reads on. Summed ball devices = trough(5) + lock(3) = 8 -> the ball
 * manager reconciles + reaches STABLE. Keep Dragon Hold 4 ("47"), the Stack/jam
 * detector ("48"), and Trough Jam ("21") OPEN — holding a jam detector faults.
 * VPX table ownership overrides these when a table is connected.
 * DELIVERY CAVEAT: Dragon LR Home ("51") is node 10 and the DIP bank ("C1".."C8")
 * is node 0 (CPU-SPI); rest-hold delivery on those channels is UNVERIFIED (same
 * node-boundary class as the ch9 Dragon Hold fix). Confirm each lands via
 * dump_switches once the shim_fs self-heal boot regression is cleared. */
static const char *const dungeons_and_dragons_le_1_01_0_rest_closed_switch_ids[] = {
    "44",  /* Dragon Hold 1 (9-SW-28, sw_id 91) */
    "45",  /* Dragon Hold 2 (9-SW-29, sw_id 92) */
    "46",  /* Dragon Hold 3 (9-SW-30, sw_id 93) — 3rd resting lock ball */
    "51",  /* Dragon LR Home (10-SW-1, sw_id 96) — Dragon rests at LR home */
    "C1", "C2", "C3", "C4", "C5", "C6", "C7", "C8",  /* DIP bank (0-SW-0..7) on at rest */
    NULL,
};

/* Force-open at rest, overriding the generic Trough<n> hold rule. */
static const char *const dungeons_and_dragons_le_1_01_0_rest_open_switch_ids[] = {
    "15",  /* Trough 6 (8-SW-32, sw_id 66) — empty; that ball rests in the Dragon Hold */
    NULL,
};

/* Driver/coil inventory. Names/manual_ids/dr_idx from build_inventory.py; the
 * playfield SLOT is corrected the same way as the switches — the tool numbered the
 * pinnode boards 9/10, but the runtime fires coils on node slots 8/9 (verified: the
 * nodebus 0x41 decode shows Left/Right Slingshot firing as 8-DR-3 / 8-DR-2, i.e.
 * tool slot 9 -> node 8; cabinet slot 1 unchanged). dr_idx is the on-node index
 * (unchanged). The node-10 Dragon stepper driver is not in the object array (like
 * Godzilla's building steppers) — a follow-up if the Dragon mech needs it. */
static const machine_driver_t dungeons_and_dragons_le_1_01_0_drivers[] = {
    {"1", "8-DR-1", "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6", "Shield", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7", "Up Right Flipper", 8, 7, MACHINE_DRIVER_COIL},
    {"10", "8-DR-8", "Left Eject", 8, 8, MACHINE_DRIVER_COIL},
    {"11", "9-DR-6", "Up Post", 9, 6, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3", "Dragon VUK", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-0", "Diverter", 9, 0, MACHINE_DRIVER_COIL},
    {"14", "9-DR-5", "Up/Down Ramp", 9, 5, MACHINE_DRIVER_COIL},
    {"15", "9-DR-2", "Magnet", 9, 2, MACHINE_DRIVER_MAGNET},
    {"16", "9-DR-7", "Dungeon", 9, 7, MACHINE_DRIVER_COIL},
    {"18", "9-DR-8", "Top VUK", 9, 8, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2", "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
    /* Node-10 SPI steppers (the Dragon mech), analogous to Godzilla's building
     * steppers: not in the object array, added from the service manual. dr_idx ==
     * the wire channel byte in the 0x31 move / 0x32 config / 0x34 home frames
     * (runtime decode confirms 10-DR-0 / 10-DR-1). kind=SERVO routes them to the
     * Servos tab. Part 520-5781-02; MTR-A=Lt/Rt (CN1, channel 0, reset sw "Dragon
     * LR Reset Detected"), MTR-B=Up/Dn (CN3, channel 1, "Dragon UD Reset Detected"). */
    {"A", "10-MTR-A", "Dragon Lt/Rt Stepper", 10, 0, MACHINE_DRIVER_SERVO},
    {"B", "10-MTR-B", "Dragon Up/Dn Stepper", 10, 1, MACHINE_DRIVER_SERVO},
};

/* Lamp inventory from build_inventory.py (firmware master/object tables).
 * NOTE: unlike switches/drivers (runtime-reconciled), the playfield lamp NODE
 * mapping is tool-derived and pending devbus name-resolution verification — the
 * tool's board->node map was +1 for switches/drivers, and node 10 shows servo
 * (not lamp) traffic, so slot-10 lamps in particular need confirmation. */
static const machine_lamp_t dungeons_and_dragons_le_1_01_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "9-LP-47",  "Left Outlane", 9, 47, MACHINE_LAMP_FEATURE},
    {"12", "9-LP-48",  "Left Return Lane", 9, 48, MACHINE_LAMP_FEATURE},
    {"13", "9-LP-51",  "Right Return Lane", 9, 51, MACHINE_LAMP_FEATURE},
    {"14", "9-LP-52",  "Right Outlane", 9, 52, MACHINE_LAMP_FEATURE},
    {"16", "9-LP-49",  "Shield", 9, 49, MACHINE_LAMP_FEATURE},
    {"17", "9-LP-50",  "Shoot Again", 9, 50, MACHINE_LAMP_FEATURE},
    {"22", "9-LP-41",  "White 1-R", 9, 41, MACHINE_LAMP_RGB_R},
    {"23", "9-LP-42",  "White 1-G", 9, 42, MACHINE_LAMP_RGB_G},
    {"24", "9-LP-43",  "White 1-B", 9, 43, MACHINE_LAMP_RGB_B},
    {"25", "9-LP-8",  "Orange 2-R", 9, 8, MACHINE_LAMP_RGB_R},
    {"26", "9-LP-9",  "Orange 2-G", 9, 9, MACHINE_LAMP_RGB_G},
    {"27", "9-LP-10",  "Orange 2-B", 9, 10, MACHINE_LAMP_RGB_B},
    {"28", "9-LP-44",  "Greenest-R", 9, 44, MACHINE_LAMP_RGB_R},
    {"29", "9-LP-45",  "Greenest-G", 9, 45, MACHINE_LAMP_RGB_G},
    {"30", "9-LP-46",  "Greenest-B", 9, 46, MACHINE_LAMP_RGB_B},
    {"31", "9-LP-11",  "Blue 2-R", 9, 11, MACHINE_LAMP_RGB_R},
    {"32", "9-LP-12",  "Blue 2-G", 9, 12, MACHINE_LAMP_RGB_G},
    {"33", "9-LP-13",  "Blue 2-B", 9, 13, MACHINE_LAMP_RGB_B},
    {"34", "9-LP-38",  "Blue 1-R", 9, 38, MACHINE_LAMP_RGB_R},
    {"35", "9-LP-39",  "Blue 1-G", 9, 39, MACHINE_LAMP_RGB_G},
    {"36", "9-LP-40",  "Blue 1-B", 9, 40, MACHINE_LAMP_RGB_B},
    {"37", "9-LP-35",  "West Gate-R", 9, 35, MACHINE_LAMP_RGB_R},
    {"38", "9-LP-36",  "West Gate-G", 9, 36, MACHINE_LAMP_RGB_G},
    {"39", "9-LP-37",  "West Gate-B", 9, 37, MACHINE_LAMP_RGB_B},
    {"40", "9-LP-14",  "Dark Hold-R", 9, 14, MACHINE_LAMP_RGB_R},
    {"41", "9-LP-15",  "Dark Hold-G", 9, 15, MACHINE_LAMP_RGB_G},
    {"42", "9-LP-16",  "Dark Hold-B", 9, 16, MACHINE_LAMP_RGB_B},
    {"43", "9-LP-17",  "Orange 1-R", 9, 17, MACHINE_LAMP_RGB_R},
    {"44", "9-LP-18",  "Orange 1-G", 9, 18, MACHINE_LAMP_RGB_G},
    {"45", "9-LP-19",  "Orange 1-B", 9, 19, MACHINE_LAMP_RGB_B},
    {"46", "9-LP-20",  "White 2-R", 9, 20, MACHINE_LAMP_RGB_R},
    {"47", "9-LP-21",  "White 2-G", 9, 21, MACHINE_LAMP_RGB_G},
    {"48", "9-LP-22",  "White 2-B", 9, 22, MACHINE_LAMP_RGB_B},
    {"49", "9-LP-23",  "Kobold Mining Town-R", 9, 23, MACHINE_LAMP_RGB_R},
    {"50", "9-LP-24",  "Kobold Mining Town-G", 9, 24, MACHINE_LAMP_RGB_G},
    {"51", "9-LP-25",  "Kobold Mining Town-B", 9, 25, MACHINE_LAMP_RGB_B},
    {"52", "9-LP-26",  "Purple 2-R", 9, 26, MACHINE_LAMP_RGB_R},
    {"53", "9-LP-27",  "Purple 2-G", 9, 27, MACHINE_LAMP_RGB_G},
    {"54", "9-LP-28",  "Purple 2-B", 9, 28, MACHINE_LAMP_RGB_B},
    {"55", "9-LP-32",  "Arabel-R", 9, 32, MACHINE_LAMP_RGB_R},
    {"56", "9-LP-33",  "Arabel-G", 9, 33, MACHINE_LAMP_RGB_G},
    {"57", "9-LP-34",  "Arabel-B", 9, 34, MACHINE_LAMP_RGB_B},
    {"58", "9-LP-29",  "Purple 1-R", 9, 29, MACHINE_LAMP_RGB_R},
    {"59", "9-LP-30",  "Purple 1-G", 9, 30, MACHINE_LAMP_RGB_G},
    {"60", "9-LP-31",  "Purple 1-B", 9, 31, MACHINE_LAMP_RGB_B},
    {"62", "9-LP-56",  "New Character 1", 9, 56, MACHINE_LAMP_FEATURE},
    {"63", "9-LP-64",  "New Character 2", 9, 64, MACHINE_LAMP_FEATURE},
    {"64", "9-LP-91",  "New Character 3", 9, 91, MACHINE_LAMP_FEATURE},
    {"66", "9-LP-57",  "Ritual", 9, 57, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-65",  "Undermountain", 9, 65, MACHINE_LAMP_FEATURE},
    {"68", "9-LP-95",  "Rescue King", 9, 95, MACHINE_LAMP_FEATURE},
    {"69", "9-LP-66",  "Blue 3-R", 9, 66, MACHINE_LAMP_RGB_R},
    {"70", "9-LP-67",  "Blue 3-G", 9, 67, MACHINE_LAMP_RGB_G},
    {"71", "9-LP-68",  "Blue 3-B", 9, 68, MACHINE_LAMP_RGB_B},
    {"72", "9-LP-61",  "Dragonspear Castle-R", 9, 61, MACHINE_LAMP_RGB_R},
    {"73", "9-LP-62",  "Dragonspear Castle-G", 9, 62, MACHINE_LAMP_RGB_G},
    {"74", "9-LP-63",  "Dragonspear Castle-B", 9, 63, MACHINE_LAMP_RGB_B},
    {"75", "9-LP-58",  "Orange 3-R", 9, 58, MACHINE_LAMP_RGB_R},
    {"76", "9-LP-59",  "Orange 3-G", 9, 59, MACHINE_LAMP_RGB_G},
    {"77", "9-LP-60",  "Orange 3-B", 9, 60, MACHINE_LAMP_RGB_B},
    {"78", "9-LP-88",  "White 3-R", 9, 88, MACHINE_LAMP_RGB_R},
    {"79", "9-LP-89",  "White 3-G", 9, 89, MACHINE_LAMP_RGB_G},
    {"80", "9-LP-90",  "White 3-B", 9, 90, MACHINE_LAMP_RGB_B},
    {"81", "9-LP-92",  "Gauntlgrym-R", 9, 92, MACHINE_LAMP_RGB_R},
    {"82", "9-LP-93",  "Gauntlgrym-G", 9, 93, MACHINE_LAMP_RGB_G},
    {"83", "9-LP-94",  "Gauntlgrym-B", 9, 94, MACHINE_LAMP_RGB_B},
    {"84", "9-LP-77",  "Purple 3-R", 9, 77, MACHINE_LAMP_RGB_R},
    {"85", "9-LP-78",  "Purple 3-G", 9, 78, MACHINE_LAMP_RGB_G},
    {"86", "9-LP-79",  "Purple 3-B", 9, 79, MACHINE_LAMP_RGB_B},
    {"88", "9-LP-80",  "Hidden TEMPLE", 9, 80, MACHINE_LAMP_FEATURE},
    {"89", "9-LP-53",  "Secret Door", 9, 53, MACHINE_LAMP_FEATURE},
    {"91", "9-LP-54",  "Double Scoring", 9, 54, MACHINE_LAMP_FEATURE},
    {"92", "9-LP-69",  "Chest 1-R", 9, 69, MACHINE_LAMP_RGB_R},
    {"93", "9-LP-70",  "Chest 1-G", 9, 70, MACHINE_LAMP_RGB_G},
    {"94", "9-LP-71",  "Chest 1-B", 9, 71, MACHINE_LAMP_RGB_B},
    {"95", "9-LP-72",  "Mimic 2-R", 9, 72, MACHINE_LAMP_RGB_R},
    {"96", "9-LP-73",  "Mimic 2-G", 9, 73, MACHINE_LAMP_RGB_G},
    {"97", "9-LP-74",  "Mimic 2-B", 9, 74, MACHINE_LAMP_RGB_B},
    {"98", "9-LP-75",  "Fizmo", 9, 75, MACHINE_LAMP_FEATURE},
    {"99", "9-LP-76",  "Treasure", 9, 76, MACHINE_LAMP_FEATURE},
    {"101", "10-LP-58",  "Left Orbit 1-R", 10, 58, MACHINE_LAMP_RGB_R},
    {"102", "10-LP-59",  "Left Orbit 1-G", 10, 59, MACHINE_LAMP_RGB_G},
    {"103", "10-LP-60",  "Left Orbit 1-B", 10, 60, MACHINE_LAMP_RGB_B},
    {"104", "10-LP-61",  "Left Orbit 2-R", 10, 61, MACHINE_LAMP_RGB_R},
    {"105", "10-LP-62",  "Left Orbit 2-G", 10, 62, MACHINE_LAMP_RGB_G},
    {"106", "10-LP-63",  "Left Orbit 2-B", 10, 63, MACHINE_LAMP_RGB_B},
    {"107", "10-LP-53",  "Cube", 10, 53, MACHINE_LAMP_FEATURE},
    {"111", "10-LP-66",  "Dragon Tgt Left", 10, 66, MACHINE_LAMP_FEATURE},
    {"112", "10-LP-65",  "Dragon Tgt Cent", 10, 65, MACHINE_LAMP_FEATURE},
    {"113", "10-LP-64",  "Dragon Tgt Right", 10, 64, MACHINE_LAMP_FEATURE},
    {"114", "10-LP-74",  "(D)RAGON", 10, 74, MACHINE_LAMP_FEATURE},
    {"115", "10-LP-73",  "D(R)AGON", 10, 73, MACHINE_LAMP_FEATURE},
    {"116", "10-LP-72",  "DR(A)GON", 10, 72, MACHINE_LAMP_FEATURE},
    {"117", "10-LP-57",  "DRA(G)ON", 10, 57, MACHINE_LAMP_FEATURE},
    {"118", "10-LP-56",  "DRAG(O)N", 10, 56, MACHINE_LAMP_FEATURE},
    {"119", "10-LP-48",  "DRAGO(N) ", 10, 48, MACHINE_LAMP_FEATURE},
    {"128", "10-LP-67",  "Dragon Eyes", 10, 67, MACHINE_LAMP_FEATURE},
    {"129", "10-LP-68",  "Dragon Head", 10, 68, MACHINE_LAMP_FEATURE},
    {"130", "9-LP-82",  "Dungeon Arrow R", 9, 82, MACHINE_LAMP_FEATURE},
    {"131", "9-LP-83",  "Dungeon Arrow G", 9, 83, MACHINE_LAMP_FEATURE},
    {"132", "9-LP-84",  "Dungeon Arrow B", 9, 84, MACHINE_LAMP_FEATURE},
    {"135", "10-LP-9",  "Left Loop 1-R", 10, 9, MACHINE_LAMP_RGB_R},
    {"136", "10-LP-10",  "Left Loop 1-G", 10, 10, MACHINE_LAMP_RGB_G},
    {"137", "10-LP-11",  "Left Loop 1-B", 10, 11, MACHINE_LAMP_RGB_B},
    {"138", "10-LP-12",  "Left Loop 2-R", 10, 12, MACHINE_LAMP_RGB_R},
    {"139", "10-LP-13",  "Left Loop 2-G", 10, 13, MACHINE_LAMP_RGB_G},
    {"140", "10-LP-14",  "Left Loop 2-B", 10, 14, MACHINE_LAMP_RGB_B},
    {"141", "10-LP-15",  "Super Jackpot", 10, 15, MACHINE_LAMP_FEATURE},
    {"142", "10-LP-16",  "Dungeon", 10, 16, MACHINE_LAMP_FEATURE},
    {"143", "10-LP-44",  "Dungeon Left Tgt", 10, 44, MACHINE_LAMP_FEATURE},
    {"144", "10-LP-41",  "Center Ramp 1-R", 10, 41, MACHINE_LAMP_RGB_R},
    {"145", "10-LP-42",  "Center Ramp 1-G", 10, 42, MACHINE_LAMP_RGB_G},
    {"146", "10-LP-43",  "Center Ramp 1-B", 10, 43, MACHINE_LAMP_RGB_B},
    {"147", "10-LP-45",  "Center Ramp 2-R", 10, 45, MACHINE_LAMP_RGB_R},
    {"148", "10-LP-46",  "Center Ramp 2-G", 10, 46, MACHINE_LAMP_RGB_G},
    {"149", "10-LP-47",  "Center Ramp 2-B", 10, 47, MACHINE_LAMP_RGB_B},
    {"150", "10-LP-40",  "Critical Hit", 10, 40, MACHINE_LAMP_FEATURE},
    {"152", "10-LP-37",  "Spinner 1-R", 10, 37, MACHINE_LAMP_RGB_R},
    {"153", "10-LP-38",  "Spinner 1-G", 10, 38, MACHINE_LAMP_RGB_G},
    {"154", "10-LP-39",  "Spinner 1-B", 10, 39, MACHINE_LAMP_RGB_B},
    {"155", "10-LP-18",  "Spinner 2-R", 10, 18, MACHINE_LAMP_RGB_R},
    {"156", "10-LP-19",  "Spinner 2-G", 10, 19, MACHINE_LAMP_RGB_G},
    {"157", "10-LP-20",  "Spinner 2-B", 10, 20, MACHINE_LAMP_RGB_B},
    {"158", "10-LP-8",  "Light Dungeon", 10, 8, MACHINE_LAMP_FEATURE},
    {"159", "10-LP-34",  "Right Loop 1-R", 10, 34, MACHINE_LAMP_RGB_R},
    {"160", "10-LP-35",  "Right Loop 1-G", 10, 35, MACHINE_LAMP_RGB_G},
    {"161", "10-LP-36",  "Right Loop 1-B", 10, 36, MACHINE_LAMP_RGB_B},
    {"162", "10-LP-31",  "Right Loop 2-R", 10, 31, MACHINE_LAMP_RGB_R},
    {"163", "10-LP-32",  "Right Loop 2-G", 10, 32, MACHINE_LAMP_RGB_G},
    {"164", "10-LP-33",  "Right Loop 2-B", 10, 33, MACHINE_LAMP_RGB_B},
    {"166", "10-LP-69",  "Right Ramp 1-R", 10, 69, MACHINE_LAMP_RGB_R},
    {"167", "10-LP-70",  "Right Ramp 1-G", 10, 70, MACHINE_LAMP_RGB_G},
    {"168", "10-LP-71",  "Right Ramp 1-B", 10, 71, MACHINE_LAMP_RGB_B},
    {"169", "10-LP-75",  "Right Ramp 2-R", 10, 75, MACHINE_LAMP_RGB_R},
    {"170", "10-LP-76",  "Right Ramp 2-G", 10, 76, MACHINE_LAMP_RGB_G},
    {"171", "10-LP-77",  "Right Ramp 2-B", 10, 77, MACHINE_LAMP_RGB_B},
    {"172", "10-LP-78",  "Extra Ball", 10, 78, MACHINE_LAMP_FEATURE},
    {"173", "10-LP-79",  "Action", 10, 79, MACHINE_LAMP_FEATURE},
    {"174", "10-LP-17",  "Dungeon Right Tgt", 10, 17, MACHINE_LAMP_FEATURE},
    {"175", "10-LP-21",  "Cube (X2)-R", 10, 21, MACHINE_LAMP_RGB_R},
    {"176", "10-LP-22",  "Cube (X2)-G", 10, 22, MACHINE_LAMP_RGB_G},
    {"177", "10-LP-23",  "Cube (X2)-B", 10, 23, MACHINE_LAMP_RGB_B},
    {"178", "10-LP-30",  "Magnet", 10, 30, MACHINE_LAMP_FEATURE},
    {"179", "10-LP-27",  "Right Orbit 1-R", 10, 27, MACHINE_LAMP_RGB_R},
    {"180", "10-LP-28",  "Right Orbit 1-G", 10, 28, MACHINE_LAMP_RGB_G},
    {"181", "10-LP-29",  "Right Orbit 1-B", 10, 29, MACHINE_LAMP_RGB_B},
    {"182", "10-LP-24",  "Right Orbit 2-R", 10, 24, MACHINE_LAMP_RGB_R},
    {"183", "10-LP-25",  "Right Orbit 2-G", 10, 25, MACHINE_LAMP_RGB_G},
    {"184", "10-LP-26",  "Right Orbit 2-B", 10, 26, MACHINE_LAMP_RGB_B},
    {"185", "9-LP-81",  "Dragon", 9, 81, MACHINE_LAMP_FEATURE},
    {"188", "10-LP-49",  "BB Dragon", 10, 49, MACHINE_LAMP_FEATURE},
    {"189", "10-LP-50",  "BB Dungeon", 10, 50, MACHINE_LAMP_FEATURE},
    {"190", "10-LP-51",  "BB Cube", 10, 51, MACHINE_LAMP_FEATURE},
    {"191", "10-LP-52",  "BB Dice Game", 10, 52, MACHINE_LAMP_FEATURE},
    {"200", "1-LP-1",  "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"201", "9-LP-0",  "Right GI-Wht", 9, 0, MACHINE_LAMP_GI},
    {"203", "9-LP-2",  "Right GI-Blu", 9, 2, MACHINE_LAMP_GI},
    {"205", "10-LP-0",  "Left GI-Wht", 10, 0, MACHINE_LAMP_GI},
    {"206", "10-LP-1",  "Back Panel GI", 10, 1, MACHINE_LAMP_GI},
    {"207", "10-LP-2",  "Left GI-Blu", 10, 2, MACHINE_LAMP_GI},
    {"210", "10-LP-3",  "Upper Left Flash", 10, 3, MACHINE_LAMP_FLASHER},
    {"211", "10-LP-4",  "Upper Right Flash", 10, 4, MACHINE_LAMP_FLASHER},
    {"212", "9-LP-86",  "Lower Left Flash", 9, 86, MACHINE_LAMP_FLASHER},
    {"213", "9-LP-87",  "Lower Right Flash", 9, 87, MACHINE_LAMP_FLASHER},
    {"214", "10-LP-5",  "Dungeon Flash", 10, 5, MACHINE_LAMP_FLASHER},
    {"215", "9-LP-55",  "Treasure Chest Flash", 9, 55, MACHINE_LAMP_FLASHER},
    {"216", "10-LP-54",  "Cave Flash", 10, 54, MACHINE_LAMP_FLASHER},
    {"220", "8-LP-1",  "Speaker 1-R", 8, 1, MACHINE_LAMP_RGB_R},
    {"221", "8-LP-0",  "Speaker 1-G", 8, 0, MACHINE_LAMP_RGB_G},
    {"222", "8-LP-2",  "Speaker 1-B", 8, 2, MACHINE_LAMP_RGB_B},
    {"223", "8-LP-4",  "Speaker 2-R", 8, 4, MACHINE_LAMP_RGB_R},
    {"224", "8-LP-3",  "Speaker 2-G", 8, 3, MACHINE_LAMP_RGB_G},
    {"225", "8-LP-5",  "Speaker 2-B", 8, 5, MACHINE_LAMP_RGB_B},
    {"226", "8-LP-7",  "Speaker 3-R", 8, 7, MACHINE_LAMP_RGB_R},
    {"227", "8-LP-6",  "Speaker 3-G", 8, 6, MACHINE_LAMP_RGB_G},
    {"228", "8-LP-8",  "Speaker 3-B", 8, 8, MACHINE_LAMP_RGB_B},
    {"229", "8-LP-10",  "Speaker 4-R", 8, 10, MACHINE_LAMP_RGB_R},
    {"230", "8-LP-9",  "Speaker 4-G", 8, 9, MACHINE_LAMP_RGB_G},
    {"231", "8-LP-11",  "Speaker 4-B", 8, 11, MACHINE_LAMP_RGB_B},
    {"232", "8-LP-13",  "Speaker 5-R", 8, 13, MACHINE_LAMP_RGB_R},
    {"233", "8-LP-12",  "Speaker 5-G", 8, 12, MACHINE_LAMP_RGB_G},
    {"234", "8-LP-14",  "Speaker 5-B", 8, 14, MACHINE_LAMP_RGB_B},
    {"235", "8-LP-16",  "Speaker 6-R", 8, 16, MACHINE_LAMP_RGB_R},
    {"236", "8-LP-15",  "Speaker 6-G", 8, 15, MACHINE_LAMP_RGB_G},
    {"237", "8-LP-17",  "Speaker 6-B", 8, 17, MACHINE_LAMP_RGB_B},
    {"238", "8-LP-19",  "Speaker 7-R", 8, 19, MACHINE_LAMP_RGB_R},
    {"239", "8-LP-18",  "Speaker 7-G", 8, 18, MACHINE_LAMP_RGB_G},
    {"240", "8-LP-20",  "Speaker 7-B", 8, 20, MACHINE_LAMP_RGB_B},
    {"241", "8-LP-22",  "Speaker 8-R", 8, 22, MACHINE_LAMP_RGB_R},
    {"242", "8-LP-21",  "Speaker 8-G", 8, 21, MACHINE_LAMP_RGB_G},
    {"243", "8-LP-23",  "Speaker 8-B", 8, 23, MACHINE_LAMP_RGB_B},
    {"244", "8-LP-25",  "Speaker 9-R", 8, 25, MACHINE_LAMP_RGB_R},
    {"245", "8-LP-24",  "Speaker 9-G", 8, 24, MACHINE_LAMP_RGB_G},
    {"246", "8-LP-26",  "Speaker 9-B", 8, 26, MACHINE_LAMP_RGB_B},
    {"247", "8-LP-28",  "Speaker 10-R", 8, 28, MACHINE_LAMP_RGB_R},
    {"248", "8-LP-27",  "Speaker 10-G", 8, 27, MACHINE_LAMP_RGB_G},
    {"249", "8-LP-29",  "Speaker 10-B", 8, 29, MACHINE_LAMP_RGB_B},
    {"250", "8-LP-31",  "Speaker 11-R", 8, 31, MACHINE_LAMP_RGB_R},
    {"251", "8-LP-30",  "Speaker 11-G", 8, 30, MACHINE_LAMP_RGB_G},
    {"252", "8-LP-32",  "Speaker 11-B", 8, 32, MACHINE_LAMP_RGB_B},
    {"253", "8-LP-34",  "Speaker 12-R", 8, 34, MACHINE_LAMP_RGB_R},
    {"254", "8-LP-33",  "Speaker 12-G", 8, 33, MACHINE_LAMP_RGB_G},
    {"255", "8-LP-35",  "Speaker 12-B", 8, 35, MACHINE_LAMP_RGB_B},
    {"256", "8-LP-37",  "Speaker 13-R", 8, 37, MACHINE_LAMP_RGB_R},
    {"257", "8-LP-36",  "Speaker 13-G", 8, 36, MACHINE_LAMP_RGB_G},
    {"258", "8-LP-38",  "Speaker 13-B", 8, 38, MACHINE_LAMP_RGB_B},
    {"259", "8-LP-40",  "Speaker 14-R", 8, 40, MACHINE_LAMP_RGB_R},
    {"260", "8-LP-39",  "Speaker 14-G", 8, 39, MACHINE_LAMP_RGB_G},
    {"261", "8-LP-41",  "Speaker 14-B", 8, 41, MACHINE_LAMP_RGB_B},
    {"262", "8-LP-43",  "Speaker 15-R", 8, 43, MACHINE_LAMP_RGB_R},
    {"263", "8-LP-42",  "Speaker 15-G", 8, 42, MACHINE_LAMP_RGB_G},
    {"264", "8-LP-44",  "Speaker 15-B", 8, 44, MACHINE_LAMP_RGB_B},
    {"265", "8-LP-46",  "Speaker 16-R", 8, 46, MACHINE_LAMP_RGB_R},
    {"266", "8-LP-45",  "Speaker 16-G", 8, 45, MACHINE_LAMP_RGB_G},
    {"267", "8-LP-47",  "Speaker 16-B", 8, 47, MACHINE_LAMP_RGB_B},
    {"268", "8-LP-49",  "Speaker 17-R", 8, 49, MACHINE_LAMP_RGB_R},
    {"269", "8-LP-48",  "Speaker 17-G", 8, 48, MACHINE_LAMP_RGB_G},
    {"270", "8-LP-50",  "Speaker 17-B", 8, 50, MACHINE_LAMP_RGB_B},
    {"271", "8-LP-52",  "Speaker 18-R", 8, 52, MACHINE_LAMP_RGB_R},
    {"272", "8-LP-51",  "Speaker 18-G", 8, 51, MACHINE_LAMP_RGB_G},
    {"273", "8-LP-53",  "Speaker 18-B", 8, 53, MACHINE_LAMP_RGB_B},
    {"274", "8-LP-55",  "Speaker 19-R", 8, 55, MACHINE_LAMP_RGB_R},
    {"275", "8-LP-54",  "Speaker 19-G", 8, 54, MACHINE_LAMP_RGB_G},
    {"276", "8-LP-56",  "Speaker 19-B", 8, 56, MACHINE_LAMP_RGB_B},
    {"277", "8-LP-58",  "Speaker 20-R", 8, 58, MACHINE_LAMP_RGB_R},
    {"278", "8-LP-57",  "Speaker 20-G", 8, 57, MACHINE_LAMP_RGB_G},
    {"279", "8-LP-59",  "Speaker 20-B", 8, 59, MACHINE_LAMP_RGB_B},
    {"280", "8-LP-61",  "Speaker 21-R", 8, 61, MACHINE_LAMP_RGB_R},
    {"281", "8-LP-60",  "Speaker 21-G", 8, 60, MACHINE_LAMP_RGB_G},
    {"282", "8-LP-62",  "Speaker 21-B", 8, 62, MACHINE_LAMP_RGB_B},
    {"283", "8-LP-64",  "Speaker 22-R", 8, 64, MACHINE_LAMP_RGB_R},
    {"284", "8-LP-63",  "Speaker 22-G", 8, 63, MACHINE_LAMP_RGB_G},
    {"285", "8-LP-65",  "Speaker 22-B", 8, 65, MACHINE_LAMP_RGB_B},
    {"286", "8-LP-67",  "Speaker 23-R", 8, 67, MACHINE_LAMP_RGB_R},
    {"287", "8-LP-66",  "Speaker 23-G", 8, 66, MACHINE_LAMP_RGB_G},
    {"288", "8-LP-68",  "Speaker 23-B", 8, 68, MACHINE_LAMP_RGB_B},
    {"217", "9-LP-85",  "Lower Left Spot Flash", 9, 85, MACHINE_LAMP_FLASHER},
    {"218", "10-LP-55",  "Lower Right Spot Flash", 10, 55, MACHINE_LAMP_FLASHER},
};

const machine_profile_t dungeons_and_dragons_le_1_01_0_profile = {
    .profile_id = "DUNGEONS_AND_DRAGONS_LE/1.01.0",
    /* TODO(PROPAGATE startup): added 2026-12-08 (startup-readiness);
     * derived for GODZILLA_LE/1.16.0 and BATMAN_66/1.14.0; verify exact
     * lifecycle hooks and scalar/queue gates before enabling here. */
    .startup = NULL,
    .game_id = "DUNGEONS_AND_DRAGONS_LE",
    .game_version = "1.01.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "DUNGEONS_AND_DRAGONS_LE 1.01.0",
    .game_dir_name = "dungeons_and_dragons_le",
    .stern_model_code = "X9",        /* from boot broadcast; factory-serial caveat above */
    .stern_game_number = "500-55X9-01",
    .machine_configuration_code = "X9", /* 000000-X9-... boot broadcast */
    .netbridge_version = "0.5.0",     /* /usr/local/spike/netbridge-0_5_0.hex */
    .node_firmware_version = "1.33.0", /* node .hex suffix family (…-1_33_0.hex) */
    .switches = dungeons_and_dragons_le_1_01_0_switches,
    .switch_count = sizeof(dungeons_and_dragons_le_1_01_0_switches) /
                    sizeof(dungeons_and_dragons_le_1_01_0_switches[0]),
    .rest_closed_switch_ids = dungeons_and_dragons_le_1_01_0_rest_closed_switch_ids,
    .rest_open_switch_ids = dungeons_and_dragons_le_1_01_0_rest_open_switch_ids,
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = dungeons_and_dragons_le_1_01_0_drivers,
    .driver_count = sizeof(dungeons_and_dragons_le_1_01_0_drivers) /
                    sizeof(dungeons_and_dragons_le_1_01_0_drivers[0]),
    .lamps = dungeons_and_dragons_le_1_01_0_lamps,
    .lamp_count = sizeof(dungeons_and_dragons_le_1_01_0_lamps) /
                  sizeof(dungeons_and_dragons_le_1_01_0_lamps[0]),
    .switch_anchors = &dungeons_and_dragons_le_1_01_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &dungeons_and_dragons_le_1_01_0_frame_timer,
    .radium_text = &dungeons_and_dragons_le_1_01_0_radium_text,
    .nodebus = &dungeons_and_dragons_le_1_01_0_nodebus,
    .patches = &dungeons_and_dragons_le_1_01_0_patch_profile,
    .eeprom_marker_repairs = dungeons_and_dragons_le_1_01_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(dungeons_and_dragons_le_1_01_0_eeprom_marker_repairs) /
                                  sizeof(dungeons_and_dragons_le_1_01_0_eeprom_marker_repairs[0]),
    .start_diag = &dungeons_and_dragons_le_1_01_0_start_diag,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
