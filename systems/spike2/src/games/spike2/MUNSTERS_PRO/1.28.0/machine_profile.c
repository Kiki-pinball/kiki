/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

/* The Munsters PRO 1.28.0 -- Stern Spike 2 (armhf ELF32 EXEC, image base 0x8000).
 *
 * Derived against the committed MUNSTERS_LE/1.27.0 profile as the reference: the two
 * binaries are the SAME SDK generation, established by twinning rather than assumed.
 * Note the Pro ships node firmware 1.33.0 where the LE ships 1.19.0 -- the .hex family
 * is a shipped-firmware axis, NOT a proxy for the binary's SDK generation, and reading
 * it as one would have sent this port down the wrong path.
 *
 * Every derived VA below was produced by a resolver that first reproduced the LE's
 * committed value as a positive control. Anything not proven that way is left 0 /
 * fail-closed rather than guessed.
 *
 * Identity from the service manual: page footer "THE MUNSTERS PRO MANUAL 500-55L1-01",
 * so model/config code L1 (the LE is L2). Netbridge 0.5.0.
 */

#include "games/spike2/MUNSTERS_PRO/1.28.0/machine_profile.h"

/* Topology {0,1,8,9}, from the manual's S3.1 node-board table (CPU node 0, Cabinet
 * node 1, and the two playfield 48V core-driver nodes 8 and 9; 8a/8b/8c/9a/9b are
 * passive sub-boards, not addressed slots) and corroborated by the S4.x pinout
 * sections listing exactly those four. No node 4 (predates Insider Connected) and no
 * node 10 SPI servo, so do NOT widen to the {0,1,4,8,9,10} baseline. */
static const machine_nodebus_slot_t munsters_pro_1_28_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* Nodebus. firmware_v encodes the loaded node firmware family 1.33.0 (v2 = 33 = 0x21),
 * the family every other committed Spike-2 profile carries -- unlike the LE's unusual
 * 1.19.0.
 *
 * These two anchors were initially left fail-closed on the theory that a 1.33.0 title
 * would classify nodes Ok by default. A live run disproved that: the game showed
 * "UPDATING NODE BOARD RUNTIME" and then failed the update for nodes 1, 8 and 9. Note
 * that a healthy present count does NOT indicate healthy node commissioning -- rendering
 * and node classification are independent, and reading one as evidence of the other is
 * what delayed finding this.
 *
 * lpc_chip_vtable 0x508c54: located by matching the LE's chip-id column at stride 0x1c,
 * the only such site in the binary, and 27/27 of the LE's records match value-for-value.
 * The count is 28 here, not the LE's 27 -- the Pro's record 27 is chip 0x411fd210, the
 * exact record the LE lacks, and record 28 is already the .rodata that follows. That is
 * the newer chip type this title's 1.33.0 firmware knows and the LE's 1.19.0 does not,
 * which is also why every other committed Spike-2 profile carries 28.
 *
 * node_status_ok_patch_va 0x10c58c is the `mov r3,#7` of the classifier's
 * version-mismatch branch -- the ONLY site in this binary where that immediate feeds a
 * store to a node-status field at [Rn,#0x18]; the same scan reproduces the LE's committed
 * 0x149b14 as its control. Its context is instruction-for-instruction the LE's
 * (ldrb [Rn,#0x1c] vs an expected byte, beq, mov r3,#7, str r3,[Rn,#0x18]). The shim
 * rewrites the low byte 0x07 -> 0x02 so present nodes classify Ok instead of looping on a
 * version mismatch.
 *
 * The version-walk anchors (node_record_base_va / firmware_list_head_va /
 * node_send_counter_va) and slot_serials remain 0 / fail-closed: they are xref-invisible
 * and SIGSEGV when wrong. */
/* TODO(PROPAGATE nodebus.factory_blocks): added 2026-09-01 (d3ed5606);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t munsters_pro_1_28_0_nodebus = {
    .node_status_ok_patch_va     = 0x10c58cULL,
    .lpc_chip_vtable_va          = 0x508c54ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = munsters_pro_1_28_0_nodebus_slots,
    .populated_slot_count = sizeof(munsters_pro_1_28_0_nodebus_slots) /
                            sizeof(munsters_pro_1_28_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-Key DRM bypass. The factory-key query (EEPROM slave 0x50, offset 0x40, length
 * 0xc0) twins uniquely from the LE's 0x1d2f90 to 0x34ffcc here. blscan enumerated FIVE
 * call sites, where the LE has six -- the same five-site shape as the other committed
 * Spike-2 titles, so the LE was the outlier. The scanner reproduced the LE's six
 * committed sites and their bl_expected words exactly before being trusted here. */
static const machine_bl_patch_t munsters_pro_1_28_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x131aa8ULL, 0xeb087947u},
    {"factory_key_gate_2", 0x1ee80cULL, 0xeb0585eeu},
    {"factory_key_gate_3", 0x255e40ULL, 0xeb03e861u},
    {"factory_key_gate_4", 0x2ce11cULL, 0xeb0207aau},
    {"factory_key_gate_5", 0x3c6590ULL, 0xebfe268du},
};

/* Word patches.
 *
 * game_sd_validation_*: the SD/game-validation gate an emulator cannot satisfy. The
 * error latch is pinned by three converging lines rather than a byte twin (its accessor
 * is too generic): of four twin candidates only 0x28f930 has BL callers (three, matching
 * the LE), its distance to the uniquely-twinned setter is exactly +0x10c0, and its
 * implied sequence address +0x9f4 is itself one of the sequence twin candidates. All
 * four instruction words then matched the LE's patch shapes exactly.
 *
 * identity_validation_force_ok / _2: the SAME defect fixed in the LE, present here and
 * fixed pre-emptively. The identity-EEPROM validator's failure block does two things --
 * it arms inhibit flag 3 (locking the machine out of its own service menu, because
 * nothing ever clears that flag) and it requests display scene 8, the validation-error
 * screen. Scene activation tears down the outgoing scene, destroying the attract task
 * group with it, so the machine renders nothing. Dead controls and a black screen are
 * ONE bug.
 *
 * The validator runs on two routes (0x39d65c and 0x39d6b4) that converge on that single
 * failure block; when the byte at sp+7 is zero the first is skipped entirely. Patching
 * one route, or one statement inside the block, fixes only half the symptom. Each route's
 * failing "beq" therefore becomes an unconditional branch to the function's own success
 * path (arm flag 2 and return) -- exactly what a machine holding a valid identity record
 * does. Route B's target 0x39d728 is "cmp r4,0 / bne <ok>", reached with r4 = 1.
 *
 * Verify these by behaviour -- confirm no scene-8 request appears in a scene trace and
 * that attract cycles -- never by confirming the word changed. */
static const machine_word_patch_t munsters_pro_1_28_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",    0x28f930ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1",  0x290324ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x290328ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter",   0x2909f0ULL, 0xe3a03001u, 0xe3a03000u},
    {"identity_validation_force_ok",      0x39d664ULL, 0x0a000002u, 0xeaffffeau},
    {"identity_validation_force_ok_2",    0x39d6bcULL, 0x0a000002u, 0xea000019u},
};

/* Frame timer. REQUIRED for boot on the portable runtime: the ARM32 timer_create
 * emulation refuses any SIGEV_THREAD request whose callback/argument do not match this
 * profile, so with it absent the guest's timer_create returns -EINVAL and the following
 * timer_settime dereferences an uninitialised handle.
 *
 * These two values are the guest's OWN arguments, read straight off the runtime's
 * KIKI_ARM32_TIMER_TRACE request line rather than derived statically:
 *   [arm32-timer] request notify=2 callback=00343b90 argument=005faed8
 * The callback independently matches what interior-chunk voting proposed from the LE's
 * 0x33c820, which is the corroboration worth having; the argument is in the RW segment
 * and was not statically derivable at all. */
static const machine_frame_timer_profile_t munsters_pro_1_28_0_frame_timer = {
    .callback_va = 0x343b90ULL,
    .callback_argument_va = 0x5faed8ULL,
    .verified = 1,
};

/* TODO(PROPAGATE patches.local_ic_word_patches): added 2026-08-31 (spike2-insider-connected);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
static const machine_patch_profile_t munsters_pro_1_28_0_patch_profile = {
    .factory_config_bl_sites = munsters_pro_1_28_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(munsters_pro_1_28_0_factory_config_bl_sites) /
                                    sizeof(munsters_pro_1_28_0_factory_config_bl_sites[0]),
    .runtime_word_patches = munsters_pro_1_28_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(munsters_pro_1_28_0_runtime_word_patches) /
                                sizeof(munsters_pro_1_28_0_runtime_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Inventory -- statically reproduced from this exact game's master and object tables,
 * then reconciled against the service manual's S3.2 Driver, S3.3 Switch and S3.4
 * Light tables. build_inventory.py reproduces every committed wire address and
 * manual_id: 18/18 drivers, 70/70 switches and 96/96 lamps. Its additional node-10
 * topper rows are firmware capability, not installed Pro hardware, and are excluded
 * because the manual's physical topology contains no node 10.
 *
 * Rows are keyed off the manual's wire-address column (8-DR-1, 0-SW-23, 9-LP-14), which
 * encodes node and per-node index directly, so there is no board->node map to reconcile.
 * That also immunises the transcription against two real defects in these tables: a long
 * name can overflow into the Node column ("Bottom Pop Bumper 9"), and row content shifts
 * horizontally with the width of the ID ("C1" vs "1" vs "150"), which silently truncates
 * anything sliced at a fixed header offset.
 *
 * Node-0 switches carry Stern's C1..C24 callouts as their row ID, which is exactly what
 * the Qt switch grid expects, so the manual_id collision fixup older binary-derived
 * profiles need does not apply here.
 *
 * sw_id_runtime is the 1-based class-1 master-table order. The count includes the
 * 16 QR status rows and two optional topper rows omitted from this physical inventory,
 * so Start is 38 rather than its position among the 70 committed rows. The same rule
 * reproduces Godzilla LE 1.15.0's 81 committed ids exactly.
 *
 * Counts: 18 drivers / 70 switches / 96 lamps (the LE has 22 / 80 / 124 -- a Pro has
 * fewer toys and lamps). Validated: parsed counts equal the raw address-token counts, no
 * duplicate address, no duplicate callout, every node inside the declared topology. */

static const machine_driver_t munsters_pro_1_28_0_drivers[] = {
    {"7", "1-DR-0", "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"33", "1-DR-2", "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
    {"4", "8-DR-0", "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"1", "8-DR-1", "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"17", "8-DR-8", "Dragula Kicker", 8, 8, MACHINE_DRIVER_COIL},
    {"13", "9-DR-0", "Up Post", 9, 0, MACHINE_DRIVER_COIL},
    {"14", "9-DR-1", "Grandpa Eject", 9, 1, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2", "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3", "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"19", "9-DR-4", "Bottom Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"15", "9-DR-6", "Trap Door-Spot", 9, 6, MACHINE_DRIVER_COIL},
    {"16", "9-DR-7", "Magnet", 9, 7, MACHINE_DRIVER_MAGNET},
};

static const machine_switch_t munsters_pro_1_28_0_switches[] = {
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
    {"C18", "0-SW-17", "Headphone Kit Cable", 0, 17, 30},
    {"C19", "0-SW-18", "Volume Encoder 1", 0, 18, 31},
    {"C20", "0-SW-19", "Volume Encoder 2", 0, 19, 32},
    {"C24", "0-SW-23", "DC Sense", 0, 23, 33},
    {"90", "1-SW-2", "Lockdown Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"103", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"93", "1-SW-11", "Start Button", 1, 11, 38, MACHINE_SWITCH_ROLE_START},
    {"94", "1-SW-12", "Tournament Start Button", 1, 12, 39, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"101", "1-SW-14", "Tilt Pendulum", 1, 14, 40, MACHINE_SWITCH_ROLE_TILT},
    {"96", "1-SW-16", "Left Coin", 1, 16, 41, MACHINE_SWITCH_ROLE_COIN_1},
    {"98", "1-SW-17", "Center Coin", 1, 17, 42, MACHINE_SWITCH_ROLE_COIN_2},
    {"97", "1-SW-18", "Right Coin", 1, 18, 43, MACHINE_SWITCH_ROLE_COIN_3},
    {"99", "1-SW-19", "Fourth Coin", 1, 19, 44, MACHINE_SWITCH_ROLE_COIN_4},
    {"100", "1-SW-20", "Fifth Coin", 1, 20, 45, MACHINE_SWITCH_ROLE_COIN_5},
    {"102", "1-SW-21", "Sixth Coin", 1, 21, 46, MACHINE_SWITCH_ROLE_COIN_6},
    {"104", "1-SW-22", "Slam Tilt", 1, 22, 47, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"32", "8-SW-8", "Shooter Lane-Upper", 8, 8, 48},
    {"40", "8-SW-10", "Target 3", 8, 10, 49},
    {"41", "8-SW-11", "Target 4", 8, 11, 50},
    {"31", "8-SW-12", "Lily Target (x2)", 8, 12, 51},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 52},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 53},
    {"2", "8-SW-18", "Left Return Lane-Left", 8, 18, 54},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 55},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 56},
    {"3", "8-SW-21", "Left Return Lane-Right", 8, 21, 57},
    {"28", "8-SW-22", "Dragula Target (x2)", 8, 22, 58},
    {"29", "8-SW-23", "Dragula Kicker", 8, 23, 59},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 60, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 61, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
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
    {"39", "9-SW-8", "Kitty Target", 9, 8, 73},
    {"70", "9-SW-9", "Right Ramp Made", 9, 9, 74},
    {"59", "9-SW-10", "Grandpa Eject", 9, 10, 75},
    {"68", "9-SW-11", "Spot Opto", 9, 11, 76},
    {"69", "9-SW-12", "Left Ramp Made", 9, 12, 77},
    {"54", "9-SW-16", "Right Top Lane", 9, 16, 78},
    {"34", "9-SW-18", "Left Spinner", 9, 18, 79},
    {"37", "9-SW-19", "Target 1", 9, 19, 80},
    {"38", "9-SW-20", "Target 2", 9, 20, 81},
    {"45", "9-SW-21", "Herman Opto", 9, 21, 82},
    {"64", "9-SW-22", "Left Orbit", 9, 22, 83},
    {"65", "9-SW-23", "Right Orbit", 9, 23, 84},
    {"50", "9-SW-28", "Left Pop Bumper", 9, 28, 85},
    {"51", "9-SW-29", "Right Pop Bumper", 9, 29, 86},
    {"52", "9-SW-30", "Bottom Pop Bumper", 9, 30, 87},
    {"53", "9-SW-31", "Left Top Lane", 9, 31, 88},
};

static const machine_lamp_t munsters_pro_1_28_0_lamps[] = {
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"150", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"5", "1-LP-4", "Lockdown Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"4", "1-LP-5", "Lockdown Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"6", "1-LP-7", "Lockdown Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"151", "8-LP-0", "Bottom GI-WHT", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1", "Bottom GI-GRN", 8, 1, MACHINE_LAMP_GI},
    {"25", "8-LP-3", "Shoot Again", 8, 3, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-4", "Right Return Lane", 8, 4, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-5", "Right Outlane", 8, 5, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-8", "Lilly Level 3", 8, 8, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-9", "Munster Madness", 8, 9, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-10", "Herman Level 3", 8, 10, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-11", "Spot Level 3", 8, 11, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-12", "2X", 8, 12, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-13", "3X", 8, 13, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-14", "Grandpa Level 3", 8, 14, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-15", "Raven Level 3", 8, 15, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-16", "Super Jackpot", 8, 16, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-17", "(D)RAGULA", 8, 17, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-18", "D(R)AGULA", 8, 18, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-19", "DR(A)GULA", 8, 19, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-20", "DRA(G)ULA", 8, 20, MACHINE_LAMP_FEATURE},
    {"36", "8-LP-21", "DRAG(U)LA", 8, 21, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-22", "DRAGU(L)A", 8, 22, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-23", "DRAGUL(A)", 8, 23, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-24", "Add-A-Ball", 8, 24, MACHINE_LAMP_FEATURE},
    {"78", "8-LP-25", "Target 1", 8, 25, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-26", "Eddie Left Orbit", 8, 26, MACHINE_LAMP_FEATURE},
    {"47", "8-LP-27", "Left Orbit Jackpot-R", 8, 27, MACHINE_LAMP_RGB_R},
    {"48", "8-LP-28", "Left Orbit Jackpot-G", 8, 28, MACHINE_LAMP_RGB_G},
    {"49", "8-LP-29", "Left Orbit Jackpot-B", 8, 29, MACHINE_LAMP_RGB_B},
    {"29", "8-LP-30", "5x Dragula", 8, 30, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-31", "Left Outlane", 8, 31, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-32", "Left Return Lane-Left", 8, 32, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-33", "Left Return Lane-Right", 8, 33, MACHINE_LAMP_FEATURE},
    {"166", "8-LP-48", "Herman Spotlight Flash", 8, 48, MACHINE_LAMP_FLASHER},
    {"162", "8-LP-49", "Spot Ramp Flash", 8, 49, MACHINE_LAMP_FLASHER},
    {"89", "8-LP-50", "(S)POT Backpanel", 8, 50, MACHINE_LAMP_FEATURE},
    {"90", "8-LP-51", "S(P)OT Backpanel", 8, 51, MACHINE_LAMP_FEATURE},
    {"91", "8-LP-52", "SP(O)T Backpanel", 8, 52, MACHINE_LAMP_FEATURE},
    {"92", "8-LP-53", "SPO(T) Backpanel", 8, 53, MACHINE_LAMP_FEATURE},
    {"86", "8-LP-54", "Top Lane Left", 8, 54, MACHINE_LAMP_FEATURE},
    {"87", "8-LP-55", "Top Lane Right", 8, 55, MACHINE_LAMP_FEATURE},
    {"154", "9-LP-0", "Top GI-WHT", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1", "Top GI-GRN", 9, 1, MACHINE_LAMP_GI},
    {"160", "9-LP-3", "Dragula Flash", 9, 3, MACHINE_LAMP_FLASHER},
    {"161", "9-LP-4", "Lily Flash", 9, 4, MACHINE_LAMP_FLASHER},
    {"165", "9-LP-5", "Herman Flash", 9, 5, MACHINE_LAMP_FLASHER},
    {"163", "9-LP-6", "Grandpa Flash", 9, 6, MACHINE_LAMP_FLASHER},
    {"43", "9-LP-8", "LIL(Y)", 9, 8, MACHINE_LAMP_FEATURE},
    {"42", "9-LP-9", "LI(L)Y", 9, 9, MACHINE_LAMP_FEATURE},
    {"41", "9-LP-10", "L(I)LY", 9, 10, MACHINE_LAMP_FEATURE},
    {"40", "9-LP-11", "(L)ILY", 9, 11, MACHINE_LAMP_FEATURE},
    {"168", "9-LP-19", "Left Pop Flash", 9, 19, MACHINE_LAMP_FLASHER},
    {"169", "9-LP-20", "Right Pop Flash", 9, 20, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-21", "Bottom Pop Flash", 9, 21, MACHINE_LAMP_FLASHER},
    {"171", "9-LP-22", "Pop Flash", 9, 22, MACHINE_LAMP_FLASHER},
    {"80", "9-LP-23", "Kitty", 9, 23, MACHINE_LAMP_FEATURE},
    {"164", "9-LP-24", "Grandpa Eject Flash", 9, 24, MACHINE_LAMP_FLASHER},
    {"73", "9-LP-27", "Right Orbit Jackpot-R", 9, 27, MACHINE_LAMP_RGB_R},
    {"74", "9-LP-28", "Right Orbit Jackpot-G", 9, 28, MACHINE_LAMP_RGB_G},
    {"75", "9-LP-29", "Right Orbit Jackpot-B", 9, 29, MACHINE_LAMP_RGB_B},
    {"72", "9-LP-30", "Eddie Right Orbit", 9, 30, MACHINE_LAMP_FEATURE},
    {"82", "9-LP-31", "Target 4", 9, 31, MACHINE_LAMP_FEATURE},
    {"102", "9-LP-32", "Right Ramp Marilyn", 9, 32, MACHINE_LAMP_FEATURE},
    {"101", "9-LP-33", "Right Ramp Spot", 9, 33, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-34", "Right Ramp Jackpot-R", 9, 34, MACHINE_LAMP_RGB_R},
    {"68", "9-LP-35", "Right Ramp Jackpot-G", 9, 35, MACHINE_LAMP_RGB_G},
    {"69", "9-LP-36", "Right Ramp Jackpot-B", 9, 36, MACHINE_LAMP_RGB_B},
    {"81", "9-LP-37", "Target 3", 9, 37, MACHINE_LAMP_FEATURE},
    {"64", "9-LP-38", "Munster Madness", 9, 38, MACHINE_LAMP_FEATURE},
    {"104", "9-LP-39", "Add Time", 9, 39, MACHINE_LAMP_FEATURE},
    {"63", "9-LP-40", "Grandpa's Lab", 9, 40, MACHINE_LAMP_FEATURE},
    {"62", "9-LP-41", "Extra Ball", 9, 41, MACHINE_LAMP_FEATURE},
    {"103", "9-LP-42", "Mystery", 9, 42, MACHINE_LAMP_FEATURE},
    {"106", "9-LP-43", "(S)POT Playfield", 9, 43, MACHINE_LAMP_FEATURE},
    {"107", "9-LP-44", "S(P)OT Playfield", 9, 44, MACHINE_LAMP_FEATURE},
    {"108", "9-LP-45", "SP(O)T Playfield", 9, 45, MACHINE_LAMP_FEATURE},
    {"109", "9-LP-46", "SPO(T) Playfield", 9, 46, MACHINE_LAMP_FEATURE},
    {"55", "9-LP-50", "Herman Jackpot-R", 9, 50, MACHINE_LAMP_RGB_R},
    {"56", "9-LP-51", "Herman Jackpot-G", 9, 51, MACHINE_LAMP_RGB_G},
    {"57", "9-LP-52", "Herman Jackpot-B", 9, 52, MACHINE_LAMP_RGB_B},
    {"58", "9-LP-53", "Herman 1", 9, 53, MACHINE_LAMP_FEATURE},
    {"59", "9-LP-54", "Herman 2", 9, 54, MACHINE_LAMP_FEATURE},
    {"60", "9-LP-55", "Herman 3", 9, 55, MACHINE_LAMP_FEATURE},
    {"79", "9-LP-56", "Target 2", 9, 56, MACHINE_LAMP_FEATURE},
    {"51", "9-LP-57", "Left Ramp Jackpot-R", 9, 57, MACHINE_LAMP_RGB_R},
    {"52", "9-LP-58", "Left Ramp Jackpot-G", 9, 58, MACHINE_LAMP_RGB_G},
    {"53", "9-LP-59", "Left Ramp Jackpot-B", 9, 59, MACHINE_LAMP_RGB_B},
    {"98", "9-LP-60", "Left Ramp SPOT", 9, 60, MACHINE_LAMP_FEATURE},
    {"96", "9-LP-61", "Left Ramp Lock 2", 9, 61, MACHINE_LAMP_FEATURE},
    {"95", "9-LP-62", "Left Ramp Lock 1", 9, 62, MACHINE_LAMP_FEATURE},
    {"97", "9-LP-63", "Left Ramp Lock 3", 9, 63, MACHINE_LAMP_FEATURE},
};


/* Coin-door interlock. 0-SW-23 "DC Sense" (manual callout C24) is the interlock the
 * CPU-SPI image carries at rx[2] bit 7. Active-low, so an all-open rest image reads it
 * as OPEN = coin door ajar and the game prints "* 48V DISABLED *" over Guided Setup for
 * the entire run. A cabinet with the door shut rests CLOSED, so it belongs here. */
static const char *const munsters_pro_1_28_0_rest_closed_switch_ids[] = {
    "C24",  /* DC Sense - coin door interlock, closed when the door is shut */
    NULL,
};

const machine_profile_t munsters_pro_1_28_0_profile = {
    .profile_id = "MUNSTERS_PRO/1.28.0",
    /* TODO(PROPAGATE startup): added 2026-12-08 (startup-readiness);
     * derived for GODZILLA_LE/1.16.0 and BATMAN_66/1.14.0; verify exact
     * lifecycle hooks and scalar/queue gates before enabling here. */
    .startup = NULL,
    .game_id = "MUNSTERS_PRO",
    .game_version = "1.28.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "MUNSTERS_PRO 1.28.0",
    .game_dir_name = "munsters_pro",
    .stern_model_code = "L1",
    .stern_game_number = "500-55L1-01",
    .machine_configuration_code = "L1",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = munsters_pro_1_28_0_switches,
    .switch_count = sizeof(munsters_pro_1_28_0_switches) / sizeof(munsters_pro_1_28_0_switches[0]),
    .rest_closed_switch_ids = munsters_pro_1_28_0_rest_closed_switch_ids,
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = munsters_pro_1_28_0_drivers,
    .driver_count = sizeof(munsters_pro_1_28_0_drivers) / sizeof(munsters_pro_1_28_0_drivers[0]),
    .lamps = munsters_pro_1_28_0_lamps,
    .lamp_count = sizeof(munsters_pro_1_28_0_lamps) / sizeof(munsters_pro_1_28_0_lamps[0]),
    .frame_timer = &munsters_pro_1_28_0_frame_timer,
    .nodebus = &munsters_pro_1_28_0_nodebus,
    .patches = &munsters_pro_1_28_0_patch_profile,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
