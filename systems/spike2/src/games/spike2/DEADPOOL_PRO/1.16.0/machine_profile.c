/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

#include "games/spike2/DEADPOOL_PRO/1.16.0/machine_profile.h"

/* Deadpool PRO 1.16.0 -- Stern Spike 2 (armhf ELF32 EXEC, image base 0x8000;
 * code VA = file offset + 0x8000, RW VA = file offset + 0x10000; game_base
 * resolves to 0). Exact ELF SHA-256 prefix 9ef129ff1586ca96 (6873932 bytes).
 *
 * Derived on 2026-09-07 against the committed DEADPOOL_LE/1.16.0 profile as
 * the reference (LE ELF 3266c93ddac2f8dc). The two editions ship the same
 * point release, byte-identical netbridge 0.5.0, conagent, and every 1.33.0
 * node .hex; ONLY the game binary differs, and it is a distinct build: every
 * function moved, so no LE RVA is carried forward. Each function below is a
 * unique whole-body masked twin of the LE function (tools/portgen/twincheck.py
 * find, armhf), and every data anchor was read at the same instruction offset
 * inside the twin after the same resolver reproduced the LE's committed value
 * as a control (tools/portgen/anchscan.py / dxref.py / blscan.py). Anything
 * that did not pass that bar is left 0 / fail-closed rather than guessed. */

/* Switch-subsystem anchors. read_switch_state 0x306acc and translate_switch
 * 0x307668 are the unique twins of the LE's 0x27ef60 / 0x27fafc (14/14 and
 * 103/103 insns); the read->translate gap is 0xb9c in both editions, as in
 * Godzilla and D&D. Data anchors from the twins' own movw/movt pairs, confirmed
 * against the Binary Ninja pseudo-C of THIS binary:
 *   read_switch_state: `if (arg1 < data_6f0684)` -> DIRECT u32 count cell;
 *                      `*(data_6eb8ac + (arg1<<5) + 0x18)` -> array ptr.
 *   translate_switch:  `r5_1 = ((chan*5)<<5) + 0x6eb8d0` -> per-channel idle
 *                      base, channel stride 0xa0; idle_base = array_ptr + 0x24
 *                      (the LE holds the same relation: 0x72da18 / 0x72da3c).
 * switch_ok_gate left 0 for the LE's reason: the twin returns a fault code, not
 * a 1=OK boolean. */
static const machine_switch_anchors_t deadpool_pro_1_16_0_switch_anchors = {
    .switch_array_ptr_va  = 0x6eb8acULL,
    .switch_count_ptr_va  = 0x6f0684ULL,
    .channel_idle_base_va = 0x6eb8d0ULL,
    .channel_idle_stride  = 0xa0ULL,
    .read_switch_state_va = 0x306accULL,
    .translate_switch_va  = 0x307668ULL,
    .switch_ok_gate_va    = 0,
};

/* Frame timer. REQUIRED for boot on the portable runtime (the ARM32
 * timer_create emulation refuses a SIGEV_THREAD request that does not match).
 * Both values come from the guest's own timer_create caller: the LE's caller
 * 0x15f158 forms the LE argument 0x731280 at +0x70 and the LE callback 0x15dbc0
 * at +0x74 (the only code site that forms that callback as data); its unique
 * twin here, 0x151fec (50/50 insns), forms 0x6e77a0 at +0x70 and 0x150a54 at
 * +0x74, and 0x150a54 is independently the unique twin of the LE callback
 * (38/38 insns). Confirm on the first --debug boot against the runtime's
 * `[arm32-timer] request ... callback= argument=` trace line. */
static const machine_frame_timer_profile_t deadpool_pro_1_16_0_frame_timer = {
    .callback_va = 0x150a54ULL,
    .callback_argument_va = 0x6e77a0ULL,
    .verified = 1,
};

/* Radium text render hook. render 0x4d6120 is the unique twin of the LE's
 * 0x4d74c0 and its first 32 bytes are byte-identical (the signature below).
 * The vtable address point is the slot layout's anchor: the render pointer sits
 * at +0x9c of the text class vtable in both editions (LE 0x6365fc - 0x636560,
 * PRO 0x63475c - 0x6346c0), the word before the address point is the typeinfo
 * pointer in both (LE 0x636548, PRO 0x6346a8), and slot 0 of the PRO vtable
 * (0x4d8004) is the unique twin of the LE's slot 0 (0x4d93a4, 278/278 insns). */
static const machine_radium_text_profile_t deadpool_pro_1_16_0_radium_text = {
    .render_va = 0x4d6120ULL,
    .vtable_address_point_va = 0x6346c0ULL,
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

/* Read-only ball accounting. The installed-ball byte 0x63a58c is formed at
 * +0x0 of both balls-in-game accessor twins (0x3eb9b4 / 0x3eba98, twins of the
 * LE's 0x2a3080 / 0x2a3164, which both form the LE's 0x63c484). The device
 * table 0x660640 was located by its name-pointer column: the only data word
 * holding the "Trough" string pointer inside a 0x28-stride run is 0x660684
 * (= row 1 + 0x1c), the row-0 sentinel names "INVALID", and rows 1..5 are the
 * same five Deadpool devices as the LE (Trough, AUTO PLUNGER, CENTER EJECT,
 * MULTIBALL LOCKUP, LIL DEADPOOL LOCKUP), so the Pro keeps the Lil Deadpool
 * lock device. The same layout check reproduces the LE's 0x662824 from the
 * LE's "Trough" pointer at 0x662868. Phase/personality and event commit
 * addresses stay unset for the LE's reason (not needed for the read-only
 * snapshot). */
static const machine_start_diag_profile_t deadpool_pro_1_16_0_start_diag = {
    .phase_mask_va = 0,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x63a58cULL,
    .device_table_va = 0x660640ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 5,
    .device_update_va = 0,
    .device_increment_va = 0,
    .device_decrement_va = 0,
    .device_tick_va = 0,
    .verified = 1,
};

/* Spike 2 node topology: {slot, chip_id, role}. The Pro service manual
 * (DEADPOOL PRO #500-55K1-01, manual #780-50K1-00) lists nodes 0 (CPU), 1
 * (cabinet), 8 (lower playfield 48V driver, with 8A trough opto receiver and
 * 8B/8C LED sub-boards) and 9 (playfield 48V core driver, with 9A/9B LED
 * sub-boards); there is no node 10 SPI servo and no topper node. Node 4 is
 * the Insider Connected QR reader the 1.16.0 software polls on both editions
 * (the LE declares it the same way); it carries the QR_READER role the offline
 * gate needs. Every chip_id is present in this binary's lpc_chip_vtable.
 * A headless KIKI_LOG_NODEBUS census (2026-09-07) probed nodes 0-31 and then
 * drove LED output frames (cmd 0x84/0x85) to exactly nodes 1, 4, 8 and 9,
 * with no reflash frames. */
static const machine_nodebus_slot_t deadpool_pro_1_16_0_nodebus_slots[] = {
    {0,  0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4,  0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* Nodebus. lpc_chip_vtable 0x5e19b8: the LE's 28-record chip-id column at
 * stride 0x1c matches at exactly one site in this binary, all 28 chip ids and
 * key2 words value-identical, and the 29th word is the same .rodata that
 * follows the LE table, so the count stays 28.
 * node_status_ok_patch_va 0x200dc0 is the `mov r3,#7` (word 0xe3a03007, read
 * live) at +0x80 of the classifier twin 0x200d40 (LE 0x2565a0 -> 0x256620,
 * 129/129 insns); the shim rewrites 0x07->0x02 so present nodes classify Ok.
 * node_record_base_va 0x6e9ad8 is the table returned by the accessor twin
 * 0x2ffdf0 (LE 0x30b538 -> 0x731770; pseudo-C `&data_6e9ad8 + arg1 * 0xe0`,
 * arg1 <= 0x1f). node_send_counter_va 0x754bbc is the literal loaded at +0x0
 * of the counter-clear twin 0x519c30 (LE 0x51afd0 -> 0x7571b4). firmware_v
 * matches the loaded node firmware 1.33.0. firmware_list_head_va and
 * slot_serials remain xref-invisible and stay 0 / fail-closed, as in the LE.
 * runtime_offsets_verified = 0 (only wakes the tech-alert reader). */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t deadpool_pro_1_16_0_nodebus = {
    .node_record_base_va         = 0x6e9ad8ULL,
    .node_record_stride          = 0xe0ULL,
    .node_send_counter_va        = 0x754bbcULL,
    .node_status_ok_patch_va     = 0x200dc0ULL,
    .lpc_chip_vtable_va          = 0x5e19b8ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = deadpool_pro_1_16_0_nodebus_slots,
    .populated_slot_count = sizeof(deadpool_pro_1_16_0_nodebus_slots) /
                            sizeof(deadpool_pro_1_16_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-Key DRM bypass. The factory-key query twin is 0x453ebc (LE
 * 0x2b1aa8, 20/20 insns; pseudo-C reads EEPROM slave 0x50 offset 0x40 length
 * 0xc0). blscan.py first reproduced the LE's five committed sites and words
 * exactly, then enumerated exactly five BL callers here; bl_expected is the
 * live word at each site. */
static const machine_bl_patch_t deadpool_pro_1_16_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x2048ccULL, 0xeb093d7au},
    {"factory_key_gate_2", 0x22c2a4ULL, 0xeb089f04u},
    {"factory_key_gate_3", 0x2e95d4ULL, 0xeb05aa38u},
    {"factory_key_gate_4", 0x487c7cULL, 0xebff308eu},
    {"factory_key_gate_5", 0x4a1ef4ULL, 0xebfec7f0u},
};

/* SD-validation bypass, same four-word shape as the LE (readers clear the boot
 * gate, the setter keeps the validator's error byte clean). The generic latch
 * accessor (`ldrb r0,[r0,#5]; bx lr`) has four byte-twins here; 0x4445c8 is
 * pinned by three converging lines: it is the only candidate with BL callers
 * (three, matching the LE's three), its +0x9f4 (0x444fbc) is itself one of the
 * two sequence twins, and its +0x10c0 (0x445688) is the setter site inside the
 * setter function 0x4453f4, which chunkfind voted 6/7 windows with a
 * 130-insn byte-identical head (its whole-body twin fails because the setter
 * body was edited between editions). All four words were read live and match
 * the LE's patch shapes.
 *
 * Insider Connected "Game validation error, Update SD card" banner: the same
 * two-word fix as the LE. The display-update state machine body twin is
 * 0x328894 (LE 0x2c2074, 46/46 insns); the raise call sits at the same +0x7c,
 * 0x328910, and its live word 0xebfef779 decodes as `bl 0x2e66fc`, the raiser
 * twin (LE 0x39b68c, 42/42 insns). The raiser's arg=4 arm `mov r4,#0x200`
 * is at the same +0xa8, 0x2e67a4 (word 0xe3a04c02 read live). */
static const machine_word_patch_t deadpool_pro_1_16_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",    0x4445c8ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1",  0x444fbcULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x444fc0ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter",   0x445688ULL, 0xe3a03001u, 0xe3a03000u},
    {"insider_connected_validation_banner_gate", 0x328910ULL, 0xebfef779u, 0xe1a00000u},
    {"insider_connected_validation_banner_bit",  0x2e67a4ULL, 0xe3a04c02u, 0xe3a04000u},
};

/* Local-IC-only Radium notification arms inside the same raiser twin
 * 0x2e66fc: arg 0 -> not-registered bit at +0x60, arg 1 -> offline bit at
 * +0x6c (the LE's 0x39b6ec / 0x39b6f8); both words read live. */
static const machine_word_patch_t deadpool_pro_1_16_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x2e675cULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x2e6768ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t deadpool_pro_1_16_0_patch_profile = {
    .factory_config_bl_sites = deadpool_pro_1_16_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(deadpool_pro_1_16_0_factory_config_bl_sites) /
                                    sizeof(deadpool_pro_1_16_0_factory_config_bl_sites[0]),
    .runtime_word_patches = deadpool_pro_1_16_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(deadpool_pro_1_16_0_runtime_word_patches) /
                                sizeof(deadpool_pro_1_16_0_runtime_word_patches[0]),
    .local_ic_word_patches = deadpool_pro_1_16_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(deadpool_pro_1_16_0_local_ic_word_patches) /
                                 sizeof(deadpool_pro_1_16_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided Setup completion marker -- structural, not an address. The writer
 * twin 0x20a2b0 (LE 0x38c9a4, 35/35 insns) writes {language, 2, checksum16_le}
 * to EEPROM slave 0x50 offset 0x140, the same shape as the LE. */
static const machine_eeprom_marker_repair_t deadpool_pro_1_16_0_eeprom_marker_repairs[] = {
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

/* Inventory -- mined from THIS binary's master table (0x67bb78, 597 records)
 * and per-class object arrays by tools/profilegen/build_inventory.py
 * (lamps obj 0x677ea0, drivers 0x677aa8, switches 0x67ab5c), then reconciled
 * row by row against the Pro service manual's 3.2 Driver, 3.3 Switch and 3.4
 * Light references (manual 780-50K1-00). The binary inventory is the LE's
 * minus exactly the LE-only hardware: the two 4-bank drop-target reset coils,
 * the Up/Down ramp kick and hold coils, and the disco-ball flasher and motor
 * lines. Every remaining wire address the manual lists is present and every
 * binary row that the manual does not list is held out (below).
 *
 * Board->node map: the manual's wire addresses settle it without a runtime
 * dump -- Trough 8-DR-1, Left Outlane 8-SW-17, (D)EAD 9-LP-8 -- so the
 * binary's tool boards 9/10 are nodes 8/9 (-1, the same map the LE reconciled
 * live), cabinet 0/1 are unchanged. Tool board 8 (69 Speaker RGB lamps, the
 * backbox HDMI-WS2812 strip) and tool board 11 (the optional topper: three
 * Motor position switches, 15 LED/motor lines) are held out: neither appears
 * in the Pro manual and no node is declared for them. Manual names replace
 * the binary's labels where the binary's are wrong or edition-specific: the
 * four outlane/return-lane rollovers (binary "(B)OOM..BOO(M)", the same
 * correction the LE needed), the DEAD/POOL stand-up TARGET rows (the LE has
 * drop targets there), 28 "Shooter Lane 2" (the LE's Up/Down Ramp rollover),
 * 52 Super Jackpot Target, 43 Lower Inside Loop, and the four top lanes 67-70
 * / lamps 115-116 that the binary still calls BAM!. Row 51 "Lil Deadpool
 * Drop Reset" is in the binary but not in the manual (the LE manual omits it
 * too, and it joined the LE's live dump cleanly), so it is kept.
 *
 * sw_id_runtime is the 1-based class-1 master-table order; the same rule
 * applied to the LE binary reproduces all 87 of the LE's live-reconciled ids
 * (control run 2026-09-07). Counts: 84 switches / 18 drivers / 113 lamps
 * (the manual lists 83 / 18 / 113). 0 (node,idx) collisions. */
static const machine_switch_t deadpool_pro_1_16_0_switches[] = {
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
    {"80", "1-SW-2", "Action Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"93", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"83", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"84", "1-SW-12", "Tournament Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"91", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"86", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"88", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"87", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"89", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"90", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"92", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"94", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"48", "8-SW-0", "Left Lil Deadpool Drop", 8, 0, 46},
    {"49", "8-SW-1", "Middle Lil Deadpool Drop", 8, 1, 47},
    {"50", "8-SW-2", "Right Lil Deadpool Drop", 8, 2, 48},
    {"51", "8-SW-3", "Lil Deadpool Drop Reset", 8, 3, 49},
    {"53", "8-SW-8", "Lil Deadpool Target", 8, 8, 50},
    {"44", "8-SW-9", "Hellhouse Eject", 8, 9, 51},
    {"54", "8-SW-10", "Lil Deadpool Lock Opto", 8, 10, 52},
    {"39", "8-SW-11", "Dazzler Spinner", 8, 11, 53},
    {"43", "8-SW-12", "Lower Inside Loop", 8, 12, 54},
    {"42", "8-SW-13", "Left Ramp Opto", 8, 13, 55},
    {"55", "8-SW-15", "Right Katana Lane Opto", 8, 15, 56},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 57},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 58},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 59},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 60},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 61},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 62, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 63, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"27", "8-SW-28", "Shooter Lane", 8, 28, 64},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 65},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 66},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 67},
    {"20", "8-SW-32", "Trough 6", 8, 32, 68},
    {"21", "8-SW-33", "Trough 5", 8, 33, 69},
    {"22", "8-SW-34", "Trough 4", 8, 34, 70},
    {"23", "8-SW-35", "Trough 3", 8, 35, 71},
    {"24", "8-SW-36", "Trough 2", 8, 36, 72},
    {"25", "8-SW-37", "Trough 1", 8, 37, 73},
    {"26", "8-SW-38", "Trough Jam", 8, 38, 74},
    {"52", "9-SW-0", "Super Jackpot Target", 9, 0, 75},
    {"45", "9-SW-1", "Top Left Ramp Opto", 9, 1, 76},
    {"33", "9-SW-8", "DEA(D) Target", 9, 8, 77},
    {"32", "9-SW-9", "DE(A)D Target", 9, 9, 78},
    {"31", "9-SW-10", "D(E)AD Target", 9, 10, 79},
    {"30", "9-SW-11", "(D)EAD Target", 9, 11, 80},
    {"34", "9-SW-12", "(P)OOL Target", 9, 12, 81},
    {"35", "9-SW-13", "P(O)OL Target", 9, 13, 82},
    {"36", "9-SW-14", "PO(O)L Target", 9, 14, 83},
    {"37", "9-SW-15", "POO(L) Target", 9, 15, 84},
    {"46", "9-SW-16", "Wolverine Spinner", 9, 16, 85},
    {"69", "9-SW-17", "Top Lane Right Center", 9, 17, 86},
    {"70", "9-SW-18", "Top Lane Right", 9, 18, 87},
    {"61", "9-SW-19", "Lock 1", 9, 19, 88},
    {"62", "9-SW-20", "Lock 2", 9, 20, 89},
    {"63", "9-SW-21", "Lock 3", 9, 21, 90},
    {"64", "9-SW-22", "Lock 4", 9, 22, 91},
    {"28", "9-SW-23", "Shooter Lane 2", 9, 23, 92},
    {"40", "9-SW-24", "Left Orbit", 9, 24, 93},
    {"71", "9-SW-25", "Right Orbit", 9, 25, 94},
    {"67", "9-SW-26", "Top Lane Left", 9, 26, 95},
    {"68", "9-SW-27", "Top Lane Left Center", 9, 27, 96},
    {"57", "9-SW-28", "Left Pop Bumper", 9, 28, 97},
    {"58", "9-SW-29", "Right Pop Bumper", 9, 29, 98},
    {"59", "9-SW-30", "Bottom Pop Bumper", 9, 30, 99},
    {"66", "9-SW-31", "Top Target", 9, 31, 100},
};

/* 9-DR-6 Left Control Gate is the skill-shot gate selector; the LE measured
 * its driver (the same address, same software) energised for the whole
 * 2.08 s skill-shot window with one release, not a pulse. Carried as a hold
 * pending a Pro measurement; the LE's second hold, the ramp hold winding, does
 * not exist on the Pro. */
static const char *const deadpool_pro_1_16_0_game_held_driver_addresses[] = {
    "9-DR-6", NULL};

static const machine_driver_t deadpool_pro_1_16_0_drivers[] = {
    {"1", "8-DR-1", "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"15", "8-DR-7", "Lil Deadpool 3 Bank Drop Trip", 8, 7, MACHINE_DRIVER_COIL},
    {"16", "8-DR-8", "Lil Deadpool 3 Bank Drop Reset", 8, 8, MACHINE_DRIVER_COIL},
    {"18", "8-DR-6", "Hellhouse Eject", 8, 6, MACHINE_DRIVER_COIL},
    {"19", "9-DR-2", "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"20", "9-DR-3", "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"21", "9-DR-4", "Bottom Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"23", "9-DR-0", "Lock Post", 9, 0, MACHINE_DRIVER_COIL},
    {"24", "9-DR-6", "Left Control Gate", 9, 6, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2", "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
};

/* Lamp kinds are the binary's own object classes (the manual types the three
 * pop-bumper lamps 171-173 as Flash; the binary, like the LE, classes them as
 * feature lamps and that classification is kept). */
static const machine_lamp_t deadpool_pro_1_16_0_lamps[] = {
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5", "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4", "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7", "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-16", "Left Outlane", 8, 16, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-17", "Left Inlane", 8, 17, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-22", "Right Inlane", 8, 22, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-23", "Right Outlane", 8, 23, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-15", "Regenerate", 8, 15, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-18", "Juggernaut", 8, 18, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-19", "Mystique", 8, 19, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-20", "Sabretooth", 8, 20, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-9", "T-Rex", 8, 9, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-8", "Megalodon", 8, 8, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-10", "3X", 8, 10, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-12", "5X", 8, 12, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-14", "4X", 8, 14, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-13", "2X", 8, 13, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-11", "Shoot Again", 8, 11, MACHINE_LAMP_FEATURE},
    {"30", "9-LP-13", "(D)EAD", 9, 13, MACHINE_LAMP_FEATURE},
    {"31", "9-LP-14", "D(E)AD", 9, 14, MACHINE_LAMP_FEATURE},
    {"32", "9-LP-15", "DE(A)D", 9, 15, MACHINE_LAMP_FEATURE},
    {"33", "9-LP-8", "DEA(D)", 9, 8, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-41", "(P)OOL", 8, 41, MACHINE_LAMP_FEATURE},
    {"36", "8-LP-40", "P(O)OL", 8, 40, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-25", "PO(O)L", 8, 25, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-24", "POO(L)", 8, 24, MACHINE_LAMP_FEATURE},
    {"40", "8-LP-21", "Sauron", 8, 21, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-32", "Mr Sinister", 8, 32, MACHINE_LAMP_FEATURE},
    {"43", "9-LP-20", "Dazzler Team Up", 9, 20, MACHINE_LAMP_FEATURE},
    {"44", "9-LP-21", "Disco", 9, 21, MACHINE_LAMP_FEATURE},
    {"45", "9-LP-22", "Left Orbit Weapon", 9, 22, MACHINE_LAMP_FEATURE},
    {"46", "9-LP-23", "Left Orbit Arrow-R", 9, 23, MACHINE_LAMP_RGB_R},
    {"47", "9-LP-24", "Left Orbit Arrow-G", 9, 24, MACHINE_LAMP_RGB_G},
    {"48", "9-LP-25", "Left Orbit Arrow-B", 9, 25, MACHINE_LAMP_RGB_B},
    {"51", "9-LP-9", "Left Katana 1", 9, 9, MACHINE_LAMP_FEATURE},
    {"52", "9-LP-10", "Left Katana 2", 9, 10, MACHINE_LAMP_FEATURE},
    {"53", "9-LP-11", "Left Katana 3", 9, 11, MACHINE_LAMP_FEATURE},
    {"54", "9-LP-12", "Left Ramp Weapon", 9, 12, MACHINE_LAMP_FEATURE},
    {"55", "9-LP-18", "Left Ramp Arrow-R", 9, 18, MACHINE_LAMP_RGB_R},
    {"56", "9-LP-17", "Left Ramp Arrow-G", 9, 17, MACHINE_LAMP_RGB_G},
    {"57", "9-LP-16", "Left Ramp Arrow-B", 9, 16, MACHINE_LAMP_RGB_B},
    {"59", "9-LP-33", "Special", 9, 33, MACHINE_LAMP_FEATURE},
    {"60", "9-LP-32", "Colossus Team Up", 9, 32, MACHINE_LAMP_FEATURE},
    {"61", "9-LP-55", "Lower Inside Loop Weapon", 9, 55, MACHINE_LAMP_FEATURE},
    {"62", "9-LP-52", "Lower Inside Loop Arrow-R", 9, 52, MACHINE_LAMP_RGB_R},
    {"63", "9-LP-53", "Lower Inside Loop Arrow-G", 9, 53, MACHINE_LAMP_RGB_G},
    {"64", "9-LP-54", "Lower Inside Loop Arrow-B", 9, 54, MACHINE_LAMP_RGB_B},
    {"66", "9-LP-34", "Quest", 9, 34, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-35", "Mystery", 9, 35, MACHINE_LAMP_FEATURE},
    {"68", "9-LP-36", "Extra Ball", 9, 36, MACHINE_LAMP_FEATURE},
    {"69", "9-LP-43", "Weapon Jackpot", 9, 43, MACHINE_LAMP_FEATURE},
    {"70", "9-LP-51", "Battle", 9, 51, MACHINE_LAMP_FEATURE},
    {"73", "8-LP-35", "Left Eye", 8, 35, MACHINE_LAMP_FEATURE},
    {"74", "8-LP-36", "Right Eye", 8, 36, MACHINE_LAMP_FEATURE},
    {"77", "8-LP-37", "3-Bank Drop Target Left", 8, 37, MACHINE_LAMP_FEATURE},
    {"78", "8-LP-38", "3-Bank Drop Target Center", 8, 38, MACHINE_LAMP_FEATURE},
    {"79", "8-LP-39", "3-Bank Drop Target Right", 8, 39, MACHINE_LAMP_FEATURE},
    {"80", "9-LP-44", "Colossal Jackpot", 9, 44, MACHINE_LAMP_FEATURE},
    {"81", "8-LP-3", "Lil Deadpool Flood-R", 8, 3, MACHINE_LAMP_RGB_R},
    {"82", "8-LP-4", "Lil Deadpool Flood-G", 8, 4, MACHINE_LAMP_RGB_G},
    {"83", "8-LP-5", "Lil Deadpool Flood-B", 8, 5, MACHINE_LAMP_RGB_B},
    {"86", "8-LP-33", "Right Katana 1", 8, 33, MACHINE_LAMP_FEATURE},
    {"87", "8-LP-34", "Right Katana 2", 8, 34, MACHINE_LAMP_FEATURE},
    {"88", "8-LP-47", "Right Katana 3", 8, 47, MACHINE_LAMP_FEATURE},
    {"89", "8-LP-48", "Right Ramp Weapon", 8, 48, MACHINE_LAMP_FEATURE},
    {"90", "8-LP-51", "Right Ramp Arrow-R", 8, 51, MACHINE_LAMP_RGB_R},
    {"91", "8-LP-50", "Right Ramp Arrow-G", 8, 50, MACHINE_LAMP_RGB_G},
    {"92", "8-LP-49", "Right Ramp Arrow-B", 8, 49, MACHINE_LAMP_RGB_B},
    {"93", "8-LP-63", "Lock", 8, 63, MACHINE_LAMP_FEATURE},
    {"96", "8-LP-42", "Domino Team Up", 8, 42, MACHINE_LAMP_FEATURE},
    {"97", "8-LP-43", "Right Orbit Weapon", 8, 43, MACHINE_LAMP_FEATURE},
    {"98", "8-LP-44", "Right Orbit Arrow-R", 8, 44, MACHINE_LAMP_RGB_R},
    {"99", "8-LP-45", "Right Orbit Arrow-G", 8, 45, MACHINE_LAMP_RGB_G},
    {"100", "8-LP-46", "Right Orbit Arrow-B", 8, 46, MACHINE_LAMP_RGB_B},
    {"103", "9-LP-45", "Wolverine Team Up", 9, 45, MACHINE_LAMP_FEATURE},
    {"104", "9-LP-46", "Center Loop Weapon", 9, 46, MACHINE_LAMP_FEATURE},
    {"105", "9-LP-47", "Center Loop Arrow-R", 9, 47, MACHINE_LAMP_RGB_R},
    {"106", "9-LP-48", "Center Loop Arrow-G", 9, 48, MACHINE_LAMP_RGB_G},
    {"107", "9-LP-49", "Center Loop Arrow-B", 9, 49, MACHINE_LAMP_RGB_B},
    {"115", "8-LP-26", "Top Lane Left", 8, 26, MACHINE_LAMP_FEATURE},
    {"116", "8-LP-27", "Top Lane Left Center", 8, 27, MACHINE_LAMP_FEATURE},
    {"117", "8-LP-28", "Top Lane Right Center", 8, 28, MACHINE_LAMP_FEATURE},
    {"118", "8-LP-29", "Top Lane Right", 8, 29, MACHINE_LAMP_FEATURE},
    {"121", "8-LP-52", "Katana Handle 1", 8, 52, MACHINE_LAMP_FEATURE},
    {"122", "8-LP-53", "Katana Handle 2", 8, 53, MACHINE_LAMP_FEATURE},
    {"123", "8-LP-54", "Katana Handle 3", 8, 54, MACHINE_LAMP_FEATURE},
    {"124", "8-LP-55", "Katana Handle 4", 8, 55, MACHINE_LAMP_FEATURE},
    {"125", "8-LP-56", "Katana Handle 5", 8, 56, MACHINE_LAMP_FEATURE},
    {"126", "8-LP-57", "Katana Handle 6", 8, 57, MACHINE_LAMP_FEATURE},
    {"127", "8-LP-58", "Katana Handle 7", 8, 58, MACHINE_LAMP_FEATURE},
    {"150", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"151", "8-LP-0", "Bottom GI", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1", "Mid Left GI", 8, 1, MACHINE_LAMP_GI},
    {"153", "8-LP-2", "Mid Right GI", 8, 2, MACHINE_LAMP_GI},
    {"154", "9-LP-0", "Upper Left GI", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1", "Upper Right GI", 9, 1, MACHINE_LAMP_GI},
    {"156", "9-LP-2", "Backpanel GI", 9, 2, MACHINE_LAMP_GI},
    {"160", "9-LP-19", "Dazzler Spinner Flash", 9, 19, MACHINE_LAMP_FLASHER},
    {"161", "9-LP-50", "Wolverine Spinner Flash", 9, 50, MACHINE_LAMP_FLASHER},
    {"162", "8-LP-30", "Truck Flash", 8, 30, MACHINE_LAMP_FLASHER},
    {"163", "9-LP-40", "Pop Bumper Flash", 9, 40, MACHINE_LAMP_FLASHER},
    {"165", "9-LP-3", "T-Rex Backpanel Flash", 9, 3, MACHINE_LAMP_FLASHER},
    {"166", "9-LP-4", "Juggernaut Backpanel Flash", 9, 4, MACHINE_LAMP_FLASHER},
    {"167", "9-LP-5", "Mystique Backpanel Flash", 9, 5, MACHINE_LAMP_FLASHER},
    {"168", "9-LP-6", "Sabretooth Backpanel Flash", 9, 6, MACHINE_LAMP_FLASHER},
    {"169", "9-LP-7", "Megalodon Backpanel Flash", 9, 7, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-41", "Eject Flash", 9, 41, MACHINE_LAMP_FLASHER},
    {"171", "9-LP-37", "Bottom Pop Bumper", 9, 37, MACHINE_LAMP_FEATURE},
    {"172", "9-LP-38", "Left Pop Bumper", 9, 38, MACHINE_LAMP_FEATURE},
    {"173", "9-LP-39", "Right Pop Bumper", 9, 39, MACHINE_LAMP_FEATURE},
};


/* Diagnostic instruction trace over the legacy 128x32 service-page pipeline
 * (see the LE profile for what each point is). Every point is the unique
 * whole-body twin of the LE point. The LE's game-specific `disco_page` (the
 * Disco Ball Test loop) has NO twin here: the Pro has no disco ball, so that
 * test page does not exist in this binary. */
static const machine_guest_trace_point_t deadpool_pro_1_16_0_trace_points[] = {
    {"page_clear",   0x151514ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_text",    0x1bf064ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_publish", 0x1509f0ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_blit",    0x37fe78ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"img_attach",   0x3879f4ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"sprite_draw",  0x528dfcULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"set_matrix4",  0x52c4bcULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

/* Radium display-manager globals at 0x6d9fa8 (the LE's 0x6dcbc0), formed at
 * +0x28 of the page_publish twin and +0x0 / +0x28 of the page_clear twin; the
 * surface size lives at +0x98 / +0x9c as in the LE. The page image object
 * pointer 0x6bc020 (LE 0x6bec38) is formed at +0x4 of page_publish, and the
 * page pool literal 0x6bc024 (LE 0x6bec3c) keeps the same +4 relation. */
static const machine_profile_probe_t deadpool_pro_1_16_0_probes[] = {
    {"dmd_surface_w", 0x6da040ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"dmd_surface_h", 0x6da044ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"dmd_sprite_w",  0x6bc020ULL, {0, 0x30, 0x0c}, 2, 4, 0, 0, 0, NULL, 0},
    {"dmd_sprite_h",  0x6bc020ULL, {0, 0x30, 0x10}, 2, 4, 0, 0, 0, NULL, 0},
};

static const machine_profile_probe_profile_t deadpool_pro_1_16_0_probe_profile = {
    .probes = deadpool_pro_1_16_0_probes,
    .probe_count = sizeof(deadpool_pro_1_16_0_probes) /
                   sizeof(deadpool_pro_1_16_0_probes[0]),
    .verified = 1,
};

static const machine_guest_trace_profile_t deadpool_pro_1_16_0_trace_profile = {
    .points = deadpool_pro_1_16_0_trace_points,
    .point_count = sizeof(deadpool_pro_1_16_0_trace_points) /
                   sizeof(deadpool_pro_1_16_0_trace_points[0]),
    .verified = 1,
};

/* Identity: the Pro service manual's footer reads DEADPOOL PRO #500-55K1-01
 * (the LE is K3), and the game's own boot broadcast on the first headless run
 * (2026-09-07, fresh state) read machine_configuration_number=000000-K1-...,
 * the FACTORY 000000 serial with no network; reconfirm against a
 * registered-serial run if one appears. netbridge 0.5.0 and node firmware
 * 1.33.0 are byte-identical to the LE root. */
const machine_profile_t deadpool_pro_1_16_0_profile = {
    .profile_id = "DEADPOOL_PRO/1.16.0",
    /* TODO(PROPAGATE startup): added 2026-12-08 (startup-readiness);
     * derived for GODZILLA_LE/1.16.0 and BATMAN_66/1.14.0; verify exact
     * lifecycle hooks and scalar/queue gates before enabling here. */
    .startup = NULL,
    .game_id = "DEADPOOL_PRO",
    .game_version = "1.16.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "DEADPOOL_PRO 1.16.0",
    .game_dir_name = "deadpool_pro",
    .stern_model_code = "K1",
    .stern_game_number = "500-55K1-01",
    .machine_configuration_code = "K1",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = deadpool_pro_1_16_0_switches,
    .switch_count = sizeof(deadpool_pro_1_16_0_switches) / sizeof(deadpool_pro_1_16_0_switches[0]),
    .game_held_driver_addresses = deadpool_pro_1_16_0_game_held_driver_addresses,
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = deadpool_pro_1_16_0_drivers,
    .driver_count = sizeof(deadpool_pro_1_16_0_drivers) / sizeof(deadpool_pro_1_16_0_drivers[0]),
    .lamps = deadpool_pro_1_16_0_lamps,
    .lamp_count = sizeof(deadpool_pro_1_16_0_lamps) / sizeof(deadpool_pro_1_16_0_lamps[0]),
    .switch_anchors = &deadpool_pro_1_16_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &deadpool_pro_1_16_0_frame_timer,
    .radium_text = &deadpool_pro_1_16_0_radium_text,
    .nodebus = &deadpool_pro_1_16_0_nodebus,
    .patches = &deadpool_pro_1_16_0_patch_profile,
    .eeprom_marker_repairs = deadpool_pro_1_16_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(deadpool_pro_1_16_0_eeprom_marker_repairs) /
                                  sizeof(deadpool_pro_1_16_0_eeprom_marker_repairs[0]),
    .start_diag = &deadpool_pro_1_16_0_start_diag,
    .profile_probes = &deadpool_pro_1_16_0_probe_profile,
    .guest_trace = &deadpool_pro_1_16_0_trace_profile,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
