/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

#include "games/spike2/SWORD_OF_RAGE_LE/1.19.0/machine_profile.h"

/* Black Knight: Sword of Rage LE 1.19.0 — Spike 2 (armhf ELF32 ARM EABI5 EXEC,
 * non-PIE, image base 0x8000; code VA = file offset + 0x8000, RW VA = file
 * offset + 0x10000; game_base resolves to 0). Eighth Spike-2 bring-up.
 *
 * GENERATION NOTE. A 2019 machine, the year the new-game playbook flags as the
 * generation where its tooling can stop applying — and, as with The Beatles,
 * the probes say otherwise. Two of the three come back "modern" and the third
 * is a partial:
 *   - `build_inventory.py` detects a master table (0x613c28, 271 records) and
 *     emits all three classes.
 *   - `twincheck.py find` resolves every shared SDK function against Deadpool
 *     LE 1.16.0 uniquely (self-twin controls reproduced Deadpool's own
 *     addresses first in every case).
 *   - device-test image labels are ABSENT. Every master record's +0x0c label
 *     pointer and its +0x18/+0x1c/+0x20 marker coords are empty/zero, where
 *     Deadpool's carry 'playfield', 'System/TestMode/...' and real coords, and
 *     the image tree ships only the generic System/TestMode cabinet, speaker,
 *     CPU-board and topper PNGs — no playfield artwork under any codename.
 * So the switch subsystem is the ordinary two-fixed-globals form that
 * machine_switch_anchors_t encodes (NOT the 2019 Munsters singleton form) and
 * the inventory comes from the firmware, but there is no device-test layout to
 * mine: this profile ships no ui_profile_firmware.json and ui_profile.json's
 * playfield.images is empty, exactly as Elvira3 and Munsters do. The Qt device
 * lists come from the arrays below and work without an image.
 *
 * The firmware also carries only UPPERCASE device-test names — all five slots
 * of each master record's name-struct alias the same all-caps string, where
 * Deadpool's hold a Title-Case variant — so the names below are the caps ones
 * the game's own Switch/Lamp/Driver Test displays. The rest-at-rest name rule
 * (spike2_input_switch_closed_at_rest) matches case-insensitively, so this
 * costs nothing but prettiness.
 *
 * Identity provenance: netbridge 0.5.0 (usr/local/spike/netbridge-0_5_0.hex);
 * node firmware 1.33.0 (the *-1_33_0.hex family in the game dir). Model/config
 * code N2 from the service manual's SKU table (BLACK KNIGHT LE = 500-55N2-01,
 * PREMIUM = 500-55N3-01) — see profile.conf; PROVISIONAL until a --debug boot
 * broadcast confirms it.
 *
 * All VAs below were derived from THIS binary. Every function twin is a
 * full-body `tools/portgen/twincheck.py` match against Deadpool LE 1.16.0 (the
 * committed reference whose same-shaped values are already runtime-proven), and
 * every data anchor was read out of this binary's own disassembly. Anything not
 * derived stays 0/NULL: an un-derived VA is zero-checked and skipped, a wrong
 * one SIGSEGVs or silently runs the wrong code.
 *
 * Twin table (Deadpool RVA -> Sword of Rage RVA, all unique, self-twin controlled):
 *   read_switch_state      0x27ef60 -> 0x17b9a4   (14 insns)
 *   translate_switch       0x27fafc -> 0x17c540   (103 insns)
 *   node status classifier 0x2565a0 -> 0x2ea278   (129 insns)
 *   factory-key query      0x2b1aa8 -> 0x379084   (20 insns)
 *   EEPROM marker writer   0x38c9a4 -> 0x25aac0   (35 insns)
 *   GameSD boot gate       0x33bb70 -> 0x19c228   (70 insns)
 *   banner overlay raiser  0x39b68c -> 0x2e295c   (42 insns)
 *   frame-timer callback   0x15dbc0 -> 0x11caf0   (38 insns)
 *   installed-ball readers 0x2a3060 -> 0x321ef8, 0x2a3164 -> 0x321ffc
 */

/* Switch-subsystem anchors, read from this binary's own disassembly. The twins
 * are instruction-identical to Deadpool's, including every struct offset:
 *   read_switch_state 0x17b9a4:  movw/movt r3,0x657bf8; ldr r3,[r3];
 *                                cmp r0,r3            -> DIRECT u32 count cell
 *                                movw/movt r3,0x654bf4; ldr r3,[r3];
 *                                add r0,r3,r0,lsl #5  -> array ptr, stride 0x20
 *                                ldrb r0,[r0,#0x18]   -> state byte +0x18
 *   translate_switch 0x17c540:   add r3,r7,r7,lsl #2 ; lsl r3,r3,#5  -> chan*0xa0
 *                                add r9,r8,#16 ; add r5,r3,#20 ; add r5,r9,r5
 *                                with r8 = 0x654bf4  -> per-channel idle base
 *                                = 0x654bf4 + 0x24 = 0x654c18, stride 0xa0.
 * The idle base is read from the instruction stream, not assumed as
 * array_ptr + const; it happens to land on the same +0x24 relation Deadpool
 * (0x72da18/0x72da3c), Beatles and King Kong hold.
 * switch_ok_gate left 0: on Spike 2 the ok-gate twin returns a fault code, not
 * a boolean success value, so it stays off the diagnostic-only readback. */
static const machine_switch_anchors_t sword_of_rage_le_1_19_0_switch_anchors = {
    .switch_array_ptr_va  = 0x654bf4ULL,
    .switch_count_ptr_va  = 0x657bf8ULL,
    .channel_idle_base_va = 0x654c18ULL,
    .channel_idle_stride  = 0xa0ULL,
    .read_switch_state_va = 0x17b9a4ULL,
    .translate_switch_va  = 0x17c540ULL,
    .switch_ok_gate_va    = 0,
};

/* frame_timer — required before the portable runtime will run a Spike-2 title
 * at all (the ARM32 timer_create emulation refuses a SIGEV_THREAD request whose
 * callback/argument do not match the profile).
 *
 * The playbook says not to derive this statically, because the values it wants
 * are the guest's own timer_create arguments. Here they were read from exactly
 * that: the literal argument set-up at the `bl timer_create` call site. The
 * callback twins uniquely (Deadpool 0x15dbc0 -> 0x11caf0), it has exactly one
 * address-forming reference in the binary (0x11e0f8), and the whole call site is
 * instruction-identical to Deadpool's committed, runtime-confirmed one:
 *   0x11e0f4  movw/movt ip,0x654bd8 ; str ip,[sp,#0x18]   sigev_value.sival_ptr
 *   0x11e0f8  movw/movt r3,0x11caf0 ; str r3,[sp,#0x24]   sigev_notify_function
 *   0x11e114  bl timer_create
 * (Deadpool: 0x15f1c8 -> 0x731280 @ [sp,#0x18], 0x15f1cc -> 0x15dbc0 @
 * [sp,#0x24] — its committed pair exactly.) Confirm against the guest anyway on
 * the first run with KIKI_ARM32_TIMER_TRACE=1. */
static const machine_frame_timer_profile_t sword_of_rage_le_1_19_0_frame_timer = {
    .callback_va = 0x11caf0ULL,
    .callback_argument_va = 0x654bd8ULL,
    .verified = 1,
};

/* Spike 2 node topology, from the service manual's own node table (S3.1):
 * Node 0 SPIKE 2 CPU Node (backbox), Node 1 Cabinet Node, Node 8 and Node 9
 * Playfield 48V Core-Driver Nodes. 8a (trough serial opto receiver extension),
 * 8b and 9a (LED boards) are passive sub-boards on those nodes, not addressed
 * slots, and the manual's pinout chapter has exactly four sections (4.1 CPU
 * Node 0, 4.2 Cabinet Node 1, 4.3 Node 8, 4.4 Node 9).
 *
 * The original hardware inventory is {0,1,8,9}; this emulated configuration
 * also installs the IC QR reader on node 4. The exact 1.19.0 binary has the
 * 16 active-high QR status descriptors at RVA 0x612ccc and their handler at
 * 0x34d208, including normal-buffer STRING notification. There is no node 10
 * SPI servo. See protocol.md, "Spike 2 QR status inputs", for the audit.
 * Roles/chip_ids mirror the other Spike-2
 * profiles (same node hardware and .hex families); every chip_id here is
 * present in this binary's own lpc_chip_vtable. Provisional until a --debug
 * enumeration confirms the used subset — the game prints its own LOCATING NODE
 * BOARDS list. */
static const machine_nodebus_slot_t sword_of_rage_le_1_19_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* Nodebus. lpc_chip_vtable 0x596c68, located by content: Deadpool's 28-record
 * chip-id column at stride 0x1c matches here uniquely and in FULL (all 28
 * chip_ids and all 28 key2 values identical; the only per-game difference is
 * each record's +0x04 name pointer, which relocates). Count checked at the END
 * too, per the Munsters lesson: record 28 is already the `.rodata` that follows
 * in both binaries, so this title keeps Deadpool's 28 rather than Munsters' 27.
 *
 * node_status_ok_patch_va 0x2ea2f8 is the `mov r3,#7` (word 0xe3a03007) at
 * classifier-twin start + 0x80 — the same +0x80 offset Deadpool (0x2565a0 ->
 * 0x256620), Beatles, Godzilla and D&D hold — guarded by the version-byte
 * compare (`ldrb r2,[r6,#0x1c]; ldrb r3,[sp,#0x1e]; cmp; beq`) and feeding
 * `str r3,[r6,#0x18]`, the per-node status field. The runtime rewrites the low
 * byte 0x07 -> 0x02 so present nodes classify Ok instead of version-mismatch
 * looping.
 *
 * firmware_v matches the loaded node firmware 1.33.0, so the default-version
 * echo classifies nodes Ok on its own. The version-walk anchors
 * (node_record_base_va / firmware_list_head_va / node_send_counter_va) and
 * slot_serials are movw/movt xref-invisible and SIGSEGV if wrong -> left 0,
 * fail-closed, unless a run proves the default path insufficient.
 * runtime_offsets_verified = 0 (it only wakes the tech-alert reader, which
 * needs more anchors). */
/* TODO(PROPAGATE nodebus.factory_blocks): added 2026-09-01 (d3ed5606);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t sword_of_rage_le_1_19_0_nodebus = {
    .node_status_ok_patch_va     = 0x2ea2f8ULL,
    .lpc_chip_vtable_va          = 0x596c68ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = sword_of_rage_le_1_19_0_nodebus_slots,
    .populated_slot_count = sizeof(sword_of_rage_le_1_19_0_nodebus_slots) /
                            sizeof(sword_of_rage_le_1_19_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-Key DRM bypass — the 5 BL callsites to this binary's public
 * factory-key query twin at 0x379084, each patched -> mov r0,#1. The twin is a
 * full-body 20/20 match of Deadpool's 0x2b1aa8 and reads the same config
 * EEPROM window (`mov r0,#0x50; mov r1,#0x40; mov r3,#0xc0`). blscan.py was
 * validated first by reproducing Deadpool's five committed sites exactly, then
 * run here; bl_expected is the exact live BL word at each site, so a wrong
 * derivation fails the applier's guard rather than patching something else. */
static const machine_bl_patch_t sword_of_rage_le_1_19_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x1108c8ULL, 0xeb09a1edu},
    {"factory_key_gate_2", 0x252770ULL, 0xeb049a43u},
    {"factory_key_gate_3", 0x2751d0ULL, 0xeb040fabu},
    {"factory_key_gate_4", 0x2d833cULL, 0xeb028350u},
    {"factory_key_gate_5", 0x30877cULL, 0xeb01c240u},
};

/* SD/game-validation bypass. Both halves ship, per the playbook's reader-vs-
 * setter rule: the readers clear the BOOT gate, the setter clears the lower
 * validator object's error byte at GAME START.
 *
 * error latch 0x390198 — pinned by CALL-GRAPH position, not by byte-twinning
 * (the accessor is `ldrb r0,[r0,#5]; bx lr`, far too generic to twin). The boot
 * gate twins uniquely (Deadpool 0x33bb70 -> 0x19c228, 70/70 insns) and its
 * first call, at gate + 0x18, is the latch: Deadpool 0x33bb88 -> 0x259ce0,
 * here 0x19c240 -> 0x390198. The two accessors are byte-identical.
 *
 * repair sequence 0x390b8c — latch + 0x9f4, exactly the offset Deadpool's
 * 0x25a6d4 sits at, and its call lands at latch + 0x278 exactly as Deadpool's
 * does (0x259f58 = its latch + 0x278). Body is instruction-identical.
 *
 * setter 0x391258 — latch + 0x10c0, the offset Deadpool's committed 0x25ada0
 * sits at, and the site reads `mov r3,#1` followed by `strb r3,[r4,#5]` — the
 * same instruction pair writing the same +5 byte the latch reads.
 *
 * banner bit 0x2e2a04 / banner gate 0x2cc7a8 — the four patches above clear the
 * validation STATE, but Deadpool and Beatles both still showed "GAME VALIDATION
 * ERROR - #3 UPDATE SD CARD" until two more patches landed, and this binary
 * carries the same overlay machinery. Deadpool's conclusion applies unchanged:
 * the message is raised from several call sites, some behind a live "validated?"
 * predicate so they re-raise during a game, so the durable fix is to gate the
 * one arm of the overlay raiser that produces it (it maps its argument to an
 * overlay flag bit, 4 -> 0x200 via `mov r4,#0x200`, and ORs it into
 * overlay_flags) plus NOP the NetInterlockSwitchOverlay call site that puts the
 * entry on the Tech Alerts screen.
 *
 * The raiser twins uniquely (Deadpool 0x39b68c -> 0x2e295c) and the bit site
 * sits at the SAME offset in both, +0xA8 (Deadpool 0x39b734; here 0x2e2a04),
 * reading the identical `mov r4,#0x200` word. The gate is pinned by structural
 * correspondence: scanning both binaries for `bl <raiser>` yields 14 call sites
 * in each, in the same argument order, and the NetInterlockSwitchOverlay
 * cluster keeps its exact spacing in both —
 *   arg 3   Deadpool 0x2c20b4   here 0x2cc76c
 *   arg 4   Deadpool 0x2c20f0   here 0x2cc7a8   (+0x3C in both)
 *   arg 0   Deadpool 0x2c2258   here 0x2cc910   (+0x168 in both)
 *   arg 1   Deadpool 0x2c22ac   here 0x2cc964   (+0x54 in both)
 * — with the five OTHER `mov r0,#4` raise sites matching one-for-one in count
 * (Deadpool 0x26e790/0x26f2c0/0x26f8d4/0x28ee28/0x31d154; here
 * 0x169a8c/0x26be70/0x26c9a0/0x26cfb4/0x3616f4). Bit 0x200 has only
 * presentational readers, so suppressing it does not touch the guided-setup
 * gate or gameplay. */
static const machine_word_patch_t sword_of_rage_le_1_19_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",    0x390198ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1",  0x390b8cULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x390b90ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter",   0x391258ULL, 0xe3a03001u, 0xe3a03000u},
    {"insider_connected_validation_banner_gate", 0x2cc7a8ULL, 0xeb00586bu, 0xe1a00000u},
    {"insider_connected_validation_banner_bit",  0x2e2a04ULL, 0xe3a04c02u, 0xe3a04000u},
};

/* Local-IC-only arg-0/arg-1 arms of the already-verified overlay raiser at
 * game_base + 0x2e295c. Forced-offline mode leaves both targeted arms intact. */
static const machine_word_patch_t sword_of_rage_le_1_19_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x2e29bcULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x2e29c8ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t sword_of_rage_le_1_19_0_patch_profile = {
    .factory_config_bl_sites = sword_of_rage_le_1_19_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(sword_of_rage_le_1_19_0_factory_config_bl_sites) /
                                    sizeof(sword_of_rage_le_1_19_0_factory_config_bl_sites[0]),
    .runtime_word_patches = sword_of_rage_le_1_19_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(sword_of_rage_le_1_19_0_runtime_word_patches) /
                                sizeof(sword_of_rage_le_1_19_0_runtime_word_patches[0]),
    .local_ic_word_patches = sword_of_rage_le_1_19_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(sword_of_rage_le_1_19_0_local_ic_word_patches) /
                                 sizeof(sword_of_rage_le_1_19_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided Setup completion marker — writer twin 0x25aac0 (Deadpool 0x38c9a4,
 * 35/35 insns). The marker shape was read from THIS binary rather than carried:
 * `mov r0,#0x50` (slave), `mov r1,#0x140` (offset), `mov r3,#4` (length),
 * `mov r5,#2` (complete state), `strb r3(=0),[r4,#4]` / `strb r5(=2),[r4,#5]`
 * and `mvn ip,r0; strh ip,[r4,#6]` for the 16-bit ones-complement checksum —
 * the same {state, 2, cksum16_le} at 0x50:0x140 as Beatles/D&D/Godzilla/
 * Deadpool. */
static const machine_eeprom_marker_repair_t sword_of_rage_le_1_19_0_eeprom_marker_repairs[] = {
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

/* Switch inventory — names / manual_ids / on-node indices from
 * build_inventory.py against this binary, and the board->node mapping
 * CROSS-VALIDATED against the service manual's Switch Reference (S3.3) rather
 * than against a live dump. That is the stronger check available here: the
 * manual states every switch's wire address (`8-SW-17`, `1-SW-11`, `0-SW-23`),
 * which encodes node and per-node index directly. All 82 emitted rows match it
 * address-for-address with NO board->node shift (firmware matrix groups 4/5/6/7
 * -> nodes 0/1/8/9, the tool's default map); Deadpool needed a -1 on its
 * playfield boards, this title does not. The same identity mapping is
 * independently confirmed by the driver and lamp tables below, which reproduce
 * the manual's Driver and Light References exactly. Every populated manual row
 * has a firmware record, in all three classes.
 *
 * Two firmware/manual deltas, both recorded rather than papered over:
 *   - `9-SW-25` INLINE DROP RESET (firmware callout 42) has no manual row —
 *     the Switch Reference leaves ID 42 blank. It is a real firmware device
 *     record on a populated node, so it ships; it simply is not wired on this
 *     edition.
 *   - `0-SW-23` is firmware callout 25 ("COIN DOOR INTERLOCK") where the manual
 *     numbers it C24 ("DC Sense"). The stored firmware value is what the game's
 *     own Switch Test displays, so C25 is what ships and what
 *     rest_closed_switch_ids keys on.
 *
 * sw_id_runtime is the game's own runtime switch-array index: the 1-based row of
 * that switch among ALL class-1 records of the master table at 0x613c28,
 * including the 16 QR-scanner status records that lead the table and are not
 * shipped here. The rule was validated against Deadpool first, where it
 * reproduces all 84 of its committed playfield/cabinet ids (the only three it
 * does not reach are Deadpool's node-12 topper rows, outside this game's node
 * map). Group ranges here: QR 1-16, node 0 -> 17-33, node 1 -> 34-45,
 * node 8 -> 46-73, node 9 -> 74-98. All 82 ids are distinct and non-zero.
 *
 * rest-at-closed: the generic name rule holds the three EOS switches and
 * Trough 1..6 (correctly leaving Trough Jam open), but NOT the coin-door
 * interlock — it matches on "Power Interlock" and this firmware names the
 * switch "COIN DOOR INTERLOCK". Without it the machine believes its door is
 * open and prints * 48V DISABLED * over Guided Setup for the whole run, so C25
 * is listed explicitly below. */
static const machine_switch_t sword_of_rage_le_1_19_0_switches[] = {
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
    {"C25", "0-SW-23", "COIN DOOR INTERLOCK", 0, 23, 33},
    {"100", "1-SW-2", "LOCKDOWN BUTTON", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"114", "1-SW-8", "TICKET NOTCH", 1, 8, 35},
    {"103", "1-SW-11", "START BUTTON", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"104", "1-SW-12", "TOURNAMENT START BUTTON", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"111", "1-SW-14", "TILT PENDULUM", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"106", "1-SW-16", "LEFT COIN", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"108", "1-SW-17", "CENTER COIN", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"107", "1-SW-18", "RIGHT COIN", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"109", "1-SW-19", "FOURTH COIN", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"110", "1-SW-20", "FIFTH COIN", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"112", "1-SW-21", "SIXTH COIN", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"113", "1-SW-22", "SLAM TILT", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"23", "8-SW-8", "SHOOTER LANE 2", 8, 8, 46},
    {"26", "8-SW-9", "LOWER LEFT 2 BANK TARGET BOTTOM", 8, 9, 47},
    {"27", "8-SW-10", "LOWER LEFT 2 BANK TARGET TOP", 8, 10, 48},
    {"33", "8-SW-11", "RIGHT 3 BANK DROP TOP", 8, 11, 49},
    {"34", "8-SW-12", "RIGHT 3 BANK DROP MIDDLE", 8, 12, 50},
    {"35", "8-SW-13", "RIGHT 3 BANK DROP BOTTOM", 8, 13, 51},
    {"24", "8-SW-15", "U/P RIGHT FLIPPER EOS", 8, 15, 52},
    {"11", "8-SW-16", "LEFT FLIPPER EOS", 8, 16, 53},
    {"1", "8-SW-17", "LEFT OUTLANE", 8, 17, 54},
    {"2", "8-SW-18", "LEFT RETURN LANE", 8, 18, 55},
    {"5", "8-SW-19", "RIGHT RETURN LANE", 8, 19, 56},
    {"6", "8-SW-20", "RIGHT OUTLANE", 8, 20, 57},
    {"60", "8-SW-21", "SHIELD VUK", 8, 21, 58},
    {"59", "8-SW-23", "SHIELD TARGET", 8, 23, 59},
    {"10", "8-SW-24", "RIGHT FLIPPER BUTTON", 8, 24, 60, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "LEFT FLIPPER BUTTON", 8, 25, 61, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "U/P RIGHT FLIPPER BUTTON", 8, 26, 62, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT},
    {"22", "8-SW-28", "SHOOTER LANE", 8, 28, 63},
    {"8", "8-SW-29", "RIGHT SLINGSHOT", 8, 29, 64},
    {"7", "8-SW-30", "LEFT SLINGSHOT", 8, 30, 65},
    {"12", "8-SW-31", "RIGHT FLIPPER EOS", 8, 31, 66},
    {"15", "8-SW-32", "TROUGH 6", 8, 32, 67},
    {"16", "8-SW-33", "TROUGH 5", 8, 33, 68},
    {"17", "8-SW-34", "TROUGH 4", 8, 34, 69},
    {"18", "8-SW-35", "TROUGH 3", 8, 35, 70},
    {"19", "8-SW-36", "TROUGH 2", 8, 36, 71},
    {"20", "8-SW-37", "TROUGH 1", 8, 37, 72},
    {"21", "8-SW-38", "TROUGH JAM", 8, 38, 73},
    {"80", "9-SW-0", "U/P LEFT ORBIT OPTO", 9, 0, 74},
    {"81", "9-SW-1", "U/P RIGHT ORBIT OPTO", 9, 1, 75},
    {"82", "9-SW-2", "U/P TARGET", 9, 2, 76},
    {"83", "9-SW-3", "U/P LOCK 1", 9, 3, 77},
    {"84", "9-SW-4", "U/P LOCK 2", 9, 4, 78},
    {"85", "9-SW-5", "U/P LOCK 3", 9, 5, 79},
    {"66", "9-SW-8", "TOP LANE LEFT", 9, 8, 80},
    {"67", "9-SW-9", "TOP LANE CENTER", 9, 9, 81},
    {"68", "9-SW-10", "TOP LANE RIGHT", 9, 10, 82},
    {"53", "9-SW-11", "FLAIL MOTOR OPTO 1", 9, 11, 83},
    {"54", "9-SW-12", "FLAIL MOTOR OPTO 2", 9, 12, 84},
    {"64", "9-SW-14", "RIGHT ORBIT", 9, 14, 85},
    {"47", "9-SW-17", "LEFT SPINNER", 9, 17, 86},
    {"48", "9-SW-18", "LEFT ORBIT", 9, 18, 87},
    {"50", "9-SW-19", "FLAIL OPTO ENTER", 9, 19, 88},
    {"51", "9-SW-20", "FLAIL EXIT", 9, 20, 89},
    {"56", "9-SW-22", "CENTER TARGET", 9, 22, 90},
    {"58", "9-SW-23", "SHIELD OPTO", 9, 23, 91},
    {"41", "9-SW-24", "LEFT 1 BANK DROP", 9, 24, 92},
    {"42", "9-SW-25", "INLINE DROP RESET", 9, 25, 93},
    {"55", "9-SW-27", "FLAIL OPTO MID", 9, 27, 94},
    {"70", "9-SW-28", "LEFT POP BUMPER", 9, 28, 95},
    {"71", "9-SW-29", "RIGHT POP BUMPER", 9, 29, 96},
    {"72", "9-SW-30", "BOTTOM POP BUMPER", 9, 30, 97},
    {"45", "9-SW-31", "CASTLE VUK", 9, 31, 98},
};

/* Switches that read CLOSED at rest beyond what the generic name rule
 * already covers — see the note above the switch array. */
static const char *const sword_of_rage_le_1_19_0_rest_closed_switch_ids[] = {
    "C25", /* COIN DOOR INTERLOCK (manual C24 "DC Sense") — else * 48V DISABLED * */
    NULL,
};

/* Drivers the game energizes and leaves energized until an explicit 0x4D
 * CoilStop, so nodebus_driver_fire_duration_ms gives them duration 0 (no
 * auto-expiry) instead of the default 120 ms pulse.
 *
 * Measured 2026-08-23, one game, after the 0x41 CoilConfig frames were split
 * off as op=config. That split is a precondition for reading this wire at all:
 * the game broadcasts a configuration refresh over every coil on a ~709 ms
 * sweep, and while those frames were decoded as fires each of these drivers
 * showed a phantom pulse train carrying its configured kick PWM (shield 512
 * clamped to 255) instead of its real drive. All three below fire at level 64
 * via nodebus_40_long and close with an explicit nodebus_4d release:
 *
 *   9-DR-0 LEFT/RIGHT GATE — the skill-shot gate selector. Fire, then release
 *     1.551 s later, four times in the session and identical to the
 *     millisecond, on a 14.58 s cycle. An order of magnitude past the default.
 *
 *   9-DR-7 MAGNET — the playfield magnet (manual part 511-5065-ND). Re-asserted
 *     every 0.584 s with no release in between, then released 65 ms after the
 *     last re-assert: ~1.23 s energized per grab.
 *
 *   9-DR-5 SHIELD — the shield downpost's 23-800 coil (manual S5.31, part
 *     090-5001-ND). Fire, explicit release 236 ms later, cycling about every
 *     500 ms; longest observed span 2.08 s.
 *
 * Coverage caveat: one game with limited play. These spans are what the mechs
 * were seen to do, not proof of their maximum, and a driver whose hold path was
 * never exercised here would not appear. Re-measure when adding a mech. */
static const char *const sword_of_rage_le_1_19_0_game_held_driver_addresses[] = {
    "9-DR-0", "9-DR-5", "9-DR-7", NULL};

/* Driver inventory — 22 rows reproduce the manual's Driver Reference (S3.2)
 * address-for-address with matching callout IDs and no board->node shift, and
 * every populated manual row (1-7, 9, 10, 12-14, 16-19, 22, 24, 26, 33-35) has
 * a firmware record. Kinds come from the firmware names: the Shaker Motor is
 * commanded on a cabinet DR line (MOTOR), `9-DR-7` MAGNET is the playfield
 * magnet (manual part 511-5065-ND), and the coin/ticket meters are digital
 * outs. The 23rd row, `9-MTR-A`, is not from the Driver Reference at all — see
 * its own comment below (same convention as Ghostbusters LE's Slimer boom and
 * Godzilla LE's 10-MTR-A building stepper).
 *
 * HELD OUT — the optional topper accessory kit. The firmware also carries
 * `10-DR-6` HEAD UP/DOWN (callout 36) and `10-DR-7` HEAD LEFT/RIGHT (37) in
 * matrix group 8, which the tool's map lands on node 10. Node 10 is not in this
 * machine's manual node table and both callouts sit past the Driver Reference's
 * last populated row (35), the same shape as Beatles' held-out group-8 topper
 * bank. They are recorded here rather than dropped: they are real devices on a
 * kit some cabinets have, and they can ship once a run enumerates the slot. */
static const machine_driver_t sword_of_rage_le_1_19_0_drivers[] = {
    {"1", "8-DR-1", "TROUGH", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "AUTO PLUNGER", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "LEFT FLIPPER", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "RIGHT FLIPPER", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "LEFT SLINGSHOT", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "RIGHT SLINGSHOT", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "SHAKER MOTOR", 1, 0, MACHINE_DRIVER_MOTOR},
    {"9", "8-DR-7", "U/P RIGHT FLIPPER", 8, 7, MACHINE_DRIVER_COIL},
    {"10", "8-DR-8", "SHIELD VUK", 8, 8, MACHINE_DRIVER_COIL},
    {"12", "9-DR-2", "LEFT POP BUMPER", 9, 2, MACHINE_DRIVER_COIL},
    {"13", "9-DR-3", "RIGHT POP BUMPER", 9, 3, MACHINE_DRIVER_COIL},
    {"14", "9-DR-4", "BOTTOM POP BUMPER", 9, 4, MACHINE_DRIVER_COIL},
    {"16", "9-DR-6", "1 BANK DROP", 9, 6, MACHINE_DRIVER_COIL},
    {"17", "9-DR-8", "U/P LOCK", 9, 8, MACHINE_DRIVER_COIL},
    {"18", "9-DR-7", "MAGNET", 9, 7, MACHINE_DRIVER_MAGNET},
    {"19", "9-DR-0", "LEFT/RIGHT GATE", 9, 0, MACHINE_DRIVER_COIL},
    {"22", "9-DR-5", "SHIELD", 9, 5, MACHINE_DRIVER_COIL},
    {"24", "9-DR-1", "CASTLE VUK", 9, 1, MACHINE_DRIVER_COIL},
    {"26", "8-DR-6", "RIGHT 3 BANK DROP", 8, 6, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2", "COIN METER", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "TICKET METER", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "TICKET DISPENSER", 1, 4, MACHINE_DRIVER_DIGITAL},
    /* The twin flail is a position-controlled motor, not a coil. The manual's
     * section 3.5 MOTOR REFERENCE lists it as two rows -- ID 1 "Flail Motor A0"
     * (9-LP-3) and ID 2 "Flail Motor A1" (9-LP-4), node 9 CN14 pins 6/5, part
     * 520-5338-00 (Dual Motor Driver) -- because those are that board's two
     * Phase-A drive halves, not two independent motors. The CPU never toggles
     * them: it commands the mech through the node-bus motor block (0x51
     * Configure / 0x55 Go / 0x56 Stop / 0x52 Status, all verified on the wire
     * addressing node 9 motor 0), and the node board runs the H-bridge locally.
     * So the profile carries ONE mech entity at the wire the game addresses,
     * with the manual's first ID. dr_idx is the motor index in that block, so
     * it repeats 9-DR-0's index; the kind is what tells a mech from a coil
     * (same convention as Ghostbusters LE's Slimer boom). */
    {"1", "9-MTR-A", "Flail Motor", 9, 0, MACHINE_DRIVER_MOTOR},
};

/* Lamp inventory — all 135 rows reproduce the manual's Light Reference (S3.4)
 * and Motor Reference (S3.5) address-for-address with matching callout IDs and
 * no board->node shift; every populated manual row has a firmware record. The
 * one blank-callout row (`0-LP-0` BACKBOX GI) is a firmware record the manual
 * has no row for, exactly as on Beatles.
 *
 * `9-LP-3` / `9-LP-4` FLAIL MOTOR A0/A1 are id-less MACHINE_LAMP_DIGITAL: they
 * are the Motor Reference's wire-end rows for the flail (see `9-MTR-A` in
 * `drivers[]` above), not independently-driven LP lines, so giving them the
 * Motor Reference's own IDs (1 and 2) would collide with Light Reference IDs 1
 * and 2 (`1-LP-0` COIN ENABLE and `1-LP-2` START BUTTON), which do publish
 * (same id-less treatment as Ghostbusters LE's `8-LP-3`/`8-LP-4` Slimer Motor
 * Forward/Backward rows).
 *
 * RESOLVED — the flail's real drive path is the node-bus motor block (0x51
 * Configure / 0x52 Status / 0x53 Home / 0x54 Away / 0x55 Go / 0x56 Stop to
 * node 9 motor 0, all verified on the wire; spike2_uart.h has the frames),
 * which spike2_uart.c's spike2_decode_motor_command() now decodes, replies
 * to, and actuates; its modelled position publishes through the `9-MTR-A`
 * driver row above.
 *
 * HELD OUT — the optional topper accessory kit, matrix group 8: 12 lamps
 * (`10-LP-0` FLAME PANEL X2, `10-LP-1..3` FACE-R/G/B, `10-LP-7/8` LEFT/RIGHT
 * EYE, `10-LP-10..15` LEFT/RIGHT SIDE 1-3), callouts 200-215 — past the Light
 * Reference's last populated row (178) and on node 10, which this machine does
 * not populate. The playfield's own flame panel and knight eyes are separate,
 * present rows (`9-LP-2`, `9-LP-59`, `9-LP-60`). */
static const machine_lamp_t sword_of_rage_le_1_19_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "COIN ENABLE", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2", "START BUTTON", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "TOURNAMENT START", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5", "LOCKDOWN BUTTON-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4", "LOCKDOWN BUTTON-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7", "LOCKDOWN BUTTON-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-56", "LEFT OUTLANE", 8, 56, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-57", "LEFT RETURN LANE", 8, 57, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-3", "KICKBACK", 8, 3, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-4", "SHOOT AGAIN", 8, 4, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-61", "RIGHT RETURN LANE", 8, 61, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-62", "RIGHT OUTLANE", 8, 62, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-49", "(K)NIGHT", 8, 49, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-48", "K(N)IGHT", 8, 48, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-47", "KN(I)GHT", 8, 47, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-46", "KNI(G)HT", 8, 46, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-45", "KNIG(H)T", 8, 45, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-44", "KNIGH(T)", 8, 44, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-60", "MAGNA-SAVE", 8, 60, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-41", "LIGHTNING BOLT 1-R", 8, 41, MACHINE_LAMP_RGB_R},
    {"27", "8-LP-42", "LIGHTNING BOLT 1-G", 8, 42, MACHINE_LAMP_RGB_G},
    {"28", "8-LP-43", "LIGHTNING BOLT 1-B", 8, 43, MACHINE_LAMP_RGB_B},
    {"29", "8-LP-38", "LIGHTNING BOLT 2-R", 8, 38, MACHINE_LAMP_RGB_R},
    {"30", "8-LP-39", "LIGHTNING BOLT 2-G", 8, 39, MACHINE_LAMP_RGB_G},
    {"31", "8-LP-40", "LIGHTNING BOLT 2-B", 8, 40, MACHINE_LAMP_RGB_B},
    {"32", "8-LP-35", "LIGHTNING BOLT 3-R", 8, 35, MACHINE_LAMP_RGB_R},
    {"33", "8-LP-36", "LIGHTNING BOLT 3-G", 8, 36, MACHINE_LAMP_RGB_G},
    {"34", "8-LP-37", "LIGHTNING BOLT 3-B", 8, 37, MACHINE_LAMP_RGB_B},
    {"35", "8-LP-32", "LIGHTNING BOLT 4-R", 8, 32, MACHINE_LAMP_RGB_R},
    {"36", "8-LP-33", "LIGHTNING BOLT 4-G", 8, 33, MACHINE_LAMP_RGB_G},
    {"37", "8-LP-34", "LIGHTNING BOLT 4-B", 8, 34, MACHINE_LAMP_RGB_B},
    {"38", "8-LP-29", "LIGHTNING BOLT 5-R", 8, 29, MACHINE_LAMP_RGB_R},
    {"39", "8-LP-30", "LIGHTNING BOLT 5-G", 8, 30, MACHINE_LAMP_RGB_G},
    {"40", "8-LP-31", "LIGHTNING BOLT 5-B", 8, 31, MACHINE_LAMP_RGB_B},
    {"41", "8-LP-26", "LIGHTNING BOLT 6-R", 8, 26, MACHINE_LAMP_RGB_R},
    {"42", "8-LP-27", "LIGHTNING BOLT 6-G", 8, 27, MACHINE_LAMP_RGB_G},
    {"43", "8-LP-28", "LIGHTNING BOLT 6-B", 8, 28, MACHINE_LAMP_RGB_B},
    {"44", "8-LP-23", "LIGHTNING BOLT 7-R", 8, 23, MACHINE_LAMP_RGB_R},
    {"45", "8-LP-24", "LIGHTNING BOLT 7-G", 8, 24, MACHINE_LAMP_RGB_G},
    {"46", "8-LP-25", "LIGHTNING BOLT 7-B", 8, 25, MACHINE_LAMP_RGB_B},
    {"47", "8-LP-20", "LIGHTNING BOLT 8-R", 8, 20, MACHINE_LAMP_RGB_R},
    {"48", "8-LP-21", "LIGHTNING BOLT 8-G", 8, 21, MACHINE_LAMP_RGB_G},
    {"49", "8-LP-22", "LIGHTNING BOLT 8-B", 8, 22, MACHINE_LAMP_RGB_B},
    {"50", "8-LP-17", "LIGHTNING BOLT 9-R", 8, 17, MACHINE_LAMP_RGB_R},
    {"51", "8-LP-18", "LIGHTNING BOLT 9-G", 8, 18, MACHINE_LAMP_RGB_G},
    {"52", "8-LP-19", "LIGHTNING BOLT 9-B", 8, 19, MACHINE_LAMP_RGB_B},
    {"53", "8-LP-14", "LIGHTNING BOLT 10-R", 8, 14, MACHINE_LAMP_RGB_R},
    {"54", "8-LP-15", "LIGHTNING BOLT 10-G", 8, 15, MACHINE_LAMP_RGB_G},
    {"55", "8-LP-16", "LIGHTNING BOLT 10-B", 8, 16, MACHINE_LAMP_RGB_B},
    {"56", "8-LP-11", "LIGHTNING BOLT 11-R", 8, 11, MACHINE_LAMP_RGB_R},
    {"57", "8-LP-12", "LIGHTNING BOLT 11-G", 8, 12, MACHINE_LAMP_RGB_G},
    {"58", "8-LP-13", "LIGHTNING BOLT 11-B", 8, 13, MACHINE_LAMP_RGB_B},
    {"59", "8-LP-8", "LIGHTNING BOLT 12-R", 8, 8, MACHINE_LAMP_RGB_R},
    {"60", "8-LP-9", "LIGHTNING BOLT 12-G", 8, 9, MACHINE_LAMP_RGB_G},
    {"61", "8-LP-10", "LIGHTNING BOLT 12-B", 8, 10, MACHINE_LAMP_RGB_B},
    {"63", "8-LP-58", "LEFT 2 BANK TARGET-BOTTOM", 8, 58, MACHINE_LAMP_FEATURE},
    {"64", "8-LP-59", "LEFT 2 BANK TARGET-TOP", 8, 59, MACHINE_LAMP_FEATURE},
    {"66", "9-LP-41", "CASTLE LIGHTNING BOLT-R", 9, 41, MACHINE_LAMP_RGB_R},
    {"67", "9-LP-42", "CASTLE LIGHTNING BOLT-G", 9, 42, MACHINE_LAMP_RGB_G},
    {"68", "9-LP-43", "CASTLE LIGHTNING BOLT-B", 9, 43, MACHINE_LAMP_RGB_B},
    {"69", "9-LP-44", "KNIGHT MODE", 9, 44, MACHINE_LAMP_FEATURE},
    {"70", "9-LP-45", "ADD-A-BALL", 9, 45, MACHINE_LAMP_FEATURE},
    {"72", "9-LP-56", "LEFT ORBIT LIGHTNING BOLT 1-R", 9, 56, MACHINE_LAMP_RGB_R},
    {"73", "9-LP-57", "LEFT ORBIT LIGHTNING BOLT 1-G", 9, 57, MACHINE_LAMP_RGB_G},
    {"74", "9-LP-58", "LEFT ORBIT LIGHTNING BOLT 1-B", 9, 58, MACHINE_LAMP_RGB_B},
    {"75", "9-LP-30", "LEFT ORBIT LIGHTNING BOLT 2-R", 9, 30, MACHINE_LAMP_RGB_R},
    {"76", "9-LP-31", "LEFT ORBIT LIGHTNING BOLT 2-G", 9, 31, MACHINE_LAMP_RGB_G},
    {"77", "9-LP-32", "LEFT ORBIT LIGHTNING BOLT 2-B", 9, 32, MACHINE_LAMP_RGB_B},
    {"79", "9-LP-27", "FLAIL LIGHTNING BOLT-R", 9, 27, MACHINE_LAMP_RGB_R},
    {"80", "9-LP-28", "FLAIL LIGHTNING BOLT-G", 9, 28, MACHINE_LAMP_RGB_G},
    {"81", "9-LP-29", "FLAIL LIGHTNING BOLT-B", 9, 29, MACHINE_LAMP_RGB_B},
    {"82", "9-LP-23", "FLAIL ARROW 1", 9, 23, MACHINE_LAMP_FEATURE},
    {"83", "9-LP-40", "FLAIL ARROW 2", 9, 40, MACHINE_LAMP_FEATURE},
    {"85", "9-LP-24", "CENTER TARGET LIGHTNING BOLT-R", 9, 24, MACHINE_LAMP_RGB_R},
    {"86", "9-LP-25", "CENTER TARGET LIGHTNING BOLT-G", 9, 25, MACHINE_LAMP_RGB_G},
    {"87", "9-LP-26", "CENTER TARGET LIGHTNING BOLT-B", 9, 26, MACHINE_LAMP_RGB_B},
    {"88", "9-LP-22", "CENTER TARGET ARROW 1", 9, 22, MACHINE_LAMP_FEATURE},
    {"89", "9-LP-15", "CENTER TARGET ARROW 2", 9, 15, MACHINE_LAMP_FEATURE},
    {"91", "9-LP-19", "SHIELD LIGHTNING BOLT-R", 9, 19, MACHINE_LAMP_RGB_R},
    {"92", "9-LP-20", "SHIELD LIGHTNING BOLT-G", 9, 20, MACHINE_LAMP_RGB_G},
    {"93", "9-LP-21", "SHIELD LIGHTNING BOLT-B", 9, 21, MACHINE_LAMP_RGB_B},
    {"94", "9-LP-12", "RIGHT LOCK", 9, 12, MACHINE_LAMP_FEATURE},
    {"95", "9-LP-13", "EXTRA BALL", 9, 13, MACHINE_LAMP_FEATURE},
    {"96", "9-LP-14", "MYSTERY", 9, 14, MACHINE_LAMP_FEATURE},
    {"98", "9-LP-16", "SHIELD TARGET LIGHTNING BOLT-R", 9, 16, MACHINE_LAMP_RGB_R},
    {"99", "9-LP-17", "SHIELD TARGET LIGHTNING BOLT-G", 9, 17, MACHINE_LAMP_RGB_G},
    {"100", "9-LP-18", "SHIELD TARGET LIGHTNING BOLT-B", 9, 18, MACHINE_LAMP_RGB_B},
    {"101", "9-LP-11", "LIGHT LOCK", 9, 11, MACHINE_LAMP_FEATURE},
    {"103", "9-LP-48", "RIGHT ORBIT LIGHTNING BOLT 1-R", 9, 48, MACHINE_LAMP_RGB_R},
    {"104", "9-LP-49", "RIGHT ORBIT LIGHTNING BOLT 1-G", 9, 49, MACHINE_LAMP_RGB_G},
    {"105", "9-LP-50", "RIGHT ORBIT LIGHTNING BOLT 1-B", 9, 50, MACHINE_LAMP_RGB_B},
    {"106", "9-LP-51", "RIGHT ORBIT LIGHTNING BOLT 2-R", 9, 51, MACHINE_LAMP_RGB_R},
    {"107", "9-LP-52", "RIGHT ORBIT LIGHTNING BOLT 2-G", 9, 52, MACHINE_LAMP_RGB_G},
    {"108", "9-LP-53", "RIGHT ORBIT LIGHTNING BOLT 2-B", 9, 53, MACHINE_LAMP_RGB_B},
    {"110", "9-LP-10", "RIGHT 3 BANK DROP-TOP", 9, 10, MACHINE_LAMP_FEATURE},
    {"111", "9-LP-9", "RIGHT 3 BANK DROP-MID", 9, 9, MACHINE_LAMP_FEATURE},
    {"112", "9-LP-8", "RIGHT 3 BANK DROP-BOTTOM", 9, 8, MACHINE_LAMP_FEATURE},
    {"115", "9-LP-33", "TOP LANE-(W)AR", 9, 33, MACHINE_LAMP_FEATURE},
    {"116", "9-LP-34", "TOP LANE-W(A)R", 9, 34, MACHINE_LAMP_FEATURE},
    {"117", "9-LP-35", "TOP LANE-WA(R)", 9, 35, MACHINE_LAMP_FEATURE},
    {"120", "9-LP-2", "FLAME PANEL", 9, 2, MACHINE_LAMP_FEATURE},
    {"125", "9-LP-59", "KNIGHT LEFT EYE", 9, 59, MACHINE_LAMP_FEATURE},
    {"126", "9-LP-60", "KNIGHT RIGHT EYE", 9, 60, MACHINE_LAMP_FEATURE},
    {"127", "9-LP-61", "KNIGHT MASK-R", 9, 61, MACHINE_LAMP_RGB_R},
    {"128", "9-LP-62", "KNIGHT MASK-G", 9, 62, MACHINE_LAMP_RGB_G},
    {"129", "9-LP-63", "KNIGHT MASK-B", 9, 63, MACHINE_LAMP_RGB_B},
    {"131", "9-LP-39", "LOCK 1", 9, 39, MACHINE_LAMP_FEATURE},
    {"132", "9-LP-47", "LOCK 2", 9, 47, MACHINE_LAMP_FEATURE},
    {"133", "9-LP-55", "LOCK 3", 9, 55, MACHINE_LAMP_FEATURE},
    {"140", "8-LP-5", "LEFT FLOOD-R", 8, 5, MACHINE_LAMP_RGB_R},
    {"141", "8-LP-6", "LEFT FLOOD-G", 8, 6, MACHINE_LAMP_RGB_G},
    {"142", "8-LP-7", "LEFT FLOOD-B", 8, 7, MACHINE_LAMP_RGB_B},
    {"143", "9-LP-5", "RIGHT FLOOD-R", 9, 5, MACHINE_LAMP_RGB_R},
    {"144", "9-LP-6", "RIGHT FLOOD-G", 9, 6, MACHINE_LAMP_RGB_G},
    {"145", "9-LP-7", "RIGHT FLOOD-B", 9, 7, MACHINE_LAMP_RGB_B},
    {"150", "1-LP-1", "COIN DOOR GI", 1, 1, MACHINE_LAMP_GI},
    {"151", "8-LP-0", "BOTTOM GI-RED", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1", "BOTTOM GI-WHT", 8, 1, MACHINE_LAMP_GI},
    {"154", "9-LP-0", "TOP GI-RED", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1", "TOP GI-WHT", 9, 1, MACHINE_LAMP_GI},
    {"160", "8-LP-2", "BOTTOM ARCH FLASH (2X)", 8, 2, MACHINE_LAMP_FLASHER},
    {"163", "8-LP-50", "CENTER FLASH", 8, 50, MACHINE_LAMP_FLASHER},
    {"165", "9-LP-46", "LEFT ORBIT FLASH", 9, 46, MACHINE_LAMP_FLASHER},
    {"166", "9-LP-54", "SHIELD VUK FLASH", 9, 54, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-36", "LEFT POP BUMPER", 9, 36, MACHINE_LAMP_FEATURE},
    {"171", "9-LP-37", "RIGHT POP BUMPER", 9, 37, MACHINE_LAMP_FEATURE},
    {"172", "9-LP-38", "BOTTOM POP BUMPER", 9, 38, MACHINE_LAMP_FEATURE},
    {"174", "8-LP-51", "FLAIL FLASH 1 (2X)", 8, 51, MACHINE_LAMP_FLASHER},
    {"175", "8-LP-52", "FLAIL FLASH 2 (2X)", 8, 52, MACHINE_LAMP_FLASHER},
    {"176", "8-LP-53", "FLAIL FLASH 3 (2X)", 8, 53, MACHINE_LAMP_FLASHER},
    {"177", "8-LP-54", "FLAIL FLASH 4 (2X)", 8, 54, MACHINE_LAMP_FLASHER},
    {"178", "8-LP-55", "FLAIL FLASH 5 (2X)", 8, 55, MACHINE_LAMP_FLASHER},
    {"", "9-LP-3", "FLAIL MOTOR A0", 9, 3, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-4", "FLAIL MOTOR A1", 9, 4, MACHINE_LAMP_DIGITAL},
};

/* start_diag — the "why is Start blocked" diagnostic; it gates nothing and is
 * only read on a dump_switches request.
 *
 * installed_balls_va 0x5de94c is derived from TWO independent references that
 * agree: the two ball-count accessors twin uniquely against Deadpool
 * (0x2a3060 -> 0x321ef8, 24/24; 0x2a3164 -> 0x321ffc, 30/30) and each forms the
 * anchor at the same instruction offset its Deadpool counterpart does (+0x20
 * and +0x00). The byte is file-backed .data and reads 6, which the manual's own
 * parts list confirms ("Pinballs — 6") and the machine's six-position trough
 * (Trough 1..6) accounts for entirely; the same read on Deadpool returns its
 * known-correct 6, which is the control.
 *
 * device_table_va is deliberately left 0 — the per-device ball-device table
 * layout has not been derived for this binary, and with it 0 the runtime
 * reports installed only, which is enough to settle the ball count. The other
 * fields keep Deadpool's structure constants so the table can be populated
 * later without re-deriving them. */
static const machine_start_diag_profile_t sword_of_rage_le_1_19_0_start_diag = {
    .phase_mask_va = 0,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x5de94cULL,
    .device_table_va = 0,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 2,
    .device_update_va = 0,
    .device_increment_va = 0,
    .device_decrement_va = 0,
    .device_tick_va = 0,
    .verified = 1,
};

/* The twin flail (node 9 motor-block selector 0) runs straight off gear motor
 * 041-5145-02, "Flail GEARMOTOR 24VDC, 500 RPM" (vendor listing for flail
 * motor assembly 511-1089-00). Its 1:1 timing belt (two 16-tooth pulleys,
 * Twin Flail Tower 500-1127-02, operations manual 500-55N1-01 p44) turns the
 * flail at the motor's speed, so a full-power turn is 60000 / 500 = 120 ms.
 * Scaled by power / 255, this matches the countdown the game sends with every
 * captured Home/Away/Go. The pinnode firmware stops the motor (status 0x0040)
 * when that many node-clock ticks pass without its watchdog opto closing
 * (docs/platforms/spike2/hardware/node-timebase.md for the clock), and the
 * game sets it to 31250 / power ms at either clock (Home 0x5a: 347 at 1000 Hz,
 * 444 at 1280 Hz; Go 0x28: 781 and 999). That is one turn at 120 * 255 /
 * power = 30600 / power ms, within 2 percent. The rated speed is unloaded.
 *
 * The flail is a spinner (spike2_uart.c): its flag (535-1899-00, manual p44)
 * has two tabs 180 degrees apart, read by FLAIL MOTOR OPTO 1 / 2 (9-SW-11 /
 * 9-SW-12) about 90 degrees apart (opto board drawing, p32). The game parks it
 * with Go 0x4b (opto 1) at boot and alternates Go 0x4b / 0x4c in play. The
 * angles are a declaration, not firmware data: opto 1 = OPEN (arms level,
 * position 25/75, the VLM rest bake), opto 2 = CLOSED (a quarter turn on,
 * 0/50, a mace hanging in the ramp lane; owner's choice, 2026-11-27). Each
 * opto reads closed within 4 units (14 degrees) of a tab centre. */
static const machine_motor_block_pacing_t sword_of_rage_le_1_19_0_motor_block_pacing[] = {
    {9, 0, 120, 2, {11, 12}, {25, 0}, 2, 4},
};

/* Exact queue allocation/insert/remove/worker proof: STARTUP_READINESS.md. */
static const machine_event_queue_profile_t sword_of_rage_le_1_19_0_event_queue = {
    .queue_state_va = 0x652a08ULL,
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
static const machine_startup_profile_t sword_of_rage_le_1_19_0_startup = {
    .game_sha256 = "a66303b42e27a938522ffd8044b385b4755b3f5f541fb76117772d0dce7f79dd",
    .initialization_entry_va = 0x308b40ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x2ebe88ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x322340ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x322578ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x36523cULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x6abeb0ULL,
    .node_state_va = 0x6abf94ULL,
    .boot_complete_va = 0x6acb94ULL,
    .factory_bitmap_pointer_va = 0x666924ULL,
    .bitmap_size = 9,
    .verified = 1,
};

const machine_profile_t sword_of_rage_le_1_19_0_profile = {
    .profile_id = "SWORD_OF_RAGE_LE/1.19.0",
    .startup = &sword_of_rage_le_1_19_0_startup,
    .event_queue = &sword_of_rage_le_1_19_0_event_queue,
    .game_id = "SWORD_OF_RAGE_LE",
    .game_version = "1.19.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "SWORD_OF_RAGE_LE 1.19.0",
    .game_dir_name = "sword_of_rage_le",
    .stern_model_code = "N2",        /* manual SKU table: LE = 500-55N2-01 */
    .stern_game_number = "500-55N2-01",
    .machine_configuration_code = "N2", /* PROVISIONAL — reconfirm from the --debug broadcast */
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = sword_of_rage_le_1_19_0_switches,
    .switch_count = sizeof(sword_of_rage_le_1_19_0_switches) /
                    sizeof(sword_of_rage_le_1_19_0_switches[0]),
    .rest_closed_switch_ids = sword_of_rage_le_1_19_0_rest_closed_switch_ids,
    .game_held_driver_addresses =
        sword_of_rage_le_1_19_0_game_held_driver_addresses,
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = sword_of_rage_le_1_19_0_drivers,
    .driver_count = sizeof(sword_of_rage_le_1_19_0_drivers) /
                    sizeof(sword_of_rage_le_1_19_0_drivers[0]),
    .lamps = sword_of_rage_le_1_19_0_lamps,
    .lamp_count = sizeof(sword_of_rage_le_1_19_0_lamps) /
                  sizeof(sword_of_rage_le_1_19_0_lamps[0]),

    /* Switch anchors derived from this ELF, full-body twinchecked, and
     * cross-checked against the manual's Switch Reference. Prove at runtime
     * with a dump_switches request: expect 82 entries and 0 logical/raw
     * mismatches at idle. */
    .switch_anchors = &sword_of_rage_le_1_19_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &sword_of_rage_le_1_19_0_frame_timer,
    /* radium_text left NULL — display-text extraction is polish and its
     * vtable address point has not been derived for this binary. */

    /* Increment 3 — nodebus commissioning. node_status_ok_patch_va is
     * byte-guarded in the runtime (writes 0x07 -> 0x02 only if the live byte is
     * 0x07), and firmware_v matches the loaded 1.33.0 records, so the
     * default-version echo classifies nodes Ok. Confirm with a --debug run:
     * "node-status writer patched (status 7->2) @ 0x2ea2f8", the game renders
     * past node-board search with no reset loop, and LOCATING NODE BOARDS
     * lists 1 8 9. */
    .nodebus = &sword_of_rage_le_1_19_0_nodebus,
    .patches = &sword_of_rage_le_1_19_0_patch_profile,
    .eeprom_marker_repairs = sword_of_rage_le_1_19_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(sword_of_rage_le_1_19_0_eeprom_marker_repairs) /
                                  sizeof(sword_of_rage_le_1_19_0_eeprom_marker_repairs[0]),
    .start_diag = &sword_of_rage_le_1_19_0_start_diag,
    /* motor_block_switch_targets: the flail's captured Configure carries no
     * home/away switch bytes ([4][5] = 00 00; the full frame is
     * motor_configure_wire in tests/platforms/spike2/spike2_motor_block.c),
     * so it stays on the timed position model. */
    .motor_block_switch_targets = 0,
    .motor_block_pacing = sword_of_rage_le_1_19_0_motor_block_pacing,
    .motor_block_pacing_count = sizeof(sword_of_rage_le_1_19_0_motor_block_pacing) /
                                sizeof(sword_of_rage_le_1_19_0_motor_block_pacing[0]),
};
