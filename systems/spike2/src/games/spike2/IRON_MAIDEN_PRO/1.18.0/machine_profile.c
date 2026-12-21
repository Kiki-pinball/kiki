#include "games/spike2/IRON_MAIDEN_PRO/1.18.0/machine_profile.h"

/* Pro 1.18.0. Device registry entries 0x5be934/40/64/70 point to
 * drivers, lamps, switches and master records. All 91 switch objects
 * follow class-1 order, including the 16 scanner states before DIP 1.
 * Stern Pro manual 780-50N5-00 sections 3.1-3.5 agree on all 75
 * contacts and 18 drivers. Lamp 161 follows master 57 (8-LP-19).
 * The manual lists 8-LP-39, which has no Pro lamp record.
 *
 * Of 141 class-3 records, 112 drive backbox GI, cabinet and playfield.
 * Group 2 is the QR backlight. Optional topper groups 8 and 9 have
 * 14 records each on slots 12 and 13 and are omitted. No expression
 * or speaker lighting groups. */
static const machine_switch_t iron_maiden_pro_1_18_0_switches[] = {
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
    {"70", "1-SW-2", "Lockdown Button (Optional)", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"83", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"73", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"74", "1-SW-12", "Tournament Start", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"81", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"76", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"78", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"77", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"79", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"80", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"82", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"84", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"52", "8-SW-8", "Mini Loop Rollunder", 8, 8, 46},
    {"53", "8-SW-9", "Right Orbit Enter", 8, 9, 47},
    {"54", "8-SW-10", "Super Jackpot Target", 8, 10, 48},
    {"55", "8-SW-11", "Mini Loop Target", 8, 11, 49},
    {"56", "8-SW-12", "Right Ramp Opto", 8, 12, 50},
    {"23", "8-SW-14", "Up Left Flipper EOS", 8, 14, 51},
    {"24", "8-SW-15", "Up Right Flipper EOS", 8, 15, 52},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 53},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 54},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 55},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 56},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 57},
    {"58", "8-SW-21", "3 Bank Drop Top", 8, 21, 58},
    {"59", "8-SW-22", "3 Bank Drop Mid", 8, 22, 59},
    {"60", "8-SW-23", "3 Bank Drop Bot", 8, 23, 60},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 61, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 62, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "Up R. Flipper Button", 8, 26, 63, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT},
    {"13", "8-SW-27", "Up L. Flipper Button", 8, 27, 64, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_LEFT},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 65},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 66},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 67},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 68},
    {"15", "8-SW-32", "Trough 6", 8, 32, 69},
    {"16", "8-SW-33", "Trough 5", 8, 33, 70},
    {"17", "8-SW-34", "Trough 4", 8, 34, 71},
    {"18", "8-SW-35", "Trough 3", 8, 35, 72},
    {"19", "8-SW-36", "Trough 2", 8, 36, 73},
    {"20", "8-SW-37", "Trough 1", 8, 37, 74},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 75},
    {"39", "9-SW-8", "Captive Target", 9, 8, 76},
    {"44", "9-SW-9", "Bulls Eye", 9, 9, 77},
    {"45", "9-SW-10", "Inner Ring", 9, 10, 78},
    {"46", "9-SW-11", "Outer Ring", 9, 11, 79},
    {"50", "9-SW-12", "Orbit Detect Opto", 9, 12, 80},
    {"29", "9-SW-16", "Pop Target", 9, 16, 81},
    {"28", "9-SW-18", "Clairvoyant Target", 9, 18, 82},
    {"26", "9-SW-19", "Mystery Target", 9, 19, 83},
    {"27", "9-SW-20", "Left Spinner", 9, 20, 84},
    {"35", "9-SW-21", "Left Ramp Opto", 9, 21, 85},
    {"36", "9-SW-22", "Left Orbit Opto", 9, 22, 86},
    {"37", "9-SW-23", "Right Spinner", 9, 23, 87},
    {"31", "9-SW-28", "Left Pop Bumper", 9, 28, 88},
    {"32", "9-SW-29", "Right Pop Bumper", 9, 29, 89},
    {"33", "9-SW-30", "Bottom Pop Bumper", 9, 30, 90},
    {"30", "9-SW-31", "Skillshot Target", 9, 31, 91},
};

static const machine_driver_t iron_maiden_pro_1_18_0_drivers[] = {
    {"1", "8-DR-1",  "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4",  "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5",  "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0",  "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3",  "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2",  "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0",  "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6",  "Up Left Flipper", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7",  "Up Right Flipper", 8, 7, MACHINE_DRIVER_COIL},
    {"10", "8-DR-8",  "3-Bank Drop Reset", 8, 8, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2",  "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3",  "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-0",  "Up Post Right", 9, 0, MACHINE_DRIVER_COIL},
    {"14", "9-DR-5",  "Up Post Left", 9, 5, MACHINE_DRIVER_COIL},
    {"19", "9-DR-4",  "Bottom Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2",  "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3",  "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4",  "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
};

static const machine_lamp_t iron_maiden_pro_1_18_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-20",  "Left Outlane", 8, 20, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-21",  "Left Inlane", 8, 21, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-22",  "Right Inlane", 8, 22, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-23",  "Right Outlane", 8, 23, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-10",  "Shoot Again", 8, 10, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-8",  "Mode 1", 8, 8, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-11",  "Mode 2", 8, 11, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-12",  "Mode 3", 8, 12, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-13",  "Mode 4", 8, 13, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-14",  "Mode 5", 8, 14, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-15",  "2 Minutes to Midnight", 8, 15, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-46",  "Advance Revive", 8, 46, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-44",  "Spinner Left", 8, 44, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-41",  "Spinner Arrow Left-R", 8, 41, MACHINE_LAMP_RGB_R},
    {"27", "8-LP-42",  "Spinner Arrow Left-G", 8, 42, MACHINE_LAMP_RGB_G},
    {"28", "8-LP-43",  "Spinner Arrow Left-B", 8, 43, MACHINE_LAMP_RGB_B},
    {"29", "8-LP-47",  "Orb Arrow", 8, 47, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-40",  "Power Jackpot", 8, 40, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-58",  "Right Pop Bumper", 8, 58, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-59",  "Bottom Pop Bumper", 8, 59, MACHINE_LAMP_FEATURE},
    {"40", "8-LP-60",  "X1", 8, 60, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-32",  "Left Ramp Arrow-R", 8, 32, MACHINE_LAMP_RGB_R},
    {"42", "8-LP-33",  "Left Ramp Arrow-G", 8, 33, MACHINE_LAMP_RGB_G},
    {"43", "8-LP-34",  "Left Ramp Arrow-B", 8, 34, MACHINE_LAMP_RGB_B},
    {"45", "8-LP-54",  "Extra Ball", 8, 54, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-53",  "X2", 8, 53, MACHINE_LAMP_FEATURE},
    {"47", "8-LP-51",  "Skill Shot", 8, 51, MACHINE_LAMP_FEATURE},
    {"48", "8-LP-55",  "Bounty 1", 8, 55, MACHINE_LAMP_FEATURE},
    {"49", "8-LP-52",  "Bounty 2", 8, 52, MACHINE_LAMP_FEATURE},
    {"50", "8-LP-50",  "Bounty 3", 8, 50, MACHINE_LAMP_FEATURE},
    {"51", "8-LP-49",  "Bounty 4", 8, 49, MACHINE_LAMP_FEATURE},
    {"52", "8-LP-48",  "Beast", 8, 48, MACHINE_LAMP_FEATURE},
    {"54", "8-LP-24",  "Power Pops", 8, 24, MACHINE_LAMP_FEATURE},
    {"55", "8-LP-25",  "Power Targets", 8, 25, MACHINE_LAMP_FEATURE},
    {"56", "8-LP-16",  "Power Spinners", 8, 16, MACHINE_LAMP_FEATURE},
    {"57", "8-LP-27",  "Power Orbits", 8, 27, MACHINE_LAMP_FEATURE},
    {"58", "8-LP-26",  "Power Ramps", 8, 26, MACHINE_LAMP_FEATURE},
    {"59", "8-LP-28",  "Cyber Multiball", 8, 28, MACHINE_LAMP_FEATURE},
    {"60", "8-LP-31",  "2X Playfield", 8, 31, MACHINE_LAMP_FEATURE},
    {"61", "8-LP-29",  "3X Playfield", 8, 29, MACHINE_LAMP_FEATURE},
    {"62", "8-LP-18",  "Lock 1", 8, 18, MACHINE_LAMP_FEATURE},
    {"63", "8-LP-17",  "Lock 2", 8, 17, MACHINE_LAMP_FEATURE},
    {"65", "9-LP-48",  "Right Ramp Arrow-R", 9, 48, MACHINE_LAMP_RGB_R},
    {"66", "9-LP-49",  "Right Ramp Arrow-G", 9, 49, MACHINE_LAMP_RGB_G},
    {"67", "9-LP-50",  "Right Ramp Arrow-B", 9, 50, MACHINE_LAMP_RGB_B},
    {"68", "9-LP-51",  "Ramps", 9, 51, MACHINE_LAMP_FEATURE},
    {"69", "9-LP-53",  "Right Orbit Arrow-R", 9, 53, MACHINE_LAMP_RGB_R},
    {"70", "9-LP-54",  "Right Orbit Arrow-G", 9, 54, MACHINE_LAMP_RGB_G},
    {"71", "9-LP-55",  "Right Orbit Arrow-B", 9, 55, MACHINE_LAMP_RGB_B},
    {"72", "9-LP-52",  "Right Orbit", 9, 52, MACHINE_LAMP_FEATURE},
    {"74", "9-LP-12",  "Big Loop Arrow-R", 9, 12, MACHINE_LAMP_RGB_R},
    {"75", "9-LP-13",  "Big Loop Arrow-G", 9, 13, MACHINE_LAMP_RGB_G},
    {"76", "9-LP-14",  "Big Loop Arrow-B", 9, 14, MACHINE_LAMP_RGB_B},
    {"77", "9-LP-15",  "Loop Jackpot-Left", 9, 15, MACHINE_LAMP_FEATURE},
    {"78", "9-LP-34",  "Spinner Arrow Right-R", 9, 34, MACHINE_LAMP_RGB_R},
    {"79", "9-LP-35",  "Spinner Arrow Right-G", 9, 35, MACHINE_LAMP_RGB_G},
    {"80", "9-LP-36",  "Spinner Arrow Right-B", 9, 36, MACHINE_LAMP_RGB_B},
    {"81", "9-LP-38",  "Left Orbit", 9, 38, MACHINE_LAMP_FEATURE},
    {"82", "9-LP-31",  "Spinner Right", 9, 31, MACHINE_LAMP_FEATURE},
    {"83", "9-LP-37",  "(M)UMMY", 9, 37, MACHINE_LAMP_FEATURE},
    {"84", "9-LP-39",  "M(U)MMY", 9, 39, MACHINE_LAMP_FEATURE},
    {"85", "9-LP-30",  "MU(M)MY", 9, 30, MACHINE_LAMP_FEATURE},
    {"86", "9-LP-10",  "MUM(M)Y", 9, 10, MACHINE_LAMP_FEATURE},
    {"87", "9-LP-11",  "MUMM(Y)", 9, 11, MACHINE_LAMP_FEATURE},
    {"88", "9-LP-32",  "Battle", 9, 32, MACHINE_LAMP_FEATURE},
    {"89", "9-LP-45",  "Center Arrow-R", 9, 45, MACHINE_LAMP_RGB_R},
    {"90", "9-LP-46",  "Center Arrow-G", 9, 46, MACHINE_LAMP_RGB_G},
    {"91", "9-LP-47",  "Center Arrow-B", 9, 47, MACHINE_LAMP_RGB_B},
    {"92", "9-LP-43",  "Lock Lit", 9, 43, MACHINE_LAMP_FEATURE},
    {"93", "9-LP-26",  "Mini Loop Arrow-R", 9, 26, MACHINE_LAMP_RGB_R},
    {"94", "9-LP-27",  "Mini Loop Arrow-G", 9, 27, MACHINE_LAMP_RGB_G},
    {"95", "9-LP-28",  "Mini Loop Arrow-B", 9, 28, MACHINE_LAMP_RGB_B},
    {"96", "9-LP-29",  "Loop Jackpot-Right", 9, 29, MACHINE_LAMP_FEATURE},
    {"97", "9-LP-25",  "Top Drop", 9, 25, MACHINE_LAMP_FEATURE},
    {"98", "9-LP-9",  "Mid Drop", 9, 9, MACHINE_LAMP_FEATURE},
    {"99", "9-LP-8",  "Bottom Drop", 9, 8, MACHINE_LAMP_FEATURE},
    {"101", "9-LP-40",  "Super Jackpot", 9, 40, MACHINE_LAMP_FEATURE},
    {"102", "9-LP-41",  "X3", 9, 41, MACHINE_LAMP_FEATURE},
    {"103", "9-LP-42",  "X4", 9, 42, MACHINE_LAMP_FEATURE},
    {"105", "9-LP-18",  "250K", 9, 18, MACHINE_LAMP_FEATURE},
    {"106", "9-LP-19",  "500K", 9, 19, MACHINE_LAMP_FEATURE},
    {"107", "9-LP-20",  "750K", 9, 20, MACHINE_LAMP_FEATURE},
    {"108", "9-LP-21",  "1M", 9, 21, MACHINE_LAMP_FEATURE},
    {"109", "9-LP-22",  "2X Loop", 9, 22, MACHINE_LAMP_FEATURE},
    {"111", "9-LP-23",  "Tomb-BB", 9, 23, MACHINE_LAMP_FEATURE},
    {"112", "9-LP-24",  "Ramps-BB", 9, 24, MACHINE_LAMP_FEATURE},
    {"114", "9-LP-6",  "Bullseye Center Blu", 9, 6, MACHINE_LAMP_FEATURE},
    {"115", "9-LP-7",  "Bullseye Red (X2)", 9, 7, MACHINE_LAMP_FEATURE},
    {"150", "1-LP-1",  "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"151", "8-LP-0",  "Bottom GI-1", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1",  "Bottom GI-2", 8, 1, MACHINE_LAMP_GI},
    {"154", "9-LP-0",  "Top GI-1", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1",  "Top GI-2", 9, 1, MACHINE_LAMP_GI},
    {"156", "9-LP-2",  "Backpanel GI", 9, 2, MACHINE_LAMP_GI},
    {"160", "8-LP-30",  "Left Lightning Flash", 8, 30, MACHINE_LAMP_FLASHER},
    {"161", "8-LP-19",  "Right Lightning Flash", 8, 19, MACHINE_LAMP_FLASHER},
    {"162", "8-LP-45",  "Left Spinner Flash", 8, 45, MACHINE_LAMP_FLASHER},
    {"163", "8-LP-4",  "Right Side Flash", 8, 4, MACHINE_LAMP_FLASHER},
    {"167", "9-LP-17",  "Right Spinner Flash", 9, 17, MACHINE_LAMP_FLASHER},
    {"168", "9-LP-33",  "Lock Flash", 9, 33, MACHINE_LAMP_FLASHER},
    {"169", "9-LP-44",  "Scoop Flash", 9, 44, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-5",  "Right Ramp Flash", 9, 5, MACHINE_LAMP_FLASHER},
    {"172", "9-LP-4",  "Pharaoh Flash", 9, 4, MACHINE_LAMP_FLASHER},
    {"173", "8-LP-57",  "Left Pop Bumper Flash", 8, 57, MACHINE_LAMP_FLASHER},
    {"174", "8-LP-35",  "Clairvoyant Orb Flash", 8, 35, MACHINE_LAMP_FLASHER},
};

/* The reader checks the count then loads byte 0x18 at stride 0x20.
 * Translation uses the same array cell and 0xa0-byte channel rows. */
static const machine_switch_anchors_t iron_maiden_pro_1_18_0_switch_anchors = {
    .switch_array_ptr_va = 0x684570ULL,
    .switch_count_ptr_va = 0x61206cULL,
    .channel_idle_base_va = 0x684594ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x314198ULL,
    .translate_switch_va = 0x314d34ULL,
    .switch_ok_gate_va = 0,
    /* Exact instruction twins: queued-edge strh [r0,#0x16], delivered-state
     * strb [r4,#0x18], and the scheduler consumer. Diagnostic hooks only. */
    .switch_event_enqueue_va = 0x314e40ULL,
    .switch_event_dispatch_va = 0x314a9cULL,
    .switch_event_schedule_va = 0x314a08ULL,
};

/* 0x1a7594..0x1a75b4 installs the sigevent value and callback.
 * The dispatcher reads the same timer cell at 0x11dc68. */
static const machine_frame_timer_profile_t iron_maiden_pro_1_18_0_frame_timer = {
    .callback_va = 0x1a5f90ULL,
    .callback_argument_va = 0x6117e8ULL,
    .proc_dispatch_va = 0x11dc4cULL,
    .verified = 1,
};

/* N6Radium4TextE address point + 0x9c resolves to Render. */
static const machine_radium_text_profile_t iron_maiden_pro_1_18_0_radium_text = {
    .render_va = 0x47f370ULL,
    .vtable_address_point_va = 0x5baf20ULL,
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

/* Group lookup 0x2961a4 uses descriptors 0x5f4770 and registry
 * 0x5f4900. The cabinet is a 520-5319. Both 520-7017 playfield
 * boards declare 96 light channels. Group 2 selects the QR reader. */
static const machine_nodebus_slot_t iron_maiden_pro_1_18_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042d502bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x2c40102bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x2c40102bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* Guest HEX reader 0x4ccc74 returns V0 1 for pin nodes and 3 for QR. */
static const machine_nodebus_slot_version_t iron_maiden_pro_1_18_0_node_versions[] = {
    {1, 1, 33, 0, 1},
    {4, 1, 33, 0, 3},
    {8, 1, 33, 0, 1},
    {9, 1, 33, 0, 1},
};

static const machine_nodebus_lighting_application_t iron_maiden_pro_1_18_0_lighting[] = {
    {1, "88f202fb342f885036a1ff204161db52cccf5f77ec7d820427d9eb780a072117"},
    {8, "126ffef7f5daba0b3f0c41ada04b56e70011953647b14b85609917f2c7d3b4b1"},
    {9, "126ffef7f5daba0b3f0c41ada04b56e70011953647b14b85609917f2c7d3b4b1"},
};

/* 0x4c2ce0 clears 128 bytes. Exchange increments the word at
 * 0x6a8d88 + 0x384 + 4 * (node & 31) at 0x4c2154. The 0xff validator
 * compares and resets it at 0x4c8ab8..0x4c8ad0. Chip lookup 0x4c2f48
 * scans 28 rows. Firmware lookup 0x4189f8 follows links at +0x3c. */
static const machine_nodebus_profile_t iron_maiden_pro_1_18_0_nodebus = {
    .node_record_base_va = 0x67be40ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0cULL,
    .node_send_counter_va = 0x6a910cULL,
    .firmware_list_head_va = 0x68f568ULL,
    .node_status_ok_patch_va = 0x292944ULL,
    .lpc_chip_vtable_va = 0x56d310ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = iron_maiden_pro_1_18_0_nodebus_slots,
    .populated_slot_count = sizeof(iron_maiden_pro_1_18_0_nodebus_slots) /
                            sizeof(iron_maiden_pro_1_18_0_nodebus_slots[0]),
    .slot_versions = iron_maiden_pro_1_18_0_node_versions,
    .slot_version_count = sizeof(iron_maiden_pro_1_18_0_node_versions) /
                          sizeof(iron_maiden_pro_1_18_0_node_versions[0]),
    .runtime_offsets_verified = 0,
    .lighting_applications = iron_maiden_pro_1_18_0_lighting,
    .lighting_application_count = sizeof(iron_maiden_pro_1_18_0_lighting) /
                                  sizeof(iron_maiden_pro_1_18_0_lighting[0]),
};

/* Count word 0x50ee44 includes INVALID, TROUGH and AUTO PLUNGER.
 * Six installed balls. Both count writers store object byte 0x17. */
static const machine_start_diag_profile_t iron_maiden_pro_1_18_0_start_diag = {
    .phase_mask_va = 0x634aa2ULL,
    .installed_balls_va = 0x5bf860ULL,
    .device_table_va = 0x5de078ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 2,
    .device_update_va = 0x221e88ULL,
    .device_increment_va = 0x2222a0ULL,
    .device_decrement_va = 0x22230cULL,
    .device_tick_va = 0x21e4acULL,
    .verified = 1,
};

/* 0x11e084 allocates 0x144000 bytes for 64 descriptors at stride
 * 0x100 with 0x5000 bytes of stack each. Insertion links +0x80/+0x84. */
static const machine_event_queue_profile_t iron_maiden_pro_1_18_0_event_queue = {
    .queue_state_va = 0x610d80ULL,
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

/* The five direct callers of the factory query at 0x2b4b00. */
static const machine_bl_patch_t iron_maiden_pro_1_18_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x409ac8ULL, 0xebfaac0cu},
    {"factory_key_site_2", 0x29acf8ULL, 0xeb006780u},
    {"factory_key_site_3", 0x4324ccULL, 0xebfa098bu},
    {"factory_key_site_4", 0x12e444ULL, 0xeb0619adu},
    {"factory_key_site_5", 0x32abe4ULL, 0xebfe27c5u},
};

/* SD latch +5 read by callers at 0x329b58, 0x32a054 and 0x41b980. */
static const machine_word_patch_t iron_maiden_pro_1_18_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x1f4f68ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x1f595cULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x1f5960ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x1f6028ULL, 0xe3a03001u, 0xe3a03000u},
};

/* The native preload and worker need decoder-local PNG scratch.
 * Both literal loads refer to 0x6a9544. Use zbuf + 0x20 until the
 * length table is built. The notification arms set bits 6 and 7. */
static const machine_word_patch_t iron_maiden_pro_1_18_0_local_ic_word_patches[] = {
    {"image_cache_idle_retention", 0x287424ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x28aed4ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error", 0x28aed8ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker", 0x288118ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf", 0x4de848ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf", 0x4de880ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x2e77dcULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x2e77e8ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t iron_maiden_pro_1_18_0_patch_profile = {
    .factory_config_bl_sites = iron_maiden_pro_1_18_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(iron_maiden_pro_1_18_0_factory_config_bl_sites) /
                                    sizeof(iron_maiden_pro_1_18_0_factory_config_bl_sites[0]),
    .runtime_word_patches = iron_maiden_pro_1_18_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(iron_maiden_pro_1_18_0_runtime_word_patches) /
                                sizeof(iron_maiden_pro_1_18_0_runtime_word_patches[0]),
    .local_ic_word_patches = iron_maiden_pro_1_18_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(iron_maiden_pro_1_18_0_local_ic_word_patches) /
                                 sizeof(iron_maiden_pro_1_18_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Writer 0x271a4c stores language, state 2 and complemented checksum. */
static const machine_eeprom_marker_repair_t iron_maiden_pro_1_18_0_eeprom_marker_repairs[] = {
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

/* Boot 0x32b08c stores the completion byte. 0x32b2d0 calls the
 * event 0x32 producer at 0x223224. The sole root POP restores nine
 * registers to the trampoline installed at 0x3d9434. The node getter
 * checks +0x80/+0x164 and 0x315830 allocates (37 >> 3) + 1 bytes. */
static const machine_startup_profile_t iron_maiden_pro_1_18_0_startup = {
    .game_sha256 = "8774b93e7f7434238dea35fafb789d062f4c638f51ef87298e48d40aa31efa63",
    .initialization_entry_va = 0x32afa8ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x2944d4ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x21f9e4ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x21fc1cULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x3d9310ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .node_flags_va = 0x67bbb8ULL,
    .node_state_va = 0x67bc9cULL,
    .boot_complete_va = 0x686cfcULL,
    .factory_bitmap_pointer_va = 0x685c14ULL,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .bitmap_size = 5,
    .verified = 1,
};

const machine_profile_t iron_maiden_pro_1_18_0_profile = {
    .switches = iron_maiden_pro_1_18_0_switches,
    .switch_count = sizeof(iron_maiden_pro_1_18_0_switches) / sizeof(iron_maiden_pro_1_18_0_switches[0]),
    .drivers = iron_maiden_pro_1_18_0_drivers,
    .driver_count = sizeof(iron_maiden_pro_1_18_0_drivers) / sizeof(iron_maiden_pro_1_18_0_drivers[0]),
    .lamps = iron_maiden_pro_1_18_0_lamps,
    .lamp_count = sizeof(iron_maiden_pro_1_18_0_lamps) / sizeof(iron_maiden_pro_1_18_0_lamps[0]),
    .profile_id = "IRON_MAIDEN_PRO/1.18.0",
    .startup = &iron_maiden_pro_1_18_0_startup,
    .game_id = "IRON_MAIDEN_PRO",
    .game_version = "1.18.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Iron Maiden Pro",
    .game_dir_name = "iron_maiden_pro",
    /* Pro model 500-55N5-01. The guest model pointer at 0x5bf764 names N5. */
    .stern_model_code = "N5",
    .stern_game_number = "500-55N5-01",
    .machine_configuration_code = "N5",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switch_anchors = &iron_maiden_pro_1_18_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &iron_maiden_pro_1_18_0_frame_timer,
    .radium_text = &iron_maiden_pro_1_18_0_radium_text,
    .start_diag = &iron_maiden_pro_1_18_0_start_diag,
    .event_queue = &iron_maiden_pro_1_18_0_event_queue,
    .nodebus = &iron_maiden_pro_1_18_0_nodebus,
    .patches = &iron_maiden_pro_1_18_0_patch_profile,
    .eeprom_marker_repairs = iron_maiden_pro_1_18_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(iron_maiden_pro_1_18_0_eeprom_marker_repairs) /
                                  sizeof(iron_maiden_pro_1_18_0_eeprom_marker_repairs[0]),
};
