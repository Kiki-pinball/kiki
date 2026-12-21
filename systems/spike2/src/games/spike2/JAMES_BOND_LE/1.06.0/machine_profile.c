/* patches.image_cache_prewarm: DERIVED 2026-11-05 (the marker that stood here);
 * see james_bond_le_1_06_0_local_ic_word_patches. Each Jaws LE 1.02.0 site (itself
 * mapped from Deadpool LE 1.16.0) maps through a full twin of its owning function
 * with a 17/17 instruction window. */

/* JAMES_BOND_LE/1.06.0 — Spike-2 new-family bring-up.
 *
 * Every runtime VA here is an RVA (image base 0x0; runtime adds game_base).
 * Every derivation reproduced a committed reference's values (Godzilla LE, Jaws
 * LE 1.02.0, Elvira LE 1.13.0, Deadpool LE 1.16.0, Stranger Things LE 1.13.0, as
 * named per field) as a positive control before it was trusted on this binary.
 *
 * First pass (static): switch read / translate anchors, factory-key BL sites,
 * SD-validation word patches, nodebus lpc_chip_vtable + node_status_ok_patch,
 * EEPROM guided-setup done-marker; frame_timer and populated_slots from runs.
 * 2026-11-05/06: inventory (board -> node reconciled against the service manual
 * and the game's slot descriptors), identity, radium_text, start_diag,
 * event_queue, proc_dispatch, switch-event hooks, nodebus version-walk anchors,
 * lighting application, local-IC patches and the jet pack motor block; every
 * TODO(PROPAGATE) marker is resolved. Runtime evidence (Guided Setup save and
 * restart, game start, service menus, offline release-readiness matrix) is
 * described with each field. */
#include "games/spike2/JAMES_BOND_LE/1.06.0/machine_profile.h"

#include <stdint.h>

/* switch_anchors: read_switch_state/translate_switch are unique full-body twins
 * of Godzilla 0x432880/0x43341c; switch_array_ptr is the movw+movt address
 * formed in both, switch_count_ptr the one formed in read_switch_state only,
 * channel_idle_base = array + 0x24, stride 0xa0 / entry 0x20 / state +0x18. */
static const machine_switch_anchors_t james_bond_le_1_06_0_switch_anchors = {
    .switch_array_ptr_va = 0x8275d0ULL,
    .switch_count_ptr_va = 0x89d738ULL,
    .channel_idle_base_va = 0x8275f4ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x30b728ULL,
    .translate_switch_va = 0x30c2c4ULL,
    .switch_ok_gate_va = 0,
    /* Switch-event observer hooks (2026-11-06), from Jaws LE 1.02.0's committed
     * set. Owners sub_30c1e4 / sub_30bf10 twin Jaws sub_572760 (interior windows
     * 3/3) / sub_57248c (96/96); control: the same searches land on Elvira LE
     * 1.13.0's 0x276f44 / 0x276c70 and reproduce its committed three values.
     * enqueue at owner +0x1ec holds strh ip,[r0,#0x16] (0xe1c0c1b6) and dispatch
     * at +0x11c holds strb r5,[r4,#0x18] (0xe5c45018), the same words as both
     * references. The schedule site +0x88 is a bl whose target 0x2fc1ec is the
     * twin of Jaws's 0x563334, beside this ELF's event-queue functions. */
    .switch_event_enqueue_va = 0x30c3d0ULL,
    .switch_event_dispatch_va = 0x30c02cULL,
    .switch_event_schedule_va = 0x30bf98ULL,
};

/* frame_timer: the guest's own timer_create request, captured live via
 * KIKI_ARM32_TIMER_TRACE (ground truth; not statically derivable). The ARM32
 * timer emulation refuses any SIGEV_THREAD whose callback/argument do not match. */
static const machine_frame_timer_profile_t james_bond_le_1_06_0_frame_timer = {
    .callback_va = 0x3663d8ULL,
    .callback_argument_va = 0x820bf8ULL,
    /* procDispatch: full-body twin (68/68) of Jaws LE 1.02.0 0x562e00 (control:
     * the same search lands on Elvira LE 1.13.0's committed 0x42d7f4). Its +0x18
     * forms the event-queue state 0x826df8 and its +0x1c this profile's
     * runtime-captured callback_argument 0x820bf8, as Jaws's forms 0x8adaf8 /
     * 0x874630. */
    .proc_dispatch_va = 0x2fbcb8ULL,
    .verified = 1,
};

/* Radium::Text Render: twincheck of Jaws LE 1.02.0 0x61b7c0 (control: Jaws ->
 * Stranger Things lands on ST's committed 0x534858). The 32-byte prologue below
 * (Jaws / ST's) is present at the twin; the vtable address point is the unique
 * cell holding render minus slot offset 0x9c (Jaws 0x7b25a0 + 0x9c; control: the
 * same search on ST gives its committed 0x7b8520). */
static const machine_radium_text_profile_t james_bond_le_1_06_0_radium_text = {
    .render_va = 0x5652a0ULL,
    .vtable_address_point_va = 0x7a1580ULL,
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
 *
 * Version-walk and status anchors (2026-11-05, reference Jaws LE 1.02.0's committed
 * values, control Elvira LE 1.13.0's):
 * node_send_counter_va 0x8b900c: the 32 x uint32 table cleared by sub_5a8c10, the
 * twin of Jaws sub_65e9a8 (control: Elvira sub_55dc58, giving its committed
 * 0x922a4c). As in both, the table is the function's +0x28 literal (0x8b8c8c) +
 * 0x380; Jaws's second base user sub_663134 twins 59/59 to sub_5ad39c, which forms
 * the same base 0x8b8c8c at the same +0xb8.
 * node_record_base_va 0x821e60, stride 0xe0: accessor sub_206544 is the 8/8 twin
 * of Jaws sub_5956b0 (control: Elvira sub_2b42f0, its committed 0x891070); all
 * eight words are equal apart from the base movw/movt and return base +
 * (slot * 7) << 5 with no active-record scan, so node_record_active_off stays 0.
 * firmware_list_head_va 0x8292fc: Jaws's three firmware-list consumers 0x4a8344 /
 * 0x4a85bc / 0x4a85f8 twin fully to 0x32274c / 0x3229c4 / 0x322a00 and form it at
 * the same +0x24, +0, +0 (control: they form Elvira's committed 0x88c820).
 * runtime_offsets_verified stays 0 (it only wakes the tech-alert reader, whose
 * anchors are not derived). */

/* populated_slots: probed node set (KIKI_LOG_NODEBUS census), confirmed by the
 * game's own slot descriptors at RVA 0x7f3184 (10 x 0x10; family registry
 * 0x7f3314, stride 20; tools/node_firmware/inspect_game_node_families.py): 0 CPU /
 * Bridge, 1 Cabinet (520-5319-XX pinnode), 4 QR Scanner (node4), 8 Lower
 * Playfield and 9 Playfield (520-6985-XX pinnode), and the optional 2 Cabinet
 * Lights, 7 "Backbox Speaker Lights (Opt)", 12 "Topper (Optional)" and 14 Topper
 * Lights (ws2812node). No descriptor names slot 10. A headless boot wrote LEDs
 * only on slots 1 / 4 / 8 / 9. The optional packages stay absent; the lamp
 * inventory records the slot-7 and slot-12 wires. Chip ids are compatible
 * emulated selections, not claims about fitted silicon. */
static const machine_nodebus_slot_t james_bond_le_1_06_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* factory_blocks: NOT APPLICABLE (resolved 2026-11-05; the marker that stood
 * here). King Kong's calibrated-mech factory read lives in ServoMotor /
 * *NodeBoardSettings classes; this ELF has no ServoMotor, NodeBoardSettings or
 * "Calibration needed" strings. Its mechanism is JetPackMotor (EncoderMotor
 * family), and a headless boot sent 0xf2 only to the QR node (slot 4), never to a
 * playfield node. */
/* lighting_applications: DERIVED (2026-11-05; the marker that stood here). The
 * decoded pinnode-LPC1112_101 1.33.0 application equals Deadpool LE 1.16.0's in
 * length (12288) and every byte except header offsets 4, 6, 8, 10, 12 and 15
 * (Jaws's / JP's relationship; the same holds for this root's LPC1112/201,
 * LPC1313, ws2812node, ws2812pinnode and coil4node images). Original
 * instructions pass the 1112 lighting probe (1,792 setters, 21,504 updates, 7,168
 * native-model records, six selection cases, lifecycle, asynchronous command,
 * timeout) and the 70 input probe (7,419 states, 0 differences); the Deadpool
 * control passes the same lighting run. Optional slot 7's WS application is not
 * admitted while that slot is absent. */
static const machine_nodebus_lighting_application_t james_bond_le_1_06_0_lighting[] = {
    {1, "3e9fd3b528532b6361dcdc64be1919fc718ec34e14a86ce7326c891deb4448f4"},
    {8, "3e9fd3b528532b6361dcdc64be1919fc718ec34e14a86ce7326c891deb4448f4"},
    {9, "3e9fd3b528532b6361dcdc64be1919fc718ec34e14a86ce7326c891deb4448f4"},
};
static const machine_nodebus_profile_t james_bond_le_1_06_0_nodebus = {
    .node_record_base_va = 0x821e60ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0,
    .node_send_counter_va = 0x8b900cULL,
    .node_status_ok_patch_va = 0x34bf98ULL,
    .firmware_list_head_va = 0x8292fcULL,
    .lpc_chip_vtable_va = 0x74a7acULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .lighting_applications = james_bond_le_1_06_0_lighting,
    .lighting_application_count = sizeof(james_bond_le_1_06_0_lighting) /
                                  sizeof(james_bond_le_1_06_0_lighting[0]),
    .populated_slots = james_bond_le_1_06_0_nodebus_slots,
    .populated_slot_count = sizeof(james_bond_le_1_06_0_nodebus_slots) /
                            sizeof(james_bond_le_1_06_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-key DRM bypass. query twin of Godzilla 0x2d7ab8 = 0x4dee58;
 * these are its BL callers with the live instruction word (bl_expected makes the
 * applier fail closed on any mismatch). Each is patched -> mov r0,#1. */
static const machine_bl_patch_t james_bond_le_1_06_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x337210ULL, 0xeb069f10u},
    {"factory_key_site_2", 0x3cac54ULL, 0xeb04507fu},
    {"factory_key_site_3", 0x4eb0d0ULL, 0xebffcf60u},
    {"factory_key_site_4", 0x519068ULL, 0xebff177au},
    {"factory_key_site_5", 0x51aa68ULL, 0xebff10fau},
};

/* SD game-validation bypass. The error-latch accessor was pinned by boot-gate
 * chunkfind + its `ldr r0,[r0,#imm]; bx lr` shape, with 2-3 independent callers
 * agreeing; repair-seq sits at latch+0x9f4 (a push entry) and the game-start
 * setter at latch+0x10c0 (a `mov r3,#1`), matching the Godzilla/Beatles offsets.
 * expected words are read live from this binary; the applier fail-closes. */
static const machine_word_patch_t james_bond_le_1_06_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x2ee070ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x2eea64ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x2eea68ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x2ef130ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Radium's shared NetInterlockSwitchOverlay can snapshot registration state
 * before conagent exists. Normal local-IC policy pins registration and
 * availability for the session, so suppress its arg-0 (not-registered) and
 * arg-1 (offline) notification arms; the explicit IC-offline runtime mode skips
 * these. Image-cache prewarm and its PNG-decoder companion as on Jaws LE
 * 1.02.0. Every Jaws committed site maps through a full unique twin of its owning
 * function: raiser 0x346128 (Jaws 0x3483a0, 42/42), idle reclaim 0x505e1c
 * (0x37cadc, 15/15), PreLoadSceneCache 0x509244 (0x37ff04, 293/293), LoadSceneCache
 * worker 0x506b9c (0x37d85c, 436/436), compute_huffman_codes 0x5c46e4 (0x67a47c,
 * 72/72). Each site sits at the Jaws offset, holds the same word, and its 17-word
 * window matches after masking (control: the same script reproduces all eight of
 * Deadpool LE 1.16.0's committed sites and words). Companion checked: mov r5,r0 at
 * huff +0xc, and both code-length literal loads resolve to one .bss cell, 0x8b9444.
 * Idle retention keeps Deadpool's measured 8960 ticks, unre-measured here. */
static const machine_word_patch_t james_bond_le_1_06_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification",   0x346188ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification",          0x346194ULL, 0x03a04080u, 0x03a04000u},
    {"image_cache_idle_retention",       0x505ef4ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x5099a4ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error",     0x5099a8ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker",  0x506be8ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf",   0x5c4778ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf",  0x5c47b0ULL, 0xe59f1140u, 0xe2851020u},
};

static const machine_patch_profile_t james_bond_le_1_06_0_patch_profile = {
    .factory_config_bl_sites = james_bond_le_1_06_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(james_bond_le_1_06_0_factory_config_bl_sites) /
                                    sizeof(james_bond_le_1_06_0_factory_config_bl_sites[0]),
    .runtime_word_patches = james_bond_le_1_06_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(james_bond_le_1_06_0_runtime_word_patches) /
                                sizeof(james_bond_le_1_06_0_runtime_word_patches[0]),
    .local_ic_word_patches = james_bond_le_1_06_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(james_bond_le_1_06_0_local_ic_word_patches) /
                                 sizeof(james_bond_le_1_06_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided-setup completion marker. The writer is a full-body twin of Godzilla's
 * (0x3ffcb4), so its slave 0x50 / offset 0x140 / {state,2,cksum16} shape carries
 * over verbatim. Repairs an existing incomplete marker only; a no-op on a virgin
 * 0xff EEPROM, so it never skips a genuinely-needed Guided Setup. */
static const machine_eeprom_marker_repair_t james_bond_le_1_06_0_eeprom_marker_repairs[] = {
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

/* Inventory. build_inventory.py's joins over the master device table 0x7f8128 (648
 * records) and the per-class object arrays below. Matrix group -> node is the armhf
 * default minus 1 on the playfield: g4->0, g5->1, g7->8, g8->9 (as D&D / Deadpool).
 * RECONCILED against the LE / Premium service manual 500-55V2-01 (driver p12, switch
 * p14-16, light p18-21) address for address with agreeing callouts, by script: 22/22
 * drivers, 90/90 switches, 129/129 lamps, 0 mismatches. Wire evidence agrees: a probe
 * boot (2026-11-05) wrote LEDs only on slots 1/4/8/9 (led_decode.log), never 10.
 *
 * Switch inventory — 92. Callout array 0x7f7044 (stride 0x28, 108 records). The 16
 * group-2 QR-reader status switches are not node-mapped and are held out. Two rows
 * have no manual row: 29 "DB5 Roof" (8-SW-4) and 31 "DB5 Roof Open Virtual"
 * (8-SW-39), firmware records kept as Godzilla / D&D keep their virtual switches.
 * sw_id_runtime = 1-based row among all class-1 master records (the Spike-2 rule). */
static const machine_switch_t james_bond_le_1_06_0_switches[] = {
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
    {"100", "1-SW-2", "Action Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"113", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"103", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"104", "1-SW-12", "Tournament Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"111", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"106", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"108", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"107", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"109", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"110", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"112", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"114", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"32", "8-SW-0", "Right Ramp Enter Opto", 8, 0, 46},
    {"33", "8-SW-1", "Side Ramp Enter Opto", 8, 1, 47},
    {"34", "8-SW-2", "Right Ramp Exit Opto", 8, 2, 48},
    {"35", "8-SW-3", "Side Ramp Target", 8, 3, 49},
    {"29", "8-SW-4", "DB5 Roof", 8, 4, 50},
    {"31", "8-SW-39", "DB5 Roof Open Virtual", 8, 39, 51},
    {"73", "8-SW-9", "Tank Hood Target", 8, 9, 52},
    {"25", "8-SW-10", "Left Eject", 8, 10, 53},
    {"45", "8-SW-11", "Left Lane", 8, 11, 54},
    {"27", "8-SW-13", "Left Spinner Opto", 8, 13, 55},
    {"23", "8-SW-14", "Up Left Flipper EOS", 8, 14, 56},
    {"74", "8-SW-15", "Tank Target", 8, 15, 57},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 58},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 59},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 60},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 61},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 62},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 63, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 64, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"13", "8-SW-27", "Up Left Flipper Button", 8, 27, 65, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_LEFT},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 66},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 67},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 68},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 69},
    {"15", "8-SW-32", "Trough 6", 8, 32, 70},
    {"16", "8-SW-33", "Trough 5", 8, 33, 71},
    {"17", "8-SW-34", "Trough 4", 8, 34, 72},
    {"18", "8-SW-35", "Trough 3", 8, 35, 73},
    {"19", "8-SW-36", "Trough 2", 8, 36, 74},
    {"20", "8-SW-37", "Trough 1", 8, 37, 75},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 76},
    {"61", "9-SW-0", "Center Lane Diverter EOS", 9, 0, 77},
    {"80", "9-SW-1", "Jetpack Home Opto", 9, 1, 78},
    {"81", "9-SW-2", "Jetpack Encoder Opto 1", 9, 2, 79},
    {"82", "9-SW-3", "Jetpack Encoder Opto 2", 9, 3, 80},
    {"77", "9-SW-4", "Back Ramp Opto", 9, 4, 81},
    {"42", "9-SW-5", "Center 3 Bank Drop Left Opto", 9, 5, 82},
    {"43", "9-SW-6", "Center 3 Bank Drop Center Opto", 9, 6, 83},
    {"44", "9-SW-7", "Center 3 Bank Drop Right Opto", 9, 7, 84},
    {"57", "9-SW-8", "Rocket VUK Opto", 9, 8, 85},
    {"58", "9-SW-9", "Rocket Lock 1 Opto", 9, 9, 86},
    {"59", "9-SW-10", "Rocket Lock 2 Opto", 9, 10, 87},
    {"60", "9-SW-11", "Rocket Lock 3 Opto", 9, 11, 88},
    {"55", "9-SW-12", "Rocket Opto 1", 9, 12, 89},
    {"56", "9-SW-13", "Rocket Opto 2", 9, 13, 90},
    {"46", "9-SW-14", "Center Lane", 9, 14, 91},
    {"38", "9-SW-15", "Left Orbit", 9, 15, 92},
    {"40", "9-SW-16", "Side Loop", 9, 16, 93},
    {"48", "9-SW-17", "Rocket Target 1", 9, 17, 94},
    {"49", "9-SW-18", "Rocket Target 2", 9, 18, 95},
    {"50", "9-SW-19", "Rocket Target 3", 9, 19, 96},
    {"51", "9-SW-20", "Rocket Target 4", 9, 20, 97},
    {"52", "9-SW-21", "Rocket Target 5", 9, 21, 98},
    {"53", "9-SW-22", "Rocket Target 6", 9, 22, 99},
    {"54", "9-SW-23", "Rocket Target 7", 9, 23, 100},
    {"30", "9-SW-24", "Right VUK Opto", 9, 24, 101},
    {"65", "9-SW-25", "Top Lane Left", 9, 25, 102},
    {"66", "9-SW-26", "Top Lane Center", 9, 26, 103},
    {"67", "9-SW-27", "Top Lane Right", 9, 27, 104},
    {"69", "9-SW-28", "Left Pop Bumper", 9, 28, 105},
    {"70", "9-SW-29", "Right Pop Bumper", 9, 29, 106},
    {"71", "9-SW-30", "Pop Bumper Exit", 9, 30, 107},
    {"39", "9-SW-31", "Right Orbit", 9, 31, 108},
};

/* Driver inventory — 22 + the jet pack motor block. Callout array 0x7f3aa0
 * (stride 0x38). */
static const machine_driver_t james_bond_le_1_06_0_drivers[] = {
    {"1", "8-DR-1",  "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4",  "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5",  "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0",  "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3",  "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2",  "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0",  "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6",  "Upper Left Flipper", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7",  "Right Return Up Post", 8, 7, MACHINE_DRIVER_COIL},
    {"11", "8-DR-8",  "Left Eject", 8, 8, MACHINE_DRIVER_COIL},
    {"12", "9-DR-7",  "Back Ramp Up Post", 9, 7, MACHINE_DRIVER_COIL},
    {"14", "9-DR-4",  "Center 3 Bank Drop Target", 9, 4, MACHINE_DRIVER_COIL},
    {"15", "9-DR-5",  "Center Lane Diverter", 9, 5, MACHINE_DRIVER_COIL},
    {"16", "9-DR-0",  "Jet Pack Magnet", 9, 0, MACHINE_DRIVER_MAGNET},
    {"17", "9-DR-8",  "Rocket VUK", 9, 8, MACHINE_DRIVER_COIL},
    {"19", "9-DR-1",  "Right VUK", 9, 1, MACHINE_DRIVER_COIL},
    {"21", "9-DR-3",  "Rocket Lock", 9, 3, MACHINE_DRIVER_COIL},
    {"23", "9-DR-2",  "Left/Right Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"26", "9-DR-6",  "Control Gate", 9, 6, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2",  "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3",  "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4",  "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
    /* JetPackMotor (EncoderMotor family) is node-9 motor-block selector 0. Its
     * Configures (KIKI_TRACE_MOTOR, 2026-11-06) name home 9-SW-1 (Jetpack Home
     * Opto 80) as 0x41 / 0xc1, encoder optos 9-SW-3 / 9-SW-2 (82 / 81), and the
     * H-bridge lines 9-LP-64 / 66 / 65 (c0 42 41, then c0 41 42 for the other
     * polarity): 89 15 51 00 41 00 00 43 42 00 c0 42 41 ... Boot runs three
     * Configure + Home rounds, then Go to encoder position 10 (89 09 55 00 0a
     * ...). The LP lines are therefore the board's own drive and stay id-less,
     * as on Elvira's House of Horrors LE 1.13.0 and Jaws LE 1.02.0; the motor
     * publishes through this row (dr_idx = selector 0, sharing 9-DR-0's index by
     * design; the runtime matches MOTOR rows by kind). Its id is the Motor
     * Reference's first callout, 1, in the motor ID space. */
    {"1", "9-MTR-0",  "Jet Pack Motor (Motor A)", 9, 0, MACHINE_DRIVER_MOTOR},
};

/* Lamp inventory — 516. Callout array 0x7f3f78 (stride 0x18, id @+0, master index
 * @+2, 517 records through 0x7f6fd8). build_inventory.py --class lamp auto-detects
 * this array (about 35 min on this image); the same base was found independently
 * from the manual's (callout, master index) pairs, and both give identical rows
 * apart from the three motor-block lines below. 129
 * Light / Motor Reference rows + BACKBOX GI (no callout) + Shooter Illum. 1 / 2
 * (Optional, 185 / 186, 1-LP-9 / 10; not in the manual) + 69 speaker legs on slot 7
 * + 315 group-9 topper RGB legs (105 px x RGB) on slot 12 (MACHINE_NODEBUS_TOPPER_LED_SLOT), as ST and Jaws.
 * Slot 12 is NOT in populated_slots: nothing drives the topper legs yet.
 * Likewise the 69 group-6 "Speaker n-R/G/B" legs (callouts 520-588) sit on slot 7,
 * the game's "Backbox Speaker Lights (Opt)" descriptor; that optional package is
 * absent, so they do not render until it is modelled.
 *
 * The manual's 3.5 Motor Reference rows (Motor A Enable / Control 1A / Control 2A
 * = 9-LP-64 / 65 / 66, callouts 1-3) are the jet pack motor block's own H-bridge
 * lines: the game's Configure names them (see the 9-MTR-0 driver row), so they
 * stay id-less MACHINE_LAMP_DIGITAL rows and the motor publishes through its
 * MACHINE_DRIVER_MOTOR row, as on Elvira's House of Horrors LE 1.13.0.
 *
 * Held out: group 2, QR SCANNER BACKLIGHT (4, 0), as in every installed profile.
 * Every row matches its master record's descriptor slot, channel and name
 * (families.json, 2026-11-05). */
static const machine_lamp_t james_bond_le_1_06_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-21",  "Left Outlane", 8, 21, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-22",  "Left Return Lane", 8, 22, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-23",  "Left Ball Save", 8, 23, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-29",  "Right Return Lane", 8, 29, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-30",  "Right Outlane", 8, 30, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-31",  "Right Ball Save", 8, 31, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-8",  "Shoot Again", 8, 8, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-16",  "Left Eject Arrow-R", 8, 16, MACHINE_LAMP_RGB_R},
    {"21", "8-LP-17",  "Left Eject Arrow-G", 8, 17, MACHINE_LAMP_RGB_G},
    {"22", "8-LP-18",  "Left Eject Arrow-B", 8, 18, MACHINE_LAMP_RGB_B},
    {"23", "8-LP-19",  "Mystery", 8, 19, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-20",  "Extra Ball", 8, 20, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-28",  "007 Logo", 8, 28, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-15",  "Diamonds Are Forever", 8, 15, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-14",  "Y.O.L.T.", 8, 14, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-13",  "Thunderball", 8, 13, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-12",  "Goldfinger", 8, 12, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-11",  "F.R.W.L.", 8, 11, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-10",  "Dr. No", 8, 10, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-9",  "H.M.S.S.", 8, 9, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-52",  "Right Ramp Arrow-R", 8, 52, MACHINE_LAMP_RGB_R},
    {"38", "8-LP-53",  "Right Ramp Arrow-G", 8, 53, MACHINE_LAMP_RGB_G},
    {"39", "8-LP-54",  "Right Ramp Arrow-B", 8, 54, MACHINE_LAMP_RGB_B},
    {"40", "8-LP-51",  "Mr. Henderson", 8, 51, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-47",  "Blofeld", 8, 47, MACHINE_LAMP_FEATURE},
    {"42", "8-LP-46",  "Largo", 8, 46, MACHINE_LAMP_FEATURE},
    {"43", "8-LP-42",  "Goldfinger-Right Ramp", 8, 42, MACHINE_LAMP_FEATURE},
    {"44", "8-LP-41",  "Rosa Klebb", 8, 41, MACHINE_LAMP_FEATURE},
    {"45", "8-LP-40",  "Dr. No-Right Ramp", 8, 40, MACHINE_LAMP_FEATURE},
    {"48", "8-LP-48",  "Right VUK Arrow-R", 8, 48, MACHINE_LAMP_RGB_R},
    {"49", "8-LP-49",  "Right VUK Arrow-G", 8, 49, MACHINE_LAMP_RGB_G},
    {"50", "8-LP-50",  "Right VUK Arrow-B", 8, 50, MACHINE_LAMP_RGB_B},
    {"51", "8-LP-43",  "Q Branch-R", 8, 43, MACHINE_LAMP_RGB_R},
    {"52", "8-LP-44",  "Q Branch-G", 8, 44, MACHINE_LAMP_RGB_G},
    {"53", "8-LP-45",  "Q Branch-B", 8, 45, MACHINE_LAMP_RGB_B},
    {"54", "8-LP-2",  "DB5 Under", 8, 2, MACHINE_LAMP_FEATURE},
    {"56", "8-LP-32",  "Ramp Target", 8, 32, MACHINE_LAMP_FEATURE},
    {"57", "8-LP-33",  "Knife Shoe", 8, 33, MACHINE_LAMP_FEATURE},
    {"58", "8-LP-34",  "Oddjob Hat", 8, 34, MACHINE_LAMP_FEATURE},
    {"59", "8-LP-35",  "Shark", 8, 35, MACHINE_LAMP_FEATURE},
    {"60", "8-LP-36",  "Bird One", 8, 36, MACHINE_LAMP_FEATURE},
    {"61", "8-LP-37",  "Bath-O-Sub", 8, 37, MACHINE_LAMP_FEATURE},
    {"62", "8-LP-38",  "Gun Barrel", 8, 38, MACHINE_LAMP_FEATURE},
    {"63", "8-LP-39",  "Tarantula", 8, 39, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-10",  "Left Orbit Arrow-R", 9, 10, MACHINE_LAMP_RGB_R},
    {"68", "9-LP-11",  "Left Orbit Arrow-G", 9, 11, MACHINE_LAMP_RGB_G},
    {"69", "9-LP-12",  "Left Orbit Arrow-B", 9, 12, MACHINE_LAMP_RGB_B},
    {"70", "9-LP-13",  "Left Orbit-T-Ball 1", 9, 13, MACHINE_LAMP_FEATURE},
    {"71", "9-LP-14",  "Left Orbit-T-Ball 2", 9, 14, MACHINE_LAMP_FEATURE},
    {"72", "9-LP-15",  "Left Orbit-T-Ball 3", 9, 15, MACHINE_LAMP_FEATURE},
    {"75", "8-LP-3",  "Left Lane Arrow-R", 8, 3, MACHINE_LAMP_RGB_R},
    {"76", "8-LP-4",  "Left Lane Arrow-G", 8, 4, MACHINE_LAMP_RGB_G},
    {"77", "8-LP-5",  "Left Lane Arrow-B", 8, 5, MACHINE_LAMP_RGB_B},
    {"80", "9-LP-40",  "Center 3 Bank Drop Left", 9, 40, MACHINE_LAMP_FEATURE},
    {"81", "9-LP-41",  "Center 3 Bank Drop Center", 9, 41, MACHINE_LAMP_FEATURE},
    {"82", "9-LP-42",  "Center 3 Bank Drop Right", 9, 42, MACHINE_LAMP_FEATURE},
    {"85", "9-LP-20",  "Rocket 1", 9, 20, MACHINE_LAMP_FEATURE},
    {"86", "9-LP-21",  "Rocket 2", 9, 21, MACHINE_LAMP_FEATURE},
    {"87", "9-LP-22",  "Rocket 3", 9, 22, MACHINE_LAMP_FEATURE},
    {"88", "9-LP-23",  "Rocket 4", 9, 23, MACHINE_LAMP_FEATURE},
    {"89", "9-LP-24",  "Rocket 5", 9, 24, MACHINE_LAMP_FEATURE},
    {"90", "9-LP-25",  "Rocket 6", 9, 25, MACHINE_LAMP_FEATURE},
    {"93", "9-LP-29",  "Center Lane Arrow-R", 9, 29, MACHINE_LAMP_RGB_R},
    {"94", "9-LP-30",  "Center Lane Arrow-G", 9, 30, MACHINE_LAMP_RGB_G},
    {"95", "9-LP-31",  "Center Lane Arrow-B", 9, 31, MACHINE_LAMP_RGB_B},
    {"96", "9-LP-32",  "Lock", 9, 32, MACHINE_LAMP_FEATURE},
    {"99", "8-LP-6",  "Tank Hood", 8, 6, MACHINE_LAMP_FEATURE},
    {"100", "8-LP-7",  "Tank", 8, 7, MACHINE_LAMP_FEATURE},
    {"101", "9-LP-33",  "Pop Exit", 9, 33, MACHINE_LAMP_FEATURE},
    {"105", "9-LP-53",  "Side Loop Arrow-R", 9, 53, MACHINE_LAMP_RGB_R},
    {"106", "9-LP-54",  "Side Loop Arrow-G", 9, 54, MACHINE_LAMP_RGB_G},
    {"107", "9-LP-55",  "Side Loop Arrow-B", 9, 55, MACHINE_LAMP_RGB_B},
    {"108", "9-LP-57",  "Tiffany Case", 9, 57, MACHINE_LAMP_FEATURE},
    {"109", "9-LP-56",  "Kissy", 9, 56, MACHINE_LAMP_FEATURE},
    {"110", "9-LP-60",  "Domino", 9, 60, MACHINE_LAMP_FEATURE},
    {"111", "9-LP-61",  "Pussy Galore", 9, 61, MACHINE_LAMP_FEATURE},
    {"112", "9-LP-62",  "Tatiana Romanova", 9, 62, MACHINE_LAMP_FEATURE},
    {"113", "9-LP-63",  "Honey Ryder", 9, 63, MACHINE_LAMP_FEATURE},
    {"116", "9-LP-37",  "Side Ramp Arrow-R", 9, 37, MACHINE_LAMP_RGB_R},
    {"117", "9-LP-38",  "Side Ramp Arrow-G", 9, 38, MACHINE_LAMP_RGB_G},
    {"118", "9-LP-39",  "Side Ramp Arrow-B", 9, 39, MACHINE_LAMP_RGB_B},
    {"119", "9-LP-28",  "Mr. Wint Mr. Kidd", 9, 28, MACHINE_LAMP_FEATURE},
    {"120", "9-LP-19",  "Mr. Osato", 9, 19, MACHINE_LAMP_FEATURE},
    {"121", "9-LP-18",  "Fiona Volpe", 9, 18, MACHINE_LAMP_FEATURE},
    {"122", "9-LP-9",  "Oddjob", 9, 9, MACHINE_LAMP_FEATURE},
    {"123", "9-LP-8",  "Grant", 9, 8, MACHINE_LAMP_FEATURE},
    {"124", "9-LP-17",  "Prof. Dent", 9, 17, MACHINE_LAMP_FEATURE},
    {"127", "8-LP-55",  "Right Orbit Arrow-R", 8, 55, MACHINE_LAMP_RGB_R},
    {"128", "8-LP-56",  "Right Orbit Arrow-G", 8, 56, MACHINE_LAMP_RGB_G},
    {"129", "8-LP-57",  "Right Orbit Arrow-B", 8, 57, MACHINE_LAMP_RGB_B},
    {"130", "8-LP-58",  "Right Orbit-1", 8, 58, MACHINE_LAMP_FEATURE},
    {"131", "8-LP-59",  "Right Orbit-2", 8, 59, MACHINE_LAMP_FEATURE},
    {"132", "8-LP-60",  "Right Orbit-3", 8, 60, MACHINE_LAMP_FEATURE},
    {"135", "9-LP-34",  "Top Lane-Left", 9, 34, MACHINE_LAMP_FEATURE},
    {"136", "9-LP-35",  "Top Lane-Center", 9, 35, MACHINE_LAMP_FEATURE},
    {"137", "9-LP-36",  "Top Lane-Right", 9, 36, MACHINE_LAMP_FEATURE},
    {"150", "1-LP-1",  "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"151", "8-LP-0",  "Lower GI", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1",  "Lower Mid GI", 8, 1, MACHINE_LAMP_GI},
    {"154", "9-LP-0",  "Upper Mid GI", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1",  "Upper GI", 9, 1, MACHINE_LAMP_GI},
    {"156", "9-LP-2",  "Backpanel GI", 9, 2, MACHINE_LAMP_GI},
    {"160", "8-LP-24",  "Left Sling Flash", 8, 24, MACHINE_LAMP_FLASHER},
    {"161", "8-LP-25",  "Right Sling Flash", 8, 25, MACHINE_LAMP_FLASHER},
    {"162", "8-LP-26",  "Underwater Flash 1", 8, 26, MACHINE_LAMP_FLASHER},
    {"163", "8-LP-27",  "Underwater Flash 2", 8, 27, MACHINE_LAMP_FLASHER},
    {"164", "8-LP-61",  "Right Ramp Flash", 8, 61, MACHINE_LAMP_FLASHER},
    {"166", "9-LP-16",  "DAF Spinner Flash", 9, 16, MACHINE_LAMP_FLASHER},
    {"167", "9-LP-26",  "Gantry Flash-Top", 9, 26, MACHINE_LAMP_FLASHER},
    {"168", "9-LP-43",  "Left Pop Bumper", 9, 43, MACHINE_LAMP_FEATURE},
    {"169", "9-LP-44",  "Right Pop Bumper", 9, 44, MACHINE_LAMP_FEATURE},
    {"170", "9-LP-27",  "Pop Flash", 9, 27, MACHINE_LAMP_FLASHER},
    {"173", "9-LP-45",  "Backpanel Flash", 9, 45, MACHINE_LAMP_FLASHER},
    {"174", "9-LP-46",  "Backpanel Flash 1", 9, 46, MACHINE_LAMP_FLASHER},
    {"175", "9-LP-47",  "Backpanel Flash 2", 9, 47, MACHINE_LAMP_FLASHER},
    {"176", "9-LP-48",  "Backpanel Flash 3", 9, 48, MACHINE_LAMP_FLASHER},
    {"177", "9-LP-49",  "Backpanel Flash 4", 9, 49, MACHINE_LAMP_FLASHER},
    {"178", "9-LP-50",  "Backpanel Flash 5", 9, 50, MACHINE_LAMP_FLASHER},
    {"179", "9-LP-51",  "Backpanel Flash 6", 9, 51, MACHINE_LAMP_FLASHER},
    {"180", "9-LP-52",  "Backpanel Flash 7", 9, 52, MACHINE_LAMP_FLASHER},
    {"185", "1-LP-9",  "Shooter Illum. 1 (Optional)", 1, 9, MACHINE_LAMP_FEATURE},
    {"186", "1-LP-10",  "Shooter Illum. 2 (Optional)", 1, 10, MACHINE_LAMP_FEATURE},
    {"200", "12-LP-1",  "Topper 1-R", 12, 1, MACHINE_LAMP_RGB_R},
    {"201", "12-LP-0",  "Topper 1-G", 12, 0, MACHINE_LAMP_RGB_G},
    {"202", "12-LP-2",  "Topper 1-B", 12, 2, MACHINE_LAMP_RGB_B},
    {"203", "12-LP-4",  "Topper 2-R", 12, 4, MACHINE_LAMP_RGB_R},
    {"204", "12-LP-3",  "Topper 2-G", 12, 3, MACHINE_LAMP_RGB_G},
    {"205", "12-LP-5",  "Topper 2-B", 12, 5, MACHINE_LAMP_RGB_B},
    {"206", "12-LP-7",  "Topper 3-R", 12, 7, MACHINE_LAMP_RGB_R},
    {"207", "12-LP-6",  "Topper 3-G", 12, 6, MACHINE_LAMP_RGB_G},
    {"208", "12-LP-8",  "Topper 3-B", 12, 8, MACHINE_LAMP_RGB_B},
    {"209", "12-LP-10",  "Topper 4-R", 12, 10, MACHINE_LAMP_RGB_R},
    {"210", "12-LP-9",  "Topper 4-G", 12, 9, MACHINE_LAMP_RGB_G},
    {"211", "12-LP-11",  "Topper 4-B", 12, 11, MACHINE_LAMP_RGB_B},
    {"212", "12-LP-13",  "Topper 5-R", 12, 13, MACHINE_LAMP_RGB_R},
    {"213", "12-LP-12",  "Topper 5-G", 12, 12, MACHINE_LAMP_RGB_G},
    {"214", "12-LP-14",  "Topper 5-B", 12, 14, MACHINE_LAMP_RGB_B},
    {"215", "12-LP-16",  "Topper 6-R", 12, 16, MACHINE_LAMP_RGB_R},
    {"216", "12-LP-15",  "Topper 6-G", 12, 15, MACHINE_LAMP_RGB_G},
    {"217", "12-LP-17",  "Topper 6-B", 12, 17, MACHINE_LAMP_RGB_B},
    {"218", "12-LP-19",  "Topper 7-R", 12, 19, MACHINE_LAMP_RGB_R},
    {"219", "12-LP-18",  "Topper 7-G", 12, 18, MACHINE_LAMP_RGB_G},
    {"220", "12-LP-20",  "Topper 7-B", 12, 20, MACHINE_LAMP_RGB_B},
    {"221", "12-LP-22",  "Topper 8-R", 12, 22, MACHINE_LAMP_RGB_R},
    {"222", "12-LP-21",  "Topper 8-G", 12, 21, MACHINE_LAMP_RGB_G},
    {"223", "12-LP-23",  "Topper 8-B", 12, 23, MACHINE_LAMP_RGB_B},
    {"224", "12-LP-25",  "Topper 9-R", 12, 25, MACHINE_LAMP_RGB_R},
    {"225", "12-LP-24",  "Topper 9-G", 12, 24, MACHINE_LAMP_RGB_G},
    {"226", "12-LP-26",  "Topper 9-B", 12, 26, MACHINE_LAMP_RGB_B},
    {"227", "12-LP-28",  "Topper 10-R", 12, 28, MACHINE_LAMP_RGB_R},
    {"228", "12-LP-27",  "Topper 10-G", 12, 27, MACHINE_LAMP_RGB_G},
    {"229", "12-LP-29",  "Topper 10-B", 12, 29, MACHINE_LAMP_RGB_B},
    {"230", "12-LP-31",  "Topper 11-R", 12, 31, MACHINE_LAMP_RGB_R},
    {"231", "12-LP-30",  "Topper 11-G", 12, 30, MACHINE_LAMP_RGB_G},
    {"232", "12-LP-32",  "Topper 11-B", 12, 32, MACHINE_LAMP_RGB_B},
    {"233", "12-LP-34",  "Topper 12-R", 12, 34, MACHINE_LAMP_RGB_R},
    {"234", "12-LP-33",  "Topper 12-G", 12, 33, MACHINE_LAMP_RGB_G},
    {"235", "12-LP-35",  "Topper 12-B", 12, 35, MACHINE_LAMP_RGB_B},
    {"236", "12-LP-37",  "Topper 13-R", 12, 37, MACHINE_LAMP_RGB_R},
    {"237", "12-LP-36",  "Topper 13-G", 12, 36, MACHINE_LAMP_RGB_G},
    {"238", "12-LP-38",  "Topper 13-B", 12, 38, MACHINE_LAMP_RGB_B},
    {"239", "12-LP-40",  "Topper 14-R", 12, 40, MACHINE_LAMP_RGB_R},
    {"240", "12-LP-39",  "Topper 14-G", 12, 39, MACHINE_LAMP_RGB_G},
    {"241", "12-LP-41",  "Topper 14-B", 12, 41, MACHINE_LAMP_RGB_B},
    {"242", "12-LP-43",  "Topper 15-R", 12, 43, MACHINE_LAMP_RGB_R},
    {"243", "12-LP-42",  "Topper 15-G", 12, 42, MACHINE_LAMP_RGB_G},
    {"244", "12-LP-44",  "Topper 15-B", 12, 44, MACHINE_LAMP_RGB_B},
    {"245", "12-LP-46",  "Topper 16-R", 12, 46, MACHINE_LAMP_RGB_R},
    {"246", "12-LP-45",  "Topper 16-G", 12, 45, MACHINE_LAMP_RGB_G},
    {"247", "12-LP-47",  "Topper 16-B", 12, 47, MACHINE_LAMP_RGB_B},
    {"248", "12-LP-49",  "Topper 17-R", 12, 49, MACHINE_LAMP_RGB_R},
    {"249", "12-LP-48",  "Topper 17-G", 12, 48, MACHINE_LAMP_RGB_G},
    {"250", "12-LP-50",  "Topper 17-B", 12, 50, MACHINE_LAMP_RGB_B},
    {"251", "12-LP-52",  "Topper 18-R", 12, 52, MACHINE_LAMP_RGB_R},
    {"252", "12-LP-51",  "Topper 18-G", 12, 51, MACHINE_LAMP_RGB_G},
    {"253", "12-LP-53",  "Topper 18-B", 12, 53, MACHINE_LAMP_RGB_B},
    {"254", "12-LP-55",  "Topper 19-R", 12, 55, MACHINE_LAMP_RGB_R},
    {"255", "12-LP-54",  "Topper 19-G", 12, 54, MACHINE_LAMP_RGB_G},
    {"256", "12-LP-56",  "Topper 19-B", 12, 56, MACHINE_LAMP_RGB_B},
    {"257", "12-LP-58",  "Topper 20-R", 12, 58, MACHINE_LAMP_RGB_R},
    {"258", "12-LP-57",  "Topper 20-G", 12, 57, MACHINE_LAMP_RGB_G},
    {"259", "12-LP-59",  "Topper 20-B", 12, 59, MACHINE_LAMP_RGB_B},
    {"260", "12-LP-61",  "Topper 21-R", 12, 61, MACHINE_LAMP_RGB_R},
    {"261", "12-LP-60",  "Topper 21-G", 12, 60, MACHINE_LAMP_RGB_G},
    {"262", "12-LP-62",  "Topper 21-B", 12, 62, MACHINE_LAMP_RGB_B},
    {"263", "12-LP-64",  "Topper 22-R", 12, 64, MACHINE_LAMP_RGB_R},
    {"264", "12-LP-63",  "Topper 22-G", 12, 63, MACHINE_LAMP_RGB_G},
    {"265", "12-LP-65",  "Topper 22-B", 12, 65, MACHINE_LAMP_RGB_B},
    {"266", "12-LP-67",  "Topper 23-R", 12, 67, MACHINE_LAMP_RGB_R},
    {"267", "12-LP-66",  "Topper 23-G", 12, 66, MACHINE_LAMP_RGB_G},
    {"268", "12-LP-68",  "Topper 23-B", 12, 68, MACHINE_LAMP_RGB_B},
    {"269", "12-LP-70",  "Topper 24-R", 12, 70, MACHINE_LAMP_RGB_R},
    {"270", "12-LP-69",  "Topper 24-G", 12, 69, MACHINE_LAMP_RGB_G},
    {"271", "12-LP-71",  "Topper 24-B", 12, 71, MACHINE_LAMP_RGB_B},
    {"272", "12-LP-73",  "Topper 25-R", 12, 73, MACHINE_LAMP_RGB_R},
    {"273", "12-LP-72",  "Topper 25-G", 12, 72, MACHINE_LAMP_RGB_G},
    {"274", "12-LP-74",  "Topper 25-B", 12, 74, MACHINE_LAMP_RGB_B},
    {"275", "12-LP-76",  "Topper 26-R", 12, 76, MACHINE_LAMP_RGB_R},
    {"276", "12-LP-75",  "Topper 26-G", 12, 75, MACHINE_LAMP_RGB_G},
    {"277", "12-LP-77",  "Topper 26-B", 12, 77, MACHINE_LAMP_RGB_B},
    {"278", "12-LP-79",  "Topper 27-R", 12, 79, MACHINE_LAMP_RGB_R},
    {"279", "12-LP-78",  "Topper 27-G", 12, 78, MACHINE_LAMP_RGB_G},
    {"280", "12-LP-80",  "Topper 27-B", 12, 80, MACHINE_LAMP_RGB_B},
    {"281", "12-LP-82",  "Topper 28-R", 12, 82, MACHINE_LAMP_RGB_R},
    {"282", "12-LP-81",  "Topper 28-G", 12, 81, MACHINE_LAMP_RGB_G},
    {"283", "12-LP-83",  "Topper 28-B", 12, 83, MACHINE_LAMP_RGB_B},
    {"284", "12-LP-85",  "Topper 29-R", 12, 85, MACHINE_LAMP_RGB_R},
    {"285", "12-LP-84",  "Topper 29-G", 12, 84, MACHINE_LAMP_RGB_G},
    {"286", "12-LP-86",  "Topper 29-B", 12, 86, MACHINE_LAMP_RGB_B},
    {"287", "12-LP-88",  "Topper 30-R", 12, 88, MACHINE_LAMP_RGB_R},
    {"288", "12-LP-87",  "Topper 30-G", 12, 87, MACHINE_LAMP_RGB_G},
    {"289", "12-LP-89",  "Topper 30-B", 12, 89, MACHINE_LAMP_RGB_B},
    {"290", "12-LP-91",  "Topper 31-R", 12, 91, MACHINE_LAMP_RGB_R},
    {"291", "12-LP-90",  "Topper 31-G", 12, 90, MACHINE_LAMP_RGB_G},
    {"292", "12-LP-92",  "Topper 31-B", 12, 92, MACHINE_LAMP_RGB_B},
    {"293", "12-LP-94",  "Topper 32-R", 12, 94, MACHINE_LAMP_RGB_R},
    {"294", "12-LP-93",  "Topper 32-G", 12, 93, MACHINE_LAMP_RGB_G},
    {"295", "12-LP-95",  "Topper 32-B", 12, 95, MACHINE_LAMP_RGB_B},
    {"296", "12-LP-97",  "Topper 33-R", 12, 97, MACHINE_LAMP_RGB_R},
    {"297", "12-LP-96",  "Topper 33-G", 12, 96, MACHINE_LAMP_RGB_G},
    {"298", "12-LP-98",  "Topper 33-B", 12, 98, MACHINE_LAMP_RGB_B},
    {"299", "12-LP-100",  "Topper 34-R", 12, 100, MACHINE_LAMP_RGB_R},
    {"300", "12-LP-99",  "Topper 34-G", 12, 99, MACHINE_LAMP_RGB_G},
    {"301", "12-LP-101",  "Topper 34-B", 12, 101, MACHINE_LAMP_RGB_B},
    {"302", "12-LP-103",  "Topper 35-R", 12, 103, MACHINE_LAMP_RGB_R},
    {"303", "12-LP-102",  "Topper 35-G", 12, 102, MACHINE_LAMP_RGB_G},
    {"304", "12-LP-104",  "Topper 35-B", 12, 104, MACHINE_LAMP_RGB_B},
    {"305", "12-LP-106",  "Topper 36-R", 12, 106, MACHINE_LAMP_RGB_R},
    {"306", "12-LP-105",  "Topper 36-G", 12, 105, MACHINE_LAMP_RGB_G},
    {"307", "12-LP-107",  "Topper 36-B", 12, 107, MACHINE_LAMP_RGB_B},
    {"308", "12-LP-109",  "Topper 37-R", 12, 109, MACHINE_LAMP_RGB_R},
    {"309", "12-LP-108",  "Topper 37-G", 12, 108, MACHINE_LAMP_RGB_G},
    {"310", "12-LP-110",  "Topper 37-B", 12, 110, MACHINE_LAMP_RGB_B},
    {"311", "12-LP-112",  "Topper 38-R", 12, 112, MACHINE_LAMP_RGB_R},
    {"312", "12-LP-111",  "Topper 38-G", 12, 111, MACHINE_LAMP_RGB_G},
    {"313", "12-LP-113",  "Topper 38-B", 12, 113, MACHINE_LAMP_RGB_B},
    {"314", "12-LP-115",  "Topper 39-R", 12, 115, MACHINE_LAMP_RGB_R},
    {"315", "12-LP-114",  "Topper 39-G", 12, 114, MACHINE_LAMP_RGB_G},
    {"316", "12-LP-116",  "Topper 39-B", 12, 116, MACHINE_LAMP_RGB_B},
    {"317", "12-LP-118",  "Topper 40-R", 12, 118, MACHINE_LAMP_RGB_R},
    {"318", "12-LP-117",  "Topper 40-G", 12, 117, MACHINE_LAMP_RGB_G},
    {"319", "12-LP-119",  "Topper 40-B", 12, 119, MACHINE_LAMP_RGB_B},
    {"320", "12-LP-121",  "Topper 41-R", 12, 121, MACHINE_LAMP_RGB_R},
    {"321", "12-LP-120",  "Topper 41-G", 12, 120, MACHINE_LAMP_RGB_G},
    {"322", "12-LP-122",  "Topper 41-B", 12, 122, MACHINE_LAMP_RGB_B},
    {"323", "12-LP-124",  "Topper 42-R", 12, 124, MACHINE_LAMP_RGB_R},
    {"324", "12-LP-123",  "Topper 42-G", 12, 123, MACHINE_LAMP_RGB_G},
    {"325", "12-LP-125",  "Topper 42-B", 12, 125, MACHINE_LAMP_RGB_B},
    {"326", "12-LP-127",  "Topper 43-R", 12, 127, MACHINE_LAMP_RGB_R},
    {"327", "12-LP-126",  "Topper 43-G", 12, 126, MACHINE_LAMP_RGB_G},
    {"328", "12-LP-128",  "Topper 43-B", 12, 128, MACHINE_LAMP_RGB_B},
    {"329", "12-LP-130",  "Topper 44-R", 12, 130, MACHINE_LAMP_RGB_R},
    {"330", "12-LP-129",  "Topper 44-G", 12, 129, MACHINE_LAMP_RGB_G},
    {"331", "12-LP-131",  "Topper 44-B", 12, 131, MACHINE_LAMP_RGB_B},
    {"332", "12-LP-133",  "Topper 45-R", 12, 133, MACHINE_LAMP_RGB_R},
    {"333", "12-LP-132",  "Topper 45-G", 12, 132, MACHINE_LAMP_RGB_G},
    {"334", "12-LP-134",  "Topper 45-B", 12, 134, MACHINE_LAMP_RGB_B},
    {"335", "12-LP-136",  "Topper 46-R", 12, 136, MACHINE_LAMP_RGB_R},
    {"336", "12-LP-135",  "Topper 46-G", 12, 135, MACHINE_LAMP_RGB_G},
    {"337", "12-LP-137",  "Topper 46-B", 12, 137, MACHINE_LAMP_RGB_B},
    {"338", "12-LP-139",  "Topper 47-R", 12, 139, MACHINE_LAMP_RGB_R},
    {"339", "12-LP-138",  "Topper 47-G", 12, 138, MACHINE_LAMP_RGB_G},
    {"340", "12-LP-140",  "Topper 47-B", 12, 140, MACHINE_LAMP_RGB_B},
    {"341", "12-LP-142",  "Topper 48-R", 12, 142, MACHINE_LAMP_RGB_R},
    {"342", "12-LP-141",  "Topper 48-G", 12, 141, MACHINE_LAMP_RGB_G},
    {"343", "12-LP-143",  "Topper 48-B", 12, 143, MACHINE_LAMP_RGB_B},
    {"344", "12-LP-145",  "Topper 49-R", 12, 145, MACHINE_LAMP_RGB_R},
    {"345", "12-LP-144",  "Topper 49-G", 12, 144, MACHINE_LAMP_RGB_G},
    {"346", "12-LP-146",  "Topper 49-B", 12, 146, MACHINE_LAMP_RGB_B},
    {"347", "12-LP-148",  "Topper 50-R", 12, 148, MACHINE_LAMP_RGB_R},
    {"348", "12-LP-147",  "Topper 50-G", 12, 147, MACHINE_LAMP_RGB_G},
    {"349", "12-LP-149",  "Topper 50-B", 12, 149, MACHINE_LAMP_RGB_B},
    {"350", "12-LP-151",  "Topper 51-R", 12, 151, MACHINE_LAMP_RGB_R},
    {"351", "12-LP-150",  "Topper 51-G", 12, 150, MACHINE_LAMP_RGB_G},
    {"352", "12-LP-152",  "Topper 51-B", 12, 152, MACHINE_LAMP_RGB_B},
    {"353", "12-LP-154",  "Topper 52-R", 12, 154, MACHINE_LAMP_RGB_R},
    {"354", "12-LP-153",  "Topper 52-G", 12, 153, MACHINE_LAMP_RGB_G},
    {"355", "12-LP-155",  "Topper 52-B", 12, 155, MACHINE_LAMP_RGB_B},
    {"356", "12-LP-157",  "Topper 53-R", 12, 157, MACHINE_LAMP_RGB_R},
    {"357", "12-LP-156",  "Topper 53-G", 12, 156, MACHINE_LAMP_RGB_G},
    {"358", "12-LP-158",  "Topper 53-B", 12, 158, MACHINE_LAMP_RGB_B},
    {"359", "12-LP-160",  "Topper 54-R", 12, 160, MACHINE_LAMP_RGB_R},
    {"360", "12-LP-159",  "Topper 54-G", 12, 159, MACHINE_LAMP_RGB_G},
    {"361", "12-LP-161",  "Topper 54-B", 12, 161, MACHINE_LAMP_RGB_B},
    {"362", "12-LP-163",  "Topper 55-R", 12, 163, MACHINE_LAMP_RGB_R},
    {"363", "12-LP-162",  "Topper 55-G", 12, 162, MACHINE_LAMP_RGB_G},
    {"364", "12-LP-164",  "Topper 55-B", 12, 164, MACHINE_LAMP_RGB_B},
    {"365", "12-LP-166",  "Topper 56-R", 12, 166, MACHINE_LAMP_RGB_R},
    {"366", "12-LP-165",  "Topper 56-G", 12, 165, MACHINE_LAMP_RGB_G},
    {"367", "12-LP-167",  "Topper 56-B", 12, 167, MACHINE_LAMP_RGB_B},
    {"368", "12-LP-169",  "Topper 57-R", 12, 169, MACHINE_LAMP_RGB_R},
    {"369", "12-LP-168",  "Topper 57-G", 12, 168, MACHINE_LAMP_RGB_G},
    {"370", "12-LP-170",  "Topper 57-B", 12, 170, MACHINE_LAMP_RGB_B},
    {"371", "12-LP-172",  "Topper 58-R", 12, 172, MACHINE_LAMP_RGB_R},
    {"372", "12-LP-171",  "Topper 58-G", 12, 171, MACHINE_LAMP_RGB_G},
    {"373", "12-LP-173",  "Topper 58-B", 12, 173, MACHINE_LAMP_RGB_B},
    {"374", "12-LP-175",  "Topper 59-R", 12, 175, MACHINE_LAMP_RGB_R},
    {"375", "12-LP-174",  "Topper 59-G", 12, 174, MACHINE_LAMP_RGB_G},
    {"376", "12-LP-176",  "Topper 59-B", 12, 176, MACHINE_LAMP_RGB_B},
    {"377", "12-LP-178",  "Topper 60-R", 12, 178, MACHINE_LAMP_RGB_R},
    {"378", "12-LP-177",  "Topper 60-G", 12, 177, MACHINE_LAMP_RGB_G},
    {"379", "12-LP-179",  "Topper 60-B", 12, 179, MACHINE_LAMP_RGB_B},
    {"380", "12-LP-181",  "Topper 61-R", 12, 181, MACHINE_LAMP_RGB_R},
    {"381", "12-LP-180",  "Topper 61-G", 12, 180, MACHINE_LAMP_RGB_G},
    {"382", "12-LP-182",  "Topper 61-B", 12, 182, MACHINE_LAMP_RGB_B},
    {"383", "12-LP-184",  "Topper 62-R", 12, 184, MACHINE_LAMP_RGB_R},
    {"384", "12-LP-183",  "Topper 62-G", 12, 183, MACHINE_LAMP_RGB_G},
    {"385", "12-LP-185",  "Topper 62-B", 12, 185, MACHINE_LAMP_RGB_B},
    {"386", "12-LP-187",  "Topper 63-R", 12, 187, MACHINE_LAMP_RGB_R},
    {"387", "12-LP-186",  "Topper 63-G", 12, 186, MACHINE_LAMP_RGB_G},
    {"388", "12-LP-188",  "Topper 63-B", 12, 188, MACHINE_LAMP_RGB_B},
    {"389", "12-LP-190",  "Topper 64-R", 12, 190, MACHINE_LAMP_RGB_R},
    {"390", "12-LP-189",  "Topper 64-G", 12, 189, MACHINE_LAMP_RGB_G},
    {"391", "12-LP-191",  "Topper 64-B", 12, 191, MACHINE_LAMP_RGB_B},
    {"392", "12-LP-193",  "Topper 65-R", 12, 193, MACHINE_LAMP_RGB_R},
    {"393", "12-LP-192",  "Topper 65-G", 12, 192, MACHINE_LAMP_RGB_G},
    {"394", "12-LP-194",  "Topper 65-B", 12, 194, MACHINE_LAMP_RGB_B},
    {"395", "12-LP-196",  "Topper 66-R", 12, 196, MACHINE_LAMP_RGB_R},
    {"396", "12-LP-195",  "Topper 66-G", 12, 195, MACHINE_LAMP_RGB_G},
    {"397", "12-LP-197",  "Topper 66-B", 12, 197, MACHINE_LAMP_RGB_B},
    {"398", "12-LP-199",  "Topper 67-R", 12, 199, MACHINE_LAMP_RGB_R},
    {"399", "12-LP-198",  "Topper 67-G", 12, 198, MACHINE_LAMP_RGB_G},
    {"400", "12-LP-200",  "Topper 67-B", 12, 200, MACHINE_LAMP_RGB_B},
    {"401", "12-LP-202",  "Topper 68-R", 12, 202, MACHINE_LAMP_RGB_R},
    {"402", "12-LP-201",  "Topper 68-G", 12, 201, MACHINE_LAMP_RGB_G},
    {"403", "12-LP-203",  "Topper 68-B", 12, 203, MACHINE_LAMP_RGB_B},
    {"404", "12-LP-205",  "Topper 69-R", 12, 205, MACHINE_LAMP_RGB_R},
    {"405", "12-LP-204",  "Topper 69-G", 12, 204, MACHINE_LAMP_RGB_G},
    {"406", "12-LP-206",  "Topper 69-B", 12, 206, MACHINE_LAMP_RGB_B},
    {"407", "12-LP-208",  "Topper 70-R", 12, 208, MACHINE_LAMP_RGB_R},
    {"408", "12-LP-207",  "Topper 70-G", 12, 207, MACHINE_LAMP_RGB_G},
    {"409", "12-LP-209",  "Topper 70-B", 12, 209, MACHINE_LAMP_RGB_B},
    {"410", "12-LP-211",  "Topper 71-R", 12, 211, MACHINE_LAMP_RGB_R},
    {"411", "12-LP-210",  "Topper 71-G", 12, 210, MACHINE_LAMP_RGB_G},
    {"412", "12-LP-212",  "Topper 71-B", 12, 212, MACHINE_LAMP_RGB_B},
    {"413", "12-LP-214",  "Topper 72-R", 12, 214, MACHINE_LAMP_RGB_R},
    {"414", "12-LP-213",  "Topper 72-G", 12, 213, MACHINE_LAMP_RGB_G},
    {"415", "12-LP-215",  "Topper 72-B", 12, 215, MACHINE_LAMP_RGB_B},
    {"416", "12-LP-217",  "Topper 73-R", 12, 217, MACHINE_LAMP_RGB_R},
    {"417", "12-LP-216",  "Topper 73-G", 12, 216, MACHINE_LAMP_RGB_G},
    {"418", "12-LP-218",  "Topper 73-B", 12, 218, MACHINE_LAMP_RGB_B},
    {"419", "12-LP-220",  "Topper 74-R", 12, 220, MACHINE_LAMP_RGB_R},
    {"420", "12-LP-219",  "Topper 74-G", 12, 219, MACHINE_LAMP_RGB_G},
    {"421", "12-LP-221",  "Topper 74-B", 12, 221, MACHINE_LAMP_RGB_B},
    {"422", "12-LP-223",  "Topper 75-R", 12, 223, MACHINE_LAMP_RGB_R},
    {"423", "12-LP-222",  "Topper 75-G", 12, 222, MACHINE_LAMP_RGB_G},
    {"424", "12-LP-224",  "Topper 75-B", 12, 224, MACHINE_LAMP_RGB_B},
    {"425", "12-LP-226",  "Topper 76-R", 12, 226, MACHINE_LAMP_RGB_R},
    {"426", "12-LP-225",  "Topper 76-G", 12, 225, MACHINE_LAMP_RGB_G},
    {"427", "12-LP-227",  "Topper 76-B", 12, 227, MACHINE_LAMP_RGB_B},
    {"428", "12-LP-229",  "Topper 77-R", 12, 229, MACHINE_LAMP_RGB_R},
    {"429", "12-LP-228",  "Topper 77-G", 12, 228, MACHINE_LAMP_RGB_G},
    {"430", "12-LP-230",  "Topper 77-B", 12, 230, MACHINE_LAMP_RGB_B},
    {"431", "12-LP-232",  "Topper 78-R", 12, 232, MACHINE_LAMP_RGB_R},
    {"432", "12-LP-231",  "Topper 78-G", 12, 231, MACHINE_LAMP_RGB_G},
    {"433", "12-LP-233",  "Topper 78-B", 12, 233, MACHINE_LAMP_RGB_B},
    {"434", "12-LP-235",  "Topper 79-R", 12, 235, MACHINE_LAMP_RGB_R},
    {"435", "12-LP-234",  "Topper 79-G", 12, 234, MACHINE_LAMP_RGB_G},
    {"436", "12-LP-236",  "Topper 79-B", 12, 236, MACHINE_LAMP_RGB_B},
    {"437", "12-LP-238",  "Topper 80-R", 12, 238, MACHINE_LAMP_RGB_R},
    {"438", "12-LP-237",  "Topper 80-G", 12, 237, MACHINE_LAMP_RGB_G},
    {"439", "12-LP-239",  "Topper 80-B", 12, 239, MACHINE_LAMP_RGB_B},
    {"440", "12-LP-241",  "Topper 81-R", 12, 241, MACHINE_LAMP_RGB_R},
    {"441", "12-LP-240",  "Topper 81-G", 12, 240, MACHINE_LAMP_RGB_G},
    {"442", "12-LP-242",  "Topper 81-B", 12, 242, MACHINE_LAMP_RGB_B},
    {"443", "12-LP-244",  "Topper 82-R", 12, 244, MACHINE_LAMP_RGB_R},
    {"444", "12-LP-243",  "Topper 82-G", 12, 243, MACHINE_LAMP_RGB_G},
    {"445", "12-LP-245",  "Topper 82-B", 12, 245, MACHINE_LAMP_RGB_B},
    {"446", "12-LP-247",  "Topper 83-R", 12, 247, MACHINE_LAMP_RGB_R},
    {"447", "12-LP-246",  "Topper 83-G", 12, 246, MACHINE_LAMP_RGB_G},
    {"448", "12-LP-248",  "Topper 83-B", 12, 248, MACHINE_LAMP_RGB_B},
    {"449", "12-LP-250",  "Topper 84-R", 12, 250, MACHINE_LAMP_RGB_R},
    {"450", "12-LP-249",  "Topper 84-G", 12, 249, MACHINE_LAMP_RGB_G},
    {"451", "12-LP-251",  "Topper 84-B", 12, 251, MACHINE_LAMP_RGB_B},
    {"452", "12-LP-253",  "Topper 85-R", 12, 253, MACHINE_LAMP_RGB_R},
    {"453", "12-LP-252",  "Topper 85-G", 12, 252, MACHINE_LAMP_RGB_G},
    {"454", "12-LP-254",  "Topper 85-B", 12, 254, MACHINE_LAMP_RGB_B},
    {"455", "12-LP-256",  "Topper 86-R", 12, 256, MACHINE_LAMP_RGB_R},
    {"456", "12-LP-255",  "Topper 86-G", 12, 255, MACHINE_LAMP_RGB_G},
    {"457", "12-LP-257",  "Topper 86-B", 12, 257, MACHINE_LAMP_RGB_B},
    {"458", "12-LP-259",  "Topper 87-R", 12, 259, MACHINE_LAMP_RGB_R},
    {"459", "12-LP-258",  "Topper 87-G", 12, 258, MACHINE_LAMP_RGB_G},
    {"460", "12-LP-260",  "Topper 87-B", 12, 260, MACHINE_LAMP_RGB_B},
    {"461", "12-LP-262",  "Topper 88-R", 12, 262, MACHINE_LAMP_RGB_R},
    {"462", "12-LP-261",  "Topper 88-G", 12, 261, MACHINE_LAMP_RGB_G},
    {"463", "12-LP-263",  "Topper 88-B", 12, 263, MACHINE_LAMP_RGB_B},
    {"464", "12-LP-265",  "Topper 89-R", 12, 265, MACHINE_LAMP_RGB_R},
    {"465", "12-LP-264",  "Topper 89-G", 12, 264, MACHINE_LAMP_RGB_G},
    {"466", "12-LP-266",  "Topper 89-B", 12, 266, MACHINE_LAMP_RGB_B},
    {"467", "12-LP-268",  "Topper 90-R", 12, 268, MACHINE_LAMP_RGB_R},
    {"468", "12-LP-267",  "Topper 90-G", 12, 267, MACHINE_LAMP_RGB_G},
    {"469", "12-LP-269",  "Topper 90-B", 12, 269, MACHINE_LAMP_RGB_B},
    {"470", "12-LP-271",  "Topper 91-R", 12, 271, MACHINE_LAMP_RGB_R},
    {"471", "12-LP-270",  "Topper 91-G", 12, 270, MACHINE_LAMP_RGB_G},
    {"472", "12-LP-272",  "Topper 91-B", 12, 272, MACHINE_LAMP_RGB_B},
    {"473", "12-LP-274",  "Topper 92-R", 12, 274, MACHINE_LAMP_RGB_R},
    {"474", "12-LP-273",  "Topper 92-G", 12, 273, MACHINE_LAMP_RGB_G},
    {"475", "12-LP-275",  "Topper 92-B", 12, 275, MACHINE_LAMP_RGB_B},
    {"476", "12-LP-277",  "Topper 93-R", 12, 277, MACHINE_LAMP_RGB_R},
    {"477", "12-LP-276",  "Topper 93-G", 12, 276, MACHINE_LAMP_RGB_G},
    {"478", "12-LP-278",  "Topper 93-B", 12, 278, MACHINE_LAMP_RGB_B},
    {"479", "12-LP-280",  "Topper 94-R", 12, 280, MACHINE_LAMP_RGB_R},
    {"480", "12-LP-279",  "Topper 94-G", 12, 279, MACHINE_LAMP_RGB_G},
    {"481", "12-LP-281",  "Topper 94-B", 12, 281, MACHINE_LAMP_RGB_B},
    {"482", "12-LP-283",  "Topper 95-R", 12, 283, MACHINE_LAMP_RGB_R},
    {"483", "12-LP-282",  "Topper 95-G", 12, 282, MACHINE_LAMP_RGB_G},
    {"484", "12-LP-284",  "Topper 95-B", 12, 284, MACHINE_LAMP_RGB_B},
    {"485", "12-LP-286",  "Topper 96-R", 12, 286, MACHINE_LAMP_RGB_R},
    {"486", "12-LP-285",  "Topper 96-G", 12, 285, MACHINE_LAMP_RGB_G},
    {"487", "12-LP-287",  "Topper 96-B", 12, 287, MACHINE_LAMP_RGB_B},
    {"488", "12-LP-289",  "Topper 97-R", 12, 289, MACHINE_LAMP_RGB_R},
    {"489", "12-LP-288",  "Topper 97-G", 12, 288, MACHINE_LAMP_RGB_G},
    {"490", "12-LP-290",  "Topper 97-B", 12, 290, MACHINE_LAMP_RGB_B},
    {"491", "12-LP-292",  "Topper 98-R", 12, 292, MACHINE_LAMP_RGB_R},
    {"492", "12-LP-291",  "Topper 98-G", 12, 291, MACHINE_LAMP_RGB_G},
    {"493", "12-LP-293",  "Topper 98-B", 12, 293, MACHINE_LAMP_RGB_B},
    {"494", "12-LP-295",  "Topper 99-R", 12, 295, MACHINE_LAMP_RGB_R},
    {"495", "12-LP-294",  "Topper 99-G", 12, 294, MACHINE_LAMP_RGB_G},
    {"496", "12-LP-296",  "Topper 99-B", 12, 296, MACHINE_LAMP_RGB_B},
    {"497", "12-LP-298",  "Topper 100-R", 12, 298, MACHINE_LAMP_RGB_R},
    {"498", "12-LP-297",  "Topper 100-G", 12, 297, MACHINE_LAMP_RGB_G},
    {"499", "12-LP-299",  "Topper 100-B", 12, 299, MACHINE_LAMP_RGB_B},
    {"500", "12-LP-301",  "Topper 101-R", 12, 301, MACHINE_LAMP_RGB_R},
    {"501", "12-LP-300",  "Topper 101-G", 12, 300, MACHINE_LAMP_RGB_G},
    {"502", "12-LP-302",  "Topper 101-B", 12, 302, MACHINE_LAMP_RGB_B},
    {"503", "12-LP-304",  "Topper 102-R", 12, 304, MACHINE_LAMP_RGB_R},
    {"504", "12-LP-303",  "Topper 102-G", 12, 303, MACHINE_LAMP_RGB_G},
    {"505", "12-LP-305",  "Topper 102-B", 12, 305, MACHINE_LAMP_RGB_B},
    {"506", "12-LP-307",  "Topper 103-R", 12, 307, MACHINE_LAMP_RGB_R},
    {"507", "12-LP-306",  "Topper 103-G", 12, 306, MACHINE_LAMP_RGB_G},
    {"508", "12-LP-308",  "Topper 103-B", 12, 308, MACHINE_LAMP_RGB_B},
    {"509", "12-LP-310",  "Topper 104-R", 12, 310, MACHINE_LAMP_RGB_R},
    {"510", "12-LP-309",  "Topper 104-G", 12, 309, MACHINE_LAMP_RGB_G},
    {"511", "12-LP-311",  "Topper 104-B", 12, 311, MACHINE_LAMP_RGB_B},
    {"512", "12-LP-313",  "Topper 105-R", 12, 313, MACHINE_LAMP_RGB_R},
    {"513", "12-LP-312",  "Topper 105-G", 12, 312, MACHINE_LAMP_RGB_G},
    {"514", "12-LP-314",  "Topper 105-B", 12, 314, MACHINE_LAMP_RGB_B},
    {"520", "7-LP-1",  "Speaker 1-R", 7, 1, MACHINE_LAMP_RGB_R},
    {"521", "7-LP-0",  "Speaker 1-G", 7, 0, MACHINE_LAMP_RGB_G},
    {"522", "7-LP-2",  "Speaker 1-B", 7, 2, MACHINE_LAMP_RGB_B},
    {"523", "7-LP-4",  "Speaker 2-R", 7, 4, MACHINE_LAMP_RGB_R},
    {"524", "7-LP-3",  "Speaker 2-G", 7, 3, MACHINE_LAMP_RGB_G},
    {"525", "7-LP-5",  "Speaker 2-B", 7, 5, MACHINE_LAMP_RGB_B},
    {"526", "7-LP-7",  "Speaker 3-R", 7, 7, MACHINE_LAMP_RGB_R},
    {"527", "7-LP-6",  "Speaker 3-G", 7, 6, MACHINE_LAMP_RGB_G},
    {"528", "7-LP-8",  "Speaker 3-B", 7, 8, MACHINE_LAMP_RGB_B},
    {"529", "7-LP-10",  "Speaker 4-R", 7, 10, MACHINE_LAMP_RGB_R},
    {"530", "7-LP-9",  "Speaker 4-G", 7, 9, MACHINE_LAMP_RGB_G},
    {"531", "7-LP-11",  "Speaker 4-B", 7, 11, MACHINE_LAMP_RGB_B},
    {"532", "7-LP-13",  "Speaker 5-R", 7, 13, MACHINE_LAMP_RGB_R},
    {"533", "7-LP-12",  "Speaker 5-G", 7, 12, MACHINE_LAMP_RGB_G},
    {"534", "7-LP-14",  "Speaker 5-B", 7, 14, MACHINE_LAMP_RGB_B},
    {"535", "7-LP-16",  "Speaker 6-R", 7, 16, MACHINE_LAMP_RGB_R},
    {"536", "7-LP-15",  "Speaker 6-G", 7, 15, MACHINE_LAMP_RGB_G},
    {"537", "7-LP-17",  "Speaker 6-B", 7, 17, MACHINE_LAMP_RGB_B},
    {"538", "7-LP-19",  "Speaker 7-R", 7, 19, MACHINE_LAMP_RGB_R},
    {"539", "7-LP-18",  "Speaker 7-G", 7, 18, MACHINE_LAMP_RGB_G},
    {"540", "7-LP-20",  "Speaker 7-B", 7, 20, MACHINE_LAMP_RGB_B},
    {"541", "7-LP-22",  "Speaker 8-R", 7, 22, MACHINE_LAMP_RGB_R},
    {"542", "7-LP-21",  "Speaker 8-G", 7, 21, MACHINE_LAMP_RGB_G},
    {"543", "7-LP-23",  "Speaker 8-B", 7, 23, MACHINE_LAMP_RGB_B},
    {"544", "7-LP-25",  "Speaker 9-R", 7, 25, MACHINE_LAMP_RGB_R},
    {"545", "7-LP-24",  "Speaker 9-G", 7, 24, MACHINE_LAMP_RGB_G},
    {"546", "7-LP-26",  "Speaker 9-B", 7, 26, MACHINE_LAMP_RGB_B},
    {"547", "7-LP-28",  "Speaker 10-R", 7, 28, MACHINE_LAMP_RGB_R},
    {"548", "7-LP-27",  "Speaker 10-G", 7, 27, MACHINE_LAMP_RGB_G},
    {"549", "7-LP-29",  "Speaker 10-B", 7, 29, MACHINE_LAMP_RGB_B},
    {"550", "7-LP-31",  "Speaker 11-R", 7, 31, MACHINE_LAMP_RGB_R},
    {"551", "7-LP-30",  "Speaker 11-G", 7, 30, MACHINE_LAMP_RGB_G},
    {"552", "7-LP-32",  "Speaker 11-B", 7, 32, MACHINE_LAMP_RGB_B},
    {"553", "7-LP-34",  "Speaker 12-R", 7, 34, MACHINE_LAMP_RGB_R},
    {"554", "7-LP-33",  "Speaker 12-G", 7, 33, MACHINE_LAMP_RGB_G},
    {"555", "7-LP-35",  "Speaker 12-B", 7, 35, MACHINE_LAMP_RGB_B},
    {"556", "7-LP-37",  "Speaker 13-R", 7, 37, MACHINE_LAMP_RGB_R},
    {"557", "7-LP-36",  "Speaker 13-G", 7, 36, MACHINE_LAMP_RGB_G},
    {"558", "7-LP-38",  "Speaker 13-B", 7, 38, MACHINE_LAMP_RGB_B},
    {"559", "7-LP-40",  "Speaker 14-R", 7, 40, MACHINE_LAMP_RGB_R},
    {"560", "7-LP-39",  "Speaker 14-G", 7, 39, MACHINE_LAMP_RGB_G},
    {"561", "7-LP-41",  "Speaker 14-B", 7, 41, MACHINE_LAMP_RGB_B},
    {"562", "7-LP-43",  "Speaker 15-R", 7, 43, MACHINE_LAMP_RGB_R},
    {"563", "7-LP-42",  "Speaker 15-G", 7, 42, MACHINE_LAMP_RGB_G},
    {"564", "7-LP-44",  "Speaker 15-B", 7, 44, MACHINE_LAMP_RGB_B},
    {"565", "7-LP-46",  "Speaker 16-R", 7, 46, MACHINE_LAMP_RGB_R},
    {"566", "7-LP-45",  "Speaker 16-G", 7, 45, MACHINE_LAMP_RGB_G},
    {"567", "7-LP-47",  "Speaker 16-B", 7, 47, MACHINE_LAMP_RGB_B},
    {"568", "7-LP-49",  "Speaker 17-R", 7, 49, MACHINE_LAMP_RGB_R},
    {"569", "7-LP-48",  "Speaker 17-G", 7, 48, MACHINE_LAMP_RGB_G},
    {"570", "7-LP-50",  "Speaker 17-B", 7, 50, MACHINE_LAMP_RGB_B},
    {"571", "7-LP-52",  "Speaker 18-R", 7, 52, MACHINE_LAMP_RGB_R},
    {"572", "7-LP-51",  "Speaker 18-G", 7, 51, MACHINE_LAMP_RGB_G},
    {"573", "7-LP-53",  "Speaker 18-B", 7, 53, MACHINE_LAMP_RGB_B},
    {"574", "7-LP-55",  "Speaker 19-R", 7, 55, MACHINE_LAMP_RGB_R},
    {"575", "7-LP-54",  "Speaker 19-G", 7, 54, MACHINE_LAMP_RGB_G},
    {"576", "7-LP-56",  "Speaker 19-B", 7, 56, MACHINE_LAMP_RGB_B},
    {"577", "7-LP-58",  "Speaker 20-R", 7, 58, MACHINE_LAMP_RGB_R},
    {"578", "7-LP-57",  "Speaker 20-G", 7, 57, MACHINE_LAMP_RGB_G},
    {"579", "7-LP-59",  "Speaker 20-B", 7, 59, MACHINE_LAMP_RGB_B},
    {"580", "7-LP-61",  "Speaker 21-R", 7, 61, MACHINE_LAMP_RGB_R},
    {"581", "7-LP-60",  "Speaker 21-G", 7, 60, MACHINE_LAMP_RGB_G},
    {"582", "7-LP-62",  "Speaker 21-B", 7, 62, MACHINE_LAMP_RGB_B},
    {"583", "7-LP-64",  "Speaker 22-R", 7, 64, MACHINE_LAMP_RGB_R},
    {"584", "7-LP-63",  "Speaker 22-G", 7, 63, MACHINE_LAMP_RGB_G},
    {"585", "7-LP-65",  "Speaker 22-B", 7, 65, MACHINE_LAMP_RGB_B},
    {"586", "7-LP-67",  "Speaker 23-R", 7, 67, MACHINE_LAMP_RGB_R},
    {"587", "7-LP-66",  "Speaker 23-G", 7, 66, MACHINE_LAMP_RGB_G},
    {"588", "7-LP-68",  "Speaker 23-B", 7, 68, MACHINE_LAMP_RGB_B},
    {"", "9-LP-64",  "Motor A Enable (MOTOR BLOCK 0)", 9, 64, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-65",  "Motor A Control 1A (MOTOR BLOCK 0)", 9, 65, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-66",  "Motor A Control 2A (MOTOR BLOCK 0)", 9, 66, MACHINE_LAMP_DIGITAL},
};

/* Ball accounting (2026-11-05), derived against Jaws LE 1.02.0's committed block
 * (itself Godzilla LE 1.16.0's method); every read was first checked on Elvira LE
 * 1.13.0's committed block. The update 0x3f688c and tick 0x3f2eb0 are full-body
 * twins of Jaws 0x55fd1c (334/334) and 0x55c340 (71/71); they form the device table
 * 0x7d56e8 at the same offsets (+0x08 / +0xd4 / +0x510 and +0x04), and update
 * +0x3a0 reads the phase halfword 0x82511e. Increment / decrement commit strb
 * r3,[r4,#0x17] at update +0x418 / +0x484 (0x3f6ca4 / 0x3f6d10) with Jaws's exact
 * words, which also pins device_count_off. Both Jaws consumers of the installed-ball
 * cell that twin fully and uniquely resolve 0x7a6b18. The device loop 0x3f2bd8
 * (twin of Jaws 0x55c068, 36/36) forms the cardinality word 0x5f8380 at the same
 * +0x1c; it holds 7 here, so rows 1-6 (Jaws 3 -> 1-2, Elvira 9 -> 1-8). Control on
 * Elvira: table 0x8243b8, phase 0x88ddb2, tick 0x3ca2e0, inc / dec 0x3ce0cc /
 * 0x3ce138, installed 0x7da686 and rows 1-8 all reproduce its committed values. */
static const machine_start_diag_profile_t james_bond_le_1_06_0_start_diag = {
    .phase_mask_va = 0x82511eULL,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x7a6b18ULL,
    .device_table_va = 0x7d56e8ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 6,
    .device_update_va = 0x3f688cULL,
    .device_increment_va = 0x3f6ca4ULL,
    .device_decrement_va = 0x3f6d10ULL,
    .device_tick_va = 0x3f2eb0ULL,
    .verified = 1,
};

/* Cooperative event queue (2026-11-05). Jaws LE 1.02.0's committed functions twin
 * fully into this ELF: link 0x562fe8 -> 0x2fbea0 (22/22), advance (procDispatch)
 * 0x562e00 -> 0x2fbcb8 (68/68) and membership 0x563a54 -> 0x2fc92c (16/16); link
 * +0 and membership +0 form 0x826df8 (control: the same three land on Elvira LE
 * 1.13.0's committed 0x42d9dc / 0x42d7f4 / 0x42e468 and its 0x8e46f8). The
 * constructor steps entries by 0xf0 (mov r2,#0xf0 at 0x2fc11c and 0x2fc21c;
 * add r4,r4,#0xf0 at 0x2fc178) where Jaws steps 0x140 and Elvira 0x100, and keeps
 * their tail stores (str r5,[r4,#-(size-0x78)]; str r4,[r4,#-(size-0x84)];
 * [r3,#0x78] / [r3,#0x84]), so the entry field offsets are theirs. */
static const machine_event_queue_profile_t james_bond_le_1_06_0_event_queue = {
    .queue_state_va = 0x826df8ULL,
    .queue_state_size = 0xdc,
    .head_ptr_off = 0x00,
    .current_ptr_off = 0x04,
    .tail_ptr_off = 0xd0,
    .free_ptr_off = 0xd4,
    .entry_size = 0xf0,
    .entry_id_off = 0x00,
    .entry_flags_off = 0x02,
    .entry_previous_off = 0x80,
    .entry_next_off = 0x84,
    .entry_ticks_off = 0x88,
    .verified = 1,
};

const machine_profile_t james_bond_le_1_06_0_profile = {
    .profile_id = "JAMES_BOND_LE/1.06.0",
    /* TODO(PROPAGATE startup): added 2026-12-08 (startup-readiness);
     * derived for GODZILLA_LE/1.16.0 and BATMAN_66/1.14.0; verify exact
     * lifecycle hooks and scalar/queue gates before enabling here. */
    .startup = NULL,
    .game_id = "JAMES_BOND_LE",
    .game_version = "1.06.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "James Bond LE",
    .game_dir_name = "james_bond_le",
    .stern_model_code = "V2",        /* manual SKU table: LE = 500-55V2-01 (Premium 500-55V3-01) */
    .stern_game_number = "500-55V2-01",
    .machine_configuration_code = "V3", /* factory 000000-V3 boot broadcast; reconfirm for a registered serial */
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = james_bond_le_1_06_0_switches,
    .switch_count = sizeof(james_bond_le_1_06_0_switches) / sizeof(james_bond_le_1_06_0_switches[0]),
    .drivers = james_bond_le_1_06_0_drivers,
    .driver_count = sizeof(james_bond_le_1_06_0_drivers) / sizeof(james_bond_le_1_06_0_drivers[0]),
    /* motor_position_feedback: NOT APPLICABLE (resolved 2026-11-06; the marker
     * that stood here). It models DC cam motors fired as plain drivers with
     * ordered position contacts (Venom, X-Men, Jaws's shark). This title's only
     * playfield motor is the jet pack, a node motor block (9-MTR-0); the
     * cabinet shaker has no position contacts. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .lamps = james_bond_le_1_06_0_lamps,
    .lamp_count = sizeof(james_bond_le_1_06_0_lamps) / sizeof(james_bond_le_1_06_0_lamps[0]),
    .topper_lamp_slot = 12,
    .switch_anchors = &james_bond_le_1_06_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &james_bond_le_1_06_0_frame_timer,
    .radium_text = &james_bond_le_1_06_0_radium_text,
    .nodebus = &james_bond_le_1_06_0_nodebus,
    .patches = &james_bond_le_1_06_0_patch_profile,
    .eeprom_marker_repairs = james_bond_le_1_06_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(james_bond_le_1_06_0_eeprom_marker_repairs) /
                                  sizeof(james_bond_le_1_06_0_eeprom_marker_repairs[0]),
    .start_diag = &james_bond_le_1_06_0_start_diag,
    .event_queue = &james_bond_le_1_06_0_event_queue,
    /* motor_block_switch_targets: 0, DERIVED 2026-11-06 (the marker that stood
     * here). The jet pack Configure names a home switch (9-SW-1) but its Go
     * targets are encoder positions (0x000a, no 0x40 switch bit), which the
     * switch-targeted model ignores. It is the encoder-positioned family
     * (docs/MECHANISMS.md): the default motor-block model runs Home as travel to
     * position 0 and Go as travel to the absolute target, as Sword of Rage's
     * flail does, and publishes the position on 9-MTR-0. */
    .motor_block_switch_targets = 0,
};
