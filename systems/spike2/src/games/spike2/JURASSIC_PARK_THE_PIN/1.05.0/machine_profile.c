#include "games/spike2/JURASSIC_PARK_THE_PIN/1.05.0/machine_profile.h"

/* Jurassic Park Home Edition. The model fallback at 0x180704 uses M4
 * from 0x557ba8. The comparison at 0x38a1ec also accepts M8. */
static const machine_switch_anchors_t jurassic_park_the_pin_1_05_0_switch_anchors = {
    .switch_array_ptr_va = 0x594ad8ULL,
    .switch_count_ptr_va = 0x5a0d78ULL,
    .channel_idle_base_va = 0x594afcULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x156d50ULL,
    .translate_switch_va = 0x1578ecULL,
    .switch_ok_gate_va = 0,
    .switch_event_enqueue_va = 0x1579f8ULL,
    .switch_event_dispatch_va = 0x157654ULL,
    .switch_event_schedule_va = 0x1575c0ULL,
};

/* 0x2eaca4 stores the timer argument and callback. The dispatch loop
 * reads the same counter at 0x186348. */
static const machine_frame_timer_profile_t jurassic_park_the_pin_1_05_0_frame_timer = {
    .callback_va = 0x2e96a0ULL,
    .callback_argument_va = 0x5ce170ULL,
    .proc_dispatch_va = 0x186300ULL,
    .verified = 1,
};

/* N6Radium4TextE address point plus 0x9c selects the render entry. */
static const machine_radium_text_profile_t jurassic_park_the_pin_1_05_0_radium_text = {
    .render_va = 0x4367c8ULL,
    .vtable_address_point_va = 0x554410ULL,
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

/* Board table 0x582064 and family table 0x58217c. Group 4 is the CPU,
 * group 2 the QR scanner and group 5 the 520-7017 playfield. The
 * flipper buttons, tilt and Start all use slot 8. There is no slot 1. */
static const machine_nodebus_slot_t jurassic_park_the_pin_1_05_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x2c40102bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* Group 6 selects a 520-6976 pin node at slot 12 with flags 0x0c.
 * Home lamp 201 is Red Flood (x4) on this board. */
static const machine_nodebus_optional_slot_t jurassic_park_the_pin_1_05_0_optional_slots[] = {
    {
        .slot = {12, 0x2c40102bu, NODEBUS_SLOT_ROLE_PINNODE},
        .package_id = "jurassic_park_topper",
        .label = "Jurassic Park Topper",
        .enable_config_key = "nodebus_jurassic_park_topper",
        .enabled_by_default = 0,
        .feature = NODEBUS_OPTIONAL_FEATURE_TOPPER,
        .identity = NODEBUS_OPTIONAL_IDENTITY_NONE,
        .factory = NODEBUS_OPTIONAL_FACTORY_NONE,
        .signing = NODEBUS_OPTIONAL_SIGNING_ZERO,
    },
};

static const machine_nodebus_slot_version_t jurassic_park_the_pin_1_05_0_versions[] = {
    {4, 1, 33, 0, 3},
    {8, 1, 33, 0, 1},
    {12, 1, 33, 0, 1},
};

static const machine_nodebus_lighting_application_t jurassic_park_the_pin_1_05_0_lighting[] = {
    {8, "27e5de6308258f3b9e36804c009764d3a2780d567fae3bf2f01a432a5ed9e07e"},
    {12, "27e5de6308258f3b9e36804c009764d3a2780d567fae3bf2f01a432a5ed9e07e"},
};

/* 0x27c55c skips records with a null descriptor at +0x0c. Firmware
 * lookup 0x2e90e4 follows +0x3c links. Chip lookup 0x47a398 reads
 * 28 rows. Send counters start at sender +0x384. The 128-byte clear
 * at 0x47a138, increment at 0x4795a0 and compare/reset at 0x47ff10
 * all resolve to the same array. */
static const machine_nodebus_profile_t jurassic_park_the_pin_1_05_0_nodebus = {
    .node_record_base_va = 0x5a2020ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0c,
    .node_send_counter_va = 0x62c6dcULL,
    .node_status_ok_patch_va = 0x327058ULL,
    .firmware_list_head_va = 0x5a6510ULL,
    .lpc_chip_vtable_va = 0x50c7ccULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21,
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .slot_versions = jurassic_park_the_pin_1_05_0_versions,
    .slot_version_count = sizeof(jurassic_park_the_pin_1_05_0_versions) / sizeof(jurassic_park_the_pin_1_05_0_versions[0]),
    .lighting_applications = jurassic_park_the_pin_1_05_0_lighting,
    .lighting_application_count = sizeof(jurassic_park_the_pin_1_05_0_lighting) /
                                  sizeof(jurassic_park_the_pin_1_05_0_lighting[0]),
    .populated_slots = jurassic_park_the_pin_1_05_0_nodebus_slots,
    .populated_slot_count = sizeof(jurassic_park_the_pin_1_05_0_nodebus_slots) /
                            sizeof(jurassic_park_the_pin_1_05_0_nodebus_slots[0]),
    .optional_slots = jurassic_park_the_pin_1_05_0_optional_slots,
    .optional_slot_count = sizeof(jurassic_park_the_pin_1_05_0_optional_slots) / sizeof(jurassic_park_the_pin_1_05_0_optional_slots[0]),
    .runtime_offsets_verified = 0,
};

/* All five calls to the EEPROM 0x50:0x40 query at 0x3e1f18. */
static const machine_bl_patch_t jurassic_park_the_pin_1_05_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x1a827cULL, 0xeb08e725u},
    {"factory_key_site_2", 0x223530ULL, 0xeb06fa78u},
    {"factory_key_site_3", 0x286e14ULL, 0xeb056c3fu},
    {"factory_key_site_4", 0x29f8f8ULL, 0xeb050986u},
    {"factory_key_site_5", 0x3db1acULL, 0xeb001b59u},
};

/* The boot poll at 0x2d51e4 reads byte +5 through the latch. */
static const machine_word_patch_t jurassic_park_the_pin_1_05_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x315ff0ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x3169e4ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x3169e8ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x3170b0ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Notification arms 0 and 1 set bits 6 and 7. Both PNG scratch loads
 * resolve to 0x62cb14 and use per-decoder storage for prewarm. */
static const machine_word_patch_t jurassic_park_the_pin_1_05_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x20b21cULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x20b228ULL, 0x03a04080u, 0x03a04000u},
    {"image_cache_idle_retention", 0x30cc08ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x3106b8ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error", 0x3106bcULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker", 0x30d8fcULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf", 0x495ca0ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf", 0x495cd8ULL, 0xe59f1140u, 0xe2851020u},
};

static const machine_patch_profile_t jurassic_park_the_pin_1_05_0_patch_profile = {
    .factory_config_bl_sites = jurassic_park_the_pin_1_05_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(jurassic_park_the_pin_1_05_0_factory_config_bl_sites) /
                                    sizeof(jurassic_park_the_pin_1_05_0_factory_config_bl_sites[0]),
    .runtime_word_patches = jurassic_park_the_pin_1_05_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(jurassic_park_the_pin_1_05_0_runtime_word_patches) /
                                sizeof(jurassic_park_the_pin_1_05_0_runtime_word_patches[0]),
    .local_ic_word_patches = jurassic_park_the_pin_1_05_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(jurassic_park_the_pin_1_05_0_local_ic_word_patches) /
                                 sizeof(jurassic_park_the_pin_1_05_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* 0x2dcf88 writes language, state 2 and the complemented checksum. */
static const machine_eeprom_marker_repair_t jurassic_park_the_pin_1_05_0_eeprom_marker_repairs[] = {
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

/* The directory at 0x55717c gives 56-byte drivers, 24-byte lamps,
 * 40-byte switches and a 48-byte master table. 0x157398 joins all
 * 79 switch objects in master order. The scanner occupies IDs 1-16. */
static const machine_switch_t jurassic_park_the_pin_1_05_0_switches[] = {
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
    {"49", "8-SW-0", "Top Pop Bumper", 8, 0, 34},
    {"46", "8-SW-1", "Smart Missile", 8, 1, 35},
    {"50", "8-SW-2", "Bottom Pop Bumper", 8, 2, 36},
    {"62", "8-SW-3", "Amber Target", 8, 3, 37},
    {"63", "8-SW-4", "Right Orbit", 8, 4, 38},
    {"59", "8-SW-5", "Top Lane Left", 8, 5, 39},
    {"60", "8-SW-6", "Top Lane Center", 8, 6, 40},
    {"61", "8-SW-7", "Top Lane Right", 8, 7, 41},
    {"28", "8-SW-8", "Raptor Pen Target", 8, 8, 42},
    {"29", "8-SW-9", "Raptor Pen 10 Pt Sw-Right", 8, 9, 43},
    {"30", "8-SW-10", "Raptor Pen 10 Pt Sw-Bottom", 8, 10, 44},
    {"55", "8-SW-12", "Right Ramp Opto", 8, 12, 45},
    {"51", "8-SW-13", "Spino Captive", 8, 13, 46},
    {"52", "8-SW-14", "Spino 10 Pt", 8, 14, 47},
    {"53", "8-SW-15", "Right Spinner", 8, 15, 48},
    {"9", "8-SW-16", "Left Flipper EOS", 8, 16, 49},
    {"2", "8-SW-17", "Left Outlane", 8, 17, 50},
    {"3", "8-SW-18", "Left Return Lane", 8, 18, 51},
    {"4", "8-SW-19", "Right Return Lane", 8, 19, 52},
    {"5", "8-SW-20", "Right Outlane", 8, 20, 53},
    {"40", "8-SW-21", "3-Bank Drop Tgt Left", 8, 21, 54},
    {"41", "8-SW-22", "3-Bank Drop Tgt Center", 8, 22, 55},
    {"42", "8-SW-23", "3-Bank Drop Tgt Right", 8, 23, 56},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 57, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"8", "8-SW-25", "Left Flipper Button", 8, 25, 58, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"35", "8-SW-26", "Left Ramp Opto", 8, 26, 59},
    {"36", "8-SW-27", "Catch Ramp Opto", 8, 27, 60},
    {"1", "8-SW-28", "Shooter Lane Opto", 8, 28, 61},
    {"7", "8-SW-29", "Right Slingshot", 8, 29, 62},
    {"6", "8-SW-30", "Left Slingshot", 8, 30, 63},
    {"11", "8-SW-31", "Right Flipper EOS", 8, 31, 64},
    {"37", "8-SW-32", "Left Orbit", 8, 32, 65},
    {"38", "8-SW-33", "Left Spinner", 8, 33, 66},
    {"25", "8-SW-34", "Control Room Target (x2)", 8, 34, 67},
    {"43", "8-SW-35", "T-Rex Left", 8, 35, 68},
    {"44", "8-SW-36", "T-Rex Right", 8, 36, 69},
    {"45", "8-SW-37", "T-Rex Head Opto", 8, 37, 70},
    {"68", "8-SW-38", "Tilt Pendulum", 8, 38, 71, MACHINE_SWITCH_ROLE_TILT},
    {"66", "8-SW-39", "Start Button", 8, 39, 72, MACHINE_SWITCH_ROLE_START},
    {"16", "8-SW-40", "Trough 6", 8, 40, 73},
    {"17", "8-SW-41", "Trough 5", 8, 41, 74},
    {"18", "8-SW-42", "Trough 4", 8, 42, 75},
    {"19", "8-SW-43", "Trough 3", 8, 43, 76},
    {"20", "8-SW-44", "Trough 2", 8, 44, 77},
    {"21", "8-SW-45", "Trough 1", 8, 45, 78},
    {"22", "8-SW-46", "Trough Jam", 8, 46, 79},
};

static const machine_driver_t jurassic_park_the_pin_1_05_0_drivers[] = {
    {"1", "8-DR-1",  "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4",  "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5",  "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0",  "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-7",  "Control Gate", 8, 7, MACHINE_DRIVER_COIL},
    {"7", "8-DR-6",  "T-Rex", 8, 6, MACHINE_DRIVER_COIL},
    {"8", "8-DR-8",  "Top/Bottom Pop Bumper", 8, 8, MACHINE_DRIVER_COIL},
    {"9", "8-DR-3",  "3-Bank Drop Reset", 8, 3, MACHINE_DRIVER_COIL},
    {"10", "8-DR-2",  "Left/Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
};

/* All 83 lamp objects comprise backbox GI, a scanner backlight owned
 * by the QR reader, 54 playfield outputs and 27 topper outputs.
 * No cabinet or speaker expression pixels appear in the master table. */
static const machine_lamp_t jurassic_park_the_pin_1_05_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "8-LP-3",  "Left Outlane", 8, 3, MACHINE_LAMP_FEATURE},
    {"2", "8-LP-4",  "Left Return Lane", 8, 4, MACHINE_LAMP_FEATURE},
    {"3", "8-LP-5",  "Right Return Lane", 8, 5, MACHINE_LAMP_FEATURE},
    {"4", "8-LP-6",  "Right Outlane", 8, 6, MACHINE_LAMP_FEATURE},
    {"5", "8-LP-7",  "Shoot Again", 8, 7, MACHINE_LAMP_FEATURE},
    {"7", "8-LP-53",  "Start", 8, 53, MACHINE_LAMP_FEATURE},
    {"9", "8-LP-20",  "2X", 8, 20, MACHINE_LAMP_FEATURE},
    {"10", "8-LP-21",  "3X", 8, 21, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-22",  "5X", 8, 22, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-23",  "Restore Power", 8, 23, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-8",  "Escape Nublar", 8, 8, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-9",  "Triceritops Mode", 8, 9, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-29",  "Pteranodon Mode", 8, 29, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-28",  "Stegosaurus Mode", 8, 28, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-19",  "Brachiosaurus Mode", 8, 19, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-39",  "Gallimimus Mode", 8, 39, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-30",  "Double Score", 8, 30, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-12",  "Control Room Bottom", 8, 12, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-11",  "Control Room Mid", 8, 11, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-10",  "Control Room Top", 8, 10, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-13",  "Left Orbit Arrow", 8, 13, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-14",  "Left Orbit C", 8, 14, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-15",  "Left Orbit Rescue", 8, 15, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-16",  "Left Ramp Arrow", 8, 16, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-17",  "Left Ramp H", 8, 17, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-18",  "Left Ramp Rescue", 8, 18, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-24",  "Left Loop Arrow", 8, 24, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-25",  "Left Loop A", 8, 25, MACHINE_LAMP_FEATURE},
    {"36", "8-LP-26",  "Left Loop Rescue", 8, 26, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-32",  "Super Jackpot", 8, 32, MACHINE_LAMP_FEATURE},
    {"39", "8-LP-36",  "Smart Missle", 8, 36, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-46",  "Spino Arrow", 8, 46, MACHINE_LAMP_FEATURE},
    {"42", "8-LP-47",  "Extra Ball", 8, 47, MACHINE_LAMP_FEATURE},
    {"44", "8-LP-43",  "Right Ramp Arrow", 8, 43, MACHINE_LAMP_FEATURE},
    {"45", "8-LP-44",  "Right Ramp O", 8, 44, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-45",  "Right Ramp Rescue", 8, 45, MACHINE_LAMP_FEATURE},
    {"48", "8-LP-49",  "Right Orbit Arrow", 8, 49, MACHINE_LAMP_FEATURE},
    {"49", "8-LP-50",  "Right Orbit S", 8, 50, MACHINE_LAMP_FEATURE},
    {"50", "8-LP-51",  "Right Orbit Rescue", 8, 51, MACHINE_LAMP_FEATURE},
    {"53", "8-LP-40",  "DNA Left", 8, 40, MACHINE_LAMP_FEATURE},
    {"54", "8-LP-41",  "DNA Center", 8, 41, MACHINE_LAMP_FEATURE},
    {"55", "8-LP-42",  "DNA Right", 8, 42, MACHINE_LAMP_FEATURE},
    {"85", "8-LP-0",  "Playfield GI-Red", 8, 0, MACHINE_LAMP_GI},
    {"86", "8-LP-1",  "Playfield GI-Wht", 8, 1, MACHINE_LAMP_GI},
    {"87", "8-LP-2",  "Backpanel GI", 8, 2, MACHINE_LAMP_GI},
    {"90", "8-LP-34",  "Top Pop Bumper", 8, 34, MACHINE_LAMP_FEATURE},
    {"91", "8-LP-35",  "Bottom Pop Bumper", 8, 35, MACHINE_LAMP_FEATURE},
    {"92", "8-LP-31",  "Left T-Rex Flash", 8, 31, MACHINE_LAMP_FLASHER},
    {"93", "8-LP-37",  "Right T-Rex Flash", 8, 37, MACHINE_LAMP_FLASHER},
    {"94", "8-LP-38",  "Backpanel Flash", 8, 38, MACHINE_LAMP_FLASHER},
    {"95", "8-LP-27",  "Left Spinner Flash", 8, 27, MACHINE_LAMP_FLASHER},
    {"96", "8-LP-33",  "T-Rex Bolt Flash", 8, 33, MACHINE_LAMP_FLASHER},
    {"97", "8-LP-48",  "Right Spinner Flash", 8, 48, MACHINE_LAMP_FLASHER},
    {"98", "8-LP-52",  "Raptor Pen Bolt Flash", 8, 52, MACHINE_LAMP_FLASHER},
    {"200", "12-LP-0",  "Left Strip", 12, 0, MACHINE_LAMP_FEATURE},
    {"201", "12-LP-1",  "Red Flood (x4)", 12, 1, MACHINE_LAMP_FEATURE},
    {"202", "12-LP-2",  "Right Strip", 12, 2, MACHINE_LAMP_FEATURE},
    {"203", "12-LP-3",  "Torch 1", 12, 3, MACHINE_LAMP_FEATURE},
    {"204", "12-LP-4",  "Torch 2", 12, 4, MACHINE_LAMP_FEATURE},
    {"205", "12-LP-5",  "Torch 3", 12, 5, MACHINE_LAMP_FEATURE},
    {"206", "12-LP-6",  "Torch 4", 12, 6, MACHINE_LAMP_FEATURE},
    {"207", "12-LP-7",  "Back LED 1", 12, 7, MACHINE_LAMP_FEATURE},
    {"208", "12-LP-8",  "Back LED 2", 12, 8, MACHINE_LAMP_FEATURE},
    {"209", "12-LP-9",  "Back LED 3", 12, 9, MACHINE_LAMP_FEATURE},
    {"210", "12-LP-10",  "Back LED 4", 12, 10, MACHINE_LAMP_FEATURE},
    {"211", "12-LP-11",  "Back LED 5", 12, 11, MACHINE_LAMP_FEATURE},
    {"212", "12-LP-12",  "Back LED 6", 12, 12, MACHINE_LAMP_FEATURE},
    {"213", "12-LP-13",  "Back LED 7", 12, 13, MACHINE_LAMP_FEATURE},
    {"214", "12-LP-14",  "Back LED 8", 12, 14, MACHINE_LAMP_FEATURE},
    {"215", "12-LP-16",  "(J)URASSIC PARK", 12, 16, MACHINE_LAMP_FEATURE},
    {"216", "12-LP-17",  "J(U)RASSIC PARK", 12, 17, MACHINE_LAMP_FEATURE},
    {"217", "12-LP-18",  "JU(R)ASSIC PARK", 12, 18, MACHINE_LAMP_FEATURE},
    {"218", "12-LP-19",  "JUR(A)SSIC PARK", 12, 19, MACHINE_LAMP_FEATURE},
    {"219", "12-LP-20",  "JURA(S)SIC PARK", 12, 20, MACHINE_LAMP_FEATURE},
    {"220", "12-LP-21",  "JURAS(S)IC PARK", 12, 21, MACHINE_LAMP_FEATURE},
    {"221", "12-LP-22",  "JURASS(I)C PARK", 12, 22, MACHINE_LAMP_FEATURE},
    {"222", "12-LP-23",  "JURASSI(C) PARK", 12, 23, MACHINE_LAMP_FEATURE},
    {"223", "12-LP-24",  "JURASSIC (P)ARK", 12, 24, MACHINE_LAMP_FEATURE},
    {"224", "12-LP-25",  "JURASSIC P(A)RK", 12, 25, MACHINE_LAMP_FEATURE},
    {"225", "12-LP-26",  "JURASSIC PA(R)K", 12, 26, MACHINE_LAMP_FEATURE},
    {"226", "12-LP-27",  "JURASSIC PAR(K)", 12, 27, MACHINE_LAMP_FEATURE},
};

/* Four installed balls. Count 4 at 0x4bf89c includes INVALID, TROUGH,
 * AUTO PLUNGER and T.Rex Head. Both count stores target byte +0x17. */
static const machine_start_diag_profile_t jurassic_park_the_pin_1_05_0_start_diag = {
    .phase_mask_va = 0x5c53baULL,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x557b8cULL,
    .device_table_va = 0x56d120ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 3,
    .device_update_va = 0x2f4cf4ULL,
    .device_increment_va = 0x2f510cULL,
    .device_decrement_va = 0x2f5178ULL,
    .device_tick_va = 0x2f1318ULL,
    .verified = 1,
};

/* 0x186760 initializes the lists. The worker at 0x186300 reads
 * flags at +2 and ticks at +0x88. The free pointer ends at +0xd8. */
static const machine_event_queue_profile_t jurassic_park_the_pin_1_05_0_event_queue = {
    .queue_state_va = 0x5975d8ULL,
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

/* 0x2874fc calls 0x2f6090 to enqueue event 0x32. The root waits for
 * 0x3290a0 and returns through the trampoline installed at 0x2e7068.
 * 0x152c28 allocates (48 >> 3) + 1 bytes. Flag 2 at name table entry
 * 0x556fec is FG_FACTORY_FREQUENCY_CHECKED. */
static const machine_startup_profile_t jurassic_park_the_pin_1_05_0_startup = {
    .game_sha256 = "dbe09e8e37a221964543813775e17eb5b97cb952fe20893607068be2c754353f",
    .initialization_entry_va = 0x2871d8ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x328be8ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x2f2850ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x2f2a88ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x2e6f48ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x5cd288ULL,
    .node_state_va = 0x5cd36cULL,
    .boot_complete_va = 0x5a493cULL,
    .factory_bitmap_pointer_va = 0x594a44ULL,
    .bitmap_size = 7,
    .verified = 1,
};

const machine_profile_t jurassic_park_the_pin_1_05_0_profile = {
    .profile_id = "JURASSIC_PARK_THE_PIN/1.05.0",
    .startup = &jurassic_park_the_pin_1_05_0_startup,
    .game_id = "JURASSIC_PARK_THE_PIN",
    .game_version = "1.05.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Jurassic Park Home Edition",
    .game_dir_name = "jurassic_park_the_pin",
    .stern_model_code = "M4",
    .stern_game_number = "500-55M4-01",
    .machine_configuration_code = "M4",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = jurassic_park_the_pin_1_05_0_switches,
    .switch_count = sizeof(jurassic_park_the_pin_1_05_0_switches) / sizeof(jurassic_park_the_pin_1_05_0_switches[0]),
    .drivers = jurassic_park_the_pin_1_05_0_drivers,
    .driver_count = sizeof(jurassic_park_the_pin_1_05_0_drivers) / sizeof(jurassic_park_the_pin_1_05_0_drivers[0]),
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .lamps = jurassic_park_the_pin_1_05_0_lamps,
    .lamp_count = sizeof(jurassic_park_the_pin_1_05_0_lamps) / sizeof(jurassic_park_the_pin_1_05_0_lamps[0]),
    .topper_lamp_slot = 12,
    .switch_anchors = &jurassic_park_the_pin_1_05_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &jurassic_park_the_pin_1_05_0_frame_timer,
    .radium_text = &jurassic_park_the_pin_1_05_0_radium_text,
    .nodebus = &jurassic_park_the_pin_1_05_0_nodebus,
    .patches = &jurassic_park_the_pin_1_05_0_patch_profile,
    .eeprom_marker_repairs = jurassic_park_the_pin_1_05_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(jurassic_park_the_pin_1_05_0_eeprom_marker_repairs) /
                                  sizeof(jurassic_park_the_pin_1_05_0_eeprom_marker_repairs[0]),
    .start_diag = &jurassic_park_the_pin_1_05_0_start_diag,
    .event_queue = &jurassic_park_the_pin_1_05_0_event_queue,
    .motor_block_switch_targets = 0,
};
