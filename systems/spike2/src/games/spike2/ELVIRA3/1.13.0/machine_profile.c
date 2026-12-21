/* patches.image_cache_prewarm: DERIVED 2026-10-03; the marker that stood here
 * is discharged by the six image-cache / stb_image rows in
 * elvira3_1_13_0_local_ic_word_patches, which carry the provenance. The
 * idle-retention tick count is Deadpool's measured 8960, a tuning constant not
 * re-measured for this title. */

#include "games/spike2/ELVIRA3/1.13.0/machine_profile.h"

/* Elvira's House of Horrors LE (elvira3) 1.13.0 — Spike-2 bring-up #6. armhf ELF32 EXEC, base 0x8000;
 * code VA = fileoff + 0x8000. Identity: netbridge 0.5.0, node fw 1.33.0. Static VAs
 * derived by full-body twin vs Jaws LE 1.02.0 (+ King Kong / Deadpool cross-checks),
 * via the parallel portgen workflow; later anchors against Deadpool LE 1.16.0 and The
 * Beatles Diamond 1.29.0 (see each block).
 *
 * Inventory reconciled against runtime evidence (headless, 2026-10-03):
 *  - switches: kiki_switch_ids --all, two agreeing passes, confirmed 92 of 93
 *    sw_id_runtime values exactly; C18 HEADPHONE KIT CABLE DETECT never reported.
 *  - drivers: every driver the game fired or configured (18 addresses) matched a
 *    profiled row (devbus driver_change profiled=1, none unprofiled).
 *  - lamps: every LP index the game animated after boot on nodes 1/8/9 matched a
 *    profiled row; the five motor LP lines were never written by the CPU, which
 *    confirms they belong to node 9's motor block.
 *  - topper rows on node 10 remain unverified (optional, off-manual, never present). */

static const machine_switch_anchors_t elvira3_1_13_0_switch_anchors = {
    .switch_array_ptr_va = 0x88c824ULL,
    .switch_count_ptr_va = 0x88e8acULL,
    .channel_idle_base_va = 0x88c848ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x276488ULL,
    .translate_switch_va = 0x277024ULL,
    .switch_ok_gate_va = 0,
    /* Switch-event observer hooks, mapped from The Beatles Diamond 1.29.0 by
     * unique full-body twins of their owners (0x276f44 for 0x1f8d4c, 0x276c70
     * for 0x1f8a78): strh ip,[r0,#0x16] and strb r5,[r4,#0x18] hold the same
     * words, and the schedule site is the same BL (relocated target). */
    .switch_event_enqueue_va = 0x277130ULL,
    .switch_event_dispatch_va = 0x276d8cULL,
    .switch_event_schedule_va = 0x276cf8ULL,
};

static const machine_frame_timer_profile_t elvira3_1_13_0_frame_timer = {
    .callback_va = 0x46bfe8ULL,
    .callback_argument_va = 0x8e5488ULL,
    /* procDispatch: full-body twin of The Beatles Diamond 1.29.0 0x1ab444,
     * forming the event-queue state 0x8e46f8 as Beatles' forms 0x5b5d00. */
    .proc_dispatch_va = 0x42d7f4ULL,
    .verified = 1,
};

/* Node topology. The LE/Premium manual (500-55J1-01, section 3.1) lists the
 * CPU node 0, the cabinet node 1 and the two Core-Driver nodes 8 and 9 (with
 * their 8a/8b/9a/9b extensions); node 4 is the retrofit QR reader the game
 * still drives (0xf2 traffic). The earlier generic cap also declared slot 10
 * as an SPI servo board, but the manual lists no node 10 and, in headless
 * runs with it declared present (KIKI_LOG_NODEBUS, 2026-10-03), the game
 * never sent slot 10 anything but presence and traffic-control frames
 * (0xfe/0xf0): no output, no 0xf2, no motor block. Like Venom LE 1.07.0, it
 * keeps querying absent slots 7, 12 and 14 with 0xff. The optional topper's
 * node is therefore unproved; see the topper rows below. */
static const machine_nodebus_slot_t elvira3_1_13_0_nodebus_slots[] = {
    {0,  0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4,  0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* Nodebus. node_status_ok_patch = mov r3,#7 at classifier-twin+0x80. lpc_chip_vtable
 * 0x780260 (28-chip-id column twin). firmware_v 0x01/0x21/00/00 (1.33.0). */
/* factory_blocks intentionally absent: no node reads a factory/calibration
 * block. In a headless boot and attract (KIKI_LOG_NODEBUS, 2026-10-02) every
 * 0xf2 frame went to slot 4, the QR reader; node 10 received none. */
/* node_send_counter_va 0x922a4c: the 32 x uint32 table cleared by sub_55dc58
 * (ldr r0,=table; mov r1,#0; mov r2,#0x80; b memset), the full-body twin of
 * Deadpool LE 1.16.0 sub_51afd0 (17/17 words equal after masking the memset
 * branch and the literal). Control: Deadpool's twin loads its committed
 * 0x7571b4. In both games the table is the function's +0x28 literal + 0x380
 * (Elvira 0x9226cc, Deadpool 0x756e34), and Elvira's lies in .bss
 * 0x86cd08..0x92385c with room for all 32 counters.
 *
 * node_record_base_va 0x891070, stride 0xe0: accessor sub_2b42f0 is the
 * full-body twin (8/8) of Deadpool LE 1.16.0 sub_30b538 (control: forms the
 * committed 0x731770) and returns base + (slot * 7) << 5 directly, with no
 * active-record scan, so node_record_active_off stays 0 as on The Beatles
 * Diamond 1.29.0. firmware_list_head_va 0x88c820: the full-body twins of
 * Beatles' three firmware-list consumers 0x358418 / 0x358690 / 0x3586cc
 * (0x275c84 / 0x275efc / 0x275f38) form it at the same offsets (+0x24, +0,
 * +0), and in both ELFs exactly those three sites form the global (Beatles
 * control: 0x602668, its committed value). It sits beside switch_array_ptr_va
 * 0x88c824 only because of this ELF's link order. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t elvira3_1_13_0_nodebus = {
    .node_record_base_va         = 0x891070ULL,
    .node_record_stride          = 0xe0ULL,
    .node_record_active_off      = 0,
    .node_send_counter_va        = 0x922a4cULL,
    .firmware_list_head_va       = 0x88c820ULL,
    .node_status_ok_patch_va     = 0x20d7d0ULL,
    .lpc_chip_vtable_va          = 0x780260ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21,
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = elvira3_1_13_0_nodebus_slots,
    .populated_slot_count = sizeof(elvira3_1_13_0_nodebus_slots) / sizeof(elvira3_1_13_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-Key DRM bypass — BL callers of the factory-key query twin; each -> mov r0,#1. */
static const machine_bl_patch_t elvira3_1_13_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x1f63a8ULL, 0xeb0782cbu},
    {"factory_key_gate_2", 0x2bc24cULL, 0xeb046b22u},
    {"factory_key_gate_3", 0x4064d4ULL, 0xebff4280u},
    {"factory_key_gate_4", 0x45ea40ULL, 0xebfde125u},
    {"factory_key_gate_5", 0x460308ULL, 0xebfddaf3u},
};

/* SD-validation bypass: error-latch (ldrb r0,[r0,#5]) -> mov r0,#0; game-start setter
 * (mov r3,#1 arming validator byte[5]) -> mov r3,#0. */
static const machine_word_patch_t elvira3_1_13_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x45d0e8ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_error_setter", 0x45e1a8ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Radium's shared NetInterlockSwitchOverlay can snapshot registration state
 * before conagent exists. Normal local-IC policy pins registration and
 * availability for the session, so suppress its arg-0 (not-registered) and
 * arg-1 (offline) notification arms; the explicit IC-offline runtime mode
 * skips these. Raiser sub_2aba18 is the full-body twin (42/42) of Deadpool LE
 * 1.16.0 game_base + 0x39b68c; the arms sit at +0x60/+0x6c as in Deadpool and
 * King Kong LE 0.97.0 (control: the same search finds King Kong's 0x5ec69c,
 * whose committed sites are +0x60/+0x6c). Both words read as expected. */
/* Image-cache prewarm and its PNG-decoder companion, mapped from Deadpool LE
 * 1.16.0 (control: that exact ELF, SHA-256 3266c93ddac2f8dc, reproduces all six
 * committed expected words). Owning functions twin uniquely: idle reclaim
 * 0x2d8374 (Deadpool 0x2b2d68), PreLoadSceneCache 0x2db79c (0x2b6190),
 * LoadSceneCache worker 0x2d90f4 (0x2b3ae8), compute_huffman_codes 0x57972c
 * (0x536aa4). Each site sits at the Deadpool offset, holds the same word, and
 * its 17-word window matches after masking branch and movw/movt immediates.
 * The companion was checked, not assumed: mov r5,r0 is at 0x579738, and both
 * code-length literal loads resolve through pool word 0x579940 to one BSS cell,
 * 0x922e84 (Deadpool 0x7575ec), formed by exactly those two sites in each ELF.
 * Idle retention keeps Deadpool's measured 8960 ticks, unre-measured here. */
static const machine_word_patch_t elvira3_1_13_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x2aba78ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x2aba84ULL, 0x03a04080u, 0x03a04000u},
    {"image_cache_idle_retention",       0x2d844cULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x2dbefcULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error",     0x2dbf00ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker",  0x2d9140ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf",   0x5797c0ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf",  0x5797f8ULL, 0xe59f1140u, 0xe2851020u},
};

static const machine_patch_profile_t elvira3_1_13_0_patch_profile = {
    .factory_config_bl_sites = elvira3_1_13_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(elvira3_1_13_0_factory_config_bl_sites) / sizeof(elvira3_1_13_0_factory_config_bl_sites[0]),
    .runtime_word_patches = elvira3_1_13_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(elvira3_1_13_0_runtime_word_patches) / sizeof(elvira3_1_13_0_runtime_word_patches[0]),
    .local_ic_word_patches = elvira3_1_13_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(elvira3_1_13_0_local_ic_word_patches) / sizeof(elvira3_1_13_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided Setup completion marker — writer twin 0x3d6a08: writes
 * {state,2,~cksum16_le} to EEPROM slave 0x50 offset 0x140. */
static const machine_eeprom_marker_repair_t elvira3_1_13_0_eeprom_marker_repairs[] = {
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

/* Switch inventory — 93. Board->node: cabinet 0/1 unchanged, playfield tool 9/10
 * -> node 8/9 (-1). sw_id_runtime confirmed by kiki_switch_ids (see the header). */
static const machine_switch_t elvira3_1_13_0_switches[] = {
    {"C1", "0-SW-0", "DIP 1", 0, 0, 17},
    {"C2", "0-SW-1", "DIP 2", 0, 1, 18},
    {"C3", "0-SW-2", "DIP 3", 0, 2, 19},
    {"C4", "0-SW-3", "DIP 4", 0, 3, 20},
    {"C5", "0-SW-4", "DIP 5", 0, 4, 21},
    {"C6", "0-SW-5", "DIP 6", 0, 5, 22},
    {"C7", "0-SW-6", "DIP 7", 0, 6, 23},
    {"C8", "0-SW-7", "DIP 8", 0, 7, 24},
    {"C9", "0-SW-8", "SERVICE SELECT", 0, 8, 25, MACHINE_SWITCH_ROLE_SERVICE_SELECT},
    {"C10", "0-SW-9", "SERVICE PLUS", 0, 9, 26, MACHINE_SWITCH_ROLE_SERVICE_PLUS},
    {"C11", "0-SW-10", "SERVICE MINUS", 0, 10, 27, MACHINE_SWITCH_ROLE_SERVICE_MINUS},
    {"C12", "0-SW-11", "SERVICE BACK", 0, 11, 28, MACHINE_SWITCH_ROLE_SERVICE_BACK},
    {"C17", "0-SW-16", "HEADPHONE DETECT", 0, 16, 29},
    {"C18", "0-SW-17", "HEADPHONE KIT CABLE DETECT", 0, 17, 30},
    {"C19", "0-SW-18", "VOLUME ENCODER 1", 0, 18, 31},
    {"C20", "0-SW-19", "VOLUME ENCODER 2", 0, 19, 32},
    {"C24", "0-SW-23", "COIN DOOR INTERLOCK", 0, 23, 33},
    {"100", "1-SW-2", "LOCKDOWN BUTTON", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"113", "1-SW-8", "TICKET NOTCH", 1, 8, 35},
    {"103", "1-SW-11", "START BUTTON", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"104", "1-SW-12", "TOURNAMENT START BUTTON", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"111", "1-SW-14", "TILT PENDULUM", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"106", "1-SW-16", "LEFT COIN", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"108", "1-SW-17", "CENTER COIN", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"107", "1-SW-18", "RIGHT COIN", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"109", "1-SW-19", "FOURTH COIN", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"110", "1-SW-20", "FIFTH COIN", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"112", "1-SW-21", "SIXTH COIN", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"114", "1-SW-22", "SLAM TILT", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"28", "8-SW-0", "TRUNK LOCK 1", 8, 0, 46},
    {"29", "8-SW-1", "TRUNK LOCK 2", 8, 1, 47},
    {"39", "8-SW-2", "GARAGE LOCK 1 OPTO", 8, 2, 48},
    {"40", "8-SW-3", "GARAGE LOCK 2 OPTO", 8, 3, 49},
    {"41", "8-SW-4", "GARAGE LOCK 3 OPTO", 8, 4, 50},
    {"25", "8-SW-8", "LEFT 3-BANK TARGET BOT.", 8, 8, 51},
    {"26", "8-SW-9", "LEFT 3-BANK TARGET MID.", 8, 9, 52},
    {"27", "8-SW-10", "LEFT 3-BANK TARGET TOP", 8, 10, 53},
    {"89", "8-SW-11", "RIGHT 3-BANK TARGET BOT.", 8, 11, 54},
    {"90", "8-SW-12", "RIGHT 3-BANK TARGET MID.", 8, 12, 55},
    {"91", "8-SW-13", "RIGHT 3-BANK TARGET TOP", 8, 13, 56},
    {"81", "8-SW-14", "RIGHT SPINNER", 8, 14, 57},
    {"11", "8-SW-16", "LEFT FLIPPER EOS", 8, 16, 58},
    {"1", "8-SW-17", "LEFT OUTLANE", 8, 17, 59},
    {"2", "8-SW-18", "LEFT RETURN LANE", 8, 18, 60},
    {"5", "8-SW-19", "RIGHT RETURN LANE", 8, 19, 61},
    {"6", "8-SW-20", "RIGHT OUTLANE", 8, 20, 62},
    {"32", "8-SW-22", "LEFT LOOP", 8, 22, 63},
    {"10", "8-SW-24", "RIGHT FLIPPER BUTTON", 8, 24, 64, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "LEFT FLIPPER BUTTON", 8, 25, 65, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"34", "8-SW-26", "LEFT RAMP ENTER OPTO", 8, 26, 66},
    {"35", "8-SW-27", "LEFT RAMP EXIT", 8, 27, 67},
    {"22", "8-SW-28", "SHOOTER LANE", 8, 28, 68},
    {"8", "8-SW-29", "RIGHT SLINGSHOT", 8, 29, 69},
    {"7", "8-SW-30", "LEFT SLINGSHOT", 8, 30, 70},
    {"12", "8-SW-31", "RIGHT FLIPPER EOS", 8, 31, 71},
    {"15", "8-SW-32", "TROUGH 6", 8, 32, 72},
    {"16", "8-SW-33", "TROUGH 5", 8, 33, 73},
    {"17", "8-SW-34", "TROUGH 4", 8, 34, 74},
    {"18", "8-SW-35", "TROUGH 3", 8, 35, 75},
    {"19", "8-SW-36", "TROUGH 2", 8, 36, 76},
    {"20", "8-SW-37", "TROUGH 1", 8, 37, 77},
    {"21", "8-SW-38", "TROUGH JAM", 8, 38, 78},
    {"49", "9-SW-0", "HOUSE RAMP MOTOR UP", 9, 0, 79},
    {"74", "9-SW-1", "CRYPT TARGET LEFT", 9, 1, 80},
    {"75", "9-SW-2", "CRYPT TARGET RIGHT", 9, 2, 81},
    {"79", "9-SW-3", "CRYPT MOTOR SW 3", 9, 3, 82},
    {"83", "9-SW-4", "RIGHT LOOP", 9, 4, 83},
    {"50", "9-SW-5", "HOUSE RAMP MOTOR DOWN", 9, 5, 84},
    {"71", "9-SW-6", "RIGHT RAMP EXIT OPTO", 9, 6, 85},
    {"86", "9-SW-8", "CRYPT VUK", 9, 8, 86},
    {"77", "9-SW-9", "CRYPT MOTOR SW 1", 9, 9, 87},
    {"78", "9-SW-10", "CRYPT MOTOR SW 2", 9, 10, 88},
    {"54", "9-SW-11", "HOUSE LOCK", 9, 11, 89},
    {"52", "9-SW-12", "HOUSE DIVERTER MOTOR UP", 9, 12, 90},
    {"53", "9-SW-13", "HOUSE DIVERTER MOTOR DOWN", 9, 13, 91},
    {"76", "9-SW-14", "CRYPT OPTO", 9, 14, 92},
    {"38", "9-SW-15", "DROP TARGET OPTO", 9, 15, 93},
    {"64", "9-SW-16", "TOP LANE RIGHT", 9, 16, 94},
    {"43", "9-SW-17", "HOUSE RAMP OPTO", 9, 17, 95},
    {"44", "9-SW-18", "CELLAR ENTER OPTO", 9, 18, 96},
    {"47", "9-SW-19", "CELLAR BACKDOOR OPTO", 9, 19, 97},
    {"48", "9-SW-20", "CELLAR VUK", 9, 20, 98},
    {"68", "9-SW-21", "POP TARGET", 9, 21, 99},
    {"45", "9-SW-22", "HOUSE TARGET LEFT", 9, 22, 100},
    {"46", "9-SW-23", "HOUSE TARGET RIGHT", 9, 23, 101},
    {"57", "9-SW-24", "TURRET OPTO 1", 9, 24, 102},
    {"58", "9-SW-25", "TURRET OPTO 2", 9, 25, 103},
    {"59", "9-SW-26", "TURRET OPTO 3", 9, 26, 104},
    {"60", "9-SW-27", "TURRET OPTO 4", 9, 27, 105},
    {"65", "9-SW-28", "LEFT POP BUMPER", 9, 28, 106},
    {"66", "9-SW-29", "RIGHT POP BUMPER", 9, 29, 107},
    {"67", "9-SW-30", "BOTTOM POP BUMPER", 9, 30, 108},
    {"63", "9-SW-31", "TOP LANE LEFT", 9, 31, 109},
};

/* Driver inventory — 22 (incl. Shaker Motor + Topper Lid + meters). playfield
 * tool 9/10 -> node 8/9 (-1). TOPPER LID 10-DR-0 is UNVERIFIED: firmware tool 11 -> node 10 by
 * the same -1 rule, but the topper is optional, off-manual and absent in every run, and node
 * 10 is no longer declared populated (see the topology note). Its row publishes nothing. */
static const machine_driver_t elvira3_1_13_0_drivers[] = {
    {"1", "8-DR-1", "TROUGH", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "AUTO PLUNGER", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "LEFT FLIPPER", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "RIGHT FLIPPER", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "LEFT SLINGSHOT", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "RIGHT SLINGSHOT", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "SHAKER MOTOR", 1, 0, MACHINE_DRIVER_MOTOR},
    {"10", "8-DR-7", "TRUNK LID", 8, 7, MACHINE_DRIVER_COIL},
    {"11", "8-DR-8", "TRUNK EJECT", 8, 8, MACHINE_DRIVER_COIL},
    {"13", "8-DR-6", "GARAGE LOCK POST", 8, 6, MACHINE_DRIVER_COIL},
    {"14", "9-DR-6", "1-BANK DROP", 9, 6, MACHINE_DRIVER_COIL},
    {"15", "9-DR-7", "HOUSE LOCK", 9, 7, MACHINE_DRIVER_COIL},
    {"17", "9-DR-1", "CRYPT VUK", 9, 1, MACHINE_DRIVER_COIL},
    {"18", "9-DR-8", "CELLAR VUK", 9, 8, MACHINE_DRIVER_COIL},
    {"19", "9-DR-5", "CONTROL GATE", 9, 5, MACHINE_DRIVER_COIL},
    {"21", "9-DR-2", "LEFT POP BUMPER", 9, 2, MACHINE_DRIVER_COIL},
    {"22", "9-DR-3", "RIGHT POP BUMPER", 9, 3, MACHINE_DRIVER_COIL},
    {"23", "9-DR-4", "BOTTOM POP BUMPER", 9, 4, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2", "TICKET METER", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "COIN METER", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "TICKET DISPENSER", 1, 4, MACHINE_DRIVER_DIGITAL},
    {"36", "10-DR-0", "TOPPER LID", 10, 0, MACHINE_DRIVER_COIL},
    /* Motor-block mechs on node 9 (manual 3.5 Motor Reference IDs). Selectors
     * verified on the wire (KIKI_TRACE_MOTOR, headless boot, 2026-10-02): each
     * Configure carries [home sw][away sw] as 0x40|node-9 switch bit, then the
     * LP lines the board drives:
     *   selector 0: 89 15 51 00 49 43 0f .. 0a 3b ..  home 9-SW-9 (77) away 9-SW-3 (79),
     *               LP 10 + 59 = Crypt Motor 1/2
     *   selector 1: 89 15 51 01 00 4c .. 0b 80 ..     away 9-SW-12 (52), LP 11 = House Diverter
     *   selector 2: 89 15 51 02 00 c0 .. 0c 80 ..     away 9-SW-0 inverted (49), LP 12 = House Ramp
     *   selector 3: 89 15 51 03 00 58 .. 02 80 ..     away 9-SW-24 (57), LP 2 = Turret
     * Boot then sends crypt Go to 9-SW-10 (78) toward away and to 9-SW-9 (77)
     * toward home (5000 ms budgets). With the host holding 9-SW-9 closed (VPX,
     * 2026-11-06), boot and each CRYPT OPTO hit instead send Go 0xc9 toward
     * home: 9-SW-9 with bit 7, arriving when it opens. Selectors 1-3 are
     * single-switch cam motors: before each Away (0x54) the game
     * re-Configures the away switch (diverter 52 -> 53, ramp inverted
     * 49 -> 50, turret 57 -> 60); see motor_block_switch_targets below. */
    {"4", "9-MTR-0", "CRYPT MOTOR", 9, 0, MACHINE_DRIVER_MOTOR},
    {"3", "9-MTR-1", "HOUSE DIVERTER MOTOR", 9, 1, MACHINE_DRIVER_MOTOR},
    {"2", "9-MTR-2", "HOUSE RAMP MOTOR", 9, 2, MACHINE_DRIVER_MOTOR},
    {"1", "9-MTR-3", "TURRET MOTOR", 9, 3, MACHINE_DRIVER_MOTOR},
};

/* Drivers the game holds until an explicit release. Headless game start with
 * KIKI_LOG_NODEBUS (2026-10-03): 9-DR-5 CONTROL GATE and 8-DR-7 TRUNK LID each
 * fire as a 0x40 long form with a 15675 ms envelope and the game then ends them
 * with a single 0x4d CoilStop 3.3-3.8 s later (and releases both at boot).
 * Listing them keeps a longer hold from expiring at that envelope. 8-DR-6
 * GARAGE LOCK POST (1222 ms) and 9-DR-7 HOUSE LOCK (246 ms) are timed pulses. */
static const char *const elvira3_1_13_0_game_held_driver_addresses[] = {
    "9-DR-5", "8-DR-7", NULL};

/* Coin-door interlock: C24 rests open under the generic name rule ("COIN DOOR
 * INTERLOCK" is not "Power Interlock"). Unlike Black Knight: Sword of Rage,
 * this title shows no "* 48V DISABLED *" in attract, Guided Setup or play and
 * drives its coils with it open (captures 2026-10-03), so no rest_closed list. */

/* Lamp inventory — 151 placed (69 speaker-RGB tool-8 legs held out, -1=absent
 * node 7). cabinet tool 1 -> node 1; playfield tool 9/10 -> node 8/9 (-1); topper tool 11
 * -> node 10 by the same -1 rule, UNVERIFIED (optional topper, absent in every run, node 10 not
 * declared; the rows publish nothing). slot == physical led node (render lookup). */
static const machine_lamp_t elvira3_1_13_0_lamps[] = {
    {"1", "1-LP-0", "COIN ENABLE", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2", "START BUTTON", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "TOURNAMENT START BUTTON", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5", "LOCKDOWN BUTTON-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4", "LOCKDOWN BUTTON-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7", "LOCKDOWN BUTTON-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-50", "LEFT OUTLANE", 8, 50, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-51", "LEFT RETURN LANE", 8, 51, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-62", "RIGHT RETURN LANE", 8, 62, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-63", "RIGHT OUTLANE", 8, 63, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-49", "DIRECTOR'S CUT", 8, 49, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-60", "SHOOT AGAIN", 8, 60, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-56", "\"B\" LEVEL 1", 8, 56, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-57", "\"B\" LEVEL 2", 8, 57, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-58", "\"B\" LEVEL 3", 8, 58, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-59", "\"B\" LEVEL 4", 8, 59, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-53", "PHASE 1", 8, 53, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-54", "PHASE 2", 8, 54, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-55", "PHASE 3", 8, 55, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-52", "2X PLAYFIELD", 8, 52, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-61", "4X PLAYFIELD", 8, 61, MACHINE_LAMP_FEATURE},
    {"32", "9-LP-26", "LEFT 3-BANK BOT.", 9, 26, MACHINE_LAMP_FEATURE},
    {"33", "9-LP-25", "LEFT 3-BANK MID.", 9, 25, MACHINE_LAMP_FEATURE},
    {"34", "9-LP-24", "LEFT 3-BANK TOP", 9, 24, MACHINE_LAMP_FEATURE},
    {"36", "9-LP-27", "JUNK 1", 9, 27, MACHINE_LAMP_FEATURE},
    {"37", "9-LP-28", "JUNK 2", 9, 28, MACHINE_LAMP_FEATURE},
    {"38", "9-LP-29", "JUNK 3", 9, 29, MACHINE_LAMP_FEATURE},
    {"39", "9-LP-30", "JUNK 4", 9, 30, MACHINE_LAMP_FEATURE},
    {"40", "9-LP-31", "JUNK 5", 9, 31, MACHINE_LAMP_FEATURE},
    {"45", "8-LP-9", "RUN FOR YOUR LIFE", 8, 9, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-10", "SCREAM TEST", 8, 10, MACHINE_LAMP_FEATURE},
    {"47", "8-LP-11", "MAKEOUT MAYHEM", 8, 11, MACHINE_LAMP_FEATURE},
    {"48", "8-LP-12", "DANCE FEVER", 8, 12, MACHINE_LAMP_FEATURE},
    {"49", "8-LP-13", "POOL PARTY", 8, 13, MACHINE_LAMP_FEATURE},
    {"52", "8-LP-20", "GARG-OIL-GAUGE 1", 8, 20, MACHINE_LAMP_FEATURE},
    {"53", "8-LP-19", "GARG-OIL-GAUGE 2", 8, 19, MACHINE_LAMP_FEATURE},
    {"54", "8-LP-18", "GARG-OIL-GAUGE 3", 8, 18, MACHINE_LAMP_FEATURE},
    {"55", "8-LP-17", "GARG-OIL-GAUGE 4", 8, 17, MACHINE_LAMP_FEATURE},
    {"57", "8-LP-44", "RIGHT 3-BANK BOT.", 8, 44, MACHINE_LAMP_FEATURE},
    {"58", "8-LP-42", "RIGHT 3-BANK MID.", 8, 42, MACHINE_LAMP_FEATURE},
    {"59", "8-LP-41", "RIGHT 3-BANK TOP", 8, 41, MACHINE_LAMP_FEATURE},
    {"62", "9-LP-13", "LEFT LOOP ARROW-R", 9, 13, MACHINE_LAMP_RGB_R},
    {"63", "9-LP-14", "LEFT LOOP ARROW-G", 9, 14, MACHINE_LAMP_RGB_G},
    {"64", "9-LP-15", "LEFT LOOP ARROW-B", 9, 15, MACHINE_LAMP_RGB_B},
    {"65", "9-LP-9", "LEFT LOOP JACKPOT", 9, 9, MACHINE_LAMP_FEATURE},
    {"66", "9-LP-8", "LEFT LOOP 1", 9, 8, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-23", "LEFT LOOP 2", 9, 23, MACHINE_LAMP_FEATURE},
    {"70", "9-LP-20", "LEFT RAMP ARROW-R", 9, 20, MACHINE_LAMP_RGB_R},
    {"71", "9-LP-21", "LEFT RAMP ARROW-G", 9, 21, MACHINE_LAMP_RGB_G},
    {"72", "9-LP-22", "LEFT RAMP ARROW-B", 9, 22, MACHINE_LAMP_RGB_B},
    {"73", "9-LP-19", "LEFT RAMP JACKPOT", 9, 19, MACHINE_LAMP_FEATURE},
    {"74", "9-LP-18", "LEFT RAMP 1", 9, 18, MACHINE_LAMP_FEATURE},
    {"75", "9-LP-17", "LEFT RAMP 2", 9, 17, MACHINE_LAMP_FEATURE},
    {"76", "9-LP-16", "LEFT RAMP TRAILER", 9, 16, MACHINE_LAMP_FEATURE},
    {"79", "9-LP-33", "DROP TARGET ARROW-R", 9, 33, MACHINE_LAMP_RGB_R},
    {"80", "9-LP-34", "DROP TARGET ARROW-G", 9, 34, MACHINE_LAMP_RGB_G},
    {"81", "9-LP-35", "DROP TARGET ARROW-B", 9, 35, MACHINE_LAMP_RGB_B},
    {"82", "9-LP-36", "ATTIC ATTACK MULTIBALL", 9, 36, MACHINE_LAMP_FEATURE},
    {"83", "9-LP-37", "ADD-A-ZOMBIE MULTIBALL", 9, 37, MACHINE_LAMP_FEATURE},
    {"84", "9-LP-38", "WILD WOMEN MULTIBALL", 9, 38, MACHINE_LAMP_FEATURE},
    {"88", "9-LP-32", "HOUSE TARGET LEFT", 9, 32, MACHINE_LAMP_FEATURE},
    {"89", "9-LP-46", "HOUSE TARGET RIGHT", 9, 46, MACHINE_LAMP_FEATURE},
    {"90", "9-LP-39", "HOUSE ARROW-R", 9, 39, MACHINE_LAMP_RGB_R},
    {"91", "9-LP-40", "HOUSE ARROW-G", 9, 40, MACHINE_LAMP_RGB_G},
    {"92", "9-LP-41", "HOUSE ARROW-B", 9, 41, MACHINE_LAMP_RGB_B},
    {"93", "9-LP-42", "HOUSE JACKPOT", 9, 42, MACHINE_LAMP_FEATURE},
    {"94", "9-LP-43", "EXTRA BALL", 9, 43, MACHINE_LAMP_FEATURE},
    {"95", "9-LP-44", "HOUSE 1", 9, 44, MACHINE_LAMP_FEATURE},
    {"96", "9-LP-45", "HOUSE 2", 9, 45, MACHINE_LAMP_FEATURE},
    {"99", "9-LP-47", "FOR SALE/WILD MARKET VALUE", 9, 47, MACHINE_LAMP_FEATURE},
    {"104", "9-LP-56", "LEFT TOP LANE", 9, 56, MACHINE_LAMP_FEATURE},
    {"105", "9-LP-57", "RIGHT TOP LANE", 9, 57, MACHINE_LAMP_FEATURE},
    {"111", "9-LP-53", "RIGHT RAMP ARROW-R", 9, 53, MACHINE_LAMP_RGB_R},
    {"112", "9-LP-54", "RIGHT RAMP ARROW-G", 9, 54, MACHINE_LAMP_RGB_G},
    {"113", "9-LP-55", "RIGHT RAMP ARROW-B", 9, 55, MACHINE_LAMP_RGB_B},
    {"114", "8-LP-22", "RIGHT RAMP JACKPOT", 8, 22, MACHINE_LAMP_FEATURE},
    {"115", "8-LP-21", "RIGHT RAMP 1", 8, 21, MACHINE_LAMP_FEATURE},
    {"116", "8-LP-14", "RIGHT RAMP TRAILER", 8, 14, MACHINE_LAMP_FEATURE},
    {"119", "8-LP-23", "CRYPT TARGET LEFT", 8, 23, MACHINE_LAMP_FEATURE},
    {"120", "8-LP-48", "CRYPT TARGET RIGHT", 8, 48, MACHINE_LAMP_FEATURE},
    {"121", "8-LP-45", "CRYPT ARROW-R", 8, 45, MACHINE_LAMP_RGB_R},
    {"122", "8-LP-46", "CRYPT ARROW-G", 8, 46, MACHINE_LAMP_RGB_G},
    {"123", "8-LP-47", "CRYPT ARROW-B", 8, 47, MACHINE_LAMP_RGB_B},
    {"124", "8-LP-15", "CRYPT JACKPOT", 8, 15, MACHINE_LAMP_FEATURE},
    {"125", "8-LP-16", "CRYPT 1", 8, 16, MACHINE_LAMP_FEATURE},
    {"129", "8-LP-33", "RIGHT LOOP ARROW-R", 8, 33, MACHINE_LAMP_RGB_R},
    {"130", "8-LP-34", "RIGHT LOOP ARROW-G", 8, 34, MACHINE_LAMP_RGB_G},
    {"131", "8-LP-35", "RIGHT LOOP ARROW-B", 8, 35, MACHINE_LAMP_RGB_B},
    {"132", "8-LP-36", "RIGHT LOOP JACKPOT", 8, 36, MACHINE_LAMP_FEATURE},
    {"133", "8-LP-37", "RIGHT LOOP 1", 8, 37, MACHINE_LAMP_FEATURE},
    {"134", "8-LP-38", "RIGHT LOOP 2", 8, 38, MACHINE_LAMP_FEATURE},
    {"138", "8-LP-24", "HOUSE WINDOW 1", 8, 24, MACHINE_LAMP_FEATURE},
    {"139", "8-LP-25", "HOUSE WINDOW 2", 8, 25, MACHINE_LAMP_FEATURE},
    {"140", "8-LP-26", "HOUSE WINDOW 3", 8, 26, MACHINE_LAMP_FEATURE},
    {"141", "8-LP-27", "HOUSE WINDOW 4", 8, 27, MACHINE_LAMP_FEATURE},
    {"142", "8-LP-28", "HOUSE WINDOW 5", 8, 28, MACHINE_LAMP_FEATURE},
    {"143", "8-LP-29", "HOUSE WINDOW 6", 8, 29, MACHINE_LAMP_FEATURE},
    {"144", "8-LP-30", "HOUSE WINDOW 7", 8, 30, MACHINE_LAMP_FEATURE},
    {"145", "8-LP-31", "HOUSE WINDOW 8", 8, 31, MACHINE_LAMP_FEATURE},
    {"146", "8-LP-32", "HOUSE WINDOW 9", 8, 32, MACHINE_LAMP_FEATURE},
    {"147", "8-LP-39", "HOUSE WINDOW 10", 8, 39, MACHINE_LAMP_FEATURE},
    {"148", "8-LP-40", "HOUSE TURRET", 8, 40, MACHINE_LAMP_FEATURE},
    {"150", "8-LP-3", "LEFT FLOOD-R", 8, 3, MACHINE_LAMP_RGB_R},
    {"151", "8-LP-4", "LEFT FLOOD-G", 8, 4, MACHINE_LAMP_RGB_G},
    {"152", "8-LP-5", "LEFT FLOOD-B", 8, 5, MACHINE_LAMP_RGB_B},
    {"153", "9-LP-3", "RIGHT FLOOD-R", 9, 3, MACHINE_LAMP_RGB_R},
    {"154", "9-LP-4", "RIGHT FLOOD-G", 9, 4, MACHINE_LAMP_RGB_G},
    {"155", "9-LP-5", "RIGHT FLOOD-B", 9, 5, MACHINE_LAMP_RGB_B},
    {"170", "1-LP-1", "COIN DOOR GI", 1, 1, MACHINE_LAMP_GI},
    {"171", "8-LP-0", "LOWER PLAYFIELD GI", 8, 0, MACHINE_LAMP_GI},
    {"172", "8-LP-1", "SHOOTER LANE GI", 8, 1, MACHINE_LAMP_GI},
    {"173", "8-LP-2", "MID PLAYFIELD GI", 8, 2, MACHINE_LAMP_GI},
    {"174", "9-LP-0", "UPPER PLAYFIELD GI", 9, 0, MACHINE_LAMP_GI},
    {"175", "9-LP-1", "BACKPANEL PLAYFIELD GI", 9, 1, MACHINE_LAMP_GI},
    {"180", "9-LP-60", "LEFT POP BUMPER", 9, 60, MACHINE_LAMP_FEATURE},
    {"181", "9-LP-61", "RIGHT POP BUMPER", 9, 61, MACHINE_LAMP_FEATURE},
    {"182", "9-LP-62", "BOTTOM POP BUMPER", 9, 62, MACHINE_LAMP_FEATURE},
    {"183", "9-LP-63", "POP BUMPER FLASH", 9, 63, MACHINE_LAMP_FLASHER},
    {"184", "9-LP-48", "RIGHT RAMP FLASH", 9, 48, MACHINE_LAMP_FLASHER},
    {"185", "9-LP-50", "CRYPT FLASH", 9, 50, MACHINE_LAMP_FLASHER},
    {"186", "9-LP-49", "CRYPT VUK FLASH", 9, 49, MACHINE_LAMP_FLASHER},
    {"187", "9-LP-51", "TRUNK FLASH", 9, 51, MACHINE_LAMP_FLASHER},
    {"188", "9-LP-52", "LOWER LEFT RAMP FLASH", 9, 52, MACHINE_LAMP_FLASHER},
    {"189", "8-LP-8", "GAPPA ANGRY FLASH", 8, 8, MACHINE_LAMP_FLASHER},
    {"190", "8-LP-43", "JUMP AROUND FLASH", 8, 43, MACHINE_LAMP_FLASHER},
    {"191", "8-LP-6", "LOCK FLASH", 8, 6, MACHINE_LAMP_FLASHER},
    {"192", "9-LP-58", "CELLAR FLASH", 9, 58, MACHINE_LAMP_FLASHER},
    {"193", "9-LP-7", "MOON", 9, 7, MACHINE_LAMP_FEATURE},
    {"194", "9-LP-6", "SKILL SHOT", 9, 6, MACHINE_LAMP_FEATURE},
    {"195", "8-LP-7", "LOWER RIGHT RAMP FLASH", 8, 7, MACHINE_LAMP_FLASHER},
    /* The manual's 3.5 Motor Reference addresses its five motors to LP lines,
       but the CPU does not drive those lines itself: node 9's motor block runs
       them (selectors 0-3 in the driver table above, wire-verified 2026-10-02).
       The lines therefore stay id-less, as Batman 66's motor lines do, and the
       mechs publish through their MACHINE_DRIVER_MOTOR rows. */
    {"", "9-LP-2", "TURRET MOTOR (MOTOR BLOCK 3)", 9, 2, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-12", "HOUSE RAMP MOTOR (MOTOR BLOCK 2)", 9, 12, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-11", "HOUSE DIVERTER MOTOR (MOTOR BLOCK 1)", 9, 11, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-10", "CRYPT MOTOR 1 (MOTOR BLOCK 0)", 9, 10, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-59", "CRYPT MOTOR 2 (MOTOR BLOCK 0)", 9, 59, MACHINE_LAMP_DIGITAL},
    {"200", "10-LP-1", "TOPPER GARGOYLE LEFT 1 (X2)", 10, 1, MACHINE_LAMP_FEATURE},
    {"201", "10-LP-2", "TOPPER GARGOYLE LEFT 2 (X2)", 10, 2, MACHINE_LAMP_FEATURE},
    {"202", "10-LP-3", "TOPPER GARGOYLE LEFT 3", 10, 3, MACHINE_LAMP_FEATURE},
    {"203", "10-LP-4", "TOPPER GARGOYLE LEFT 4", 10, 4, MACHINE_LAMP_FEATURE},
    {"204", "10-LP-5", "TOPPER GARGOYLE LEFT 5", 10, 5, MACHINE_LAMP_FEATURE},
    {"205", "10-LP-6", "TOPPER SKULL LEFT EYES (X2)", 10, 6, MACHINE_LAMP_FEATURE},
    {"206", "10-LP-7", "TOPPER CENTER 1", 10, 7, MACHINE_LAMP_FEATURE},
    {"207", "10-LP-8", "TOPPER CENTER 2", 10, 8, MACHINE_LAMP_FEATURE},
    {"208", "10-LP-9", "TOPPER CENTER 3", 10, 9, MACHINE_LAMP_FEATURE},
    {"209", "10-LP-10", "TOPPER GARGOYLE RIGHT 1 (X2)", 10, 10, MACHINE_LAMP_FEATURE},
    {"210", "10-LP-11", "TOPPER GARGOYLE RIGHT 2 (X2)", 10, 11, MACHINE_LAMP_FEATURE},
    {"211", "10-LP-12", "TOPPER GARGOYLE RIGHT 3", 10, 12, MACHINE_LAMP_FEATURE},
    {"212", "10-LP-13", "TOPPER GARGOYLE RIGHT 4", 10, 13, MACHINE_LAMP_FEATURE},
    {"213", "10-LP-14", "TOPPER GARGOYLE RIGHT 5", 10, 14, MACHINE_LAMP_FEATURE},
    {"214", "10-LP-15", "TOPPER SKULL RIGHT EYES (X2)", 10, 15, MACHINE_LAMP_FEATURE},
    {"215", "10-LP-0", "TOPPER LID GI", 10, 0, MACHINE_LAMP_GI},
};

/* Ball accounting from this ELF, derived against The Beatles Diamond 1.29.0
 * (each Beatles function's anchor reproduces its committed value first). The
 * cardinality word 0x5aadbc is 9, including invalid row 0; rows 1-8 at
 * 0x8243b8 (stride 0x28, name pointer +0x1c) are TROUGH, AUTO PLUNGER, TRUNK,
 * GARAGE, HOUSE and CELLAR LOCKUP, CRYPT LOCKUP and HAND OF FATE PHANTOM.
 * Loop 0x3ca098 (twin of Beatles 0x1fa58c) forms the count word and table;
 * tick 0x3ca2e0 (twin of 0x1fa7d4) forms the table at the same +0x04.
 * Installed-ball consumers 0x3cb39c / 0x3cb480 (twins of 0x1fb8e4 / 0x1fb9c8)
 * resolve 0x7da686. The update 0x3cdc9c is Beatles 0x1fe1b0 with its head
 * edited (chunkfind 9/13 windows; identical 10-word prologue apart from the
 * table literal): it forms the table at +0x08/+0xd4 as Beatles does, and its
 * later code sits 0x18 further on, so increment/decrement commit
 * strb r3,[r4,#0x17] at 0x3ce0cc / 0x3ce138 (Beatles +0x418/+0x484) and the
 * phase halfword 0x88ddb2 is read at +0x3b8 (Beatles +0x3a0). Consumer
 * 0x1be28, the full-body twin of Beatles 0x1b298, reads the same halfword at
 * the same +0xf8. No independently proven personality bitmap is needed. */
static const machine_start_diag_profile_t elvira3_1_13_0_start_diag = {
    .phase_mask_va = 0x88ddb2ULL,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x7da686ULL,
    .device_table_va = 0x8243b8ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 8,
    .device_update_va = 0x3cdc9cULL,
    .device_increment_va = 0x3ce0ccULL,
    .device_decrement_va = 0x3ce138ULL,
    .device_tick_va = 0x3ca2e0ULL,
    .verified = 1,
};

/* Cooperative event queue, derived against The Beatles Diamond 1.29.0:
 * procDispatch 0x42d7f4, link 0x42d9dc and membership 0x42e468 (full-body
 * twins of Beatles 0x1ab444 / 0x1ab62c / 0x1ac098) form state 0x8e46f8 at the
 * same offsets (Beatles control: 0x5b5d00). The constructor 0x42dc2c is edited
 * (no twin): it clears head/current/tail (+0x00/+0x04/+0xd0), sets free at
 * +0xd4 and steps entries by 0x100 (mov r2,#0x100; add r4,r4,#0x100), not
 * Beatles' 0x110; its prev/next stores land at the same +0x78/+0x84 relative to
 * each entry. The twinned link/dispatch bodies keep the shared
 * previous/next/ticks offsets. */
static const machine_event_queue_profile_t elvira3_1_13_0_event_queue = {
    .queue_state_va = 0x8e46f8ULL,
    .queue_state_size = 0xdc,
    .head_ptr_off = 0x00,
    .current_ptr_off = 0x04,
    .tail_ptr_off = 0xd0,
    .free_ptr_off = 0xd4,
    .entry_size = 0x100,
    .entry_id_off = 0x00,
    .entry_flags_off = 0x02,
    .entry_previous_off = 0x80,
    .entry_next_off = 0x84,
    .entry_ticks_off = 0x88,
    .verified = 1,
};

/* Shared legacy operator-page display pipeline: unique full-body twins of The
 * Beatles Diamond 1.29.0's points (themselves derived from Deadpool LE 1.16.0);
 * sprite_draw+0x19c calls set_matrix4 here as in Beatles (bl 0xeb000d47). */
static const machine_guest_trace_point_t elvira3_1_13_0_trace_points[] = {
    {"page_clear",   0x46caa4ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_text",    0x309598ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_publish", 0x46bf84ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_blit",    0x4d49ccULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"img_attach",   0x31af8cULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"sprite_draw",  0x56ce24ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"set_matrix4",  0x5704e4ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

static const machine_guest_trace_profile_t elvira3_1_13_0_trace_profile = {
    .points = elvira3_1_13_0_trace_points,
    .point_count = sizeof(elvira3_1_13_0_trace_points) / sizeof(elvira3_1_13_0_trace_points[0]),
    .verified = 1,
};

/* Operator-page surface probes, Beatles' diagnostic contract: constructor
 * 0x46c0b8 (full-body twin of Beatles 0x1347c4) loads the display manager
 * 0x906558 at +0x18 and stores the image cell 0x8e85d0 at +0x64 (Beatles
 * 0x5b1830 / 0x5938a8); surface width/height are manager +0x98/+0x9c. Image
 * constructor 0x4d4660 (twin of Beatles 0x335d6c) keeps the sprite at +0x30
 * and float width/height at +0x0c/+0x10; probes expose raw u32 float bits. */
static const machine_profile_probe_t elvira3_1_13_0_probes[] = {
    {"dmd_surface_w", 0x9065f0ULL, {0, 0, 0},       0, 4, 0, 0, 0, NULL, 0},
    {"dmd_surface_h", 0x9065f4ULL, {0, 0, 0},       0, 4, 0, 0, 0, NULL, 0},
    {"dmd_sprite_w",  0x8e85d0ULL, {0, 0x30, 0x0c}, 2, 4, 0, 0, 0, NULL, 0},
    {"dmd_sprite_h",  0x8e85d0ULL, {0, 0x30, 0x10}, 2, 4, 0, 0, 0, NULL, 0},
};

static const machine_profile_probe_profile_t elvira3_1_13_0_probe_profile = {
    .probes = elvira3_1_13_0_probes,
    .probe_count = sizeof(elvira3_1_13_0_probes) / sizeof(elvira3_1_13_0_probes[0]),
    .verified = 1,
};

/* The crypt's three cam contacts, home first: CRYPT MOTOR SW 1 (77, 9-SW-9),
 * SW 2 (78, 9-SW-10), SW 3 (79, 9-SW-3). The Configure names 77 and 79 as home
 * and away, and boot sends Go to 78 toward away, so 78 lies between them; the
 * home..away bit run (9-SW-3..9) would reject 78 and read the right loop, house
 * ramp down, right ramp exit and crypt VUK switches as positions. */
static const machine_motor_block_positions_t elvira3_1_13_0_motor_block_positions[] = {
    {9, 0, 3, {9, 10, 3, 0}},
};

/* Radium::Text vtable slot 41 and Render prologue, verified against the
 * ELVIRA3/1.13.0 game ELF. */
static const machine_radium_text_profile_t elvira3_1_13_0_radium_text = {
    .render_va = 0x51a2e8ULL,
    .vtable_address_point_va = 0x7d56d8ULL,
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

/* Exact-image static startup proof: STARTUP_READINESS.md. Native pending. */
static const machine_startup_profile_t elvira3_1_13_0_startup = {
    .game_sha256 = "e1bc1ea7d1b3a110fcb083374e03e2fecaf7556d1c5b04500b9da6797cfcfc38",
    .initialization_entry_va = 0x1f676cULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x20f360ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x3cb7c4ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x3cb9fcULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x4e0290ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .node_flags_va = 0x88b320ULL,
    .node_state_va = 0x88b404ULL,
    .boot_complete_va = 0x88ad7cULL,
    .factory_bitmap_pointer_va = 0x893630ULL,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .bitmap_size = 10,
    .verified = 1,
};

const machine_profile_t elvira3_1_13_0_profile = {
    .profile_id = "ELVIRA3/1.13.0",
    .startup = &elvira3_1_13_0_startup,
    .game_id = "ELVIRA3",
    .game_version = "1.13.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "ELVIRA3 1.13.0",
    .game_dir_name = "elvira3",
    .stern_model_code = "J2",        /* boot broadcast 000000-J2-... (headless, 2026-10-02); factory-serial caveat */
    .stern_game_number = "500-55J1-01", /* the LE/Premium manual's own number; its code differs from the broadcast */
    .machine_configuration_code = "J2",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = elvira3_1_13_0_switches,
    .switch_count = sizeof(elvira3_1_13_0_switches)/sizeof(elvira3_1_13_0_switches[0]),
    /* drivers.motor_position_feedback: not applicable. Every Elvira motor is a
     * node-9 motor-block mech (see the driver table), not a driver-line DC cam
     * motor; the crypt's contacts are served by motor_block_switch_targets. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .game_held_driver_addresses = elvira3_1_13_0_game_held_driver_addresses,
    .drivers = elvira3_1_13_0_drivers,
    .driver_count = sizeof(elvira3_1_13_0_drivers)/sizeof(elvira3_1_13_0_drivers[0]),
    .lamps = elvira3_1_13_0_lamps,
    .lamp_count = sizeof(elvira3_1_13_0_lamps)/sizeof(elvira3_1_13_0_lamps[0]),
    .switch_anchors = &elvira3_1_13_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &elvira3_1_13_0_frame_timer,
    .radium_text = &elvira3_1_13_0_radium_text,
    .nodebus = &elvira3_1_13_0_nodebus,
    .patches = &elvira3_1_13_0_patch_profile,
    .eeprom_marker_repairs = elvira3_1_13_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(elvira3_1_13_0_eeprom_marker_repairs) / sizeof(elvira3_1_13_0_eeprom_marker_repairs[0]),
    .start_diag = &elvira3_1_13_0_start_diag,
    .event_queue = &elvira3_1_13_0_event_queue,
    .profile_probes = &elvira3_1_13_0_probe_profile,
    .guest_trace = &elvira3_1_13_0_trace_profile,
    /* 1: the crypt's Configure names home 9-SW-9 and away 9-SW-3 and its Go
     * targets a switch (KIKI_TRACE_MOTOR, 2026-10-02). Selectors 1-3 name one
     * away switch per move, retargeted by a fresh Configure before each Away;
     * the house ramp's references carry bit 7, which the pinnode firmware's
     * evaluator (0x40e0) reads as "arrive when the switch opens". Each motor
     * publishes +1 while it runs. The host owns every position switch:
     * 77-79 (crypt), 52/53 (diverter), 49/50 (ramp), 57-60 (turret). */
    .motor_block_switch_targets = 1,
    .motor_block_positions = elvira3_1_13_0_motor_block_positions,
    .motor_block_position_count = sizeof(elvira3_1_13_0_motor_block_positions) / sizeof(elvira3_1_13_0_motor_block_positions[0]),
};
