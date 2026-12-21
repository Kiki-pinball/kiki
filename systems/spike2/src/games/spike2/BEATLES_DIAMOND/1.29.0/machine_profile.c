/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

#include "games/spike2/BEATLES_DIAMOND/1.29.0/machine_profile.h"

/* The Beatles Diamond Edition 1.29.0 — Spike 2 (armhf ELF32 ARM EABI5 EXEC,
 * non-PIE, image base 0x8000; code VA = file offset + 0x8000, RW VA = file
 * offset + 0x10000; game_base resolves to 0). Seventh Spike-2 bring-up.
 *
 * GENERATION NOTE. The machine is a 2018 title, which the new-game playbook
 * flags as the generation where its tooling can stop applying. It does not here
 * — all three generation probes came back "modern":
 *   - `build_inventory.py` detects a master table (0x571118, 249 records) and
 *     emits all three classes.
 *   - `twincheck.py find` resolves the shared SDK functions against Deadpool LE
 *     1.16.0 uniquely (self-twin controls reproduced Deadpool's own addresses
 *     first in every case).
 *   - the binary carries device-test image labels (`Test/beatles_playfield`,
 *     `Test/beatles_backpanel`).
 * So the switch subsystem is still the two-fixed-globals form that
 * machine_switch_anchors_t encodes, NOT the 2019 Munsters singleton form, and
 * the inventory comes from the firmware rather than only the manual.
 *
 * Identity provenance: netbridge 0.5.0 (usr/local/spike/netbridge-0_5_0.hex,
 * md5-identical to Deadpool's and Munsters Pro's); node firmware 1.33.0 (the
 * *-1_33_0.hex family in the game dir). Model code K9 from the service
 * manual's SKU table (Diamond = 500-55K9-01). The shared game binary broadcasts
 * factory configuration K8 on a clean 1.29.0 boot; that software configuration
 * identity is distinct from the Diamond model/SKU. See profile.conf.
 *
 * All VAs below were derived from THIS binary. Every function twin is a
 * full-body `tools/portgen/twincheck.py` match against Deadpool LE 1.16.0 (the
 * committed reference whose same-shaped values are already runtime-proven), and
 * every data anchor was read out of this binary's own disassembly. Anything not
 * derived stays 0/NULL: an un-derived VA is zero-checked and skipped, a wrong
 * one SIGSEGVs or silently runs the wrong code.
 *
 * Twin table (Deadpool RVA -> Beatles RVA, all unique, self-twin controlled):
 *   read_switch_state      0x27ef60 -> 0x1f8290   (14 insns)
 *   translate_switch       0x27fafc -> 0x1f8e2c   (103 insns)
 *   node status classifier 0x2565a0 -> 0x15b77c   (129 insns)
 *   factory-key query      0x2b1aa8 -> 0x1e5624   (20 insns)
 *   EEPROM marker writer   0x38c9a4 -> 0x193a44   (35 insns)
 *   GameSD boot gate       0x33bb70 -> 0xfc084    (70 insns)
 *   GameSD repair sequence 0x25a6d4 -> 0x1aab04   (see note below)
 *   GameSD setter body     0x25ab0c -> 0x1aaf3c   (chunkfind, 6/7 windows)
 *   frame-timer callback   0x15dbc0 -> 0x1346f4   (38 insns)
 */

/* Switch-subsystem anchors, read from this binary's own disassembly. The twins
 * are instruction-identical to Deadpool's, including every struct offset:
 *   read_switch_state 0x1f8290:  movw/movt r3,0x602dd0; ldr r3,[r3];
 *                                cmp r0,r3            -> DIRECT u32 count cell
 *                                movw/movt r3,0x5b7294; ldr r3,[r3];
 *                                add r0,r3,r0,lsl #5  -> array ptr, stride 0x20
 *                                ldrb r0,[r0,#0x18]   -> state byte +0x18
 *   translate_switch 0x1f8e2c:   add r3,r7,r7,lsl #2 ; lsl r3,r3,#5  -> chan*0xa0
 *                                add r9,r8,#16 ; add r5,r3,#20 ; add r5,r9,r5
 *                                with r8 = 0x5b7294  -> per-channel idle base
 *                                = 0x5b7294 + 0x24 = 0x5b72b8, stride 0xa0.
 * The idle base is read from the instruction stream, not assumed as
 * array_ptr + const; it happens to land on the same +0x24 relation Deadpool
 * (0x72da18/0x72da3c) and King Kong hold.
 * switch_ok_gate left 0: on Spike 2 the ok-gate twin returns a fault code, not
 * a boolean success value, so it stays off the diagnostic-only readback. */
static const machine_switch_anchors_t beatles_diamond_1_29_0_switch_anchors = {
    .switch_array_ptr_va  = 0x5b7294ULL,
    .switch_count_ptr_va  = 0x602dd0ULL,
    .channel_idle_base_va = 0x5b72b8ULL,
    .channel_idle_stride  = 0xa0ULL,
    .read_switch_state_va = 0x1f8290ULL,
    .translate_switch_va  = 0x1f8e2cULL,
    .switch_ok_gate_va    = 0,
    /* Godzilla LE 1.15.0 translate/dispatch twins, with the same live
     * register operands: strh ip,[r0,#0x16], strb r5,[r4,#0x18], and the
     * event-scheduler BL respectively. These hooks observe switch delivery. */
    .switch_event_enqueue_va = 0x1f8f38ULL,
    .switch_event_dispatch_va = 0x1f8b94ULL,
    .switch_event_schedule_va = 0x1f8b00ULL,
};

/* frame_timer — required before the portable runtime will run a Spike-2 title
 * at all (the ARM32 timer_create emulation refuses a SIGEV_THREAD request whose
 * callback/argument do not match the profile).
 *
 * The playbook says not to derive this statically, because the values it wants
 * are the guest's own timer_create arguments. Here they were read from exactly
 * that: the literal argument set-up at the `bl timer_create` call site. The
 * callback twins uniquely (Deadpool 0x15dbc0 -> 0x1346f4), it has exactly one
 * address-forming reference in the binary (0x135cfc), and the surrounding six
 * instructions are byte-identical to Deadpool's committed, runtime-confirmed
 * site:
 *   0x135cf8  movw/movt ip,0x586f80 ; str ip,[sp,#0x18]   sigev_value.sival_ptr
 *   0x135cfc  movw/movt r3,0x1346f4 ; str r3,[sp,#0x24]   sigev_notify_function
 *   0x135d18  bl timer_create
 * (Deadpool: 0x15f1c8 -> 0x731280 @ [sp,#0x18], 0x15f1cc -> 0x15dbc0 @
 * [sp,#0x24] — its committed pair exactly.) Confirm against the guest anyway on
 * the first run with KIKI_ARM32_TIMER_TRACE=1. */
static const machine_frame_timer_profile_t beatles_diamond_1_29_0_frame_timer = {
    .callback_va = 0x1346f4ULL,
    .callback_argument_va = 0x586f80ULL,
    /* Unique 68-instruction twin of Godzilla LE 1.15.0 procDispatch
     * at 0x4af448; diagnostic thread identity, not a scheduling patch. */
    .proc_dispatch_va = 0x1ab444ULL,
    .verified = 1,
};

/* Exact 1.29.0 ELF SHA-256:
 * 3e1281563cd4fe5024668b78998276e61388e4a64a530a782e82c9bd84c9d2ae.
 * Radium::Text render is the Deadpool LE 1.16.0 0x4d74c0 twin: all code
 * through +0x460 matches after relocation masking; the remaining tail is
 * its literal pool. RTTI at 0x53c438 names N6Radium4TextE, the vtable starts
 * at 0x53c448, and address point +39*4 contains this render entry. The
 * enabled byte and std::string member offsets are unchanged in that body. */
static const machine_radium_text_profile_t beatles_diamond_1_29_0_radium_text = {
    .render_va = 0x40fa28ULL,
    .vtable_address_point_va = 0x53c450ULL,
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

/* Spike 2 node topology, from the service manual's own node table (S3.1):
 * Node 0 SPIKE 2 CPU Node (backbox), Node 1 Cabinet Node, Node 8 and Node 9
 * Playfield 48V Core-Driver Nodes. 8a (trough serial opto receiver extension)
 * and 8b/8c/8d/9a (LED boards) are passive sub-boards on those nodes, not
 * addressed slots.
 *
 * The original manual predates the Insider Connected upgrade kit. Its
 * {0,1,8,9} base topology therefore does not exclude the retrofit reader.
 * Model that reader as node 4, like Deadpool LE 1.16.0; the 1.29.0 binary
 * carries its 16 status pseudo-switches and QR SCANNER BACKLIGHT record.
 * Live 1.29.0 verification: node 4 classifies Ok (2), and an injected scan
 * reaches player_auth through the guest's normal QR handler (2026-09-19).
 * Node 10 remains absent: no SPI servo is declared for this machine.
 * Roles/chip_ids mirror the other Spike-2 profiles (same node hardware and
 * .hex families); every chip_id here is present in this binary's own
 * lpc_chip_vtable. Provisional until a --debug enumeration confirms the used
 * subset — the game prints its own LOCATING NODE BOARDS list. */
static const machine_nodebus_slot_t beatles_diamond_1_29_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* Nodebus. lpc_chip_vtable 0x4f6df8, located by content: Deadpool's 28-record
 * chip-id column at stride 0x1c matches here uniquely and in FULL (all 28
 * chip_ids and all 28 key2 values identical; the only per-game difference is
 * each record's +0x04 name pointer, which relocates). Count checked at the END
 * too, per the Munsters lesson: record 28 is already the `.rodata` string that
 * follows in both binaries, so this title keeps Deadpool's 28 rather than
 * Munsters' 27.
 *
 * node_status_ok_patch_va 0x15b7fc is the `mov r3,#7` (word 0xe3a03007) at
 * classifier-twin start + 0x80 — the same +0x80 offset Deadpool (0x2565a0 ->
 * 0x256620), Godzilla and D&D hold — guarded by the version-byte compare
 * (`ldrb r2,[r6,#0x1c]; ldrb r3,[sp,#0x1e]; cmp; beq`) and feeding
 * `str r3,[r6,#0x18]`, the per-node status field. The runtime rewrites the low
 * byte 0x07 -> 0x02 so present nodes classify Ok instead of version-mismatch
 * looping.
 *
 * firmware_v matches the loaded node firmware 1.33.0, so the default-version
 * echo classifies nodes Ok on its own. The exact-ELF accessor 0x8dd34 is the
 * full twin of Deadpool LE 1.16.0 0x30b538 and returns 0x584290 + slot*0xe0
 * directly, with no active-record scan. The counter-clear twin at 0x453398
 * resolves its literal to 0x61c83c (Deadpool 0x51afd0 -> 0x7571b4); UART
 * status replies must echo this per-slot counter rather than zero.
 * Firmware-list consumers 0x358418, 0x358690 and 0x3586cc independently form
 * 0x602668, matching Godzilla LE 1.15.0's three consumers of 0x7e233c.
 * Slot serials are optional synthetic wire identities, not executable offsets.
 * No verified runtime offsets are available on this platform. */
/* factory_blocks intentionally absent: the declared topology has no servo
 * board to receive a factory-calibration payload. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t beatles_diamond_1_29_0_nodebus = {
    .node_record_base_va         = 0x584290ULL,
    .node_record_stride          = 0xe0ULL,
    .node_record_active_off      = 0,
    .node_send_counter_va        = 0x61c83cULL,
    .node_status_ok_patch_va     = 0x15b7fcULL,
    .firmware_list_head_va       = 0x602668ULL,
    .lpc_chip_vtable_va          = 0x4f6df8ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = beatles_diamond_1_29_0_nodebus_slots,
    .populated_slot_count = sizeof(beatles_diamond_1_29_0_nodebus_slots) /
                            sizeof(beatles_diamond_1_29_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-Key DRM bypass — the 5 BL callsites to this binary's public
 * factory-key query twin at 0x1e5624, each patched -> mov r0,#1. The twin is a
 * full-body 20/20 match of Deadpool's 0x2b1aa8 and reads the same config
 * EEPROM window (`mov r0,#0x50; mov r1,#0x40; mov r3,#0xc0`). blscan.py was
 * validated first by reproducing Deadpool's five committed sites exactly, then
 * run here; bl_expected is the exact live BL word at each site, so a wrong
 * derivation fails the applier's guard rather than patching something else. */
static const machine_bl_patch_t beatles_diamond_1_29_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x0b49ccULL, 0xeb04c314u},
    {"factory_key_gate_2", 0x10a464ULL, 0xeb036c6eu},
    {"factory_key_gate_3", 0x188a6cULL, 0xeb0172ecu},
    {"factory_key_gate_4", 0x19a03cULL, 0xeb012d78u},
    {"factory_key_gate_5", 0x1ae2b8ULL, 0xeb00dcd9u},
};

/* SD/game-validation bypass. Both halves ship, per the playbook's reader-vs-
 * setter rule: the readers clear the BOOT gate, the setter clears the lower
 * validator object's error byte at GAME START.
 *
 * error latch 0x1aa110 — pinned by CALL-GRAPH position, not by byte-twinning
 * (the accessor is `ldrb r0,[r0,#5]; bx lr`, far too generic to twin). The boot
 * gate twins uniquely (Deadpool 0x33bb70 -> 0xfc084, 70/70 insns) and its first
 * call, at gate + 0x18, is the latch: Deadpool 0x33bb88 -> 0x259ce0, Beatles
 * 0xfc09c -> 0x1aa110. The two accessors are byte-identical.
 *
 * repair sequence 0x1aab04 — the whole-body find is NOT unique for this small
 * 7-instruction function (two candidates here, and two in Deadpool itself), so
 * it is pinned by three agreeing signals instead: it sits at latch + 0x9f4,
 * exactly as Deadpool's 0x25a6d4 does; its two calls land at latch + 0x278 and
 * latch + 0x484, exactly as Deadpool's do (0x259f58 / 0x25a164); and the rival
 * candidate 0x1504bc diverges from Deadpool's body at + 0x1c (a `mov r0,#0x49`
 * and a call outside the neighbourhood).
 *
 * setter 0x1ab1d0 — whole-body find returned ZERO candidates, which means an
 * edited body rather than a bad scan, so chunkfind was used: 6 of 7 interior
 * windows agree on start 0x1aaf3c, the head is byte-identical for 130 of 174
 * instructions, both bodies are 174 instructions, and the preceding
 * instruction is a return. The setter site is that start + 0x294 (Deadpool
 * 0x25ab0c + 0x294 = 0x25ada0), and the site reads `mov r3,#1` followed by
 * `strb r3,[r4,#5]` — the same instruction pair, at the same offset, writing
 * the same +5 byte the latch reads. */
/* Deadpool's additional cosmetic IC-validation-banner patches are not needed
 * by the retained 1.29.0 runs: local-IC attract/game start and the combined
 * factory-invalid/QR-disconnected/offline saved-state run render without that
 * banner. Keep the original notification behavior unless a Beatles run proves
 * otherwise; identical SDK code alone does not establish a missing patch. */
static const machine_word_patch_t beatles_diamond_1_29_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",    0x1aa110ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1",  0x1aab04ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x1aab08ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter",   0x1ab1d0ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Local-IC notification arms: the complete 44-word raiser at 0x85e1c
 * is instruction-identical after relocation masking to Deadpool LE 1.16.0
 * 0x39b68c, including its tail after the first return. Args 0 and 1 select
 * the not-registered/offline bits; only those arms change. Offline runtime
 * mode leaves these words untouched. Connectivity itself needs no game RVA. */
static const machine_word_patch_t beatles_diamond_1_29_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x85e7cULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x85e88ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t beatles_diamond_1_29_0_patch_profile = {
    .factory_config_bl_sites = beatles_diamond_1_29_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(beatles_diamond_1_29_0_factory_config_bl_sites) /
                                    sizeof(beatles_diamond_1_29_0_factory_config_bl_sites[0]),
    .runtime_word_patches = beatles_diamond_1_29_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(beatles_diamond_1_29_0_runtime_word_patches) /
                                sizeof(beatles_diamond_1_29_0_runtime_word_patches[0]),
    .local_ic_word_patches = beatles_diamond_1_29_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(beatles_diamond_1_29_0_local_ic_word_patches) /
                                sizeof(beatles_diamond_1_29_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided Setup completion marker — writer twin 0x193a44 (Deadpool 0x38c9a4,
 * 35/35 insns). The marker shape was read from THIS binary rather than carried:
 * `mov r0,#0x50` (slave), `mov r1,#0x140` (offset), `mov r3,#4` (length),
 * `mov r5,#2` (complete state), `strb r3(=0),[r4,#4]` / `strb r5(=2),[r4,#5]`
 * and `mvn ip,r0; strh ip,[r4,#6]` for the 16-bit ones-complement checksum —
 * the same {state, 2, cksum16_le} at 0x50:0x140 as D&D/Godzilla/Deadpool. */
static const machine_eeprom_marker_repair_t beatles_diamond_1_29_0_eeprom_marker_repairs[] = {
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
 * which encodes node and per-node index directly, and all 76 emitted rows match
 * it address-for-address with manual_id agreement and NO board->node shift
 * (firmware matrix groups 4/5/6/7 -> nodes 0/1/8/9, the tool's default map).
 * Deadpool needed a -1 on its playfield boards; this title does not. The same
 * identity mapping is independently confirmed by the driver and lamp tables
 * below, which reproduce the manual's Driver and Light References exactly.
 *
 * The manual's ID 83 "Ticket Notch" (1-SW-8) has no record in the firmware's
 * device tables, so it is not emitted; every other populated manual row is
 * present. Node-0 callouts already use Stern's C1..C24 scheme, so the
 * manual_id-collision fixup older binary-derived profiles need does not apply.
 *
 * sw_id_runtime is the game's own runtime switch-array index: the 1-based row of
 * that switch among ALL class-1 records of the master table at 0x571118,
 * including the 16 QR-scanner status records that lead the table and are not
 * shipped here. The rule was validated against Deadpool first, where it
 * reproduces every committed id (its node-0 block also starts at 17, after the
 * same 16 QR records). Beatles group ranges: QR 1-16, node 0 -> 17-33,
 * node 1 -> 34-42, node 8 -> 43-69, node 9 -> 70-92.
 *
 * rest-at-closed: the generic name rule holds the four flipper EOS switches,
 * "Coin Door Power Interlock" (C24 DC Sense — without it the game prints
 * * 48V DISABLED * over Guided Setup) and Trough 1..6 while correctly leaving
 * Trough Jam open. The game installs 4 balls in the 6-position trough
 * (service-menu ball count, owner-verified 2026-09-19), so Trough 5 and 6
 * rest empty and are forced open below — otherwise the game counts two
 * phantom balls, and a VPX session's 4 simulated balls never open them. */
static const machine_switch_t beatles_diamond_1_29_0_switches[] = {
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
    {"73", "1-SW-11", "Start Button", 1, 11, 34, MACHINE_SWITCH_ROLE_START},
    {"81", "1-SW-14", "Tilt Pendulum", 1, 14, 35, MACHINE_SWITCH_ROLE_TILT},
    {"76", "1-SW-16", "Left Coin", 1, 16, 36, MACHINE_SWITCH_ROLE_COIN_1},
    {"78", "1-SW-17", "Center Coin", 1, 17, 37, MACHINE_SWITCH_ROLE_COIN_2},
    {"77", "1-SW-18", "Right Coin", 1, 18, 38, MACHINE_SWITCH_ROLE_COIN_3},
    {"79", "1-SW-19", "Fourth Coin", 1, 19, 39, MACHINE_SWITCH_ROLE_COIN_4},
    {"80", "1-SW-20", "Fifth Coin", 1, 20, 40, MACHINE_SWITCH_ROLE_COIN_5},
    {"82", "1-SW-21", "Sixth Coin", 1, 21, 41, MACHINE_SWITCH_ROLE_COIN_6},
    {"84", "1-SW-22", "Slam Tilt", 1, 22, 42, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"28", "8-SW-12", "Lower Left Target", 8, 12, 43},
    {"32", "8-SW-13", "Super Jackpot Target", 8, 13, 44},
    {"23", "8-SW-14", "Up Left Flipper EOS", 8, 14, 45},
    {"24", "8-SW-15", "Up Right Flipper EOS", 8, 15, 46},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 47},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 48},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 49},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 50},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 51},
    {"29", "8-SW-21", "Lt 3 Bank Drop Lt", 8, 21, 52},
    {"30", "8-SW-22", "Lt 3 Bank Drop Cntr", 8, 22, 53},
    {"31", "8-SW-23", "Lt 3 Bank Drop Rt", 8, 23, 54},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 55, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 56, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "Up Rt Flipper Button", 8, 26, 57, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT},
    {"13", "8-SW-27", "Up Lt Flipper Button", 8, 27, 58, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_LEFT},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 59},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 60},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 61},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 62},
    {"15", "8-SW-32", "Trough 6", 8, 32, 63},
    {"16", "8-SW-33", "Trough 5", 8, 33, 64},
    {"17", "8-SW-34", "Trough 4", 8, 34, 65},
    {"18", "8-SW-35", "Trough 3", 8, 35, 66},
    {"19", "8-SW-36", "Trough 2", 8, 36, 67},
    {"20", "8-SW-37", "Trough 1", 8, 37, 68},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 69},
    {"62", "9-SW-8", "Left Orbit Opto", 9, 8, 70},
    {"63", "9-SW-9", "Top Magnet Opto", 9, 9, 71},
    {"64", "9-SW-10", "Right Orbit Opto", 9, 10, 72},
    {"44", "9-SW-11", "Target 1", 9, 11, 73},
    {"45", "9-SW-12", "Target 2", 9, 12, 74},
    {"46", "9-SW-13", "Target 3", 9, 13, 75},
    {"47", "9-SW-14", "Target 4", 9, 14, 76},
    {"49", "9-SW-15", "Left Orbit Target", 9, 15, 77},
    {"55", "9-SW-17", "Rt 4 Bank Drop Left", 9, 17, 78},
    {"56", "9-SW-18", "Rt 4 Bank Drop Lt Ctr", 9, 18, 79},
    {"57", "9-SW-19", "Rt 4 Bank Drop R-Cntr", 9, 19, 80},
    {"58", "9-SW-20", "Rt 4 Bank Drop Right", 9, 20, 81},
    {"41", "9-SW-21", "Spinner Right Orbit", 9, 21, 82},
    {"42", "9-SW-22", "Skill Shot Rollover", 9, 22, 83},
    {"40", "9-SW-23", "Right Orbit Target", 9, 23, 84},
    {"35", "9-SW-24", "Cntr 4 Bank Drop Lt", 9, 24, 85},
    {"36", "9-SW-25", "Cntr 4 Bank Drop Lt Cntr", 9, 25, 86},
    {"37", "9-SW-26", "Cntr 4bank Drop R-Cntr", 9, 26, 87},
    {"38", "9-SW-27", "Cntr 4 Bank Drop Rt", 9, 27, 88},
    {"50", "9-SW-28", "Left Pop Bumper", 9, 28, 89},
    {"51", "9-SW-29", "Right Pop Bumper", 9, 29, 90},
    {"52", "9-SW-30", "Top Pop Bumper", 9, 30, 91},
    {"61", "9-SW-31", "Spinner Left", 9, 31, 92},
};

/* Driver inventory — all 18 rows reproduce the manual's Driver Reference (S3.2)
 * address-for-address with matching callout IDs and no board->node shift. The
 * manual's ID 34 "Ticket Meter" (1-DR-3) and ID 35 "Ticket Dispenser" (1-DR-4)
 * have no firmware device record and are therefore not emitted; the manual has
 * no other populated driver row. Kinds come from the firmware names: the
 * Shaker Motor is commanded on a cabinet DR line (MOTOR), the two record/top
 * magnets are MAGNET, the Coin Meter is a digital out. */
static const machine_driver_t beatles_diamond_1_29_0_drivers[] = {
    {"1", "8-DR-1", "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6", "Up Left Flipper", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7", "Up Right Flipper", 8, 7, MACHINE_DRIVER_COIL},
    {"10", "8-DR-8", "Left 3 Bank Drop", 8, 8, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2", "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3", "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-0", "Magnet-Record", 9, 0, MACHINE_DRIVER_MAGNET},
    {"14", "9-DR-5", "Center 4 Bank Drop", 9, 5, MACHINE_DRIVER_COIL},
    {"15", "9-DR-6", "Magnet-Top", 9, 6, MACHINE_DRIVER_MAGNET},
    {"17", "9-DR-1", "Right 4 Bank Drop", 9, 1, MACHINE_DRIVER_COIL},
    {"19", "9-DR-4", "Top Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2", "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
};

/* Lamp inventory — 112 rows. All 109 rows carrying a callout reproduce the
 * manual's Light Reference (S3.4) address-for-address with matching IDs and no
 * board->node shift; "BACKBOX GI" (0-LP-0) is a firmware record with no
 * Light Reference row, so it ships with an empty manual_id rather than an
 * invented one.
 *
 * The last two rows are the Motor Reference (S3.5), which is a SEPARATE callout
 * space restarting at 1 — so manual_id 1 and 2 each appear twice in this array.
 * That duplication is the sanctioned kind: the mech is driven straight off two
 * LP lines (the manual gives its address as 8-LP-4 / 8-LP-5, not an MTR wire),
 * so both rows are MACHINE_LAMP_MOTOR and publish into the motor ID space,
 * leaving them unambiguous against lamp callouts 1 and 2.
 *
 * HELD OUT — the firmware's 25-record matrix group 8, which the board->node map
 * places on node 10, a slot this machine does not populate (the manual's node
 * table stops at 9). These are the optional Topper accessory kit's lamps: the
 * CPU node's CN12 RJ45 is documented as "SPIKE node bus - To Topper accessory
 * Kit", the names are generic ("Lamp 1".."Lamp 14") plus a BEATLEMANIA letter
 * bank, and their callouts 170-196 sit past the Light Reference's last
 * populated row (162). Recorded here so a later reader knows the shipped
 * inventory is a deliberate subset; place them once a gameplay-mode
 * led_decode.log shows which node actually receives these writes.
 *   170-183  10-LP-0 .. 10-LP-13   Lamp 1 .. Lamp 14
 *   186-196  10-LP-16 .. 10-LP-26  (B)EATLEMANIA .. BEATLEMANI(A)
 * The QR reader's status pseudo-switches and backlight are handled by the
 * shared QR transport, outside the playfield inventory, as in Deadpool. */
static const machine_lamp_t beatles_diamond_1_29_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"11", "9-LP-59", "Left Outlane", 9, 59, MACHINE_LAMP_FEATURE},
    {"12", "9-LP-60", "Left Inlane", 9, 60, MACHINE_LAMP_FEATURE},
    {"13", "9-LP-61", "Shoot Again", 9, 61, MACHINE_LAMP_FEATURE},
    {"14", "9-LP-62", "Right Inlane", 9, 62, MACHINE_LAMP_FEATURE},
    {"15", "9-LP-63", "Right Outlane", 9, 63, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-18", "All My Loving-R", 8, 18, MACHINE_LAMP_RGB_R},
    {"19", "8-LP-19", "All My Loving-G", 8, 19, MACHINE_LAMP_RGB_G},
    {"20", "8-LP-20", "All My Loving-B", 8, 20, MACHINE_LAMP_RGB_B},
    {"21", "8-LP-21", "Drive My Car-R", 8, 21, MACHINE_LAMP_RGB_R},
    {"22", "8-LP-22", "Drive My Car-G", 8, 22, MACHINE_LAMP_RGB_G},
    {"23", "8-LP-23", "Drive My Car-B", 8, 23, MACHINE_LAMP_RGB_B},
    {"24", "8-LP-15", "I Should've Known Better-R", 8, 15, MACHINE_LAMP_RGB_R},
    {"25", "8-LP-16", "I Should've Known Better-G", 8, 16, MACHINE_LAMP_RGB_G},
    {"26", "8-LP-17", "I Should've Known Better-B", 8, 17, MACHINE_LAMP_RGB_B},
    {"27", "8-LP-9", "Ticket To Ride-R", 8, 9, MACHINE_LAMP_RGB_R},
    {"28", "8-LP-10", "Ticket To Ride-G", 8, 10, MACHINE_LAMP_RGB_G},
    {"29", "8-LP-11", "Ticket To Ride-B", 8, 11, MACHINE_LAMP_RGB_B},
    {"30", "8-LP-12", "It Won't Be Long-R", 8, 12, MACHINE_LAMP_RGB_R},
    {"31", "8-LP-13", "It Won't Be Long-G", 8, 13, MACHINE_LAMP_RGB_G},
    {"32", "8-LP-14", "It Won't Be Long-B", 8, 14, MACHINE_LAMP_RGB_B},
    {"36", "8-LP-29", "1", 8, 29, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-30", "2", 8, 30, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-31", "3", 8, 31, MACHINE_LAMP_FEATURE},
    {"40", "9-LP-55", "1K Bonus", 9, 55, MACHINE_LAMP_FEATURE},
    {"41", "9-LP-54", "2K Bonus", 9, 54, MACHINE_LAMP_FEATURE},
    {"42", "9-LP-50", "3K Bonus", 9, 50, MACHINE_LAMP_FEATURE},
    {"43", "9-LP-30", "4K Bonus", 9, 30, MACHINE_LAMP_FEATURE},
    {"44", "9-LP-28", "5K Bonus", 9, 28, MACHINE_LAMP_FEATURE},
    {"45", "9-LP-26", "6K Bonus", 9, 26, MACHINE_LAMP_FEATURE},
    {"46", "9-LP-22", "7K Bonus", 9, 22, MACHINE_LAMP_FEATURE},
    {"47", "9-LP-21", "8K Bonus", 9, 21, MACHINE_LAMP_FEATURE},
    {"48", "9-LP-20", "9K Bonus", 9, 20, MACHINE_LAMP_FEATURE},
    {"49", "9-LP-29", "10K Bonus", 9, 29, MACHINE_LAMP_FEATURE},
    {"50", "9-LP-27", "20K Bonus", 9, 27, MACHINE_LAMP_FEATURE},
    {"52", "8-LP-25", "1X Bonus", 8, 25, MACHINE_LAMP_FEATURE},
    {"53", "8-LP-24", "2X Bonus", 8, 24, MACHINE_LAMP_FEATURE},
    {"54", "8-LP-8", "4X Bonus", 8, 8, MACHINE_LAMP_FEATURE},
    {"58", "9-LP-53", "Mystery", 9, 53, MACHINE_LAMP_FEATURE},
    {"59", "9-LP-52", "(F)AB", 9, 52, MACHINE_LAMP_FEATURE},
    {"60", "9-LP-51", "F(A)B", 9, 51, MACHINE_LAMP_FEATURE},
    {"61", "9-LP-47", "FA(B)", 9, 47, MACHINE_LAMP_FEATURE},
    {"62", "9-LP-49", "Advance Loops 1 Lt 3 Bank", 9, 49, MACHINE_LAMP_FEATURE},
    {"63", "9-LP-48", "Advance Multipliers X Lt 3 Bank", 9, 48, MACHINE_LAMP_FEATURE},
    {"64", "9-LP-31", "Score Bonus Lt 3 Bank", 9, 31, MACHINE_LAMP_FEATURE},
    {"65", "9-LP-56", "Super Jackpot-R", 9, 56, MACHINE_LAMP_RGB_R},
    {"66", "9-LP-57", "Super Jackpot-G", 9, 57, MACHINE_LAMP_RGB_G},
    {"67", "9-LP-58", "Super Jackpot-B", 9, 58, MACHINE_LAMP_RGB_B},
    {"69", "9-LP-23", "Jackpot-R", 9, 23, MACHINE_LAMP_RGB_R},
    {"70", "9-LP-24", "Jackpot-G", 9, 24, MACHINE_LAMP_RGB_G},
    {"71", "9-LP-25", "Jackpot-B", 9, 25, MACHINE_LAMP_RGB_B},
    {"73", "9-LP-7", "Skill Shot Rollover-R", 9, 7, MACHINE_LAMP_RGB_R},
    {"74", "9-LP-6", "Skill Shot Rollover-G", 9, 6, MACHINE_LAMP_RGB_G},
    {"75", "9-LP-5", "Skill Shot Rollover-B", 9, 5, MACHINE_LAMP_RGB_B},
    {"77", "9-LP-12", "John Spinner", 9, 12, MACHINE_LAMP_FEATURE},
    {"78", "9-LP-11", "Paul Spinner", 9, 11, MACHINE_LAMP_FEATURE},
    {"79", "9-LP-10", "George Spinner", 9, 10, MACHINE_LAMP_FEATURE},
    {"80", "9-LP-9", "Ringo Spinner", 9, 9, MACHINE_LAMP_FEATURE},
    {"84", "8-LP-36", "(F)OUR", 8, 36, MACHINE_LAMP_FEATURE},
    {"85", "8-LP-35", "F(O)UR", 8, 35, MACHINE_LAMP_FEATURE},
    {"86", "8-LP-34", "FO(U)R", 8, 34, MACHINE_LAMP_FEATURE},
    {"87", "8-LP-33", "FOU(R)", 8, 33, MACHINE_LAMP_FEATURE},
    {"88", "8-LP-37", "Advance Loops 2 Center 4 Bank", 8, 37, MACHINE_LAMP_FEATURE},
    {"89", "8-LP-38", "Advance Multipliers X Center 4 Bank", 8, 38, MACHINE_LAMP_FEATURE},
    {"90", "8-LP-39", "Score Bonus Center 4 Bank", 8, 39, MACHINE_LAMP_FEATURE},
    {"94", "9-LP-32", "John Pop Target", 9, 32, MACHINE_LAMP_FEATURE},
    {"95", "9-LP-33", "Paul Pop Target", 9, 33, MACHINE_LAMP_FEATURE},
    {"96", "9-LP-34", "George Pop Target", 9, 34, MACHINE_LAMP_FEATURE},
    {"97", "9-LP-35", "Ringo Pop Target", 9, 35, MACHINE_LAMP_FEATURE},
    {"98", "8-LP-45", "Advance Loops 3 Rt 4 Bank", 8, 45, MACHINE_LAMP_FEATURE},
    {"99", "8-LP-46", "Adv Multipliers X Rt 4 Bank", 8, 46, MACHINE_LAMP_FEATURE},
    {"100", "8-LP-47", "Score Bonus Rt 4 Bank", 8, 47, MACHINE_LAMP_FEATURE},
    {"103", "9-LP-40", "Left Orbit Target", 9, 40, MACHINE_LAMP_FEATURE},
    {"104", "9-LP-41", "Left Orbit 2X", 9, 41, MACHINE_LAMP_FEATURE},
    {"105", "9-LP-42", "Left Orbit 1", 9, 42, MACHINE_LAMP_FEATURE},
    {"106", "9-LP-43", "Left Orbit 2", 9, 43, MACHINE_LAMP_FEATURE},
    {"107", "9-LP-44", "Left Orbit 3", 9, 44, MACHINE_LAMP_FEATURE},
    {"108", "9-LP-45", "Left Orbit 4", 9, 45, MACHINE_LAMP_FEATURE},
    {"109", "9-LP-46", "Left Orbit 5", 9, 46, MACHINE_LAMP_FEATURE},
    {"111", "9-LP-13", "Right Orbit Target", 9, 13, MACHINE_LAMP_FEATURE},
    {"112", "9-LP-14", "Right Orbit 2X", 9, 14, MACHINE_LAMP_FEATURE},
    {"113", "9-LP-15", "Right Orbit 1", 9, 15, MACHINE_LAMP_FEATURE},
    {"114", "9-LP-16", "Right Orbit 2", 9, 16, MACHINE_LAMP_FEATURE},
    {"115", "9-LP-17", "Right Orbit 3", 9, 17, MACHINE_LAMP_FEATURE},
    {"116", "9-LP-18", "Right Orbit 4", 9, 18, MACHINE_LAMP_FEATURE},
    {"117", "9-LP-19", "Right Orbit 5", 9, 19, MACHINE_LAMP_FEATURE},
    {"120", "8-LP-44", "(1)964", 8, 44, MACHINE_LAMP_FEATURE},
    {"121", "8-LP-43", "1(9)64", 8, 43, MACHINE_LAMP_FEATURE},
    {"122", "8-LP-42", "19(6)4", 8, 42, MACHINE_LAMP_FEATURE},
    {"123", "8-LP-41", "196(4)", 8, 41, MACHINE_LAMP_FEATURE},
    {"139", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"140", "8-LP-0", "Lower Playfield GI 1", 8, 0, MACHINE_LAMP_GI},
    {"141", "8-LP-1", "Lower Playfield GI 2", 8, 1, MACHINE_LAMP_GI},
    {"142", "9-LP-0", "Playfield Upper GI Left", 9, 0, MACHINE_LAMP_GI},
    {"143", "9-LP-1", "Playfield Upper GI Right", 9, 1, MACHINE_LAMP_GI},
    {"144", "9-LP-2", "Back Panel GI", 9, 2, MACHINE_LAMP_GI},
    {"150", "8-LP-28", "Left Sling Flash", 8, 28, MACHINE_LAMP_FLASHER},
    {"151", "8-LP-26", "Right Sling Flash", 8, 26, MACHINE_LAMP_FLASHER},
    {"152", "8-LP-27", "Drum Flash (x3)", 8, 27, MACHINE_LAMP_FLASHER},
    {"154", "8-LP-32", "Record Flash (x2)", 8, 32, MACHINE_LAMP_FLASHER},
    {"155", "9-LP-8", "Up Right Flipper Flash", 9, 8, MACHINE_LAMP_FLASHER},
    {"156", "9-LP-36", "Left Pop Flash", 9, 36, MACHINE_LAMP_FLASHER},
    {"157", "9-LP-37", "Right Pop Flash", 9, 37, MACHINE_LAMP_FLASHER},
    {"158", "9-LP-38", "Top Pop Flash", 9, 38, MACHINE_LAMP_FLASHER},
    {"159", "9-LP-39", "Pop Flash", 9, 39, MACHINE_LAMP_FLASHER},
    {"160", "8-LP-40", "Top Magnet Flash", 8, 40, MACHINE_LAMP_FLASHER},
    {"161", "9-LP-3", "Left Spinner Flash", 9, 3, MACHINE_LAMP_FLASHER},
    {"162", "9-LP-4", "Right Spinner Flash", 9, 4, MACHINE_LAMP_FLASHER},
    /* Motor Reference (S3.5) — its own callout space, restarting at 1. */
    {"1", "8-LP-4", "Motor A0 Driver", 8, 4, MACHINE_LAMP_MOTOR},
    {"2", "8-LP-5", "Motor A1 Driver", 8, 5, MACHINE_LAMP_MOTOR},
};

/* Ball accounting from this ELF, not a copied device count: the cardinality
 * word at 0x49bd3c is 3, including invalid row 0. Rows 1 and 2 at 0x559f8c
 * are TROUGH and AUTO PLUNGER. 0x1fa58c loops from 1 while index<count;
 * 0x1fa7d4 and 0x1fe1b0 independently verify stride 0x28 and count byte +0x17.
 * Installed-ball consumers 0x1fb8e4/0x1fb9c8 independently resolve 0x540870.
 * Godzilla LE 1.15.0's update/tick full-body twins pin the event addresses;
 * increment/decrement both commit strb r3,[r4,#0x17]. The update's +0x3a0
 * phase reader and the 0x1b298 consumer both resolve halfword 0x5b45de.
 * No independently proven personality bitmap is needed by these readers. */
static const machine_start_diag_profile_t beatles_diamond_1_29_0_start_diag = {
    .phase_mask_va = 0x5b45deULL,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x540870ULL,
    .device_table_va = 0x559f8cULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 2,
    .device_update_va = 0x1fe1b0ULL,
    .device_increment_va = 0x1fe5c8ULL,
    .device_decrement_va = 0x1fe634ULL,
    .device_tick_va = 0x1fa7d4ULL,
    .verified = 1,
};

/* Cooperative event queue: procDispatch 0x1ab444, link 0x1ab62c and
 * membership 0x1ac098 independently resolve state 0x5b5d00. Constructor
 * 0x1ab87c clears head/current/tail, initializes free at +0xd4 and allocates
 * entries of 0x110 bytes (NOT Godzilla LE 1.15.0's 0x140). Link/dispatch
 * consumers verify the shared previous/next/ticks offsets. Only the readable
 * state prefix used by the diagnostic is exposed. */
static const machine_event_queue_profile_t beatles_diamond_1_29_0_event_queue = {
    .queue_state_va = 0x5b5d00ULL,
    .queue_state_size = 0xdc,
    .head_ptr_off = 0x00,
    .current_ptr_off = 0x04,
    .tail_ptr_off = 0xd0,
    .free_ptr_off = 0xd4,
    .entry_size = 0x110,
    .entry_id_off = 0x00,
    .entry_flags_off = 0x02,
    .entry_previous_off = 0x80,
    .entry_next_off = 0x84,
    .entry_ticks_off = 0x88,
    .verified = 1,
};

/* Force-open at rest, overriding the generic Trough<n> hold rule: the game
 * installs 4 balls in the 6-position trough (service-menu ball count,
 * owner-verified 2026-09-19), so positions 5 and 6 rest empty. Without this
 * the game counts two phantom balls, and a VPX table's 4 simulated balls
 * never open the two boot-closed positions (the D&D Trough 6 precedent). */
static const char *const beatles_diamond_1_29_0_rest_open_switch_ids[] = {
    "16",  /* Trough 5 (8-SW-33, sw_id 64) */
    "15",  /* Trough 6 (8-SW-32, sw_id 63) */
    NULL,
};

/* Shared legacy operator-page display pipeline, derived from Deadpool LE
 * 1.16.0 with unique self/target masked matches over complete code spans:
 * page_clear 8 insns (through tail call), page_text 18 (through tail call),
 * page_publish 25, page_blit 51, img_attach 81, sprite_draw 352, set_matrix4 34.
 * page_publish calls the derived blit/attach; sprite_draw+0x19c calls matrix4.
 * Deadpool's disco_page is a title-specific test and has no entry here. */
static const machine_guest_trace_point_t beatles_diamond_1_29_0_trace_points[] = {
    {"page_clear",   0x1351b0ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_text",    0x14e300ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_publish", 0x134690ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_blit",    0x3360d8ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"img_attach",   0x1e2e04ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"sprite_draw",  0x462564ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"set_matrix4",  0x465c24ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

/* Constructor 0x1347c4 (35-insn twin of Deadpool 0x15dc90) loads surface
 * dimensions at display manager 0x5b1830+0x98/+0x9c and stores the image at
 * 0x5938a8. Image constructor 0x335d6c stores its sprite at +0x30; stores
 * 0x335ea8/0x335eac establish float width/height +0x0c/+0x10. Sprite probes
 * expose raw u32 float bits, matching Deadpool's diagnostic contract. */
static const machine_profile_probe_t beatles_diamond_1_29_0_probes[] = {
    {"dmd_surface_w", 0x5b18c8ULL, {0, 0, 0},       0, 4, 0, 0, 0, NULL, 0},
    {"dmd_surface_h", 0x5b18ccULL, {0, 0, 0},       0, 4, 0, 0, 0, NULL, 0},
    {"dmd_sprite_w",  0x5938a8ULL, {0, 0x30, 0x0c}, 2, 4, 0, 0, 0, NULL, 0},
    {"dmd_sprite_h",  0x5938a8ULL, {0, 0x30, 0x10}, 2, 4, 0, 0, 0, NULL, 0},
};

static const machine_profile_probe_profile_t beatles_diamond_1_29_0_probe_profile = {
    .probes = beatles_diamond_1_29_0_probes,
    .probe_count = sizeof(beatles_diamond_1_29_0_probes) /
                   sizeof(beatles_diamond_1_29_0_probes[0]),
    .verified = 1,
};

static const machine_guest_trace_profile_t beatles_diamond_1_29_0_trace_profile = {
    .points = beatles_diamond_1_29_0_trace_points,
    .point_count = sizeof(beatles_diamond_1_29_0_trace_points) /
                   sizeof(beatles_diamond_1_29_0_trace_points[0]),
    .verified = 1,
};

/* Exact-image static startup proof: STARTUP_READINESS.md. Native pending. */
static const machine_startup_profile_t beatles_diamond_1_29_0_startup = {
    .game_sha256 = "3e1281563cd4fe5024668b78998276e61388e4a64a530a782e82c9bd84c9d2ae",
    .initialization_entry_va = 0x188e30ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x15d38cULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x1fbd0cULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x1fbf44ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x214b08ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .node_flags_va = 0x5b32f0ULL,
    .node_state_va = 0x5b33d4ULL,
    .boot_complete_va = 0x5b4ce0ULL,
    .factory_bitmap_pointer_va = 0x5b28dcULL,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .bitmap_size = 14,
    .verified = 1,
};

const machine_profile_t beatles_diamond_1_29_0_profile = {
    .profile_id = "BEATLES_DIAMOND/1.29.0",
    .startup = &beatles_diamond_1_29_0_startup,
    .game_id = "BEATLES_DIAMOND",
    .game_version = "1.29.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "BEATLES_DIAMOND 1.29.0",
    .game_dir_name = "beatles",
    .stern_model_code = "K9",        /* manual SKU table: Diamond = 500-55K9-01 */
    .stern_game_number = "500-55K9-01",
    .machine_configuration_code = "K8", /* factory 000000-K8 boot broadcast; reconfirm for a registered serial */
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = beatles_diamond_1_29_0_switches,
    .switch_count = sizeof(beatles_diamond_1_29_0_switches) /
                    sizeof(beatles_diamond_1_29_0_switches[0]),
    /* rest_closed_switch_ids left NULL: the generic name rule already holds the
     * flipper EOS switches, C24 "Coin Door Power Interlock" and Trough 1..6.
     * The machine has no lock/vault device, so no extra ball needs resting for
     * the ball-accounting reconcile; Trough 5 and 6 rest open (4 installed
     * balls in the 6-position trough). */
    .rest_open_switch_ids = beatles_diamond_1_29_0_rest_open_switch_ids,
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = beatles_diamond_1_29_0_drivers,
    .driver_count = sizeof(beatles_diamond_1_29_0_drivers) /
                    sizeof(beatles_diamond_1_29_0_drivers[0]),
    .lamps = beatles_diamond_1_29_0_lamps,
    .lamp_count = sizeof(beatles_diamond_1_29_0_lamps) /
                  sizeof(beatles_diamond_1_29_0_lamps[0]),

    /* Switch anchors derived from this ELF, full-body twinchecked, and
     * cross-checked against the manual's Switch Reference. Prove at runtime
     * with a dump_switches request: expect 76 entries and 0 logical/raw
     * mismatches at idle. */
    .switch_anchors = &beatles_diamond_1_29_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &beatles_diamond_1_29_0_frame_timer,
    .radium_text = &beatles_diamond_1_29_0_radium_text,

    /* Increment 3 — nodebus commissioning. node_status_ok_patch_va is
     * byte-guarded in the runtime (writes 0x07 -> 0x02 only if the live byte is
     * 0x07), and firmware_v matches the loaded 1.33.0 records, so the
     * default-version echo classifies nodes Ok. Live 1.29.0 runs pass node-board
     * search without a reset loop; the service menu reports the retrofit QR
     * Scanner as 1.33.0 READY and node 4 diagnostics report status 2. */
    .nodebus = &beatles_diamond_1_29_0_nodebus,
    .patches = &beatles_diamond_1_29_0_patch_profile,
    .eeprom_marker_repairs = beatles_diamond_1_29_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(beatles_diamond_1_29_0_eeprom_marker_repairs) /
                                  sizeof(beatles_diamond_1_29_0_eeprom_marker_repairs[0]),
    .start_diag = &beatles_diamond_1_29_0_start_diag,
    .event_queue = &beatles_diamond_1_29_0_event_queue,
    .profile_probes = &beatles_diamond_1_29_0_probe_profile,
    .guest_trace = &beatles_diamond_1_29_0_trace_profile,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
