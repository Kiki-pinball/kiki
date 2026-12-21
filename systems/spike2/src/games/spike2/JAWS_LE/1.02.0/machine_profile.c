/* patches.image_cache_prewarm: DERIVED 2026-11-01 (the marker that stood here);
 * see jaws_le_1_02_0_local_ic_word_patches. Each Deadpool site maps through a
 * twin of its owning function with a 17/17 instruction window. IC-online
 * headless runs apply all eight guarded sites and reach player login; offline
 * runs leave them unapplied. */

#include "games/spike2/JAWS_LE/1.02.0/machine_profile.h"

/* Jaws LE 1.02.0 — fifth Spike-2 game bring-up (after Godzilla, D&D, Deadpool,
 * King Kong). armhf ELF32 EXEC, base 0x8000; code VA = fileoff + 0x8000. Identity:
 * netbridge 0.5.0 (identical hex), node fw 1.33.0, config code V7 (confirmed by the
 * game's own machine_configuration_number=000000-V7-... broadcast in a headless boot,
 * 2026-11-01). Static VAs derived by full-body twin against Godzilla LE
 * 1.14.0 / D&D LE 1.01.0 (tools/portgen). Inventory (switches/drivers/lamps) is
 * reconciled against a live dump_switches / driver_change / led_decode after boot. */

/* Switch anchors — unique full-body twins of Godzilla (read 14/14, translate
 * 103/103). switch_array_ptr = translate's movw/movt r8 (resolve.py confirmed);
 * channel_idle_base = array_ptr + 0x24; stride 0xa0 = (chan*5)<<5; switch_count_ptr
 * = read_switch_state's bounds-check `ldr r3,[0x87adf0]; cmp r0,r3` (direct u32).
 * switch_ok_gate left 0 (fault-code twin). RUNTIME dump_switches proof pending. */
static const machine_switch_anchors_t jaws_le_1_02_0_switch_anchors = {
    .switch_array_ptr_va = 0x8ae1c4ULL,
    .switch_count_ptr_va = 0x87adf0ULL,
    .channel_idle_base_va = 0x8ae1e8ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x571ca4ULL,
    .translate_switch_va = 0x572840ULL,
    .switch_ok_gate_va = 0,
    /* Switch-event observer hooks (2026-11-01). Owners sub_572760 / sub_57248c
     * are the unique full-body twins of Godzilla LE 1.16.0 0x379398 / 0x3790c4
     * and of Elvira 0x276f44 / 0x276c70 (both references agree). enqueue at
     * owner +0x1ec holds strh ip,[r0,#0x16] (0xe1c0c1b6) and dispatch at
     * +0x11c holds strb r5,[r4,#0x18] (0xe5c45018), the same words as both
     * references. The schedule site +0x88 is a bl whose target 0x563334 is the
     * full-body twin (49/49) of Godzilla's 0x3f2fe0 (Elvira's differs: its
     * event queue uses the older 0x100-byte entries). */
    .switch_event_enqueue_va = 0x57294cULL,
    .switch_event_dispatch_va = 0x5725a8ULL,
    .switch_event_schedule_va = 0x572514ULL,
};

static const machine_frame_timer_profile_t jaws_le_1_02_0_frame_timer = {
    .callback_va = 0x3c6490ULL,
    .callback_argument_va = 0x874630ULL,
    /* procDispatch: full-body twin (68/68) of Godzilla LE 1.16.0 0x3f2aac and of
     * The Beatles Diamond 1.29.0 0x1ab444 (control: Beatles -> Elvira lands on
     * Elvira's committed 0x42d7f4). It forms the event-queue state 0x8adaf8 at
     * +0x18 and this profile's callback_argument 0x874630 at +0x1c, as
     * Godzilla's forms 0x7d6278 / 0x7d4c30. */
    .proc_dispatch_va = 0x562e00ULL,
    .verified = 1,
};

static const machine_radium_text_profile_t jaws_le_1_02_0_radium_text = {
    .render_va = 0x61b7c0ULL,
    .vtable_address_point_va = 0x7b25a0ULL,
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

/* Exact 1.02.0 descriptors at RVA 0x8303cc (10 x 0x10; family registry
 * 0x83055c, stride 20) name slots 0 CPU, 1 Cabinet, 4 QR, 7 Backbox Speaker
 * Lights (ws2812node), 8 Lower and 9 Upper Playfield (pinnode), and the
 * optional 2 Cabinet Lights, 12 Topper and 14 Topper Lights. No descriptor
 * names slot 10; the former node-10 SPI servo was a template carry-over (the
 * run-3 census sent it only F0/FE). The LE speaker board is populated; the
 * optional cabinet-light and topper packages stay absent until qualified, and
 * the lamp inventory still records the topper's slot-12 wires. Chip ids are
 * compatible emulated selections, not claims about fitted silicon. */
static const machine_nodebus_slot_t jaws_le_1_02_0_nodebus_slots[] = {
    {0,  0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4,  0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {7,  0x2C40102Bu, NODEBUS_SLOT_ROLE_WS2812NODE},
};

/* Slot 7's FE tuple, from the original F-range handler of the supplied WS-only
 * 1.33.0 application: version 1.33.0, clock 60 Hz, family 5 (control: the
 * Deadpool 1.16.0 image returns the same twelve bytes, JP's committed tuple).
 * Pin slots take theirs from lighting_applications. The QR node4 image is
 * mode-1 and has no runnable FE control, so slot 4 keeps the global tuple. */
static const machine_nodebus_slot_version_t jaws_le_1_02_0_slot_versions[] = {
    {7,  0x01, 0x21, 0x00, 0x05},
};

/* Nodebus. node_status_ok_patch_va 0x29dde8 = `mov r3,#7` at classifier-twin
 * (0x29dd68)+0x80. lpc_chip_vtable 0x74c780 (unique 28-chip-id column match vs
 * Godzilla). firmware_v 01/21/00/00 (1.33.0); V0 per board still needs its run.
 *
 * Version-walk and status anchors (2026-11-01, control-first):
 * node_send_counter_va 0x90cea4: the 32 x uint32 table cleared by sub_65e9a8,
 * the unique twin of Deadpool LE 1.16.0 sub_51afd0 (control: the same search
 * from Deadpool lands on Elvira's sub_55dc58, and each loads its committed
 * table, 0x7571b4 / 0x922a4c). As in both references the table is the
 * function's +0x28 literal (0x90cb24) + 0x380, formed by exactly one site, and
 * lies in .bss (0x85aee0..0x90dcb4) with room for all 32 counters. Second
 * reference: Deadpool's third base user sub_51f75c twins 59/59 to sub_663134,
 * which forms the same base 0x90cb24 at the same +0xb8.
 * node_record_base_va 0x8aff50, stride 0xe0: accessor sub_5956b0 is the twin
 * of Deadpool sub_30b538 (control: Deadpool -> Elvira lands on Elvira's
 * sub_2b42f0, forming their committed 0x731770 / 0x891070); all eight words
 * are equal apart from the base movw/movt and return base + (slot * 7) << 5
 * with no active-record scan, so node_record_active_off stays 0. 17 sites form
 * the base, as in Deadpool. firmware_list_head_va 0x8ac100: the three Beatles
 * Diamond 1.29.0 firmware-list consumers 0x358418 / 0x358690 / 0x3586cc twin
 * fully to 0x4a8344 / 0x4a85bc / 0x4a85f8 and form 0x8ac100 at the same +0x24,
 * +0, +0 (control: they twin to Elvira's 0x275c84 / 0x275efc / 0x275f38, which
 * form Elvira's committed 0x88c820); exactly those three sites form it in each
 * ELF. Static only: send-count echo and record readback still need their run.
 * runtime_offsets_verified stays 0 (it only wakes the tech-alert reader, whose
 * anchors are not derived).
 *
 * factory_blocks: NOT APPLICABLE (resolved 2026-11-01; the marker that stood
 * here). King Kong's
 * calibrated-mech factory read lives in ServoMotor / *NodeBoardSettings classes
 * with "Calibration needed" pages; this ELF has no ServoMotor, NodeBoardSettings
 * or calibration strings at all. Its mechanisms are FinMotor (EncoderMotor
 * family) and SharkMotor (SingleDirectionCoilMotor), neither of which reads a
 * node 0xf2 factory block. */
/* lighting_applications: DERIVED (2026-11-01; the marker that stood here).
 * The decoded pinnode-LPC1112_101 and ws2812node-LPC1313 1.33.0 applications
 * equal Deadpool 1.16.0's in length and every byte except header offsets 4, 6,
 * 8, 10, 12 and 15 (JP's relationship). Original Jaws instructions pass the
 * 1112 lighting probe (1,792 setters, 21,504 updates, selection, lifecycle,
 * FE family 1 at 1280 Hz, main loop, timeout), the 70 input probe (7,419 states,
 * 0 differences) and 8,000 WS pattern frames plus lifecycle, parser and
 * invalid-command probes; the Deadpool controls pass the same runs. */
static const machine_nodebus_lighting_application_t jaws_le_1_02_0_lighting[] = {
    {1, "078ca28692b9c2d10dee36b034f7ceaeec5b5ea956ecbbdeab36d563137cf22f"},
    {8, "078ca28692b9c2d10dee36b034f7ceaeec5b5ea956ecbbdeab36d563137cf22f"},
    {9, "078ca28692b9c2d10dee36b034f7ceaeec5b5ea956ecbbdeab36d563137cf22f"},
    {7, "39adbbc14626180db0b6677019071c1e75fb0f3bc8ae553147ffbb77e69360de"},
};
static const machine_nodebus_profile_t jaws_le_1_02_0_nodebus = {
    .node_status_ok_patch_va     = 0x29dde8ULL,
    .lpc_chip_vtable_va          = 0x74c780ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21,
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .node_record_base_va         = 0x8aff50ULL,
    .node_record_stride          = 0xe0ULL,
    .node_record_active_off      = 0,
    .node_send_counter_va        = 0x90cea4ULL,
    .firmware_list_head_va       = 0x8ac100ULL,
    .slot_versions = jaws_le_1_02_0_slot_versions,
    .slot_version_count = sizeof(jaws_le_1_02_0_slot_versions) /
                          sizeof(jaws_le_1_02_0_slot_versions[0]),
    .populated_slots = jaws_le_1_02_0_nodebus_slots,
    .populated_slot_count = sizeof(jaws_le_1_02_0_nodebus_slots) /
                            sizeof(jaws_le_1_02_0_nodebus_slots[0]),
    .lighting_applications = jaws_le_1_02_0_lighting,
    .lighting_application_count = sizeof(jaws_le_1_02_0_lighting) /
                                  sizeof(jaws_le_1_02_0_lighting[0]),
    .runtime_offsets_verified = 0,
};

/* ===================== Offline release-readiness =====================
 * Gate: docs/platforms/spike/guides/offline-release-readiness.md.
 * Runs 2026-11-01 against this exact image: FFmpeg runtime, video decode on,
 * each from a fresh copy of a commissioned state (Guided Setup complete).
 * PASSED: every row of the Spike 2 checklist.
 *
 * PASSED:
 *  - IC_ONLINE baseline: ic_online=1; attract and game start; the player
 *    panel reads "PLAYER 1 - LOG IN".
 *  - IC unset: ic_online=0; Stern cloud requests 503, loopback answers 200;
 *    the panel reads "PLAYER 1" with no login, scan or connect text in attract.
 *  - Factory invalid alone: "[spike2-patches] factory config forced invalid
 *    ... (8 applied, 0 already applied)"; attract, coin, Start, BALL 1.
 *  - QR disconnected alone: "[spike2-uart] QR reader forced disconnected";
 *    the boot locate screen names node 4 NODE NOT FOUND, then continues to
 *    attract and BALL 1. Node 4 classifier status 8 (absent).
 *  - Both together from a clean state and again from that saved state: both
 *    markers, attract, BALL 1 with the 8-DR-1 trough eject, zero loss
 *    counters and no guest exit.
 *  - Service menu (both flags): enter, Diagnostics, Switch Test, Technician
 *    Alerts and back out to attract. No SD-validation, node-update, factory,
 *    QR or IC nag blocks play.
 *  - Service menu reporting factory configuration invalid: with the flag,
 *    selecting Stern Insider Connected shows "This machine has an invalid
 *    Factory Config. Contact your distributor."; the control run without it
 *    opens Stern Insider Connected Setup (About, game JAWS PRE/LE 1.02.0).
 *
 * The GStreamer fallback (FFmpeg-less build) is not a valid harness for this
 * title: a commissioned state reaches attract video and the guest calls
 * exit_group(5) about 15 s later. VPX's FFmpeg path does not. */
/* Factory-Key DRM bypass — 5 BL callers of the factory-key query twin sub_59a1a8
 * (twin of D&D sub_2aa484), each -> mov r0,#1. bl_expected is the exact live word. */
static const machine_bl_patch_t jaws_le_1_02_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x2adf14ULL, 0xeb0bb0a3u},
    {"factory_key_gate_2", 0x2b98ecULL, 0xeb0b822du},
    {"factory_key_gate_3", 0x3691dcULL, 0xeb08c3f1u},
    {"factory_key_gate_4", 0x5b7924ULL, 0xebff8a1fu},
    {"factory_key_gate_5", 0x5c4764ULL, 0xebff568fu},
};

/* SD-validation bypass. error-latch 0x3ce8f8 (`ldrb r0,[r0,#5]`) pinned by
 * call-graph — the boot gate sub_5d0210's `while(sub_3ce8f8()!=0)` callee -> return
 * 0. game-start setter 0x3cf9b8 (`mov r3,#1` arming the validator byte[5]; twin of
 * D&D 0x4d0b60) -> mov r3,#0. */
static const machine_word_patch_t jaws_le_1_02_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",  0x3ce8f8ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_error_setter", 0x3cf9b8ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Radium's shared NetInterlockSwitchOverlay can snapshot registration state
 * before conagent exists. Normal local-IC policy pins registration and
 * availability for the session, so suppress its arg-0 (not-registered) and
 * arg-1 (offline) notification arms; the explicit IC-offline runtime mode
 * skips these. Raiser sub_3483a0 is the full-body twin (42/42) of Deadpool LE
 * 1.16.0 game_base + 0x39b68c (control: the same search lands on King Kong LE
 * 0.97.0's 0x5ec69c, whose committed sites are +0x60/+0x6c); both words read
 * as expected here.
 *
 * Image-cache prewarm and its PNG-decoder companion, mapped from Deadpool LE
 * 1.16.0 exactly as Elvira's House of Horrors LE 1.13.0 was (control: the same
 * script reproduces all six of Elvira's committed sites and words). Owning
 * functions twin uniquely: idle reclaim 0x37cadc (Deadpool 0x2b2d68),
 * PreLoadSceneCache 0x37ff04 (0x2b6190), LoadSceneCache worker 0x37d85c
 * (0x2b3ae8), compute_huffman_codes 0x67a47c (0x536aa4). Each site sits at the
 * Deadpool offset, holds the same word, and its 17-word window matches after
 * masking branch and movw/movt immediates. The companion was checked, not
 * assumed: mov r5,r0 is at 0x67a488, and both code-length literal loads resolve
 * to one .bss cell, 0x90d2dc (Deadpool 0x7575ec), formed by exactly those two
 * sites. Idle retention keeps Deadpool's measured 8960 ticks, unre-measured here. */
static const machine_word_patch_t jaws_le_1_02_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x348400ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification",        0x34840cULL, 0x03a04080u, 0x03a04000u},
    {"image_cache_idle_retention",       0x37cbb4ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x380664ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error",     0x380668ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker",  0x37d8a8ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf",   0x67a510ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf",  0x67a548ULL, 0xe59f1140u, 0xe2851020u},
};

static const machine_patch_profile_t jaws_le_1_02_0_patch_profile = {
    .factory_config_bl_sites = jaws_le_1_02_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(jaws_le_1_02_0_factory_config_bl_sites) /
                                    sizeof(jaws_le_1_02_0_factory_config_bl_sites[0]),
    .runtime_word_patches = jaws_le_1_02_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(jaws_le_1_02_0_runtime_word_patches) /
                                sizeof(jaws_le_1_02_0_runtime_word_patches[0]),
    .runtime_patches_verified = 1,
    .local_ic_word_patches = jaws_le_1_02_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(jaws_le_1_02_0_local_ic_word_patches) /
                                 sizeof(jaws_le_1_02_0_local_ic_word_patches[0]),
};

/* Guided Setup completion marker — writer twin sub_45a394 (twin of D&D sub_48372c):
 * writes {state,2,~cksum16_le} to EEPROM slave 0x50 offset 0x140. */
static const machine_eeprom_marker_repair_t jaws_le_1_02_0_eeprom_marker_repairs[] = {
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

/* Switch inventory — 92, joined 1:1 to a live dump_switches (0 mismatches).
 * Playfield tool 9/10 -> node 8/9 (-1); cabinet 0/1 unchanged; 16 ch4 DIP/aux omitted. */
static const machine_switch_t jaws_le_1_02_0_switches[] = {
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
    {"30", "8-SW-8", "Quickshot Bottom", 8, 8, 46},
    {"31", "8-SW-9", "Bottom Rt Tgt", 8, 9, 47},
    {"32", "8-SW-10", "Mid Flipper Lane", 8, 10, 48},
    {"34", "8-SW-11", "Quickshot Gate", 8, 11, 49},
    {"23", "8-SW-14", "Mid Rt Flipper EOS", 8, 14, 50},
    {"24", "8-SW-15", "Up Right Flipper EOS", 8, 15, 51},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 52},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 53, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 54, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "Up Right Flipper Button", 8, 26, 55, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 56},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 57},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 58},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 59},
    {"15", "8-SW-32", "Trough 6", 8, 32, 60},
    {"16", "8-SW-33", "Trough 5", 8, 33, 61},
    {"17", "8-SW-34", "Trough 4", 8, 34, 62},
    {"18", "8-SW-35", "Trough 3", 8, 35, 63},
    {"19", "8-SW-36", "Trough 2", 8, 36, 64},
    {"20", "8-SW-37", "Trough 1", 8, 37, 65},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 66},
    {"72", "9-SW-0", "Left Ramp Made Opto", 9, 0, 67},
    {"73", "9-SW-1", "Right Ramp  Made Opto", 9, 1, 68},
    {"36", "9-SW-2", "3 Bank Bot", 9, 2, 69},
    {"37", "9-SW-3", "3 Bank Mid", 9, 3, 70},
    {"38", "9-SW-4", "3 Bank Top", 9, 4, 71},
    {"45", "9-SW-5", "Tgt 1", 9, 5, 72},
    {"71", "9-SW-6", "Left Ramp Enter", 9, 6, 73},
    {"47", "9-SW-7", "Tgt 2", 9, 7, 74},
    {"64", "9-SW-8", "Boat Hit- Left Opto", 9, 8, 75},
    {"65", "9-SW-9", "Boat Hit- Center Opto", 9, 9, 76},
    {"66", "9-SW-10", "Boat Hit- Right Opto", 9, 10, 77},
    {"43", "9-SW-11", "Left Loop Entrance", 9, 11, 78},
    {"68", "9-SW-12", "Shark Up-Mag Sw", 9, 12, 79},
    {"69", "9-SW-13", "Shark Down-Mag Sw", 9, 13, 80},
    {"70", "9-SW-14", "Shark Hit", 9, 14, 81},
    {"48", "9-SW-15", "Tgt 3", 9, 15, 82},
    {"40", "9-SW-16", "Spinner Opto", 9, 16, 83},
    {"1", "9-SW-17", "Left Outlane", 9, 17, 84},
    {"2", "9-SW-18", "Left Return Lane", 9, 18, 85},
    {"5", "9-SW-19", "Right Return Lane", 9, 19, 86},
    {"6", "9-SW-20", "Right Outlane", 9, 20, 87},
    {"3", "9-SW-21", "Bot R Outlane", 9, 21, 88},
    {"46", "9-SW-22", "Chum Bucket Tgt", 9, 22, 89},
    {"49", "9-SW-23", "Fishing Reel Mag Sw", 9, 23, 90},
    {"80", "9-SW-24", "Up PF Tgt", 9, 24, 91},
    {"81", "9-SW-25", "Up PF Ship Wheel Mag", 9, 25, 92},
    {"82", "9-SW-26", "Up PF Ramp Made", 9, 26, 93},
    {"51", "9-SW-28", "Center Ramp Made", 9, 28, 94},
    {"33", "9-SW-29", "Right Pop Bumper", 9, 29, 95},
    {"42", "9-SW-30", "Quickshot Mid", 9, 30, 96},
    {"41", "9-SW-31", "Quickshot Top", 9, 31, 97},
    {"61", "9-SW-32", "Shark Position 7", 9, 32, 98},
    {"60", "9-SW-33", "Shark Position 6", 9, 33, 99},
    {"59", "9-SW-34", "Shark Position 5", 9, 34, 100},
    {"58", "9-SW-35", "Shark Position 4", 9, 35, 101},
    {"57", "9-SW-36", "Shark Position 3", 9, 36, 102},
    {"56", "9-SW-37", "Shark Position 2", 9, 37, 103},
    {"55", "9-SW-38", "Shark Position 1", 9, 38, 104},
    {"54", "9-SW-39", "Shark Fin Tgt", 9, 39, 105},
    {"107", "9-SW-61", "Left Return Lane Fired Virtual", 9, 61, 106},
    {"108", "9-SW-62", "Right Return Lane Fired Virtual", 9, 62, 107},
    {"109", "9-SW-63", "Fin Target Fired Virtual", 9, 63, 108},
};

/* Driver inventory — 18, playfield tool 9/10 -> node 8/9 (-1, runtime driver_change
 * profiled=1 confirms); cabinet 1. Includes 2 motors + coin/ticket meters. */
static const machine_driver_t jaws_le_1_02_0_drivers[] = {
    {"238", "1-DR-0", "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"244", "1-DR-2", "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"246", "1-DR-3", "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"256", "1-DR-4", "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
    {"258", "8-DR-0", "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"260", "8-DR-1", "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"262", "8-DR-2", "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"264", "8-DR-3", "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"268", "8-DR-4", "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"270", "8-DR-5", "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"272", "8-DR-6", "Mid R Flip", 8, 6, MACHINE_DRIVER_COIL},
    {"274", "8-DR-7", "Up P/F R Flip", 8, 7, MACHINE_DRIVER_COIL},
    {"276", "9-DR-0", "Shark Motor Up/Down", 9, 0, MACHINE_DRIVER_MOTOR},
    {"278", "9-DR-1", "3 Bank Drop", 9, 1, MACHINE_DRIVER_COIL},
    {"280", "9-DR-3", "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"282", "9-DR-5", "Shark Fin Up/Down", 9, 5, MACHINE_DRIVER_COIL},
    {"284", "9-DR-6", "Rt Inlane Up Post", 9, 6, MACHINE_DRIVER_COIL},
    {"286", "9-DR-7", "Lt Inlane Up Post", 9, 7, MACHINE_DRIVER_COIL},
};

/* Lamp inventory — 435 of the master table's 436 records at RVA 0x834ad8
 * (563 x 0x30; build_inventory clean). Each row's slot is its descriptor's wire
 * slot: 0/1 cabinet and backbox, 8/9 lower and upper playfield, 7 the 69 LE
 * speaker LEDs (manual IDs 220-288, R/G/B per speaker), 12 the 198 optional
 * topper legs. Left out: QR SCANNER BACKLIGHT (4, 0), as in every installed
 * profile; QR backlight behavior is not modelled. 0 collisions. */
/* Shark (manual 5.34/5.35): motor 041-5132-00 on 9-DR-0 turns a crank one
 * way; a magnet passes the dual 180-degree hall board, 9-SW-13 Shark Down-Mag
 * and 9-SW-12 Shark Up-Mag, so each move is a half turn of a wrapping
 * two-position ring. Boot capture 2026-11-01: the game sends the 47-byte
 * 0x41 config (level 0x5a, 0x3200 ticks = 10 s budget, stop reference byte
 * 27 = 0x4c Up or 0x4d Down) and fires it with the one-byte 0x40; it sweeps
 * Up then Down, so Down is the power-on detent. The runtime's configured-drive
 * model applies that stop reference. Timing is a geometry estimate (no motor
 * speed published), not a video calibration: 150 ms sensor release, then
 * 1350 ms to the opposite sensor. These sensors are mechanism-owned; a host
 * table animates the shark from them and must not drive them. */
static const machine_motor_position_feedback_t jaws_le_1_02_0_motor_positions[] = {
    {9, 0, 9, 2, {13, 12, 0, 0}, 0, 1, 150, 1350},
};

static const machine_lamp_t jaws_le_1_02_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"180", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"5", "1-LP-4", "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"4", "1-LP-5", "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"6", "1-LP-7", "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"181", "8-LP-0", "Bottom GI (x6)", 8, 0, MACHINE_LAMP_GI},
    {"182", "8-LP-1", "Top GI (x8)", 8, 1, MACHINE_LAMP_GI},
    {"183", "8-LP-2", "Bottom Arch GI (x3)", 8, 2, MACHINE_LAMP_GI},
    {"25", "8-LP-8", "Mako Shark", 8, 8, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-9", "Left Outlane", 8, 9, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-10", "Left Return Lane", 8, 10, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-11", "Shoot Again", 8, 11, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-12", "Right Return Lane", 8, 12, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-13", "Left Return 1", 8, 13, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-14", "Left Return 2", 8, 14, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-15", "Left Return 3", 8, 15, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-16", "Right Return 1", 8, 16, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-17", "Right Return 2", 8, 17, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-18", "Right Return 3", 8, 18, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-19", "Hammerhead Shark", 8, 19, MACHINE_LAMP_FEATURE},
    {"190", "8-LP-20", "Lower Left Spotlight", 8, 20, MACHINE_LAMP_FEATURE},
    {"191", "8-LP-21", "Lower Right Spotlight", 8, 21, MACHINE_LAMP_FEATURE},
    {"193", "8-LP-22", "Pop Bumper", 8, 22, MACHINE_LAMP_FEATURE},
    {"95", "8-LP-23", "Advance Bounty Right", 8, 23, MACHINE_LAMP_FEATURE},
    {"96", "8-LP-24", "Activate Fishfinder", 8, 24, MACHINE_LAMP_FEATURE},
    {"97", "8-LP-25", "Light Life Ring", 8, 25, MACHINE_LAMP_FEATURE},
    {"135", "8-LP-26", "Target 2", 8, 26, MACHINE_LAMP_FEATURE},
    {"136", "8-LP-27", "Target 3", 8, 27, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-28", "Great White", 8, 28, MACHINE_LAMP_FEATURE},
    {"61", "8-LP-29", "Collect Quickshot", 8, 29, MACHINE_LAMP_FEATURE},
    {"62", "8-LP-30", "Attach Barrel", 8, 30, MACHINE_LAMP_FEATURE},
    {"63", "8-LP-31", "Fin-R", 8, 31, MACHINE_LAMP_RGB_R},
    {"64", "8-LP-32", "Fin-G", 8, 32, MACHINE_LAMP_RGB_G},
    {"65", "8-LP-33", "Fin-B", 8, 33, MACHINE_LAMP_RGB_B},
    {"66", "8-LP-34", "Encounter Jackpot", 8, 34, MACHINE_LAMP_FEATURE},
    {"67", "8-LP-35", "Extra Ball", 8, 35, MACHINE_LAMP_FEATURE},
    {"108", "8-LP-36", "Target 1", 8, 36, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-37", "Tiger Shark", 8, 37, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-38", "Thresher Shark", 8, 38, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-39", "Rescue", 8, 39, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-40", "Dart", 8, 40, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-41", "Tracker", 8, 41, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-42", "4th of July", 8, 42, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-43", "Shark Cage", 8, 43, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-44", "Oxygen", 8, 44, MACHINE_LAMP_FEATURE},
    {"36", "8-LP-45", "Binoculars", 8, 45, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-46", "Barrel Hook", 8, 46, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-47", "Search", 8, 47, MACHINE_LAMP_FEATURE},
    {"57", "8-LP-48", "Quickshot 1X", 8, 48, MACHINE_LAMP_FEATURE},
    {"58", "8-LP-49", "Quickshot 2X", 8, 49, MACHINE_LAMP_FEATURE},
    {"59", "8-LP-50", "Quickshot 4X", 8, 50, MACHINE_LAMP_FEATURE},
    {"54", "8-LP-51", "Quickshot", 8, 51, MACHINE_LAMP_FEATURE},
    {"119", "8-LP-52", "Chumline Advance", 8, 52, MACHINE_LAMP_FEATURE},
    {"120", "8-LP-53", "Advance Bounty Left", 8, 53, MACHINE_LAMP_FEATURE},
    {"195", "8-LP-54", "West Beach Flasher", 8, 54, MACHINE_LAMP_FLASHER},
    {"197", "8-LP-55", "Fishing Reel Flash", 8, 55, MACHINE_LAMP_FLASHER},
    {"189", "8-LP-56", "Mid Right Spotlight", 8, 56, MACHINE_LAMP_FEATURE},
    {"48", "8-LP-57", "FF Super Buoys", 8, 57, MACHINE_LAMP_FEATURE},
    {"49", "8-LP-58", "FF Super Life Ring", 8, 58, MACHINE_LAMP_FEATURE},
    {"50", "8-LP-59", "Ff Cast N Catch", 8, 59, MACHINE_LAMP_FEATURE},
    {"192", "8-LP-60", "Fish Finder Multiball Flash", 8, 60, MACHINE_LAMP_FLASHER},
    {"51", "8-LP-61", "FF Light Video Mode", 8, 61, MACHINE_LAMP_FEATURE},
    {"52", "8-LP-62", "FF Night Search", 8, 62, MACHINE_LAMP_FEATURE},
    {"196", "8-LP-66", "Boat Flash", 8, 66, MACHINE_LAMP_FLASHER},
    {"164", "8-LP-67", "Quint's BB 1 Top", 8, 67, MACHINE_LAMP_FEATURE},
    {"165", "8-LP-68", "Quint's BB 2 Mid", 8, 68, MACHINE_LAMP_FEATURE},
    {"166", "8-LP-69", "Quint's BB 3 Bot", 8, 69, MACHINE_LAMP_FEATURE},
    {"156", "8-LP-70", "Orca BB Left", 8, 70, MACHINE_LAMP_FEATURE},
    {"157", "8-LP-71", "Orca BB Right", 8, 71, MACHINE_LAMP_FEATURE},
    {"199", "8-LP-72", "Backpanel Ramp Flash", 8, 72, MACHINE_LAMP_FLASHER},
    {"200", "8-LP-73", "Backpanel Center Flash (2X)", 8, 73, MACHINE_LAMP_FLASHER},
    {"201", "8-LP-74", "Backpanel Right Flash", 8, 74, MACHINE_LAMP_FLASHER},
    {"159", "8-LP-75", "Shark BB 1 Top", 8, 75, MACHINE_LAMP_FEATURE},
    {"160", "8-LP-76", "Shark BB 2", 8, 76, MACHINE_LAMP_FEATURE},
    {"161", "8-LP-77", "Shark BB 3", 8, 77, MACHINE_LAMP_FEATURE},
    {"162", "8-LP-78", "Shark BB 4 Bot", 8, 78, MACHINE_LAMP_FEATURE},
    {"55", "8-LP-81", "Harpoon", 8, 81, MACHINE_LAMP_FEATURE},
    {"47", "8-LP-82", "3 Bank Top", 8, 82, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-83", "3 Bank Mid", 8, 83, MACHINE_LAMP_FEATURE},
    {"45", "8-LP-84", "3 Bank Bottom", 8, 84, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-85", "Ready Barrel", 8, 85, MACHINE_LAMP_FEATURE},
    {"43", "8-LP-86", "Light Machete", 8, 86, MACHINE_LAMP_FEATURE},
    {"42", "8-LP-87", "Pipit", 8, 87, MACHINE_LAMP_FEATURE},
    {"185", "9-LP-0", "Top GI-Red (x8)", 9, 0, MACHINE_LAMP_GI},
    {"186", "9-LP-1", "Top GI-Grn (x8)", 9, 1, MACHINE_LAMP_GI},
    {"187", "9-LP-2", "Top GI-Blu (x8)", 9, 2, MACHINE_LAMP_GI},
    {"131", "9-LP-3", "Boat Hit Left", 9, 3, MACHINE_LAMP_FEATURE},
    {"132", "9-LP-4", "Boat Hit Center", 9, 4, MACHINE_LAMP_FEATURE},
    {"133", "9-LP-5", "Boat Hit Right", 9, 5, MACHINE_LAMP_FEATURE},
    {"99", "9-LP-8", "West Beach-R", 9, 8, MACHINE_LAMP_RGB_R},
    {"100", "9-LP-9", "West Beach-G", 9, 9, MACHINE_LAMP_RGB_G},
    {"101", "9-LP-10", "West Beach-B", 9, 10, MACHINE_LAMP_RGB_B},
    {"102", "9-LP-11", "West Beach Rescue Top", 9, 11, MACHINE_LAMP_FEATURE},
    {"103", "9-LP-12", "West Beach Rescue Left", 9, 12, MACHINE_LAMP_FEATURE},
    {"104", "9-LP-13", "West Beach Rescue Right", 9, 13, MACHINE_LAMP_FEATURE},
    {"105", "9-LP-14", "West Beach Shark", 9, 14, MACHINE_LAMP_FEATURE},
    {"106", "9-LP-15", "West Beach Closed X", 9, 15, MACHINE_LAMP_FEATURE},
    {"110", "9-LP-16", "Marina-R", 9, 16, MACHINE_LAMP_RGB_R},
    {"111", "9-LP-17", "Marina-G", 9, 17, MACHINE_LAMP_RGB_G},
    {"112", "9-LP-18", "Marina-B", 9, 18, MACHINE_LAMP_RGB_B},
    {"113", "9-LP-19", "Marina Rescue Top", 9, 19, MACHINE_LAMP_FEATURE},
    {"114", "9-LP-20", "Marina Rescue Left", 9, 20, MACHINE_LAMP_FEATURE},
    {"115", "9-LP-21", "Marina Rescue Right", 9, 21, MACHINE_LAMP_FEATURE},
    {"116", "9-LP-22", "Marina Shark", 9, 22, MACHINE_LAMP_FEATURE},
    {"117", "9-LP-23", "Marina Closed X", 9, 23, MACHINE_LAMP_FEATURE},
    {"122", "9-LP-24", "North Beach-R", 9, 24, MACHINE_LAMP_RGB_R},
    {"123", "9-LP-25", "North Beach-G", 9, 25, MACHINE_LAMP_RGB_G},
    {"124", "9-LP-26", "North Beach-B", 9, 26, MACHINE_LAMP_RGB_B},
    {"125", "9-LP-27", "North Beach Rescue Top", 9, 27, MACHINE_LAMP_FEATURE},
    {"126", "9-LP-28", "North Beach Rescue Left", 9, 28, MACHINE_LAMP_FEATURE},
    {"127", "9-LP-29", "North Beach Rescue Right", 9, 29, MACHINE_LAMP_FEATURE},
    {"128", "9-LP-30", "North Beach Shark", 9, 30, MACHINE_LAMP_FEATURE},
    {"129", "9-LP-31", "North Beach Closed X", 9, 31, MACHINE_LAMP_FEATURE},
    {"138", "9-LP-32", "The Pond-R", 9, 32, MACHINE_LAMP_RGB_R},
    {"139", "9-LP-33", "The Pond-G", 9, 33, MACHINE_LAMP_RGB_G},
    {"140", "9-LP-34", "The Pond-B", 9, 34, MACHINE_LAMP_RGB_B},
    {"141", "9-LP-35", "The Pond Rescue Top", 9, 35, MACHINE_LAMP_FEATURE},
    {"142", "9-LP-36", "The Pond Rescue Left", 9, 36, MACHINE_LAMP_FEATURE},
    {"143", "9-LP-37", "The Pond Rescue Right", 9, 37, MACHINE_LAMP_FEATURE},
    {"144", "9-LP-38", "The Pond Shark", 9, 38, MACHINE_LAMP_FEATURE},
    {"145", "9-LP-39", "The Pond Closed X", 9, 39, MACHINE_LAMP_FEATURE},
    {"147", "9-LP-40", "East Beach-R", 9, 40, MACHINE_LAMP_RGB_R},
    {"148", "9-LP-41", "East Beach-G", 9, 41, MACHINE_LAMP_RGB_G},
    {"149", "9-LP-42", "East Beach-B", 9, 42, MACHINE_LAMP_RGB_B},
    {"150", "9-LP-43", "East Beach Rescue Top", 9, 43, MACHINE_LAMP_FEATURE},
    {"151", "9-LP-44", "East Beach Rescue Left", 9, 44, MACHINE_LAMP_FEATURE},
    {"152", "9-LP-45", "East Beach Rescue Right", 9, 45, MACHINE_LAMP_FEATURE},
    {"153", "9-LP-46", "East Beach Shark", 9, 46, MACHINE_LAMP_FEATURE},
    {"154", "9-LP-47", "East Beach Closed X", 9, 47, MACHINE_LAMP_FEATURE},
    {"69", "9-LP-48", "Barrel 1", 9, 48, MACHINE_LAMP_FEATURE},
    {"76", "9-LP-49", "Fin Target 2-R", 9, 49, MACHINE_LAMP_RGB_R},
    {"77", "9-LP-50", "Fin Target 2-G", 9, 50, MACHINE_LAMP_RGB_G},
    {"78", "9-LP-51", "Fin Target 2-B", 9, 51, MACHINE_LAMP_RGB_B},
    {"73", "9-LP-52", "Fin Target 1-R", 9, 52, MACHINE_LAMP_RGB_R},
    {"74", "9-LP-53", "Fin Target 1-G", 9, 53, MACHINE_LAMP_RGB_G},
    {"75", "9-LP-54", "Fin Target 1-B", 9, 54, MACHINE_LAMP_RGB_B},
    {"79", "9-LP-55", "Fin Target 3-R", 9, 55, MACHINE_LAMP_RGB_R},
    {"80", "9-LP-56", "Fin Target 3-G", 9, 56, MACHINE_LAMP_RGB_G},
    {"81", "9-LP-57", "Fin Target 3-B", 9, 57, MACHINE_LAMP_RGB_B},
    {"85", "9-LP-58", "Fin Target 5-R", 9, 58, MACHINE_LAMP_RGB_R},
    {"86", "9-LP-59", "Fin Target 5-G", 9, 59, MACHINE_LAMP_RGB_G},
    {"87", "9-LP-60", "Fin Target 5-B", 9, 60, MACHINE_LAMP_RGB_B},
    {"82", "9-LP-61", "Fin Target 4-R", 9, 61, MACHINE_LAMP_RGB_R},
    {"83", "9-LP-62", "Fin Target 4-G", 9, 62, MACHINE_LAMP_RGB_G},
    {"84", "9-LP-63", "Fin Target 4-B", 9, 63, MACHINE_LAMP_RGB_B},
    {"70", "9-LP-64", "Barrel 2", 9, 64, MACHINE_LAMP_FEATURE},
    {"91", "9-LP-65", "Fin Target 7-R", 9, 65, MACHINE_LAMP_RGB_R},
    {"92", "9-LP-66", "Fin Target 7-G", 9, 66, MACHINE_LAMP_RGB_G},
    {"93", "9-LP-67", "Fin Target 7-B", 9, 67, MACHINE_LAMP_RGB_B},
    {"88", "9-LP-68", "Fin Target 6-R", 9, 68, MACHINE_LAMP_RGB_R},
    {"89", "9-LP-69", "Fin Target 6-G", 9, 69, MACHINE_LAMP_RGB_G},
    {"90", "9-LP-70", "Fin Target 6-B", 9, 70, MACHINE_LAMP_RGB_B},
    {"71", "9-LP-71", "Barrel 3", 9, 71, MACHINE_LAMP_FEATURE},
    /* The LE/Premium manual's 3.5 Motor Reference, all three of its rows: IDs 1-3
       named exactly as below, node 9 ext g CN1, addresses 9-LP-72/73/74, type
       Motor (511-3111-00 / 041-5161-00), part 520-6996-00. One bi-directional
       H-bridge group, and the page's MOTOR A truth table gives the drive states
       an enable/control pair encodes — Coast, Brake, Dir 1, Dir 2 — with the
       caution that its lamp sense is inverted (L = Lamp On).
       None of the three appears in the manual's 3.4 Light Reference.
       The CPU does not drive these lines itself: node 9's motor block runs them.
       The game's 0x51 Configure for motor-block selector 0 names all three
       (KIKI_TRACE_MOTOR, 2026-11-01: 89 15 51 00 66 60 00 00 00 00 c8 4a 49 ...,
       0xc8 = 0x80|72, 0x4a = 74, 0x49 = 73), so, as on Elvira's House of Horrors
       LE 1.13.0 and Batman 66 1.14.0, the lines stay id-less and the fin motor
       publishes through its MACHINE_DRIVER_MOTOR row 276 (9-DR-0, the manual's
       "Shark Motor Up/Down"; see motor_block_switch_targets). */
    {"", "9-LP-72", "Motor A Enable (MOTOR BLOCK 0)", 9, 72, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-73", "Motor A Control 1A (MOTOR BLOCK 0)", 9, 73, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-74", "Motor A Control 2A (MOTOR BLOCK 0)", 9, 74, MACHINE_LAMP_DIGITAL},
    {"170", "9-LP-80", "Upper PF Ramp-R", 9, 80, MACHINE_LAMP_RGB_R},
    {"171", "9-LP-81", "Upper PF Ramp-G", 9, 81, MACHINE_LAMP_RGB_G},
    {"172", "9-LP-82", "Upper PF Ramp-B", 9, 82, MACHINE_LAMP_RGB_B},
    {"173", "9-LP-83", "Upper PF Ship Wheel-R", 9, 83, MACHINE_LAMP_RGB_R},
    {"174", "9-LP-84", "Upper PF Ship Wheel-G", 9, 84, MACHINE_LAMP_RGB_G},
    {"175", "9-LP-85", "Upper PF Ship Wheel-B", 9, 85, MACHINE_LAMP_RGB_B},
    {"176", "9-LP-86", "Upper PF Radio", 9, 86, MACHINE_LAMP_FEATURE},
    {"204", "9-LP-87", "Upper PF Ship Wheel Flash", 9, 87, MACHINE_LAMP_FLASHER},
    {"203", "9-LP-88", "Upper PF Flash", 9, 88, MACHINE_LAMP_FLASHER},
    {"301", "12-LP-0", "Topper Back Lighting Left 1-G", 12, 0, MACHINE_LAMP_RGB_G},
    {"300", "12-LP-1", "Topper Back Lighting Left 1-R", 12, 1, MACHINE_LAMP_RGB_R},
    {"302", "12-LP-2", "Topper Back Lighting Left 1-B", 12, 2, MACHINE_LAMP_RGB_B},
    {"304", "12-LP-3", "Topper Back Lighting 2-G", 12, 3, MACHINE_LAMP_RGB_G},
    {"303", "12-LP-4", "Topper Back Lighting 2-R", 12, 4, MACHINE_LAMP_RGB_R},
    {"305", "12-LP-5", "Topper Back Lighting 2-B", 12, 5, MACHINE_LAMP_RGB_B},
    {"307", "12-LP-6", "Topper Back Lighting 3-G", 12, 6, MACHINE_LAMP_RGB_G},
    {"306", "12-LP-7", "Topper Back Lighting 3-R", 12, 7, MACHINE_LAMP_RGB_R},
    {"308", "12-LP-8", "Topper Back Lighting 3-B", 12, 8, MACHINE_LAMP_RGB_B},
    {"310", "12-LP-9", "Topper Back Lighting 4-G", 12, 9, MACHINE_LAMP_RGB_G},
    {"309", "12-LP-10", "Topper Back Lighting 4-R", 12, 10, MACHINE_LAMP_RGB_R},
    {"311", "12-LP-11", "Topper Back Lighting 4-B", 12, 11, MACHINE_LAMP_RGB_B},
    {"313", "12-LP-12", "Topper Back Lighting 5-G", 12, 12, MACHINE_LAMP_RGB_G},
    {"312", "12-LP-13", "Topper Back Lighting 5-R", 12, 13, MACHINE_LAMP_RGB_R},
    {"314", "12-LP-14", "Topper Back Lighting 5-B", 12, 14, MACHINE_LAMP_RGB_B},
    {"316", "12-LP-15", "Topper Back Lighting 6-G", 12, 15, MACHINE_LAMP_RGB_G},
    {"315", "12-LP-16", "Topper Back Lighting 6-R", 12, 16, MACHINE_LAMP_RGB_R},
    {"317", "12-LP-17", "Topper Back Lighting 6-B", 12, 17, MACHINE_LAMP_RGB_B},
    {"319", "12-LP-18", "Topper Back Lighting 7-G", 12, 18, MACHINE_LAMP_RGB_G},
    {"318", "12-LP-19", "Topper Back Lighting 7-R", 12, 19, MACHINE_LAMP_RGB_R},
    {"320", "12-LP-20", "Topper Back Lighting 7-B", 12, 20, MACHINE_LAMP_RGB_B},
    {"322", "12-LP-21", "Topper Back Lighting 8-G", 12, 21, MACHINE_LAMP_RGB_G},
    {"321", "12-LP-22", "Topper Back Lighting 8-R", 12, 22, MACHINE_LAMP_RGB_R},
    {"323", "12-LP-23", "Topper Back Lighting 8-B", 12, 23, MACHINE_LAMP_RGB_B},
    {"325", "12-LP-24", "Topper Back Lighting 9-G", 12, 24, MACHINE_LAMP_RGB_G},
    {"324", "12-LP-25", "Topper Back Lighting 9-R", 12, 25, MACHINE_LAMP_RGB_R},
    {"326", "12-LP-26", "Topper Back Lighting 9-B", 12, 26, MACHINE_LAMP_RGB_B},
    {"328", "12-LP-27", "Topper Back Lighting 10-G", 12, 27, MACHINE_LAMP_RGB_G},
    {"327", "12-LP-28", "Topper Back Lighting 10-R", 12, 28, MACHINE_LAMP_RGB_R},
    {"329", "12-LP-29", "Topper Back Lighting 10-B", 12, 29, MACHINE_LAMP_RGB_B},
    {"331", "12-LP-30", "Topper Back Lighting 11-G", 12, 30, MACHINE_LAMP_RGB_G},
    {"330", "12-LP-31", "Topper Back Lighting 11-R", 12, 31, MACHINE_LAMP_RGB_R},
    {"332", "12-LP-32", "Topper Back Lighting 11-B", 12, 32, MACHINE_LAMP_RGB_B},
    {"334", "12-LP-33", "Topper Back Lighting 12-G", 12, 33, MACHINE_LAMP_RGB_G},
    {"333", "12-LP-34", "Topper Back Lighting 12-R", 12, 34, MACHINE_LAMP_RGB_R},
    {"335", "12-LP-35", "Topper Back Lighting 12-B", 12, 35, MACHINE_LAMP_RGB_B},
    {"337", "12-LP-36", "Topper Back Lighting 13-G", 12, 36, MACHINE_LAMP_RGB_G},
    {"336", "12-LP-37", "Topper Back Lighting 13-R", 12, 37, MACHINE_LAMP_RGB_R},
    {"338", "12-LP-38", "Topper Back Lighting 13-B", 12, 38, MACHINE_LAMP_RGB_B},
    {"340", "12-LP-39", "Topper Back Lighting 14-G", 12, 39, MACHINE_LAMP_RGB_G},
    {"339", "12-LP-40", "Topper Back Lighting 14-R", 12, 40, MACHINE_LAMP_RGB_R},
    {"341", "12-LP-41", "Topper Back Lighting 14-B", 12, 41, MACHINE_LAMP_RGB_B},
    {"343", "12-LP-42", "Topper Back Lighting 15-G", 12, 42, MACHINE_LAMP_RGB_G},
    {"342", "12-LP-43", "Topper Back Lighting 15-R", 12, 43, MACHINE_LAMP_RGB_R},
    {"344", "12-LP-44", "Topper Back Lighting 15-B", 12, 44, MACHINE_LAMP_RGB_B},
    {"346", "12-LP-45", "Topper Back Lighting 16-G", 12, 45, MACHINE_LAMP_RGB_G},
    {"345", "12-LP-46", "Topper Back Lighting 16-R", 12, 46, MACHINE_LAMP_RGB_R},
    {"347", "12-LP-47", "Topper Back Lighting 16-B", 12, 47, MACHINE_LAMP_RGB_B},
    {"349", "12-LP-48", "Topper Back Lighting 17-G", 12, 48, MACHINE_LAMP_RGB_G},
    {"348", "12-LP-49", "Topper Back Lighting 17-R", 12, 49, MACHINE_LAMP_RGB_R},
    {"350", "12-LP-50", "Topper Back Lighting 17-B", 12, 50, MACHINE_LAMP_RGB_B},
    {"352", "12-LP-51", "Topper Back Lighting 18-G", 12, 51, MACHINE_LAMP_RGB_G},
    {"351", "12-LP-52", "Topper Back Lighting 18-R", 12, 52, MACHINE_LAMP_RGB_R},
    {"353", "12-LP-53", "Topper Back Lighting 18-B", 12, 53, MACHINE_LAMP_RGB_B},
    {"355", "12-LP-54", "Topper Back Lighting 19-G", 12, 54, MACHINE_LAMP_RGB_G},
    {"354", "12-LP-55", "Topper Back Lighting 19-R", 12, 55, MACHINE_LAMP_RGB_R},
    {"356", "12-LP-56", "Topper Back Lighting 19-B", 12, 56, MACHINE_LAMP_RGB_B},
    {"358", "12-LP-57", "Topper Back Lighting 20-G", 12, 57, MACHINE_LAMP_RGB_G},
    {"357", "12-LP-58", "Topper Back Lighting 20-R", 12, 58, MACHINE_LAMP_RGB_R},
    {"359", "12-LP-59", "Topper Back Lighting 20-B", 12, 59, MACHINE_LAMP_RGB_B},
    {"361", "12-LP-60", "Topper Back Lighting 21-G", 12, 60, MACHINE_LAMP_RGB_G},
    {"360", "12-LP-61", "Topper Back Lighting 21-R", 12, 61, MACHINE_LAMP_RGB_R},
    {"362", "12-LP-62", "Topper Back Lighting 21-B", 12, 62, MACHINE_LAMP_RGB_B},
    {"364", "12-LP-63", "Topper Back Lighting 22-G", 12, 63, MACHINE_LAMP_RGB_G},
    {"363", "12-LP-64", "Topper Back Lighting 22-R", 12, 64, MACHINE_LAMP_RGB_R},
    {"365", "12-LP-65", "Topper Back Lighting 22-B", 12, 65, MACHINE_LAMP_RGB_B},
    {"367", "12-LP-66", "Topper Back Lighting 23-G", 12, 66, MACHINE_LAMP_RGB_G},
    {"366", "12-LP-67", "Topper Back Lighting 23-R", 12, 67, MACHINE_LAMP_RGB_R},
    {"368", "12-LP-68", "Topper Back Lighting 23-B", 12, 68, MACHINE_LAMP_RGB_B},
    {"370", "12-LP-69", "Topper Back Lighting 24-G", 12, 69, MACHINE_LAMP_RGB_G},
    {"369", "12-LP-70", "Topper Back Lighting 24-R", 12, 70, MACHINE_LAMP_RGB_R},
    {"371", "12-LP-71", "Topper Back Lighting 24-B", 12, 71, MACHINE_LAMP_RGB_B},
    {"373", "12-LP-72", "Topper Back Lighting 25-G", 12, 72, MACHINE_LAMP_RGB_G},
    {"372", "12-LP-73", "Topper Back Lighting 25-R", 12, 73, MACHINE_LAMP_RGB_R},
    {"374", "12-LP-74", "Topper Back Lighting 25-B", 12, 74, MACHINE_LAMP_RGB_B},
    {"376", "12-LP-75", "Topper Back Lighting 26-G", 12, 75, MACHINE_LAMP_RGB_G},
    {"375", "12-LP-76", "Topper Back Lighting 26-R", 12, 76, MACHINE_LAMP_RGB_R},
    {"377", "12-LP-77", "Topper Back Lighting 26-B", 12, 77, MACHINE_LAMP_RGB_B},
    {"379", "12-LP-78", "Topper Back Lighting 27-G", 12, 78, MACHINE_LAMP_RGB_G},
    {"378", "12-LP-79", "Topper Back Lighting 27-R", 12, 79, MACHINE_LAMP_RGB_R},
    {"380", "12-LP-80", "Topper Back Lighting 27-B", 12, 80, MACHINE_LAMP_RGB_B},
    {"382", "12-LP-81", "Topper Back Lighting 28-G", 12, 81, MACHINE_LAMP_RGB_G},
    {"381", "12-LP-82", "Topper Back Lighting 28-R", 12, 82, MACHINE_LAMP_RGB_R},
    {"383", "12-LP-83", "Topper Back Lighting 28-B", 12, 83, MACHINE_LAMP_RGB_B},
    {"385", "12-LP-84", "Topper Back Lighting 29-G", 12, 84, MACHINE_LAMP_RGB_G},
    {"384", "12-LP-85", "Topper Back Lighting 29-R", 12, 85, MACHINE_LAMP_RGB_R},
    {"386", "12-LP-86", "Topper Back Lighting 29-B", 12, 86, MACHINE_LAMP_RGB_B},
    {"388", "12-LP-87", "Topper Back Lighting Right 30-G", 12, 87, MACHINE_LAMP_RGB_G},
    {"387", "12-LP-88", "Topper Back Lighting Right 30-R", 12, 88, MACHINE_LAMP_RGB_R},
    {"389", "12-LP-89", "Topper Back Lighting Right 30-B", 12, 89, MACHINE_LAMP_RGB_B},
    {"481", "12-LP-90", "Topper Front Lighting R 61-G", 12, 90, MACHINE_LAMP_RGB_G},
    {"480", "12-LP-91", "Topper Front Lighting R 61-R", 12, 91, MACHINE_LAMP_RGB_R},
    {"482", "12-LP-92", "Topper Front Lighting R 61-B", 12, 92, MACHINE_LAMP_RGB_B},
    {"484", "12-LP-93", "Topper Front Lighting R 62-G", 12, 93, MACHINE_LAMP_RGB_G},
    {"483", "12-LP-94", "Topper Front Lighting R 62-R", 12, 94, MACHINE_LAMP_RGB_R},
    {"485", "12-LP-95", "Topper Front Lighting R 62-B", 12, 95, MACHINE_LAMP_RGB_B},
    {"487", "12-LP-96", "Topper Front Lighting R 63-G", 12, 96, MACHINE_LAMP_RGB_G},
    {"486", "12-LP-97", "Topper Front Lighting R 63-R", 12, 97, MACHINE_LAMP_RGB_R},
    {"488", "12-LP-98", "Topper Front Lighting R 63-B", 12, 98, MACHINE_LAMP_RGB_B},
    {"490", "12-LP-99", "Topper Front Lighting R 64-G", 12, 99, MACHINE_LAMP_RGB_G},
    {"489", "12-LP-100", "Topper Front Lighting R 64-R", 12, 100, MACHINE_LAMP_RGB_R},
    {"491", "12-LP-101", "Topper Front Lighting R 64-B", 12, 101, MACHINE_LAMP_RGB_B},
    {"493", "12-LP-102", "Topper Front Lighting R 65-G", 12, 102, MACHINE_LAMP_RGB_G},
    {"492", "12-LP-103", "Topper Front Lighting R 65-R", 12, 103, MACHINE_LAMP_RGB_R},
    {"494", "12-LP-104", "Topper Front Lighting R 65-B", 12, 104, MACHINE_LAMP_RGB_B},
    {"496", "12-LP-105", "Topper Front Lighting R 66-G", 12, 105, MACHINE_LAMP_RGB_G},
    {"495", "12-LP-106", "Topper Front Lighting R 66-R", 12, 106, MACHINE_LAMP_RGB_R},
    {"497", "12-LP-107", "Topper Front Lighting R 66-B", 12, 107, MACHINE_LAMP_RGB_B},
    {"391", "12-LP-108", "Topper Front Lighting L 31-G", 12, 108, MACHINE_LAMP_RGB_G},
    {"390", "12-LP-109", "Topper Front Lighting L 31-R", 12, 109, MACHINE_LAMP_RGB_R},
    {"392", "12-LP-110", "Topper Front Lighting L 31-B", 12, 110, MACHINE_LAMP_RGB_B},
    {"394", "12-LP-111", "Topper Front Lighting L 32-G", 12, 111, MACHINE_LAMP_RGB_G},
    {"393", "12-LP-112", "Topper Front Lighting L 32-R", 12, 112, MACHINE_LAMP_RGB_R},
    {"395", "12-LP-113", "Topper Front Lighting L 32-B", 12, 113, MACHINE_LAMP_RGB_B},
    {"397", "12-LP-114", "Topper Front Lighting L 33-G", 12, 114, MACHINE_LAMP_RGB_G},
    {"396", "12-LP-115", "Topper Front Lighting L 33-R", 12, 115, MACHINE_LAMP_RGB_R},
    {"398", "12-LP-116", "Topper Front Lighting L 33-B", 12, 116, MACHINE_LAMP_RGB_B},
    {"400", "12-LP-117", "Topper Front Lighting L 34-G", 12, 117, MACHINE_LAMP_RGB_G},
    {"399", "12-LP-118", "Topper Front Lighting L 34-R", 12, 118, MACHINE_LAMP_RGB_R},
    {"401", "12-LP-119", "Topper Front Lighting L 34-B", 12, 119, MACHINE_LAMP_RGB_B},
    {"403", "12-LP-120", "Topper Front Lighting L 35-G", 12, 120, MACHINE_LAMP_RGB_G},
    {"402", "12-LP-121", "Topper Front Lighting L 35-R", 12, 121, MACHINE_LAMP_RGB_R},
    {"404", "12-LP-122", "Topper Front Lighting L 35-B", 12, 122, MACHINE_LAMP_RGB_B},
    {"406", "12-LP-123", "Topper Front Lighting L 36-G", 12, 123, MACHINE_LAMP_RGB_G},
    {"405", "12-LP-124", "Topper Front Lighting L 36-R", 12, 124, MACHINE_LAMP_RGB_R},
    {"407", "12-LP-125", "Topper Front Lighting L 36-B", 12, 125, MACHINE_LAMP_RGB_B},
    {"409", "12-LP-126", "Topper Billboard Lighting 1-G", 12, 126, MACHINE_LAMP_RGB_G},
    {"408", "12-LP-127", "Topper Billboard Lighting 1-R", 12, 127, MACHINE_LAMP_RGB_R},
    {"410", "12-LP-128", "Topper Billboard Lighting 1-B", 12, 128, MACHINE_LAMP_RGB_B},
    {"412", "12-LP-129", "Topper Billboard Lighting 2-G", 12, 129, MACHINE_LAMP_RGB_G},
    {"411", "12-LP-130", "Topper Billboard Lighting 2-R", 12, 130, MACHINE_LAMP_RGB_R},
    {"413", "12-LP-131", "Topper Billboard Lighting 2-B", 12, 131, MACHINE_LAMP_RGB_B},
    {"415", "12-LP-132", "Topper Billboard Lighting 3-G", 12, 132, MACHINE_LAMP_RGB_G},
    {"414", "12-LP-133", "Topper Billboard Lighting 3-R", 12, 133, MACHINE_LAMP_RGB_R},
    {"416", "12-LP-134", "Topper Billboard Lighting 3-B", 12, 134, MACHINE_LAMP_RGB_B},
    {"418", "12-LP-135", "Topper Billboard Lighting 4-G", 12, 135, MACHINE_LAMP_RGB_G},
    {"417", "12-LP-136", "Topper Billboard Lighting 4-R", 12, 136, MACHINE_LAMP_RGB_R},
    {"419", "12-LP-137", "Topper Billboard Lighting 4-B", 12, 137, MACHINE_LAMP_RGB_B},
    {"421", "12-LP-138", "Topper Billboard Lighting 5-G", 12, 138, MACHINE_LAMP_RGB_G},
    {"420", "12-LP-139", "Topper Billboard Lighting 5-R", 12, 139, MACHINE_LAMP_RGB_R},
    {"422", "12-LP-140", "Topper Billboard Lighting 5-B", 12, 140, MACHINE_LAMP_RGB_B},
    {"424", "12-LP-141", "Topper Billboard Lighting 6-G", 12, 141, MACHINE_LAMP_RGB_G},
    {"423", "12-LP-142", "Topper Billboard Lighting 6-R", 12, 142, MACHINE_LAMP_RGB_R},
    {"425", "12-LP-143", "Topper Billboard Lighting 6-B", 12, 143, MACHINE_LAMP_RGB_B},
    {"427", "12-LP-144", "Topper Billboard Lighting 7-G", 12, 144, MACHINE_LAMP_RGB_G},
    {"426", "12-LP-145", "Topper Billboard Lighting 7-R", 12, 145, MACHINE_LAMP_RGB_R},
    {"428", "12-LP-146", "Topper Billboard Lighting 7-B", 12, 146, MACHINE_LAMP_RGB_B},
    {"430", "12-LP-147", "Topper Billboard Lighting 8-G", 12, 147, MACHINE_LAMP_RGB_G},
    {"429", "12-LP-148", "Topper Billboard Lighting 8-R", 12, 148, MACHINE_LAMP_RGB_R},
    {"431", "12-LP-149", "Topper Billboard Lighting 8-B", 12, 149, MACHINE_LAMP_RGB_B},
    {"433", "12-LP-150", "Topper Billboard Lighting 9-G", 12, 150, MACHINE_LAMP_RGB_G},
    {"432", "12-LP-151", "Topper Billboard Lighting 9-R", 12, 151, MACHINE_LAMP_RGB_R},
    {"434", "12-LP-152", "Topper Billboard Lighting 9-B", 12, 152, MACHINE_LAMP_RGB_B},
    {"436", "12-LP-153", "Topper Billboard Lighting 10-G", 12, 153, MACHINE_LAMP_RGB_G},
    {"435", "12-LP-154", "Topper Billboard Lighting 10-R", 12, 154, MACHINE_LAMP_RGB_R},
    {"437", "12-LP-155", "Topper Billboard Lighting 10-B", 12, 155, MACHINE_LAMP_RGB_B},
    {"439", "12-LP-156", "Topper Billboard Lighting 11-G", 12, 156, MACHINE_LAMP_RGB_G},
    {"438", "12-LP-157", "Topper Billboard Lighting 11-R", 12, 157, MACHINE_LAMP_RGB_R},
    {"440", "12-LP-158", "Topper Billboard Lighting 11-B", 12, 158, MACHINE_LAMP_RGB_B},
    {"442", "12-LP-159", "Topper Billboard Lighting 12-G", 12, 159, MACHINE_LAMP_RGB_G},
    {"441", "12-LP-160", "Topper Billboard Lighting 12-R", 12, 160, MACHINE_LAMP_RGB_R},
    {"443", "12-LP-161", "Topper Billboard Lighting 12-B", 12, 161, MACHINE_LAMP_RGB_B},
    {"445", "12-LP-162", "Topper Billboard Lighting R 13-G", 12, 162, MACHINE_LAMP_RGB_G},
    {"444", "12-LP-163", "Topper Billboard Lighting R 13-R", 12, 163, MACHINE_LAMP_RGB_R},
    {"446", "12-LP-164", "Topper Billboard Lighting R 13-B", 12, 164, MACHINE_LAMP_RGB_B},
    {"448", "12-LP-165", "Topper Billboard Lighting R 14-G", 12, 165, MACHINE_LAMP_RGB_G},
    {"447", "12-LP-166", "Topper Billboard Lighting R 14-R", 12, 166, MACHINE_LAMP_RGB_R},
    {"449", "12-LP-167", "Topper Billboard Lighting R 14-B", 12, 167, MACHINE_LAMP_RGB_B},
    {"451", "12-LP-168", "Topper Billboard Lighting R 15-G", 12, 168, MACHINE_LAMP_RGB_G},
    {"450", "12-LP-169", "Topper Billboard Lighting R 15-R", 12, 169, MACHINE_LAMP_RGB_R},
    {"452", "12-LP-170", "Topper Billboard Lighting R 15-B", 12, 170, MACHINE_LAMP_RGB_B},
    {"454", "12-LP-171", "Topper Billboard Lighting R 16-G", 12, 171, MACHINE_LAMP_RGB_G},
    {"453", "12-LP-172", "Topper Billboard Lighting R 16-R", 12, 172, MACHINE_LAMP_RGB_R},
    {"455", "12-LP-173", "Topper Billboard Lighting R 16-B", 12, 173, MACHINE_LAMP_RGB_B},
    {"457", "12-LP-174", "Topper Billboard Lighting R 17-G", 12, 174, MACHINE_LAMP_RGB_G},
    {"456", "12-LP-175", "Topper Billboard Lighting R 17-R", 12, 175, MACHINE_LAMP_RGB_R},
    {"458", "12-LP-176", "Topper Billboard Lighting R 17-B", 12, 176, MACHINE_LAMP_RGB_B},
    {"460", "12-LP-177", "Topper Billboard Lighting R 18-G", 12, 177, MACHINE_LAMP_RGB_G},
    {"459", "12-LP-178", "Topper Billboard Lighting R 18-R", 12, 178, MACHINE_LAMP_RGB_R},
    {"461", "12-LP-179", "Topper Billboard Lighting R 18-B", 12, 179, MACHINE_LAMP_RGB_B},
    {"463", "12-LP-180", "Topper Billboard Lighting R 19-G", 12, 180, MACHINE_LAMP_RGB_G},
    {"462", "12-LP-181", "Topper Billboard Lighting R 19-R", 12, 181, MACHINE_LAMP_RGB_R},
    {"464", "12-LP-182", "Topper Billboard Lighting R 19-B", 12, 182, MACHINE_LAMP_RGB_B},
    {"466", "12-LP-183", "Topper Billboard Lighting R 20-G", 12, 183, MACHINE_LAMP_RGB_G},
    {"465", "12-LP-184", "Topper Billboard Lighting R 20-R", 12, 184, MACHINE_LAMP_RGB_R},
    {"467", "12-LP-185", "Topper Billboard Lighting R 20-B", 12, 185, MACHINE_LAMP_RGB_B},
    {"469", "12-LP-186", "Topper Billboard Lighting R 21-G", 12, 186, MACHINE_LAMP_RGB_G},
    {"468", "12-LP-187", "Topper Billboard Lighting R 21-R", 12, 187, MACHINE_LAMP_RGB_R},
    {"470", "12-LP-188", "Topper Billboard Lighting R 21-B", 12, 188, MACHINE_LAMP_RGB_B},
    {"472", "12-LP-189", "Topper Billboard Lighting R 22-G", 12, 189, MACHINE_LAMP_RGB_G},
    {"471", "12-LP-190", "Topper Billboard Lighting R 22-R", 12, 190, MACHINE_LAMP_RGB_R},
    {"473", "12-LP-191", "Topper Billboard Lighting R 22-B", 12, 191, MACHINE_LAMP_RGB_B},
    {"475", "12-LP-192", "Topper Billboard Lighting R 23-G", 12, 192, MACHINE_LAMP_RGB_G},
    {"474", "12-LP-193", "Topper Billboard Lighting R 23-R", 12, 193, MACHINE_LAMP_RGB_R},
    {"476", "12-LP-194", "Topper Billboard Lighting R 23-B", 12, 194, MACHINE_LAMP_RGB_B},
    {"478", "12-LP-195", "Topper Billboard Lighting R 24-G", 12, 195, MACHINE_LAMP_RGB_G},
    {"477", "12-LP-196", "Topper Billboard Lighting R 24-R", 12, 196, MACHINE_LAMP_RGB_R},
    {"479", "12-LP-197", "Topper Billboard Lighting R 24-B", 12, 197, MACHINE_LAMP_RGB_B},
    {"220", "7-LP-1", "Speaker 1-R", 7, 1, MACHINE_LAMP_RGB_R},
    {"221", "7-LP-0", "Speaker 1-G", 7, 0, MACHINE_LAMP_RGB_G},
    {"222", "7-LP-2", "Speaker 1-B", 7, 2, MACHINE_LAMP_RGB_B},
    {"223", "7-LP-4", "Speaker 2-R", 7, 4, MACHINE_LAMP_RGB_R},
    {"224", "7-LP-3", "Speaker 2-G", 7, 3, MACHINE_LAMP_RGB_G},
    {"225", "7-LP-5", "Speaker 2-B", 7, 5, MACHINE_LAMP_RGB_B},
    {"226", "7-LP-7", "Speaker 3-R", 7, 7, MACHINE_LAMP_RGB_R},
    {"227", "7-LP-6", "Speaker 3-G", 7, 6, MACHINE_LAMP_RGB_G},
    {"228", "7-LP-8", "Speaker 3-B", 7, 8, MACHINE_LAMP_RGB_B},
    {"229", "7-LP-10", "Speaker 4-R", 7, 10, MACHINE_LAMP_RGB_R},
    {"230", "7-LP-9", "Speaker 4-G", 7, 9, MACHINE_LAMP_RGB_G},
    {"231", "7-LP-11", "Speaker 4-B", 7, 11, MACHINE_LAMP_RGB_B},
    {"232", "7-LP-13", "Speaker 5-R", 7, 13, MACHINE_LAMP_RGB_R},
    {"233", "7-LP-12", "Speaker 5-G", 7, 12, MACHINE_LAMP_RGB_G},
    {"234", "7-LP-14", "Speaker 5-B", 7, 14, MACHINE_LAMP_RGB_B},
    {"235", "7-LP-16", "Speaker 6-R", 7, 16, MACHINE_LAMP_RGB_R},
    {"236", "7-LP-15", "Speaker 6-G", 7, 15, MACHINE_LAMP_RGB_G},
    {"237", "7-LP-17", "Speaker 6-B", 7, 17, MACHINE_LAMP_RGB_B},
    {"238", "7-LP-19", "Speaker 7-R", 7, 19, MACHINE_LAMP_RGB_R},
    {"239", "7-LP-18", "Speaker 7-G", 7, 18, MACHINE_LAMP_RGB_G},
    {"240", "7-LP-20", "Speaker 7-B", 7, 20, MACHINE_LAMP_RGB_B},
    {"241", "7-LP-22", "Speaker 8-R", 7, 22, MACHINE_LAMP_RGB_R},
    {"242", "7-LP-21", "Speaker 8-G", 7, 21, MACHINE_LAMP_RGB_G},
    {"243", "7-LP-23", "Speaker 8-B", 7, 23, MACHINE_LAMP_RGB_B},
    {"244", "7-LP-25", "Speaker 9-R", 7, 25, MACHINE_LAMP_RGB_R},
    {"245", "7-LP-24", "Speaker 9-G", 7, 24, MACHINE_LAMP_RGB_G},
    {"246", "7-LP-26", "Speaker 9-B", 7, 26, MACHINE_LAMP_RGB_B},
    {"247", "7-LP-28", "Speaker 10-R", 7, 28, MACHINE_LAMP_RGB_R},
    {"248", "7-LP-27", "Speaker 10-G", 7, 27, MACHINE_LAMP_RGB_G},
    {"249", "7-LP-29", "Speaker 10-B", 7, 29, MACHINE_LAMP_RGB_B},
    {"250", "7-LP-31", "Speaker 11-R", 7, 31, MACHINE_LAMP_RGB_R},
    {"251", "7-LP-30", "Speaker 11-G", 7, 30, MACHINE_LAMP_RGB_G},
    {"252", "7-LP-32", "Speaker 11-B", 7, 32, MACHINE_LAMP_RGB_B},
    {"253", "7-LP-34", "Speaker 12-R", 7, 34, MACHINE_LAMP_RGB_R},
    {"254", "7-LP-33", "Speaker 12-G", 7, 33, MACHINE_LAMP_RGB_G},
    {"255", "7-LP-35", "Speaker 12-B", 7, 35, MACHINE_LAMP_RGB_B},
    {"256", "7-LP-37", "Speaker 13-R", 7, 37, MACHINE_LAMP_RGB_R},
    {"257", "7-LP-36", "Speaker 13-G", 7, 36, MACHINE_LAMP_RGB_G},
    {"258", "7-LP-38", "Speaker 13-B", 7, 38, MACHINE_LAMP_RGB_B},
    {"259", "7-LP-40", "Speaker 14-R", 7, 40, MACHINE_LAMP_RGB_R},
    {"260", "7-LP-39", "Speaker 14-G", 7, 39, MACHINE_LAMP_RGB_G},
    {"261", "7-LP-41", "Speaker 14-B", 7, 41, MACHINE_LAMP_RGB_B},
    {"262", "7-LP-43", "Speaker 15-R", 7, 43, MACHINE_LAMP_RGB_R},
    {"263", "7-LP-42", "Speaker 15-G", 7, 42, MACHINE_LAMP_RGB_G},
    {"264", "7-LP-44", "Speaker 15-B", 7, 44, MACHINE_LAMP_RGB_B},
    {"265", "7-LP-46", "Speaker 16-R", 7, 46, MACHINE_LAMP_RGB_R},
    {"266", "7-LP-45", "Speaker 16-G", 7, 45, MACHINE_LAMP_RGB_G},
    {"267", "7-LP-47", "Speaker 16-B", 7, 47, MACHINE_LAMP_RGB_B},
    {"268", "7-LP-49", "Speaker 17-R", 7, 49, MACHINE_LAMP_RGB_R},
    {"269", "7-LP-48", "Speaker 17-G", 7, 48, MACHINE_LAMP_RGB_G},
    {"270", "7-LP-50", "Speaker 17-B", 7, 50, MACHINE_LAMP_RGB_B},
    {"271", "7-LP-52", "Speaker 18-R", 7, 52, MACHINE_LAMP_RGB_R},
    {"272", "7-LP-51", "Speaker 18-G", 7, 51, MACHINE_LAMP_RGB_G},
    {"273", "7-LP-53", "Speaker 18-B", 7, 53, MACHINE_LAMP_RGB_B},
    {"274", "7-LP-55", "Speaker 19-R", 7, 55, MACHINE_LAMP_RGB_R},
    {"275", "7-LP-54", "Speaker 19-G", 7, 54, MACHINE_LAMP_RGB_G},
    {"276", "7-LP-56", "Speaker 19-B", 7, 56, MACHINE_LAMP_RGB_B},
    {"277", "7-LP-58", "Speaker 20-R", 7, 58, MACHINE_LAMP_RGB_R},
    {"278", "7-LP-57", "Speaker 20-G", 7, 57, MACHINE_LAMP_RGB_G},
    {"279", "7-LP-59", "Speaker 20-B", 7, 59, MACHINE_LAMP_RGB_B},
    {"280", "7-LP-61", "Speaker 21-R", 7, 61, MACHINE_LAMP_RGB_R},
    {"281", "7-LP-60", "Speaker 21-G", 7, 60, MACHINE_LAMP_RGB_G},
    {"282", "7-LP-62", "Speaker 21-B", 7, 62, MACHINE_LAMP_RGB_B},
    {"283", "7-LP-64", "Speaker 22-R", 7, 64, MACHINE_LAMP_RGB_R},
    {"284", "7-LP-63", "Speaker 22-G", 7, 63, MACHINE_LAMP_RGB_G},
    {"285", "7-LP-65", "Speaker 22-B", 7, 65, MACHINE_LAMP_RGB_B},
    {"286", "7-LP-67", "Speaker 23-R", 7, 67, MACHINE_LAMP_RGB_R},
    {"287", "7-LP-66", "Speaker 23-G", 7, 66, MACHINE_LAMP_RGB_G},
    {"288", "7-LP-68", "Speaker 23-B", 7, 68, MACHINE_LAMP_RGB_B},
};

/* Ball accounting from this ELF (2026-11-01), derived against Godzilla LE
 * 1.16.0, whose committed block uses the same SDK generation; each method was
 * checked on a reference first. The update 0x55fd1c and tick 0x55c340 are
 * full-body twins of Godzilla 0x389e28 (334/334) and 0x386438 (71/71); they
 * form the device table 0x8121ac at the same offsets (+0x08/+0xd4/+0x510 and
 * +0x04) where Godzilla's form its committed 0x756ff8, and update+0x3a0 reads
 * the phase halfword 0x874d0e where Godzilla's reads 0x7d116a. Four further
 * Godzilla phase consumers twinned uniquely (0x1c420, 0x2a7dc4, 0x300d48,
 * 0x3892c0, including the Beatles-style +0xf8 reader) all form 0x874d0e at
 * the same offsets. Increment/decrement commit strb r3,[r4,#0x17] at update
 * +0x418/+0x484 (0x560134 / 0x5601a0) with Godzilla's exact words, which also
 * pins device_count_off. Three installed-ball consumers (twins of Godzilla
 * 0x387528, 0x38762c, 0x2bc504) all resolve 0x7b8604. The device loop
 * 0x55c068 (twin of Godzilla 0x386160) forms the cardinality word 0x6aea30 at
 * the same +0x1c; it holds 3 here (Godzilla's holds 6 for its rows 1-5,
 * Elvira's 9 for 1-8), so rows 1-2: this title's trough and shooter devices.
 * The table is populated at run time, so row names come from the run's diag.
 * No personality bitmap survived the same proof, as on Godzilla.
 * Runtime (headless boot to attract, fresh state, 2026-11-01): start
 * diagnostics VALID with rows TROUGH (6) and AUTO PLUNGER (0), installed 6,
 * reconciled, phase 0x110. */
static const machine_start_diag_profile_t jaws_le_1_02_0_start_diag = {
    .phase_mask_va = 0x874d0eULL,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x7b8604ULL,
    .device_table_va = 0x8121acULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 2,
    .device_update_va = 0x55fd1cULL,
    .device_increment_va = 0x560134ULL,
    .device_decrement_va = 0x5601a0ULL,
    .device_tick_va = 0x55c340ULL,
    .verified = 1,
};

/* Cooperative event queue (2026-11-01). Godzilla LE 1.16.0's committed
 * 0x140-entry functions twin fully into this ELF: link 0x3f2c94 -> 0x562fe8
 * (22/22), advance (procDispatch) 0x3f2aac -> 0x562e00 (68/68) and membership
 * 0x3f3700 -> 0x563a54 (16/16), and its constructor 0x3f2ee4 -> 0x563238; all
 * form 0x8adaf8 where Godzilla's form 0x7d6278. Independently, the Beatles
 * Diamond 1.29.0 link / dispatch / membership functions (control: they land on
 * Elvira's committed 0x42d9dc / 0x42d7f4 / 0x42e468) twin to the same three
 * Jaws functions. The constructor clears head/current/tail (+0x00/+0x04/
 * +0xd0), sets free at +0xd4, steps entries by 0x140 (mov r2,#0x140; add
 * r4,r4,#0x140), and stores prev/next at +0x78/+0x84 of each entry (str r5,
 * [r4,#-0xc8]; str r4,[r4,#-0xbc]) - Godzilla's layout, not Elvira's 0x100.
 * Runtime (same boot): event-queue VALID, 10 linked entries, capacity 64,
 * walk TERMINATED with the tail matching. */
static const machine_event_queue_profile_t jaws_le_1_02_0_event_queue = {
    .queue_state_va = 0x8adaf8ULL,
    .queue_state_size = 0xdc,
    .head_ptr_off = 0x00,
    .current_ptr_off = 0x04,
    .tail_ptr_off = 0xd0,
    .free_ptr_off = 0xd4,
    .entry_size = 0x140,
    .entry_id_off = 0x00,
    .entry_flags_off = 0x02,
    .entry_previous_off = 0x80,
    .entry_next_off = 0x84,
    .entry_ticks_off = 0x88,
    .verified = 1,
};

/* Exact-image static startup witnesses; qualification is recorded in STARTUP_READINESS.md.
 * See STARTUP_READINESS.md. Completion requires witnessed normal return. */
static const machine_startup_profile_t jaws_le_1_02_0_startup = {
    .game_sha256 = "62b5328fe3277af12b90c62e80cc2d63f801e6df54b2fd78fa7d16ea1399af0a",
    .initialization_entry_va = 0x3695a0ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x29f978ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x55d878ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x55dab0ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x5d1620ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x873d5cULL,
    .node_state_va = 0x873e40ULL,
    .boot_complete_va = 0x87c9a0ULL,
    .factory_bitmap_pointer_va = 0x87bc58ULL,
    .bitmap_size = 5,
    .verified = 1,
};

const machine_profile_t jaws_le_1_02_0_profile = {
    .profile_id = "JAWS_LE/1.02.0",
    .startup = &jaws_le_1_02_0_startup,
    .game_id = "JAWS_LE",
    .game_version = "1.02.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "JAWS_LE 1.02.0",
    .game_dir_name = "jaws_le",
    .stern_model_code = "V7",        /* 000000-V7-… boot broadcast; factory-serial caveat */
    .stern_game_number = "500-55V7-01",
    .machine_configuration_code = "V7",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = jaws_le_1_02_0_switches,
    .switch_count = sizeof(jaws_le_1_02_0_switches)/sizeof(jaws_le_1_02_0_switches[0]),
    .motor_position_feedback = jaws_le_1_02_0_motor_positions,
    .motor_position_feedback_count = sizeof(jaws_le_1_02_0_motor_positions) /
                                     sizeof(jaws_le_1_02_0_motor_positions[0]),
    .drivers = jaws_le_1_02_0_drivers,
    .driver_count = sizeof(jaws_le_1_02_0_drivers)/sizeof(jaws_le_1_02_0_drivers[0]),
    .topper_lamp_slot = 12,
    .lamps = jaws_le_1_02_0_lamps,
    .lamp_count = sizeof(jaws_le_1_02_0_lamps)/sizeof(jaws_le_1_02_0_lamps[0]),
    .switch_anchors = &jaws_le_1_02_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &jaws_le_1_02_0_frame_timer,
    .radium_text = &jaws_le_1_02_0_radium_text,
    .nodebus = &jaws_le_1_02_0_nodebus,
    .patches = &jaws_le_1_02_0_patch_profile,
    .eeprom_marker_repairs = jaws_le_1_02_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(jaws_le_1_02_0_eeprom_marker_repairs) /
                                  sizeof(jaws_le_1_02_0_eeprom_marker_repairs[0]),
    .start_diag = &jaws_le_1_02_0_start_diag,
    .event_queue = &jaws_le_1_02_0_event_queue,
    /* 1 (2026-11-01, the marker that stood here resolved): the shark fin's
     * motor-block selector 0 Configure names home 0x66 (9-SW-38, switch 55
     * Shark Position 1) and away 0x60 (9-SW-32, switch 61 Shark Position 7),
     * and its Go targets a switch (89 09 55 00 60 00 ..., target 9-SW-32;
     * KIKI_TRACE_MOTOR, headless boot). Positions 1-7 are the contiguous run
     * 9-SW-38..32, the same descending home..away shape as Batman 66's crane,
     * so no motor_block_positions row is needed. The motor publishes +1 toward
     * away, -1 toward home, 0 stopped on row 276; the host owns switches 55-61
     * (and the fin target 54). */
    .motor_block_switch_targets = 1,
};
