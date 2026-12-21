#include "games/spike2/STAR_WARS_ELG/1.10.0/machine_profile.h"

/* SPIKE 2 Star Wars Home Edition. The model fallback at 0x9b068
 * loads L8 from 0x5452cc. The validator at 0x136348 also accepts L9. */
static const machine_switch_anchors_t star_wars_elg_1_10_0_switch_anchors = {
    .switch_array_ptr_va = 0x601cc4ULL,
    .switch_count_ptr_va = 0x5930e4ULL,
    .channel_idle_base_va = 0x601ce8ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x36ee8cULL,
    .translate_switch_va = 0x36fa28ULL,
    .switch_ok_gate_va = 0,
    .switch_event_enqueue_va = 0x36fb34ULL,
    .switch_event_dispatch_va = 0x36f790ULL,
    .switch_event_schedule_va = 0x36f6fcULL,
};

/* 0x2e4260 pairs the timer argument and callback. The dispatch loop
 * reads the counter at 0x15b988. */
static const machine_frame_timer_profile_t star_wars_elg_1_10_0_frame_timer = {
    .callback_va = 0x2e2c5cULL,
    .callback_argument_va = 0x5911f8ULL,
    .proc_dispatch_va = 0x15b940ULL,
    .verified = 1,
};

/* N6Radium4TextE address point plus 0x9c selects the render entry. */
static const machine_radium_text_profile_t star_wars_elg_1_10_0_radium_text = {
    .render_va = 0x41de10ULL,
    .vtable_address_point_va = 0x540458ULL,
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

/* Group table 0x571fc8, family table 0x5720e0. Group 4 is the CPU,
 * group 2 the QR scanner and group 5 the 520-7017 Core pin node.
 * Slot 8 handles Start, tilt and both flipper buttons. Its 71 lamp
 * positions require the LPC1313. There is no cabinet pin node on 1. */
static const machine_nodebus_slot_t star_wars_elg_1_10_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x2c40102bu, NODEBUS_SLOT_ROLE_PINNODE},
};

static const machine_nodebus_slot_version_t star_wars_elg_1_10_0_versions[] = {
    {4, 1, 33, 0, 3},
    {8, 1, 33, 0, 1},
};

static const machine_nodebus_lighting_application_t star_wars_elg_1_10_0_lighting[] = {
    {8, "9433bab6f4fb7273b262a96bae5b0256d7b4059690660452e21d2695a4cf5a66"},
};

/* 0x166d84 walks records with a descriptor at +0x0c. Firmware lookup
 * 0x2fab64 follows +0x3c links. The 128-byte counter clear at
 * 0x461780, increment at 0x460be8 and echo check/reset at 0x467558
 * all reference the 32 counters at 0x620024. */
static const machine_nodebus_profile_t star_wars_elg_1_10_0_nodebus = {
    .node_record_base_va = 0x58daa0ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0c,
    .node_send_counter_va = 0x620024ULL,
    .node_status_ok_patch_va = 0xc78dcULL,
    .firmware_list_head_va = 0x5ff998ULL,
    .lpc_chip_vtable_va = 0x4f9b78ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21,
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .slot_versions = star_wars_elg_1_10_0_versions,
    .slot_version_count = sizeof(star_wars_elg_1_10_0_versions) / sizeof(star_wars_elg_1_10_0_versions[0]),
    .lighting_applications = star_wars_elg_1_10_0_lighting,
    .lighting_application_count = sizeof(star_wars_elg_1_10_0_lighting) /
                                  sizeof(star_wars_elg_1_10_0_lighting[0]),
    .populated_slots = star_wars_elg_1_10_0_nodebus_slots,
    .populated_slot_count = sizeof(star_wars_elg_1_10_0_nodebus_slots) /
                            sizeof(star_wars_elg_1_10_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* All five direct calls to the EEPROM 0x50:0x40 query at 0x1df7c8. */
static const machine_bl_patch_t star_wars_elg_1_10_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0xcaef4ULL, 0xeb045233u},
    {"factory_key_site_2", 0x175018ULL, 0xeb01a9eau},
    {"factory_key_site_3", 0x37f734ULL, 0xebf98023u},
    {"factory_key_site_4", 0x3ba85cULL, 0xebf893d9u},
    {"factory_key_site_5", 0x3bc25cULL, 0xebf88d59u},
};

/* The boot poll at 0x337f30 calls the byte +5 accessor. */
static const machine_word_patch_t star_wars_elg_1_10_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x2ff420ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x2ffe14ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x2ffe18ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x3004e0ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Notification bits 6 and 7 are set at 0x1224e4 and 0x1224f0.
 * Both PNG scratch loads reference 0x62045c before prewarm. */
static const machine_word_patch_t star_wars_elg_1_10_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x1224e4ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x1224f0ULL, 0x03a04080u, 0x03a04000u},
    {"image_cache_idle_retention", 0x1d92fcULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x1dcdacULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error", 0x1dcdb0ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker", 0x1d9ff0ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf", 0x47d2e8ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf", 0x47d320ULL, 0xe59f1140u, 0xe2851020u},
};

static const machine_patch_profile_t star_wars_elg_1_10_0_patch_profile = {
    .factory_config_bl_sites = star_wars_elg_1_10_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(star_wars_elg_1_10_0_factory_config_bl_sites) /
                                    sizeof(star_wars_elg_1_10_0_factory_config_bl_sites[0]),
    .runtime_word_patches = star_wars_elg_1_10_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(star_wars_elg_1_10_0_runtime_word_patches) /
                                sizeof(star_wars_elg_1_10_0_runtime_word_patches[0]),
    .local_ic_word_patches = star_wars_elg_1_10_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(star_wars_elg_1_10_0_local_ic_word_patches) /
                                 sizeof(star_wars_elg_1_10_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* 0x35c530 writes the language, state 2 and complemented checksum. */
static const machine_eeprom_marker_repair_t star_wars_elg_1_10_0_eeprom_marker_repairs[] = {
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

/* 0x36f4e8 joins switch objects to the 48-byte master table.
 * Status bits 1-16 belong to the QR scanner. Slot 8 switch 35 is
 * Start (object 61, CN10 pin 5), with 32 ms on each edge.
 * Group 6 at 0x572028 is the optional R2-D2 topper (flags 0x0c,
 * 520-5329 coil4node, slot 12). Its three optos use IDs 70-72
 * and its lights, motor and projector use LP 1-7 and 16-21.
 * The base machine excludes these accessory records. */
static const machine_switch_t star_wars_elg_1_10_0_switches[] = {
    {"C9", "0-SW-8", "Service Select", 0, 8, 17, MACHINE_SWITCH_ROLE_SERVICE_SELECT},
    {"C10", "0-SW-9", "Service Plus", 0, 9, 18, MACHINE_SWITCH_ROLE_SERVICE_PLUS},
    {"C11", "0-SW-10", "Service Minus", 0, 10, 19, MACHINE_SWITCH_ROLE_SERVICE_MINUS},
    {"C12", "0-SW-11", "Service Back", 0, 11, 20, MACHINE_SWITCH_ROLE_SERVICE_BACK},
    {"C17", "0-SW-16", "Headphone Detect", 0, 16, 21},
    {"C18", "0-SW-17", "Headphone Kit Cable Detect", 0, 17, 22},
    {"C19", "0-SW-18", "Volume Encoder 1", 0, 18, 23},
    {"C20", "0-SW-19", "Volume Encoder 2", 0, 19, 24},
    {"C24", "0-SW-23", "Coin Door Power Interlock", 0, 23, 25},
    {"39", "8-SW-0", "Right Pop Bumper", 8, 0, 26},
    {"33", "8-SW-1", "Death Star Target", 8, 1, 27},
    {"38", "8-SW-2", "Bottom Pop Bumper", 8, 2, 28},
    {"31", "8-SW-3", "Left Luke Orbit", 8, 3, 29},
    {"32", "8-SW-4", "Hidden Target", 8, 4, 30},
    {"34", "8-SW-5", "Top Lane Left", 8, 5, 31},
    {"35", "8-SW-6", "Top Lane Center", 8, 6, 32},
    {"36", "8-SW-7", "Top Lane Right", 8, 7, 33},
    {"47", "8-SW-8", "Center Target", 8, 8, 34},
    {"48", "8-SW-9", "R2-D2 Lock 1", 8, 9, 35},
    {"49", "8-SW-10", "Leia Spinner Opto", 8, 10, 36},
    {"50", "8-SW-11", "Leia Orbit", 8, 11, 37},
    {"51", "8-SW-12", "Right Luke Orbit", 8, 12, 38},
    {"52", "8-SW-13", "Right Ramp Target", 8, 13, 39},
    {"53", "8-SW-14", "R2-D2 Lock 2", 8, 14, 40},
    {"37", "8-SW-15", "Left Pop Bumper", 8, 15, 41},
    {"9", "8-SW-16", "Left Flipper EOS", 8, 16, 42},
    {"2", "8-SW-17", "Left Outlane", 8, 17, 43},
    {"3", "8-SW-18", "Left Return Lane", 8, 18, 44},
    {"4", "8-SW-19", "Right Return Lane", 8, 19, 45},
    {"5", "8-SW-20", "Right Outlane", 8, 20, 46},
    {"43", "8-SW-21", "Drop Target Left", 8, 21, 47},
    {"44", "8-SW-22", "Drop Target Center", 8, 22, 48},
    {"45", "8-SW-23", "Drop Target Right", 8, 23, 49},
    {"10", "8-SW-24", "R Flipper Button", 8, 24, 50, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"8", "8-SW-25", "L Flipper Button", 8, 25, 51, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"40", "8-SW-26", "Han Ramp Enter", 8, 26, 52},
    {"41", "8-SW-27", "Han Ramp Exit Opto", 8, 27, 53},
    {"1", "8-SW-28", "Shooter Lane Opto", 8, 28, 54},
    {"7", "8-SW-29", "Right Slingshot", 8, 29, 55},
    {"6", "8-SW-30", "Left Slingshot", 8, 30, 56},
    {"11", "8-SW-31", "Right Flipper EOS", 8, 31, 57},
    {"24", "8-SW-32", "Force Target Bottom", 8, 32, 58},
    {"25", "8-SW-33", "Force Target Top", 8, 33, 59},
    {"26", "8-SW-34", "Yoda Mystery Target", 8, 34, 60},
    {"56", "8-SW-35", "Start Button", 8, 35, 61, MACHINE_SWITCH_ROLE_START},
    {"58", "8-SW-36", "Tilt Pendulum", 8, 36, 62, MACHINE_SWITCH_ROLE_TILT},
    {"16", "8-SW-40", "Trough 6", 8, 40, 63},
    {"17", "8-SW-41", "Trough 5", 8, 41, 64},
    {"18", "8-SW-42", "Trough 4", 8, 42, 65},
    {"19", "8-SW-43", "Trough 3", 8, 43, 66},
    {"20", "8-SW-44", "Trough 2", 8, 44, 67},
    {"21", "8-SW-45", "Trough 1", 8, 45, 68},
    {"22", "8-SW-46", "Trough Jam", 8, 46, 69},
};

static const machine_driver_t star_wars_elg_1_10_0_drivers[] = {
    {"1", "8-DR-1",  "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4",  "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5",  "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0",  "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-7",  "Left/Right Slingshot", 8, 7, MACHINE_DRIVER_COIL},
    {"7", "8-DR-6",  "Left/Right Pop Bumper", 8, 6, MACHINE_DRIVER_COIL},
    {"8", "8-DR-8",  "Bottom Pop Bumper", 8, 8, MACHINE_DRIVER_COIL},
    {"9", "8-DR-3",  "Drop Target Reset", 8, 3, MACHINE_DRIVER_COIL},
    {"10", "8-DR-2",  "Left/Right Control Gates", 8, 2, MACHINE_DRIVER_COIL},
};

/* The 86 lamp objects comprise 71 Core outputs, backbox GI, the QR
 * reader's own backlight and 13 optional R2-D2 outputs. No cabinet
 * or speaker expression pixels appear in the master table. */
static const machine_lamp_t star_wars_elg_1_10_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "8-LP-3",  "Left Outlane", 8, 3, MACHINE_LAMP_FEATURE},
    {"2", "8-LP-4",  "Left Return Lane", 8, 4, MACHINE_LAMP_FEATURE},
    {"3", "8-LP-5",  "Right Return Lane", 8, 5, MACHINE_LAMP_FEATURE},
    {"4", "8-LP-6",  "Right Outlane", 8, 6, MACHINE_LAMP_FEATURE},
    {"5", "8-LP-7",  "Shoot Again", 8, 7, MACHINE_LAMP_FEATURE},
    {"7", "8-LP-70",  "Start Button", 8, 70, MACHINE_LAMP_FEATURE},
    {"10", "8-LP-18",  "Han", 8, 18, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-19",  "Leia", 8, 19, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-20",  "R2-D2", 8, 20, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-21",  "Luke", 8, 21, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-8",  "Bonus 1", 8, 8, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-9",  "Bonus 2", 8, 9, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-10",  "Bonus 3", 8, 10, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-11",  "Bonus 4", 8, 11, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-12",  "Bonus 5", 8, 12, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-13",  "Bonus 10", 8, 13, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-14",  "Bonus 20", 8, 14, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-15",  "Bonus 30", 8, 15, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-16",  "Bonus 40", 8, 16, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-17",  "Bonus ?", 8, 17, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-22",  "2X", 8, 22, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-23",  "3X", 8, 23, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-24",  "Double Scoring", 8, 24, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-25",  "Jedi Multiball", 8, 25, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-62",  "(F)ORCE", 8, 62, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-63",  "F(O)RCE", 8, 63, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-26",  "FO(R)CE", 8, 26, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-27",  "FOR(C)E", 8, 27, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-28",  "FORC(E)", 8, 28, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-61",  "Yoda Mystery", 8, 61, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-29",  "Left Luke 10K", 8, 29, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-30",  "Left Luke 25K", 8, 30, MACHINE_LAMP_FEATURE},
    {"39", "8-LP-31",  "Left Luke Arrow", 8, 31, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-32",  "Left Han 10K", 8, 32, MACHINE_LAMP_FEATURE},
    {"42", "8-LP-33",  "Left Han 25K", 8, 33, MACHINE_LAMP_FEATURE},
    {"43", "8-LP-34",  "Left Han Arrow", 8, 34, MACHINE_LAMP_FEATURE},
    {"45", "8-LP-44",  "Drop Target Left", 8, 44, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-43",  "Drop Target Center", 8, 43, MACHINE_LAMP_FEATURE},
    {"47", "8-LP-42",  "Drop Target Right", 8, 42, MACHINE_LAMP_FEATURE},
    {"50", "8-LP-41",  "R2-D2 Multiball", 8, 41, MACHINE_LAMP_FEATURE},
    {"52", "8-LP-35",  "Top Lane Left", 8, 35, MACHINE_LAMP_FEATURE},
    {"53", "8-LP-36",  "Top Lane Center", 8, 36, MACHINE_LAMP_FEATURE},
    {"54", "8-LP-37",  "Top Lane Right", 8, 37, MACHINE_LAMP_FEATURE},
    {"56", "8-LP-39",  "R2-D2 Arrow", 8, 39, MACHINE_LAMP_FEATURE},
    {"57", "8-LP-38",  "Extra Ball", 8, 38, MACHINE_LAMP_FEATURE},
    {"59", "8-LP-45",  "Leia Spinner 10K", 8, 45, MACHINE_LAMP_FEATURE},
    {"60", "8-LP-46",  "Leia Spinner 25K", 8, 46, MACHINE_LAMP_FEATURE},
    {"61", "8-LP-47",  "Leia Spinner Arrow", 8, 47, MACHINE_LAMP_FEATURE},
    {"63", "8-LP-48",  "Right Ramp Arrow", 8, 48, MACHINE_LAMP_FEATURE},
    {"64", "8-LP-49",  "Tie Fighter Multiball", 8, 49, MACHINE_LAMP_FEATURE},
    {"65", "8-LP-50",  "Tie Fighter Hurry Up", 8, 50, MACHINE_LAMP_FEATURE},
    {"67", "8-LP-55",  "Leia 10K", 8, 55, MACHINE_LAMP_FEATURE},
    {"68", "8-LP-56",  "Leia 25K", 8, 56, MACHINE_LAMP_FEATURE},
    {"69", "8-LP-57",  "Leia Arrow", 8, 57, MACHINE_LAMP_FEATURE},
    {"71", "8-LP-58",  "Right Luke Arrow", 8, 58, MACHINE_LAMP_FEATURE},
    {"72", "8-LP-59",  "Right Luke 25K", 8, 59, MACHINE_LAMP_FEATURE},
    {"73", "8-LP-60",  "Right Luke 10K", 8, 60, MACHINE_LAMP_FEATURE},
    {"77", "8-LP-64",  "Ramp 1", 8, 64, MACHINE_LAMP_FEATURE},
    {"78", "8-LP-65",  "Ramp 2", 8, 65, MACHINE_LAMP_FEATURE},
    {"79", "8-LP-66",  "Ramp 3", 8, 66, MACHINE_LAMP_FEATURE},
    {"80", "8-LP-67",  "Ramp 4", 8, 67, MACHINE_LAMP_FEATURE},
    {"81", "8-LP-68",  "Ramp 5", 8, 68, MACHINE_LAMP_FEATURE},
    {"82", "8-LP-69",  "Ramp 6", 8, 69, MACHINE_LAMP_FEATURE},
    {"83", "8-LP-51",  "Death Star (X2)", 8, 51, MACHINE_LAMP_FEATURE},
    {"85", "8-LP-0",  "Playfield GI 1", 8, 0, MACHINE_LAMP_GI},
    {"86", "8-LP-1",  "Playfield GI 2", 8, 1, MACHINE_LAMP_GI},
    {"87", "8-LP-2",  "Playfield GI 3", 8, 2, MACHINE_LAMP_GI},
    {"94", "8-LP-40",  "Millennium Falcon (Optional)", 8, 40, MACHINE_LAMP_FEATURE},
    {"96", "8-LP-52",  "Backpanel Flash L", 8, 52, MACHINE_LAMP_FLASHER},
    {"97", "8-LP-53",  "Backpanel Flash C", 8, 53, MACHINE_LAMP_FLASHER},
    {"98", "8-LP-54",  "Backpanel Flash R", 8, 54, MACHINE_LAMP_FLASHER},
};

/* Four installed balls at 0x5452b0. The count at 0x4a8990 includes
 * INVALID, TROUGH, AUTO PLUNGER and CAPTIVE BALL. */
static const machine_start_diag_profile_t star_wars_elg_1_10_0_start_diag = {
    .phase_mask_va = 0x58b76aULL,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x5452b0ULL,
    .device_table_va = 0x55c0dcULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 3,
    .device_update_va = 0x106be8ULL,
    .device_increment_va = 0x107000ULL,
    .device_decrement_va = 0x10706cULL,
    .device_tick_va = 0x10320cULL,
    .verified = 1,
};

/* The generic trough rule closes all six positions. With four balls,
 * Trough 5 and 6 are empty at startup. */
static const char *const star_wars_elg_1_10_0_rest_open_switch_ids[] = {
    "16", "17", NULL,
};

/* 0x15bda0 initializes the lists and 0xf0-byte entries. The free
 * pointer at +0xd4 ends at +0xd8. */
static const machine_event_queue_profile_t star_wars_elg_1_10_0_event_queue = {
    .queue_state_va = 0x58d4d8ULL,
    .queue_state_size = 0xd8,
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

/* 0xcb5dc calls 0x107f84 to enqueue event 0x32. The root returns
 * through the trampoline installed at 0x2eee34. 0x28a144 allocates
 * (102 >> 3) + 1 bytes. Entry 2 at 0x54344c names the factory flag. */
static const machine_startup_profile_t star_wars_elg_1_10_0_startup = {
    .game_sha256 = "154c865e69f28897b2f4b2da1b14e8b7461812ead328913fd721e77d204e2c33",
    .initialization_entry_va = 0xcb2b8ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0xc946cULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x104744ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x10497cULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x2eed14ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x58ae28ULL,
    .node_state_va = 0x58af0cULL,
    .boot_complete_va = 0x58b0d0ULL,
    .factory_bitmap_pointer_va = 0x5929d0ULL,
    .bitmap_size = 13,
    .verified = 1,
};

const machine_profile_t star_wars_elg_1_10_0_profile = {
    .profile_id = "STAR_WARS_ELG/1.10.0",
    .startup = &star_wars_elg_1_10_0_startup,
    .game_id = "STAR_WARS_ELG",
    .game_version = "1.10.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Star Wars Home Edition",
    .game_dir_name = "star_wars_elg",
    .stern_model_code = "L8",
    .stern_game_number = "500-55L8-01",
    .machine_configuration_code = "L8",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = star_wars_elg_1_10_0_switches,
    .switch_count = sizeof(star_wars_elg_1_10_0_switches) / sizeof(star_wars_elg_1_10_0_switches[0]),
    .drivers = star_wars_elg_1_10_0_drivers,
    .driver_count = sizeof(star_wars_elg_1_10_0_drivers) / sizeof(star_wars_elg_1_10_0_drivers[0]),
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .lamps = star_wars_elg_1_10_0_lamps,
    .lamp_count = sizeof(star_wars_elg_1_10_0_lamps) / sizeof(star_wars_elg_1_10_0_lamps[0]),
    .rest_open_switch_ids = star_wars_elg_1_10_0_rest_open_switch_ids,
    .switch_anchors = &star_wars_elg_1_10_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &star_wars_elg_1_10_0_frame_timer,
    .radium_text = &star_wars_elg_1_10_0_radium_text,
    .nodebus = &star_wars_elg_1_10_0_nodebus,
    .patches = &star_wars_elg_1_10_0_patch_profile,
    .eeprom_marker_repairs = star_wars_elg_1_10_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(star_wars_elg_1_10_0_eeprom_marker_repairs) /
                                  sizeof(star_wars_elg_1_10_0_eeprom_marker_repairs[0]),
    .start_diag = &star_wars_elg_1_10_0_start_diag,
    .event_queue = &star_wars_elg_1_10_0_event_queue,
    .motor_block_switch_targets = 0,
};
