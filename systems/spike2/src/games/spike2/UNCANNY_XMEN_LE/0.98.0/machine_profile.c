/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

/* UNCANNY_XMEN_LE/0.98.0 — Spike-2 new-family bring-up.
 *
 * Every runtime VA here is an RVA (image base 0x0; runtime adds game_base).
 * Every derivation reproduced Godzilla LE 1.15.0's committed values as a
 * positive control before it was trusted on this binary.
 *
 * DERIVED STATICALLY: switch_anchors, factory-key BL sites, SD-validation
 *   word patches, nodebus lpc_chip_vtable + node_status_ok_patch, EEPROM
 *   guided-setup done-marker, the local-IC notification arms, the full
 *   switch/driver/lamp inventory (reconciled to manual 500-55Y6-01), the
 *   firmware device-test layout (ui_profile_firmware.json: 56 switches, 17
 *   drivers and 112 lamps on the playfield drawing plus the cabinet,
 *   CPU-board and button images) and the Radium::Text render entry.
 * CAPTURED LIVE: frame_timer (KIKI_ARM32_TIMER_TRACE ground truth), nodebus
 *   populated_slots (census + the manual), the identity code (the game's own
 *   machine_configuration_number broadcast, Gadget run 2026-09-11 16:13).
 * STILL OPEN: start_diag (only if Start is ever blocked; find_ball_devices.py
 *   places the ball-device table at 0x614f00 with TROUGH and AUTO PLUNGER,
 *   device_first/last 1..2, not yet confirmed live). No secondary display: this binary
 *   carries no /dev/fb2 or mxc_hdmi string, so the DisplayRenderer drives the
 *   backbox LCD only. The coin-door interlock C24 "Coin Door Power Interlock"
 *   rests closed alongside the two normally closed Sentinel impact contacts.
 *   Sentinel cam feedback is verified below; jaw feedback remains host-owned. */
#include "games/spike2/UNCANNY_XMEN_LE/0.98.0/machine_profile.h"

#include <stdint.h>

/* switch_anchors: read_switch_state/translate_switch are unique full-body twins
 * of Godzilla 0x432880/0x43341c; switch_array_ptr is the movw+movt address
 * formed in both, switch_count_ptr the one formed in read_switch_state only,
 * channel_idle_base = array + 0x24, stride 0xa0 / entry 0x20 / state +0x18. */
static const machine_switch_anchors_t uncanny_xmen_le_0_98_0_switch_anchors = {
    .switch_array_ptr_va = 0x65c824ULL,
    .switch_count_ptr_va = 0x6c5d1cULL,
    .channel_idle_base_va = 0x65c848ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x316d00ULL,
    .translate_switch_va = 0x31789cULL,
    .switch_ok_gate_va = 0,
};

/* frame_timer: the guest's own timer_create request, captured live via
 * KIKI_ARM32_TIMER_TRACE (ground truth; not statically derivable). The ARM32
 * timer emulation refuses any SIGEV_THREAD whose callback/argument do not match. */
static const machine_frame_timer_profile_t uncanny_xmen_le_0_98_0_frame_timer = {
    .callback_va = 0x380200ULL,
    .callback_argument_va = 0x663ce8ULL,
    .verified = 1,
};

/* _ZTVN6Radium4TextE: this ELF keeps the vtable in .dynsym at 0x5f0500
 * (typeinfo 0x5f04f0), address point 0x5f0500 + 8 = 0x5f0508, the render
 * entry at slot 39 -> 0x4ae4c8; the 32-byte render prologue is byte-identical
 * to Venom LE 1.07.0's 0x51a070 and Godzilla's 0x563810, and the signature
 * search finds 0x4ae4c8 uniquely in this ELF, so the vtable slot and the
 * signature agree. The render entry tests the enabled byte at +0xb2 (the
 * signature's second word). Binary Ninja verification, 2026-09-20:
 * Text constructor game_base + 0x4adcd4 seeds std::string at +0xc0 and
 * enabled at +0xb2; Character constructor game_base + 0x4861fc seeds the
 * name std::string at +0x10. The vtable slot was read back at 0x5f05a4. */
static const machine_radium_text_profile_t uncanny_xmen_le_0_98_0_radium_text = {
    .render_va = 0x4ae4c8ULL,
    .vtable_address_point_va = 0x5f0508ULL,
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

/* nodebus: lpc_chip_vtable located by scanning for Godzilla's HW-constant chip-id
 * column (stride 0x1c); node_status_ok_patch is the classifier's version-mismatch
 * `mov r3,#7` (str r3,[rN,#0x18] then a branch, guarded by a reg-reg cmp), the byte
 * the runtime rewrites 0x07->0x02. firmware_v = 01/21/00/00 (node fw 1.33.0).
 * The send-counter table is cleared by sub_4f1e38 (0x80 bytes) and incremented
 * per addressed UART request by sub_4f0fac at 0x6e1d0c + slot*4. Status 0xff
 * must echo this counter; returning zero causes repeated node configuration.
 * Unverified version-walk anchors stay fail-closed (runtime/.bss). */

/* populated_slots: probed node set (KIKI_LOG_NODEBUS census) intersected
 * with the Spike-2 baseline {0,1,4,8,9,10}, then verified by a re-run where
 * the nodes commission (no reflash/locating loop). Slots this game probes but
 * that sit outside the baseline (topper 12, LCD-insert 24, pass-through 2/7,
 * ...) are held out pending a manual or a per-slot version record. */
static const machine_nodebus_slot_t uncanny_xmen_le_0_98_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* nodebus.factory_blocks: not applicable. A factory block carries servo
 * calibration for a Multi-Servo SPI node (King Kong LE 0.97.0, node 10);
 * this machine has no such node (census + manual: nodes 0, 1, 4, 8, 9 and
 * the optional topper 12) and its only mechanism motors are plain DC drivers
 * (Sentinel 9-DR-5, Shaker 1-DR-0). */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t uncanny_xmen_le_0_98_0_nodebus = {
    .node_send_counter_va = 0x6e1d0cULL,
    .node_status_ok_patch_va = 0x1a0fd4ULL,
    .lpc_chip_vtable_va = 0x59d774ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = uncanny_xmen_le_0_98_0_nodebus_slots,
    .populated_slot_count = sizeof(uncanny_xmen_le_0_98_0_nodebus_slots) /
                            sizeof(uncanny_xmen_le_0_98_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-key DRM bypass. query twin of Godzilla 0x2d7ab8 = 0x39cda0;
 * these are its BL callers with the live instruction word (bl_expected makes the
 * applier fail closed on any mismatch). Each is patched -> mov r0,#1. */
static const machine_bl_patch_t uncanny_xmen_le_0_98_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x193c10ULL, 0xeb082462u},
    {"factory_key_site_2", 0x2b2cbcULL, 0xeb03a837u},
    {"factory_key_site_3", 0x3add84ULL, 0xebffbc05u},
    {"factory_key_site_4", 0x450848ULL, 0xebfd3154u},
    {"factory_key_site_5", 0x47bdbcULL, 0xebfc83f7u},
};

/* SD game-validation bypass. The error-latch accessor was pinned by boot-gate
 * chunkfind + its `ldr r0,[r0,#imm]; bx lr` shape, with 2-3 independent callers
 * agreeing; repair-seq sits at latch+0x9f4 (a push entry) and the game-start
 * setter at latch+0x10c0 (a `mov r3,#1`), matching the Godzilla/Beatles offsets.
 * expected words are read live from this binary; the applier fail-closes. */
static const machine_word_patch_t uncanny_xmen_le_0_98_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x33bf80ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x33c974ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x33c978ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x33d040ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Local-IC-only notification arms, derived by a unique 42-instruction
 * full-body twin of King Kong LE 0.97.0 game_base + 0x5ec69c. */
static const machine_word_patch_t uncanny_xmen_le_0_98_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x43d548ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x43d554ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t uncanny_xmen_le_0_98_0_patch_profile = {
    .factory_config_bl_sites = uncanny_xmen_le_0_98_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(uncanny_xmen_le_0_98_0_factory_config_bl_sites) /
                                    sizeof(uncanny_xmen_le_0_98_0_factory_config_bl_sites[0]),
    .runtime_word_patches = uncanny_xmen_le_0_98_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(uncanny_xmen_le_0_98_0_runtime_word_patches) /
                                sizeof(uncanny_xmen_le_0_98_0_runtime_word_patches[0]),
    .local_ic_word_patches = uncanny_xmen_le_0_98_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(uncanny_xmen_le_0_98_0_local_ic_word_patches) /
                                 sizeof(uncanny_xmen_le_0_98_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided-setup completion marker. The writer is a full-body twin of Godzilla's
 * (0x3ffcb4), so its slave 0x50 / offset 0x140 / {state,2,cksum16} shape carries
 * over verbatim. Repairs an existing incomplete marker only; a no-op on a virgin
 * 0xff EEPROM, so it never skips a genuinely-needed Guided Setup. */
static const machine_eeprom_marker_repair_t uncanny_xmen_le_0_98_0_eeprom_marker_repairs[] = {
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

/* Switch inventory (runtime-reconciled 2026-08-22). build_inventory.py --platform
 * The shared-firmware scan mined 93 switches; board->node reconciled against the output-verified
 * topology {0,1,4,8,9}: cabinet nodes 0/1 kept, playfield tool-nodes 9/10 shifted
 * -1 to the real nodes 8/9 (the documented Spike-2 playfield offset; confirmed by
 * output frames reaching nodes 8 and 9). The 3 "Topper - Opto" switches on
 * tool-node 11 map to an absent node 10 (optional topper accessory) and are held
 * out. sw_id_runtime is the 1-based class-1 master-table order emitted by the tool. */
static const machine_switch_t uncanny_xmen_le_0_98_0_switches[] = {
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
    {"38", "8-SW-0", "Kitty Sneak-In", 8, 0, 46},
    {"44", "8-SW-1", "X Mansion Ramp Exit Opto", 8, 1, 47},
    {"45", "8-SW-2", "X Mansion Tgt", 8, 2, 48},
    {"39", "8-SW-4", "Kitty Sneak-In Tgt", 8, 4, 49},
    {"40", "8-SW-5", "XJET Tgt", 8, 5, 50},
    {"41", "8-SW-6", "XJET Lane Opto", 8, 6, 51},
    {"30", "8-SW-8", "DR Tgt", 8, 8, 52},
    {"31", "8-SW-9", "DR 10pt Sw", 8, 9, 53},
    {"32", "8-SW-10", "DR Ramp Tgt", 8, 10, 54},
    {"33", "8-SW-11", "Drain Tgt", 8, 11, 55},
    {"34", "9-SW-8", "DR Ramp Exit", 9, 8, 87},
    {"35", "8-SW-13", "Spinner Opto", 8, 13, 56},
    {"23", "8-SW-14", "DR Flipper EOS", 8, 14, 57},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 58},
    {"1", "8-SW-17", "DR Bottom Return", 8, 17, 59},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 60},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 61},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 62},
    {"3", "8-SW-21", "DR Top Return", 8, 21, 63},
    {"4", "8-SW-22", "DR Flipper Tgt", 8, 22, 64},
    {"24", "8-SW-23", "Right Outlane Drain", 8, 23, 65},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 66, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 67, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"13", "8-SW-27", "DR Left Flipper Button", 8, 27, 68},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 69},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 70},
    {"47", "8-SW-30", "Right Pop Bumper", 8, 30, 71},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 72},
    {"15", "8-SW-32", "Trough 6", 8, 32, 73},
    {"16", "8-SW-33", "Trough 5", 8, 33, 74},
    {"17", "8-SW-34", "Trough 4", 8, 34, 75},
    {"18", "8-SW-35", "Trough 3", 8, 35, 76},
    {"19", "8-SW-36", "Trough 2", 8, 36, 77},
    {"20", "8-SW-37", "Trough 1", 8, 37, 78},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 79},
    {"50", "9-SW-0", "Left Ramp Tgt", 9, 0, 81},
    {"51", "9-SW-1", "Left Loop Opto", 9, 1, 82},
    {"52", "9-SW-2", "Right Center Ramp Exit Opto", 9, 2, 83},
    {"53", "9-SW-3", "Left Ramp Exit Opto", 9, 3, 84},
    {"55", "9-SW-5", "Right Ramp Tgt", 9, 5, 85},
    {"56", "9-SW-6", "Upper Shooter Lane", 9, 6, 86},
    {"48", "9-SW-9", "Left Pop Bumper", 9, 9, 88},
    {"43", "9-SW-10", "Left Loop Ramp Exit", 9, 10, 89},
    {"67", "9-SW-17", "Sentinel Head", 9, 17, 90},
    {"69", "9-SW-19", "Sentinel Jaw Open Opto", 9, 19, 91},
    {"70", "9-SW-20", "Sentinel Kick Tgt", 9, 20, 92},
    {"71", "9-SW-21", "Sentinel Head Up", 9, 21, 93},
    {"72", "9-SW-22", "Sentinel Head Down", 9, 22, 94},
    {"75", "9-SW-24", "Beast's Lab Bot", 9, 24, 95},
    {"76", "9-SW-25", "Beast's Lab Mid", 9, 25, 96},
    {"77", "9-SW-26", "Beast's Lab Top", 9, 26, 97},
    {"78", "9-SW-27", "Beast's Lab Tgt", 9, 27, 98},
    {"59", "9-SW-28", "Right Ramp Exit Opto", 9, 28, 99},
    {"60", "9-SW-29", "Right Center Ramp Enter", 9, 29, 100},
    {"61", "9-SW-30", "Left Center Ramp Exit", 9, 30, 101},
    {"63", "9-SW-31", "Left Cent Ramp Entrance", 9, 31, 102},
    {"", "9-SW-32", "Diverter Reflex", 9, 32, 103},
    {"", "8-SW-3", "Right Post Reflex", 8, 3, 80},
    {"", "9-SW-33", "Cerebro Reflex", 9, 33, 104},
    {"", "9-SW-34", "Sentinel Kick Tgt Reflex", 9, 34, 105},
    {"", "9-SW-35", "Sentinel Hand Reflex", 9, 35, 106},
};

/* drivers / lamps: firmware master table joined to the per-class callout arrays
 * (tools/profilegen/build_inventory.py --class driver|lamp --emit, 2026-09-11),
 * then reconciled to the LE/Premium manual 500-55Y6-01 sections 3.2 and 3.4.
 * This firmware numbers its driver and lamp matrix-groups one step above the
 * tool's ARM32 map (group 6 is the WS2812 speaker node 7, groups 7/8 are the
 * playfield nodes 8/9), so every derived playfield node was moved down by one
 * and the speaker group to node 7; the switch groups were already right. Every
 * driver row matches the manual's address column; the lamp address sequence
 * matches the manual's light reference in order (199 rows; the three Shooter
 * Bezel lamps and the optional topper are not in the manual). The topper rows
 * (400-404 Topper GI, and the Motor Enable/Control lines that reuse callouts
 * 1-3) sit on slot 12, the Spike-2 topper convention (John Wick precedent);
 * the firmware puts Topper GI White and UV on the same 12-LP-0 output. */
static const machine_driver_t uncanny_xmen_le_0_98_0_drivers[] = {
    {"1", "8-DR-1",  "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4",  "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5",  "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0",  "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3",  "Right Pop Bumper", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2",  "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0",  "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6",  "DR Flipper", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7",  "Right Return Up Post", 8, 7, MACHINE_DRIVER_COIL},
    {"10", "9-DR-4",  "Left Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2",  "Sentinel Jaw", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3",  "Sentinel Mouth", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-5",  "Sentinel Motor", 9, 5, MACHINE_DRIVER_MOTOR},
    {"14", "9-DR-0",  "Magnet", 9, 0, MACHINE_DRIVER_MAGNET},
    {"15", "9-DR-8",  "Sentinel Finger", 9, 8, MACHINE_DRIVER_COIL},
    {"16", "9-DR-6",  "Cerebro", 9, 6, MACHINE_DRIVER_COIL},
    {"17", "9-DR-1",  "Diverter", 9, 1, MACHINE_DRIVER_COIL},
    {"21", "9-DR-7",  "Sentinel Hand", 9, 7, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2",  "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3",  "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4",  "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
};

static const machine_lamp_t uncanny_xmen_le_0_98_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-45",  "DR Target Top", 8, 45, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-46",  "DR Target Mid", 8, 46, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-47",  "DR Target Bot", 8, 47, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-44",  "DR Ramp Target", 8, 44, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-37",  "DR Flip Target", 8, 37, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-38",  "Drain Target", 8, 38, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-34",  "Left Return Top", 8, 34, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-35",  "Left Return Mid", 8, 35, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-36",  "Left Return Bot", 8, 36, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-39",  "Shoot Again", 8, 39, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-40",  "DR Ramp BB-Cerebro", 8, 40, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-21",  "XJET Arrow-R", 8, 21, MACHINE_LAMP_RGB_R},
    {"25", "8-LP-22",  "XJET Arrow-G", 8, 22, MACHINE_LAMP_RGB_G},
    {"26", "8-LP-23",  "XJET Arrow-B", 8, 23, MACHINE_LAMP_RGB_B},
    {"27", "8-LP-24",  "XJET Sentinel-R", 8, 24, MACHINE_LAMP_RGB_R},
    {"28", "8-LP-25",  "XJET Sentinel-G", 8, 25, MACHINE_LAMP_RGB_G},
    {"29", "8-LP-26",  "XJET Sentinel-B", 8, 26, MACHINE_LAMP_RGB_B},
    {"30", "8-LP-27",  "XJET Combo", 8, 27, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-30",  "Kitty Sneak-In Target", 8, 30, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-31",  "STC", 8, 31, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-29",  "XJET Target", 8, 29, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-16",  "Wizard Mode 1", 8, 16, MACHINE_LAMP_FEATURE},
    {"39", "8-LP-17",  "Wizard Mode 2", 8, 17, MACHINE_LAMP_FEATURE},
    {"40", "8-LP-15",  "Mode 1", 8, 15, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-14",  "Mode 2", 8, 14, MACHINE_LAMP_FEATURE},
    {"42", "8-LP-13",  "Mode 3", 8, 13, MACHINE_LAMP_FEATURE},
    {"43", "8-LP-11",  "Mode 4", 8, 11, MACHINE_LAMP_FEATURE},
    {"44", "8-LP-12",  "Mode 5", 8, 12, MACHINE_LAMP_FEATURE},
    {"45", "8-LP-10",  "Mode 6", 8, 10, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-9",  "Mode 7", 8, 9, MACHINE_LAMP_FEATURE},
    {"47", "8-LP-8",  "Mode 8", 8, 8, MACHINE_LAMP_FEATURE},
    {"48", "8-LP-18",  "Future-R", 8, 18, MACHINE_LAMP_RGB_R},
    {"49", "8-LP-19",  "Future-G", 8, 19, MACHINE_LAMP_RGB_G},
    {"50", "8-LP-20",  "Future-B", 8, 20, MACHINE_LAMP_RGB_B},
    {"54", "8-LP-48",  "X-Mansion", 8, 48, MACHINE_LAMP_FEATURE},
    {"56", "8-LP-50",  "Right Pop Top", 8, 50, MACHINE_LAMP_FEATURE},
    {"57", "8-LP-51",  "Right Pop Mid", 8, 51, MACHINE_LAMP_FEATURE},
    {"58", "8-LP-52",  "Right Pop Bot", 8, 52, MACHINE_LAMP_FEATURE},
    {"59", "8-LP-54",  "Right Return", 8, 54, MACHINE_LAMP_FEATURE},
    {"60", "8-LP-55",  "Right Outlane", 8, 55, MACHINE_LAMP_FEATURE},
    {"61", "8-LP-49",  "Extra Ball", 8, 49, MACHINE_LAMP_FEATURE},
    {"63", "9-LP-26",  "Left Loop Arrow-R", 9, 26, MACHINE_LAMP_RGB_R},
    {"64", "9-LP-27",  "Left Loop Arrow-G", 9, 27, MACHINE_LAMP_RGB_G},
    {"65", "9-LP-28",  "Left Loop Arrow-B", 9, 28, MACHINE_LAMP_RGB_B},
    {"66", "9-LP-29",  "Left Loop Sentinel-R", 9, 29, MACHINE_LAMP_RGB_R},
    {"67", "9-LP-30",  "Left Loop Sentinel-G", 9, 30, MACHINE_LAMP_RGB_G},
    {"68", "9-LP-31",  "Left Loop Sentinel-B", 9, 31, MACHINE_LAMP_RGB_B},
    {"69", "9-LP-32",  "Left Loop Combo", 9, 32, MACHINE_LAMP_FEATURE},
    {"72", "9-LP-33",  "Left Ramp Target", 9, 33, MACHINE_LAMP_FEATURE},
    {"73", "9-LP-11",  "Left Ramp Arrow-R", 9, 11, MACHINE_LAMP_RGB_R},
    {"74", "9-LP-12",  "Left Ramp Arrow-G", 9, 12, MACHINE_LAMP_RGB_G},
    {"75", "9-LP-13",  "Left Ramp Arrow-B", 9, 13, MACHINE_LAMP_RGB_B},
    {"76", "9-LP-14",  "Left Ramp Sentinel-R", 9, 14, MACHINE_LAMP_RGB_R},
    {"77", "9-LP-15",  "Left Ramp Sentinel-G", 9, 15, MACHINE_LAMP_RGB_G},
    {"78", "9-LP-16",  "Left Ramp Sentinel-B", 9, 16, MACHINE_LAMP_RGB_B},
    {"79", "9-LP-8",  "Left Ramp Combo", 9, 8, MACHINE_LAMP_FEATURE},
    {"80", "9-LP-9",  "Left Ramp Cerebro", 9, 9, MACHINE_LAMP_FEATURE},
    {"83", "9-LP-17",  "Beast's Lab-R", 9, 17, MACHINE_LAMP_RGB_R},
    {"84", "9-LP-18",  "Beast's Lab-G", 9, 18, MACHINE_LAMP_RGB_G},
    {"85", "9-LP-19",  "Beast's Lab-B", 9, 19, MACHINE_LAMP_RGB_B},
    {"88", "9-LP-23",  "Lt Center Ramp Arrow-R", 9, 23, MACHINE_LAMP_RGB_R},
    {"89", "9-LP-24",  "Lt Center Ramp Arrow-G", 9, 24, MACHINE_LAMP_RGB_G},
    {"90", "9-LP-25",  "Lt Center Ramp Arrow-B", 9, 25, MACHINE_LAMP_RGB_B},
    {"91", "9-LP-20",  "Lt Center Ramp Sentinel-R", 9, 20, MACHINE_LAMP_RGB_R},
    {"92", "9-LP-21",  "Lt Center Ramp Sentinel-G", 9, 21, MACHINE_LAMP_RGB_G},
    {"93", "9-LP-22",  "Lt Center Ramp Sentinel-B", 9, 22, MACHINE_LAMP_RGB_B},
    {"94", "9-LP-10",  "Lt Center Combo", 9, 10, MACHINE_LAMP_FEATURE},
    {"99", "9-LP-41",  "Sentinel Mid", 9, 41, MACHINE_LAMP_FEATURE},
    {"104", "9-LP-43",  "Magnet 1", 9, 43, MACHINE_LAMP_FEATURE},
    {"105", "9-LP-44",  "Magnet 2", 9, 44, MACHINE_LAMP_FEATURE},
    {"106", "9-LP-45",  "Magnet 3", 9, 45, MACHINE_LAMP_FEATURE},
    {"107", "9-LP-47",  "Magnet 4", 9, 47, MACHINE_LAMP_FEATURE},
    {"108", "9-LP-48",  "Magnet 5", 9, 48, MACHINE_LAMP_FEATURE},
    {"109", "9-LP-49",  "Magnet 6", 9, 49, MACHINE_LAMP_FEATURE},
    {"113", "9-LP-56",  "Rt Center Ramp Arrow-R", 9, 56, MACHINE_LAMP_RGB_R},
    {"114", "9-LP-57",  "Rt Center Ramp Arrow-G", 9, 57, MACHINE_LAMP_RGB_G},
    {"115", "9-LP-58",  "Rt Center Ramp Arrow-B", 9, 58, MACHINE_LAMP_RGB_B},
    {"116", "9-LP-59",  "Rt Center Ramp Sentinel-R", 9, 59, MACHINE_LAMP_RGB_R},
    {"117", "9-LP-60",  "Rt Center Ramp Sentinel-G", 9, 60, MACHINE_LAMP_RGB_G},
    {"118", "9-LP-61",  "Rt Center Ramp Sentinel-B", 9, 61, MACHINE_LAMP_RGB_B},
    {"119", "9-LP-62",  "Rt Center Combo", 9, 62, MACHINE_LAMP_FEATURE},
    {"121", "9-LP-46",  "Right Ramp Target", 9, 46, MACHINE_LAMP_FEATURE},
    {"123", "9-LP-53",  "Right Ramp BB-Cerebro", 9, 53, MACHINE_LAMP_FEATURE},
    {"124", "8-LP-56",  "Right Ramp Arrow-R", 8, 56, MACHINE_LAMP_RGB_R},
    {"125", "8-LP-57",  "Right Ramp Arrow-G", 8, 57, MACHINE_LAMP_RGB_G},
    {"126", "8-LP-58",  "Right Ramp Arrow-B", 8, 58, MACHINE_LAMP_RGB_B},
    {"127", "8-LP-59",  "Right Ramp Sentinel-R", 8, 59, MACHINE_LAMP_RGB_R},
    {"128", "8-LP-60",  "Right Ramp Sentinel-G", 8, 60, MACHINE_LAMP_RGB_G},
    {"129", "8-LP-61",  "Right Ramp Sentinel-B", 8, 61, MACHINE_LAMP_RGB_B},
    {"130", "8-LP-62",  "Right Ramp Combo", 8, 62, MACHINE_LAMP_FEATURE},
    {"133", "9-LP-36",  "Beast's Lab Bot", 9, 36, MACHINE_LAMP_FEATURE},
    {"134", "9-LP-37",  "Beast's Lab Mid", 9, 37, MACHINE_LAMP_FEATURE},
    {"135", "9-LP-38",  "Beast's Lab Top", 9, 38, MACHINE_LAMP_FEATURE},
    {"137", "9-LP-3",  "Backpanel Colossus", 9, 3, MACHINE_LAMP_FEATURE},
    {"138", "9-LP-5",  "Backpanel Beast's Lab", 9, 5, MACHINE_LAMP_FEATURE},
    {"139", "9-LP-6",  "Backpanel Explosion", 9, 6, MACHINE_LAMP_FEATURE},
    {"140", "9-LP-7",  "Backpanel Cyclops", 9, 7, MACHINE_LAMP_FEATURE},
    {"141", "9-LP-4",  "Left Ramp Backpanel", 9, 4, MACHINE_LAMP_FEATURE},
    {"142", "9-LP-39",  "Right Ramp Backpanel", 9, 39, MACHINE_LAMP_FEATURE},
    {"144", "8-LP-3",  "DR Flood-R", 8, 3, MACHINE_LAMP_RGB_R},
    {"145", "8-LP-4",  "DR Flood-G", 8, 4, MACHINE_LAMP_RGB_G},
    {"146", "8-LP-5",  "DR Flood-B", 8, 5, MACHINE_LAMP_RGB_B},
    {"150", "1-LP-1",  "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"151", "8-LP-0",  "Bottom GI-Wht", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1",  "Bottom GI-Red", 8, 1, MACHINE_LAMP_GI},
    {"153", "8-LP-2",  "Bottom GI-Blu", 8, 2, MACHINE_LAMP_GI},
    {"155", "9-LP-0",  "Top GI-Wht", 9, 0, MACHINE_LAMP_GI},
    {"156", "9-LP-1",  "Top GI-Red", 9, 1, MACHINE_LAMP_GI},
    {"157", "9-LP-2",  "Top GI-Blu", 9, 2, MACHINE_LAMP_GI},
    {"161", "8-LP-42",  "DR Spinner Flash", 8, 42, MACHINE_LAMP_FLASHER},
    {"162", "8-LP-43",  "Danger Room Flash", 8, 43, MACHINE_LAMP_FLASHER},
    {"164", "8-LP-33",  "Left Pop Flash", 8, 33, MACHINE_LAMP_FLASHER},
    {"165", "8-LP-53",  "Right Pop Flash", 8, 53, MACHINE_LAMP_FLASHER},
    {"167", "8-LP-32",  "Sentinel Finger Flash", 8, 32, MACHINE_LAMP_FLASHER},
    {"168", "8-LP-63",  "Sentinel Hand Flash", 8, 63, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-52",  "Wolverine Flash", 9, 52, MACHINE_LAMP_FLASHER},
    {"173", "9-LP-34",  "Beast's Lab Flash", 9, 34, MACHINE_LAMP_FLASHER},
    {"175", "9-LP-50",  "Sentinel Eye Left", 9, 50, MACHINE_LAMP_FEATURE},
    {"176", "9-LP-51",  "Sentinel Eye Right", 9, 51, MACHINE_LAMP_FEATURE},
    {"178", "8-LP-6",  "Right Sling Flash", 8, 6, MACHINE_LAMP_FLASHER},
    {"179", "8-LP-7",  "Right Sentinel Spot", 8, 7, MACHINE_LAMP_FEATURE},
    {"180", "9-LP-54",  "Left Sentinel Spot", 9, 54, MACHINE_LAMP_FEATURE},
    {"182", "9-LP-40",  "Sentinel Left Flash", 9, 40, MACHINE_LAMP_FLASHER},
    {"183", "9-LP-42",  "Sentinel Right Flash", 9, 42, MACHINE_LAMP_FLASHER},
    {"290", "1-LP-9",  "Shooter Bezel 1", 1, 9, MACHINE_LAMP_FEATURE},
    {"291", "1-LP-10",  "Shooter Bezel 2", 1, 10, MACHINE_LAMP_FEATURE},
    {"292", "1-LP-11",  "Shooter Bezel 3", 1, 11, MACHINE_LAMP_FEATURE},
    {"220", "7-LP-1",  "Speaker 1-R", 7, 1, MACHINE_LAMP_RGB_R},
    {"221", "7-LP-0",  "Speaker 1-G", 7, 0, MACHINE_LAMP_RGB_G},
    {"222", "7-LP-2",  "Speaker 1-B", 7, 2, MACHINE_LAMP_RGB_B},
    {"223", "7-LP-4",  "Speaker 2-R", 7, 4, MACHINE_LAMP_RGB_R},
    {"224", "7-LP-3",  "Speaker 2-G", 7, 3, MACHINE_LAMP_RGB_G},
    {"225", "7-LP-5",  "Speaker 2-B", 7, 5, MACHINE_LAMP_RGB_B},
    {"226", "7-LP-7",  "Speaker 3-R", 7, 7, MACHINE_LAMP_RGB_R},
    {"227", "7-LP-6",  "Speaker 3-G", 7, 6, MACHINE_LAMP_RGB_G},
    {"228", "7-LP-8",  "Speaker 3-B", 7, 8, MACHINE_LAMP_RGB_B},
    {"229", "7-LP-10",  "Speaker 4-R", 7, 10, MACHINE_LAMP_RGB_R},
    {"230", "7-LP-9",  "Speaker 4-G", 7, 9, MACHINE_LAMP_RGB_G},
    {"231", "7-LP-11",  "Speaker 4-B", 7, 11, MACHINE_LAMP_RGB_B},
    {"232", "7-LP-13",  "Speaker 5-R", 7, 13, MACHINE_LAMP_RGB_R},
    {"233", "7-LP-12",  "Speaker 5-G", 7, 12, MACHINE_LAMP_RGB_G},
    {"234", "7-LP-14",  "Speaker 5-B", 7, 14, MACHINE_LAMP_RGB_B},
    {"235", "7-LP-16",  "Speaker 6-R", 7, 16, MACHINE_LAMP_RGB_R},
    {"236", "7-LP-15",  "Speaker 6-G", 7, 15, MACHINE_LAMP_RGB_G},
    {"237", "7-LP-17",  "Speaker 6-B", 7, 17, MACHINE_LAMP_RGB_B},
    {"238", "7-LP-19",  "Speaker 7-R", 7, 19, MACHINE_LAMP_RGB_R},
    {"239", "7-LP-18",  "Speaker 7-G", 7, 18, MACHINE_LAMP_RGB_G},
    {"240", "7-LP-20",  "Speaker 7-B", 7, 20, MACHINE_LAMP_RGB_B},
    {"241", "7-LP-22",  "Speaker 8-R", 7, 22, MACHINE_LAMP_RGB_R},
    {"242", "7-LP-21",  "Speaker 8-G", 7, 21, MACHINE_LAMP_RGB_G},
    {"243", "7-LP-23",  "Speaker 8-B", 7, 23, MACHINE_LAMP_RGB_B},
    {"244", "7-LP-25",  "Speaker 9-R", 7, 25, MACHINE_LAMP_RGB_R},
    {"245", "7-LP-24",  "Speaker 9-G", 7, 24, MACHINE_LAMP_RGB_G},
    {"246", "7-LP-26",  "Speaker 9-B", 7, 26, MACHINE_LAMP_RGB_B},
    {"247", "7-LP-28",  "Speaker 10-R", 7, 28, MACHINE_LAMP_RGB_R},
    {"248", "7-LP-27",  "Speaker 10-G", 7, 27, MACHINE_LAMP_RGB_G},
    {"249", "7-LP-29",  "Speaker 10-B", 7, 29, MACHINE_LAMP_RGB_B},
    {"250", "7-LP-31",  "Speaker 11-R", 7, 31, MACHINE_LAMP_RGB_R},
    {"251", "7-LP-30",  "Speaker 11-G", 7, 30, MACHINE_LAMP_RGB_G},
    {"252", "7-LP-32",  "Speaker 11-B", 7, 32, MACHINE_LAMP_RGB_B},
    {"253", "7-LP-34",  "Speaker 12-R", 7, 34, MACHINE_LAMP_RGB_R},
    {"254", "7-LP-33",  "Speaker 12-G", 7, 33, MACHINE_LAMP_RGB_G},
    {"255", "7-LP-35",  "Speaker 12-B", 7, 35, MACHINE_LAMP_RGB_B},
    {"256", "7-LP-37",  "Speaker 13-R", 7, 37, MACHINE_LAMP_RGB_R},
    {"257", "7-LP-36",  "Speaker 13-G", 7, 36, MACHINE_LAMP_RGB_G},
    {"258", "7-LP-38",  "Speaker 13-B", 7, 38, MACHINE_LAMP_RGB_B},
    {"259", "7-LP-40",  "Speaker 14-R", 7, 40, MACHINE_LAMP_RGB_R},
    {"260", "7-LP-39",  "Speaker 14-G", 7, 39, MACHINE_LAMP_RGB_G},
    {"261", "7-LP-41",  "Speaker 14-B", 7, 41, MACHINE_LAMP_RGB_B},
    {"262", "7-LP-43",  "Speaker 15-R", 7, 43, MACHINE_LAMP_RGB_R},
    {"263", "7-LP-42",  "Speaker 15-G", 7, 42, MACHINE_LAMP_RGB_G},
    {"264", "7-LP-44",  "Speaker 15-B", 7, 44, MACHINE_LAMP_RGB_B},
    {"265", "7-LP-46",  "Speaker 16-R", 7, 46, MACHINE_LAMP_RGB_R},
    {"266", "7-LP-45",  "Speaker 16-G", 7, 45, MACHINE_LAMP_RGB_G},
    {"267", "7-LP-47",  "Speaker 16-B", 7, 47, MACHINE_LAMP_RGB_B},
    {"268", "7-LP-49",  "Speaker 17-R", 7, 49, MACHINE_LAMP_RGB_R},
    {"269", "7-LP-48",  "Speaker 17-G", 7, 48, MACHINE_LAMP_RGB_G},
    {"270", "7-LP-50",  "Speaker 17-B", 7, 50, MACHINE_LAMP_RGB_B},
    {"271", "7-LP-52",  "Speaker 18-R", 7, 52, MACHINE_LAMP_RGB_R},
    {"272", "7-LP-51",  "Speaker 18-G", 7, 51, MACHINE_LAMP_RGB_G},
    {"273", "7-LP-53",  "Speaker 18-B", 7, 53, MACHINE_LAMP_RGB_B},
    {"274", "7-LP-55",  "Speaker 19-R", 7, 55, MACHINE_LAMP_RGB_R},
    {"275", "7-LP-54",  "Speaker 19-G", 7, 54, MACHINE_LAMP_RGB_G},
    {"276", "7-LP-56",  "Speaker 19-B", 7, 56, MACHINE_LAMP_RGB_B},
    {"277", "7-LP-58",  "Speaker 20-R", 7, 58, MACHINE_LAMP_RGB_R},
    {"278", "7-LP-57",  "Speaker 20-G", 7, 57, MACHINE_LAMP_RGB_G},
    {"279", "7-LP-59",  "Speaker 20-B", 7, 59, MACHINE_LAMP_RGB_B},
    {"280", "7-LP-61",  "Speaker 21-R", 7, 61, MACHINE_LAMP_RGB_R},
    {"281", "7-LP-60",  "Speaker 21-G", 7, 60, MACHINE_LAMP_RGB_G},
    {"282", "7-LP-62",  "Speaker 21-B", 7, 62, MACHINE_LAMP_RGB_B},
    {"283", "7-LP-64",  "Speaker 22-R", 7, 64, MACHINE_LAMP_RGB_R},
    {"284", "7-LP-63",  "Speaker 22-G", 7, 63, MACHINE_LAMP_RGB_G},
    {"285", "7-LP-65",  "Speaker 22-B", 7, 65, MACHINE_LAMP_RGB_B},
    {"286", "7-LP-67",  "Speaker 23-R", 7, 67, MACHINE_LAMP_RGB_R},
    {"287", "7-LP-66",  "Speaker 23-G", 7, 66, MACHINE_LAMP_RGB_G},
    {"288", "7-LP-68",  "Speaker 23-B", 7, 68, MACHINE_LAMP_RGB_B},
    {"400", "12-LP-1",  "Topper GI Red", 12, 1, MACHINE_LAMP_GI},
    {"401", "12-LP-2",  "Topper GI Green", 12, 2, MACHINE_LAMP_GI},
    {"402", "12-LP-3",  "Topper GI Blue", 12, 3, MACHINE_LAMP_GI},
    {"403", "12-LP-0",  "Topper GI White", 12, 0, MACHINE_LAMP_GI},
    {"404", "12-LP-0",  "Topper GI UV", 12, 0, MACHINE_LAMP_GI},
    {"1", "12-LP-16",  "Motor Enable", 12, 16, MACHINE_LAMP_MOTOR},
    {"2", "12-LP-17",  "Motor Control 1A", 12, 17, MACHINE_LAMP_MOTOR},
    {"3", "12-LP-18",  "Motor Control 2A", 12, 18, MACHINE_LAMP_MOTOR},
};

/* Manual 500-55Y6-01 head assembly: a 10 RPM cam motor, two end contacts.
 * Live service capture 2026-09-20: 9-DR-5 uses 0x40 long, level 86,
 * 7813 ms, then the game sends 0x4d after the requested contact closes.
 * The UP adjustment continues driving for 240 ms after contact. A 350 ms
 * contact dwell permits that overrun; 2650 ms transit approximates the
 * motor's three-second half-turn. Timing is a geometry estimate, not a
 * measured video calibration. DOWN (72) is the power-on detent. */
static const machine_motor_position_feedback_t uncanny_xmen_le_0_98_0_motor_positions[] = {
    {9, 5, 9, 2, {22, 21, 0, 0}, 0, 1, 350, 2650},
};

/* Head and mouth impact contacts are normally closed; service tests show
 * HIT when opened. Jaw open opto 69 remains host-owned. */
static const char *const uncanny_xmen_le_0_98_0_rest_closed[] = {"C24", "67", "70", NULL};

/* Exact queue allocation/insert/remove/worker proof: STARTUP_READINESS.md. */
static const machine_event_queue_profile_t uncanny_xmen_le_0_98_0_event_queue = {
    .queue_state_va = 0x6c7b30ULL,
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
static const machine_startup_profile_t uncanny_xmen_le_0_98_0_startup = {
    .game_sha256 = "82bb07db7db0174a83d922f418a554774e297b30f497bf8e5c0a6dc357571821",
    .initialization_entry_va = 0x193fd4ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x1a2b64ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x134808ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x134a40ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x481b9cULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x653778ULL,
    .node_state_va = 0x65385cULL,
    .boot_complete_va = 0x652b44ULL,
    .factory_bitmap_pointer_va = 0x659e68ULL,
    .bitmap_size = 4,
    .verified = 1,
};

const machine_profile_t uncanny_xmen_le_0_98_0_profile = {
    /* Local qualification build: right-return post is triggered by lane 5,
     * then released by game code. Keep the scope explicit until the matching
     * node firmware's CoilConfig mode bits have been independently verified. */
    .software_released_reflex_drivers = (const uint16_t[]){0x0807},
    .software_released_reflex_driver_count = 1,
    .timed_reflex_drivers = (const uint16_t[]){0x0906},
    .timed_reflex_driver_count = 1,
    .motor_position_feedback = uncanny_xmen_le_0_98_0_motor_positions,
    .motor_position_feedback_count = 1,
    .rest_closed_switch_ids = uncanny_xmen_le_0_98_0_rest_closed,
    .profile_id = "UNCANNY_XMEN_LE/0.98.0",
    .startup = &uncanny_xmen_le_0_98_0_startup,
    .event_queue = &uncanny_xmen_le_0_98_0_event_queue,
    .game_id = "UNCANNY_XMEN_LE",
    .game_version = "0.98.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "The Uncanny X-Men LE",
    .game_dir_name = "uncanny_xmen_le",
    /* The shared LE/Premium image broadcasts
     * machine_configuration_number=000000-Y7-000000000000 with a blank EEPROM
     * (Gadget run 2026-09-11 16:13, ic_server.log): the Venom U2/U3 shape,
     * where manual 500-55Y6-01 covers both models and the game itself sends
     * the Premium code. */
    .stern_model_code = "Y7",
    .stern_game_number = "500-55Y7-01",
    .machine_configuration_code = "Y7",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = uncanny_xmen_le_0_98_0_switches,
    .switch_count = sizeof(uncanny_xmen_le_0_98_0_switches) /
                    sizeof(uncanny_xmen_le_0_98_0_switches[0]),
    .drivers = uncanny_xmen_le_0_98_0_drivers,
    .driver_count = sizeof(uncanny_xmen_le_0_98_0_drivers) /
                    sizeof(uncanny_xmen_le_0_98_0_drivers[0]),
    .lamps = uncanny_xmen_le_0_98_0_lamps,
    .lamp_count = sizeof(uncanny_xmen_le_0_98_0_lamps) /
                  sizeof(uncanny_xmen_le_0_98_0_lamps[0]),
    .switch_anchors = &uncanny_xmen_le_0_98_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &uncanny_xmen_le_0_98_0_frame_timer,
    .radium_text = &uncanny_xmen_le_0_98_0_radium_text,
    .nodebus = &uncanny_xmen_le_0_98_0_nodebus,
    .patches = &uncanny_xmen_le_0_98_0_patch_profile,
    .eeprom_marker_repairs = uncanny_xmen_le_0_98_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(uncanny_xmen_le_0_98_0_eeprom_marker_repairs) /
                                  sizeof(uncanny_xmen_le_0_98_0_eeprom_marker_repairs[0]),
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
