#include "games/spike2/GUARDIANS_PRO/1.15.0/machine_profile.h"

/* Guardians Pro, Stern 500-55L5-01. The master at 0x5da3a4 contains
 * 284 rows. Class-1 IDs include the first 16 QR status bits. The switch,
 * driver and lamp arrays start at 0x5d94a4, 0x5d8024 and 0x5d84bc.
 * Manual sections 3.2 through 3.5 agree with all 214 listed addresses.
 *
 * Of 168 lamp records, one is the QR backlight and 48 are optional
 * topper outputs (group 8, slot 12, callouts 300..347). Neither belongs
 * to the cabinet lamp array. No cabinet or speaker expression channels.
 * Backbox GI and the three Motor A (Orb) lines are firmware-only rows.
 * Motor B drives the Groot jaw on 8-LP-59..61. */
static const machine_switch_t guardians_pro_1_15_0_switches[] = {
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
    {"80", "1-SW-2", "LOCKDOWN BUTTON", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"97", "1-SW-8", "TICKET NOTCH", 1, 8, 35},
    {"84", "1-SW-11", "START BUTTON", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"85", "1-SW-12", "TOURNAMENT START BUTTON", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"95", "1-SW-14", "TILT PENDULUM", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"90", "1-SW-16", "LEFT COIN", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"92", "1-SW-17", "CENTER COIN", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"91", "1-SW-18", "RIGHT COIN", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"93", "1-SW-19", "FOURTH COIN", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"94", "1-SW-20", "FIFTH COIN", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"96", "1-SW-21", "SIXTH COIN", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"98", "1-SW-22", "SLAM TILT", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"71", "8-SW-8", "RIGHT SCOOP", 8, 8, 46},
    {"49", "8-SW-9", "CENTER DROP TARGET", 8, 9, 47},
    {"50", "8-SW-12", "ORB STANDUP TARGET", 8, 12, 48},
    {"68", "8-SW-14", "H.E. TARGET 4", 8, 14, 49},
    {"69", "8-SW-15", "H.E. TARGET 5", 8, 15, 50},
    {"11", "8-SW-16", "LEFT FLIPPER EOS", 8, 16, 51},
    {"1", "8-SW-17", "LEFT OUTLANE", 8, 17, 52},
    {"2", "8-SW-18", "LEFT RETURN LANE (L)", 8, 18, 53},
    {"5", "8-SW-19", "RIGHT RETURN LANE", 8, 19, 54},
    {"6", "8-SW-20", "RIGHT OUTLANE", 8, 20, 55},
    {"3", "8-SW-21", "LEFT RETURN LANE (R)", 8, 21, 56},
    {"10", "8-SW-24", "RIGHT FLIPPER BUTTON", 8, 24, 57, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "LEFT FLIPPER BUTTON", 8, 25, 58, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"22", "8-SW-28", "SHOOTER LANE", 8, 28, 59},
    {"8", "8-SW-29", "RIGHT SLINGSHOT", 8, 29, 60},
    {"7", "8-SW-30", "LEFT SLINGSHOT", 8, 30, 61},
    {"12", "8-SW-31", "RIGHT FLIPPER EOS", 8, 31, 62},
    {"15", "8-SW-32", "TROUGH 6", 8, 32, 63},
    {"16", "8-SW-33", "TROUGH 5", 8, 33, 64},
    {"17", "8-SW-34", "TROUGH 4", 8, 34, 65},
    {"18", "8-SW-35", "TROUGH 3", 8, 35, 66},
    {"19", "8-SW-36", "TROUGH 2", 8, 36, 67},
    {"20", "8-SW-37", "TROUGH 1", 8, 37, 68},
    {"21", "8-SW-38", "TROUGH JAM", 8, 38, 69},
    {"41", "9-SW-0", "GROOT OPTO", 9, 0, 70},
    {"42", "9-SW-1", "GROOT TROUGH 1", 9, 1, 71},
    {"43", "9-SW-2", "GROOT TROUGH 2", 9, 2, 72},
    {"44", "9-SW-3", "GROOT TROUGH 3", 9, 3, 73},
    {"45", "9-SW-4", "GROOT TROUGH 4", 9, 4, 74},
    {"46", "9-SW-5", "GROOT MOTOR AWAY", 9, 5, 75},
    {"47", "9-SW-6", "GROOT MOTOR HOME", 9, 6, 76},
    {"35", "9-SW-8", "LEFT ORBIT", 9, 8, 77},
    {"55", "9-SW-9", "RIGHT ORBIT", 9, 9, 78},
    {"39", "9-SW-10", "GROOT TARGET-LEFT", 9, 10, 79},
    {"40", "9-SW-11", "GROOT TARGET-RIGHT", 9, 11, 80},
    {"37", "9-SW-12", "LEFT RAMP EXIT", 9, 12, 81},
    {"56", "9-SW-13", "RIGHT RAMP EXIT", 9, 13, 82},
    {"63", "9-SW-16", "TOP LANE-RIGHT", 9, 16, 83},
    {"65", "9-SW-17", "H.E. TARGET 1", 9, 17, 84},
    {"66", "9-SW-18", "H.E. TARGET 2", 9, 18, 85},
    {"67", "9-SW-19", "H.E. TARGET 3", 9, 19, 86},
    {"30", "9-SW-20", "GUARDIANS TARGET-TOP", 9, 20, 87},
    {"31", "9-SW-21", "GUARDIANS TARGET-BOTTOM", 9, 21, 88},
    {"36", "9-SW-23", "KICKBACK OPTO", 9, 23, 89},
    {"28", "9-SW-26", "LEFT LANE", 9, 26, 90},
    {"29", "9-SW-27", "LEFT LANE TARGET", 9, 27, 91},
    {"58", "9-SW-28", "LEFT POP BUMPER", 9, 28, 92},
    {"59", "9-SW-29", "RIGHT POP BUMPER", 9, 29, 93},
    {"60", "9-SW-30", "BOTTOM POP BUMPER", 9, 30, 94},
    {"62", "9-SW-31", "TOP LANE-LEFT", 9, 31, 95},
};

static const machine_driver_t guardians_pro_1_15_0_drivers[] = {
    {"7", "1-DR-0", "SHAKER MOTOR", 1, 0, MACHINE_DRIVER_MOTOR},
    {"33", "1-DR-2", "COIN METER", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "TICKET METER", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "TICKET DISPENSER", 1, 4, MACHINE_DRIVER_DIGITAL},
    {"4", "8-DR-0", "RIGHT FLIPPER", 8, 0, MACHINE_DRIVER_COIL},
    {"1", "8-DR-1", "TROUGH", 8, 1, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "RIGHT SLINGSHOT", 8, 2, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "LEFT SLINGSHOT", 8, 3, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "AUTO PLUNGER", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "LEFT FLIPPER", 8, 5, MACHINE_DRIVER_COIL},
    {"11", "8-DR-6", "CENTER DROP TARGET-UP", 8, 6, MACHINE_DRIVER_COIL},
    {"10", "8-DR-7", "CENTER DROP TARGET-DOWN", 8, 7, MACHINE_DRIVER_COIL},
    {"9", "8-DR-8", "RIGHT SCOOP", 8, 8, MACHINE_DRIVER_COIL},
    {"17", "9-DR-0", "ORBIT CONTROL GATES-L/R", 9, 0, MACHINE_DRIVER_COIL},
    {"20", "9-DR-1", "GROOT-TROUGH EJECT", 9, 1, MACHINE_DRIVER_COIL},
    {"13", "9-DR-2", "LEFT POP BUMPER", 9, 2, MACHINE_DRIVER_COIL},
    {"14", "9-DR-3", "RIGHT POP BUMPER", 9, 3, MACHINE_DRIVER_COIL},
    {"15", "9-DR-4", "BOTTOM POP BUMPER", 9, 4, MACHINE_DRIVER_COIL},
    {"21", "9-DR-6", "TOP MAGNET", 9, 6, MACHINE_DRIVER_MAGNET},
    {"24", "9-DR-8", "KICKBACK", 9, 8, MACHINE_DRIVER_COIL},
};

static const machine_lamp_t guardians_pro_1_15_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "COIN ENABLE", 1, 0, MACHINE_LAMP_DIGITAL},
    {"150", "1-LP-1", "COIN DOOR GI", 1, 1, MACHINE_LAMP_GI},
    {"2", "1-LP-2", "START BUTTON", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "TOURNAMENT START", 1, 3, MACHINE_LAMP_FEATURE},
    {"5", "1-LP-4", "LOCKDOWN BUTTON-GRN", 1, 4, MACHINE_LAMP_RGB_G},
    {"4", "1-LP-5", "LOCKDOWN BUTTON-RED", 1, 5, MACHINE_LAMP_RGB_R},
    {"6", "1-LP-7", "LOCKDOWN BUTTON-BLU", 1, 7, MACHINE_LAMP_RGB_B},
    {"152", "8-LP-1", "BOTTOM GI 1", 8, 1, MACHINE_LAMP_GI},
    {"153", "8-LP-2", "BOTTOM GI 2", 8, 2, MACHINE_LAMP_GI},
    {"164", "8-LP-3", "LEFT RAMP BOTTOM", 8, 3, MACHINE_LAMP_FEATURE},
    {"166", "8-LP-4", "RIGHT RAMP BOTTOM", 8, 4, MACHINE_LAMP_FEATURE},
    {"162", "8-LP-5", "YONDU", 8, 5, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-9", "ORB MULTIBALL-BOTTOM", 8, 9, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-10", "SAVE XANDAR", 8, 10, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-11", "SHOOT AGAIN (X2)", 8, 11, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-13", "GROOT MULTIBALL-BOTTOM", 8, 13, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-15", "QUILLS QUEST", 8, 15, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-16", "YAKA ARROW", 8, 16, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-17", "KNOWHERE", 8, 17, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-18", "ESCAPE KYLN", 8, 18, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-19", "SIBLING RIVALRY", 8, 19, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-20", "ANTIQUITIES SHOP", 8, 20, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-21", "POD CHASE", 8, 21, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-22", "IMMOLATION INITIATIVE", 8, 22, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-23", "SANCTUARY", 8, 23, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-24", "RIGHT RETURN LANE", 8, 24, MACHINE_LAMP_FEATURE},
    {"105", "8-LP-25", "RIGHT SCOOP ARROW-RED", 8, 25, MACHINE_LAMP_RGB_R},
    {"106", "8-LP-26", "RIGHT SCOOP ARROW-GRN", 8, 26, MACHINE_LAMP_RGB_G},
    {"107", "8-LP-27", "RIGHT SCOOP ARROW-BLU", 8, 27, MACHINE_LAMP_RGB_B},
    {"121", "8-LP-28", "HADRON ENFORCER 5", 8, 28, MACHINE_LAMP_FEATURE},
    {"109", "8-LP-29", "RIGHT SCOOP RECTANGLE", 8, 29, MACHINE_LAMP_FEATURE},
    {"108", "8-LP-30", "RIGHT SCOOP X", 8, 30, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-31", "RIGHT OUTLANE", 8, 31, MACHINE_LAMP_FEATURE},
    {"102", "8-LP-32", "RIGHT ORBIT X", 8, 32, MACHINE_LAMP_FEATURE},
    {"112", "8-LP-33", "BILLBOARD 1", 8, 33, MACHINE_LAMP_FEATURE},
    {"113", "8-LP-34", "BILLBOARD 2", 8, 34, MACHINE_LAMP_FEATURE},
    {"114", "8-LP-35", "BILLBOARD 3", 8, 35, MACHINE_LAMP_FEATURE},
    {"115", "8-LP-36", "BILLBOARD 4", 8, 36, MACHINE_LAMP_FEATURE},
    {"99", "8-LP-37", "RIGHT ORBIT ARROW-RED", 8, 37, MACHINE_LAMP_RGB_R},
    {"100", "8-LP-38", "RIGHT ORBIT ARROW-GRN", 8, 38, MACHINE_LAMP_RGB_G},
    {"101", "8-LP-39", "RIGHT ORBIT ARROW-BLU", 8, 39, MACHINE_LAMP_RGB_B},
    {"103", "8-LP-40", "RIGHT ORBIT RECTANGLE", 8, 40, MACHINE_LAMP_FEATURE},
    {"120", "8-LP-41", "HADRON ENFORCER 4", 8, 41, MACHINE_LAMP_FEATURE},
    {"93", "8-LP-42", "RIGHT RAMP ARROW-RED", 8, 42, MACHINE_LAMP_RGB_R},
    {"94", "8-LP-43", "RIGHT RAMP ARROW-GRN", 8, 43, MACHINE_LAMP_RGB_G},
    {"95", "8-LP-44", "RIGHT RAMP ARROW-BLU", 8, 44, MACHINE_LAMP_RGB_B},
    {"86", "8-LP-45", "ORB ARROW-RED", 8, 45, MACHINE_LAMP_RGB_R},
    {"87", "8-LP-46", "ORB ARROW-GRN", 8, 46, MACHINE_LAMP_RGB_G},
    {"88", "8-LP-47", "ORB ARROW-BLU", 8, 47, MACHINE_LAMP_RGB_B},
    {"91", "8-LP-48", "ORB MULTIBALL", 8, 48, MACHINE_LAMP_FEATURE},
    {"90", "8-LP-49", "ORB RECTANGLE", 8, 49, MACHINE_LAMP_FEATURE},
    {"97", "8-LP-50", "RIGHT RAMP RECTANGLE", 8, 50, MACHINE_LAMP_FEATURE},
    {"89", "8-LP-51", "ORB X", 8, 51, MACHINE_LAMP_FEATURE},
    {"96", "8-LP-52", "RIGHT RAMP X", 8, 52, MACHINE_LAMP_FEATURE},
    {"132", "8-LP-53", "ORB-RED", 8, 53, MACHINE_LAMP_RGB_R},
    {"133", "8-LP-54", "ORB-GRN", 8, 54, MACHINE_LAMP_RGB_G},
    {"134", "8-LP-55", "ORB-BLU", 8, 55, MACHINE_LAMP_RGB_B},
    {"1", "8-LP-56", "MOTOR A ENABLE-ORB", 8, 56, MACHINE_LAMP_MOTOR},
    {"2", "8-LP-57", "MOTOR A CONTROL 1A-ORB", 8, 57, MACHINE_LAMP_MOTOR},
    {"3", "8-LP-58", "MOTOR A CONTROL 2A-ORB", 8, 58, MACHINE_LAMP_MOTOR},
    {"5", "8-LP-59", "MOTOR B ENABLE-GROOT JAW", 8, 59, MACHINE_LAMP_MOTOR},
    {"6", "8-LP-60", "MOTOR B CONTROL 1A-GROOT JAW", 8, 60, MACHINE_LAMP_MOTOR},
    {"7", "8-LP-61", "MOTOR B CONTROL 2A-GROOT JAW", 8, 61, MACHINE_LAMP_MOTOR},
    {"154", "9-LP-0", "BACKPANEL GI", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1", "TOP GI 1", 9, 1, MACHINE_LAMP_GI},
    {"156", "9-LP-2", "TOP GI 2", 9, 2, MACHINE_LAMP_GI},
    {"163", "9-LP-3", "LEFT RAMP TOP", 9, 3, MACHINE_LAMP_FEATURE},
    {"165", "9-LP-4", "RIGHT RAMP TOP", 9, 4, MACHINE_LAMP_FEATURE},
    {"167", "9-LP-5", "POP BUMPER", 9, 5, MACHINE_LAMP_FEATURE},
    {"169", "9-LP-6", "DROP TARGET", 9, 6, MACHINE_LAMP_FEATURE},
    {"70", "9-LP-8", "GROOT TARGET-RIGHT", 9, 8, MACHINE_LAMP_FEATURE},
    {"125", "9-LP-9", "LEFT POP BUMPER", 9, 9, MACHINE_LAMP_FEATURE},
    {"126", "9-LP-10", "RIGHT POP BUMPER", 9, 10, MACHINE_LAMP_FEATURE},
    {"127", "9-LP-11", "BOTTOM POP BUMPER", 9, 11, MACHINE_LAMP_FEATURE},
    {"129", "9-LP-12", "TOP LANE-LEFT", 9, 12, MACHINE_LAMP_FEATURE},
    {"130", "9-LP-13", "TOP LANE-RIGHT", 9, 13, MACHINE_LAMP_FEATURE},
    {"71", "9-LP-16", "GROOT MULTIBALL", 9, 16, MACHINE_LAMP_FEATURE},
    {"72", "9-LP-17", "GROOT ARROW-RED", 9, 17, MACHINE_LAMP_RGB_R},
    {"73", "9-LP-18", "GROOT ARROW-GRN", 9, 18, MACHINE_LAMP_RGB_G},
    {"74", "9-LP-19", "GROOT ARROW-BLU", 9, 19, MACHINE_LAMP_RGB_B},
    {"69", "9-LP-20", "GROOT TARGET-LEFT", 9, 20, MACHINE_LAMP_FEATURE},
    {"63", "9-LP-21", "LEFT RAMP ARROW-RED", 9, 21, MACHINE_LAMP_RGB_R},
    {"64", "9-LP-22", "LEFT RAMP ARROW-GRN", 9, 22, MACHINE_LAMP_RGB_G},
    {"65", "9-LP-23", "LEFT RAMP ARROW-BLU", 9, 23, MACHINE_LAMP_RGB_B},
    {"66", "9-LP-24", "LEFT RAMP X", 9, 24, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-25", "LEFT RAMP RECTANGLE", 9, 25, MACHINE_LAMP_FEATURE},
    {"81", "9-LP-26", "LOCK 1", 9, 26, MACHINE_LAMP_FEATURE},
    {"82", "9-LP-27", "LOCK 2", 9, 27, MACHINE_LAMP_FEATURE},
    {"83", "9-LP-28", "LOCK 3", 9, 28, MACHINE_LAMP_FEATURE},
    {"84", "9-LP-29", "LOCK 4", 9, 29, MACHINE_LAMP_FEATURE},
    {"76", "9-LP-30", "GROOT RECTANGLE", 9, 30, MACHINE_LAMP_FEATURE},
    {"75", "9-LP-31", "GROOT X", 9, 31, MACHINE_LAMP_FEATURE},
    {"54", "9-LP-32", "LEFT ORBIT RECTANGLE", 9, 32, MACHINE_LAMP_FEATURE},
    {"50", "9-LP-33", "LEFT ORBIT ARROW-RED", 9, 33, MACHINE_LAMP_RGB_R},
    {"51", "9-LP-34", "LEFT ORBIT ARROW-GRN", 9, 34, MACHINE_LAMP_RGB_G},
    {"52", "9-LP-35", "LEFT ORBIT ARROW-BLU", 9, 35, MACHINE_LAMP_RGB_B},
    {"53", "9-LP-36", "LEFT ORBIT X", 9, 36, MACHINE_LAMP_FEATURE},
    {"41", "9-LP-37", "GUARDIANS-LEFT", 9, 37, MACHINE_LAMP_FEATURE},
    {"42", "9-LP-38", "GUARDIANS-CENTER", 9, 38, MACHINE_LAMP_FEATURE},
    {"43", "9-LP-39", "GUARDIANS-RIGHT", 9, 39, MACHINE_LAMP_FEATURE},
    {"60", "9-LP-40", "ROCKET RECTANGLE", 9, 40, MACHINE_LAMP_FEATURE},
    {"119", "9-LP-41", "HADRON ENFORCER 3", 9, 41, MACHINE_LAMP_FEATURE},
    {"59", "9-LP-42", "ROCKET X", 9, 42, MACHINE_LAMP_FEATURE},
    {"56", "9-LP-43", "ROCKET ARROW-RED", 9, 43, MACHINE_LAMP_RGB_R},
    {"57", "9-LP-44", "ROCKET ARROW-GRN", 9, 44, MACHINE_LAMP_RGB_G},
    {"58", "9-LP-45", "ROCKET ARROW-BLU", 9, 45, MACHINE_LAMP_RGB_B},
    {"118", "9-LP-46", "HADRON ENFORCER 2", 9, 46, MACHINE_LAMP_FEATURE},
    {"61", "9-LP-47", "ROCKET RAMPAGE", 9, 47, MACHINE_LAMP_FEATURE},
    {"11", "9-LP-51", "LEFT OUTLANE", 9, 51, MACHINE_LAMP_FEATURE},
    {"12", "9-LP-52", "LEFT RETURN LANE-LEFT", 9, 52, MACHINE_LAMP_FEATURE},
    {"13", "9-LP-53", "LEFT RETURN LANE-RIGHT", 9, 53, MACHINE_LAMP_FEATURE},
    {"168", "9-LP-54", "MAGNET", 9, 54, MACHINE_LAMP_FEATURE},
    {"117", "9-LP-55", "HADRON ENFORCER 1", 9, 55, MACHINE_LAMP_FEATURE},
    {"39", "9-LP-56", "LEFT LANE RECTANGLE", 9, 56, MACHINE_LAMP_FEATURE},
    {"35", "9-LP-57", "LEFT LANE ARROW-RED", 9, 57, MACHINE_LAMP_RGB_R},
    {"36", "9-LP-58", "LEFT LANE ARROW-GRN", 9, 58, MACHINE_LAMP_RGB_G},
    {"37", "9-LP-59", "LEFT LANE ARROW-BLU", 9, 59, MACHINE_LAMP_RGB_B},
    {"38", "9-LP-63", "LEFT LANE X", 9, 63, MACHINE_LAMP_FEATURE},
};

/* The six balls rest in the main trough. The four Groot lock optos
 * are empty and C24 is the closed cabinet power interlock. */
static const char *const guardians_pro_1_15_0_rest_open_switch_ids[] = {
    "42", "43", "44", "45", NULL};
static const char *const guardians_pro_1_15_0_rest_closed_switch_ids[] = {"C24", NULL};

static const machine_switch_anchors_t guardians_pro_1_15_0_switch_anchors = {
    .switch_array_ptr_va = 0x62c1dcULL,
    .switch_count_ptr_va = 0x62f988ULL,
    .channel_idle_base_va = 0x62c200ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x33ec08ULL,
    .translate_switch_va = 0x33f7a4ULL,
    .switch_event_enqueue_va = 0x33f8b0ULL,
    .switch_event_dispatch_va = 0x33f50cULL,
    .switch_event_schedule_va = 0x33f478ULL,
};

/* Timer registration at 0x17f4a8, dispatch consumes the same tick cell. */
static const machine_frame_timer_profile_t guardians_pro_1_15_0_frame_timer = {
    .callback_va = 0x17dea0ULL,
    .callback_argument_va = 0x61cff8ULL,
    .proc_dispatch_va = 0x2f8f04ULL,
    .verified = 1,
};

/* Radium::Text slot 39. The constructor at 0x450edc sets +0xb2 and +0xc0. */
static const machine_radium_text_profile_t guardians_pro_1_15_0_radium_text = {
    .render_va = 0x4516d0ULL,
    .vtable_address_point_va = 0x59f478ULL,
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

/* Group lookup 0x2db4f4 indexes the descriptors at 0x5d7784.
 * Groups 4..7 resolve to CPU, cabinet and two playfield nodes.
 * Group 2 supplies the QR scanner. The two 64-channel playfield
 * banks and cabinet use the LPC1112/101 application. */
static const machine_nodebus_slot_t guardians_pro_1_15_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* HEX reader 0x49efd4 and transform 0x49e7e8 distinguish QR type 3. */
static const machine_nodebus_slot_version_t guardians_pro_1_15_0_versions[] = {
    {1, 1, 33, 0, 1},
    {4, 1, 33, 0, 3},
    {8, 1, 33, 0, 1},
    {9, 1, 33, 0, 1},
};

static const machine_nodebus_lighting_application_t guardians_pro_1_15_0_lighting[] = {
    {1, "bb4445afb9c06ba973f5c866d8b52cd9b8b342ff0ba359aec1379e0d6c29ba14"},
    {8, "bb4445afb9c06ba973f5c866d8b52cd9b8b342ff0ba359aec1379e0d6c29ba14"},
    {9, "bb4445afb9c06ba973f5c866d8b52cd9b8b342ff0ba359aec1379e0d6c29ba14"},
};

/* Slot walk 0x2db8d0, firmware list 0x3257e4, chip lookup 0x495294.
 * The 128-byte clear at 0x495040, increment at 0x4944b4 and status
 * comparison/reset at 0x49ae18..0x49ae30 use 0x68adf8 + 0x384. */
static const machine_nodebus_profile_t guardians_pro_1_15_0_nodebus = {
    .node_record_base_va = 0x626e08ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0cULL,
    .node_send_counter_va = 0x68b17cULL,
    .node_status_ok_patch_va = 0x1ad9a4ULL,
    .firmware_list_head_va = 0x62b9e0ULL,
    .lpc_chip_vtable_va = 0x554fecULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21,
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = guardians_pro_1_15_0_nodebus_slots,
    .populated_slot_count = sizeof(guardians_pro_1_15_0_nodebus_slots) /
                            sizeof(guardians_pro_1_15_0_nodebus_slots[0]),
    .slot_versions = guardians_pro_1_15_0_versions,
    .slot_version_count = sizeof(guardians_pro_1_15_0_versions) /
                          sizeof(guardians_pro_1_15_0_versions[0]),
    .lighting_applications = guardians_pro_1_15_0_lighting,
    .lighting_application_count = sizeof(guardians_pro_1_15_0_lighting) /
                                  sizeof(guardians_pro_1_15_0_lighting[0]),
    .runtime_offsets_verified = 0,
};

/* All direct calls to the factory configuration query at 0x382058. */
static const machine_bl_patch_t guardians_pro_1_15_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x15094cULL, 0xeb08c5c1u},
    {"factory_key_site_2", 0x16af40ULL, 0xeb085c44u},
    {"factory_key_site_3", 0x1ec724ULL, 0xeb06564bu},
    {"factory_key_site_4", 0x223268ULL, 0xeb057b7au},
    {"factory_key_site_5", 0x40675cULL, 0xebfdee3du},
};

/* SD latch +5, repair sequence and setter store at 0x1d1718. */
static const machine_word_patch_t guardians_pro_1_15_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x1d0650ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x1d1044ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x1d1048ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x1d1710ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Keep prewarm paired with both PNG scratch loads. In 0x4b0b14,
 * r5 holds the zbuf. Its +0x20 table is rebuilt after code lengths.
 * The local notification arms select bits 0x40 and 0x80. */
static const machine_word_patch_t guardians_pro_1_15_0_local_ic_word_patches[] = {
    {"image_cache_idle_retention", 0x21ca20ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x2204d0ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error", 0x2204d4ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker", 0x21d714ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf", 0x4b0ba8ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf", 0x4b0be0ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x2d9e18ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x2d9e24ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t guardians_pro_1_15_0_patch_profile = {
    .factory_config_bl_sites = guardians_pro_1_15_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(guardians_pro_1_15_0_factory_config_bl_sites) /
                                    sizeof(guardians_pro_1_15_0_factory_config_bl_sites[0]),
    .runtime_word_patches = guardians_pro_1_15_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(guardians_pro_1_15_0_runtime_word_patches) /
                                sizeof(guardians_pro_1_15_0_runtime_word_patches[0]),
    .local_ic_word_patches = guardians_pro_1_15_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(guardians_pro_1_15_0_local_ic_word_patches) /
                                 sizeof(guardians_pro_1_15_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Completion writer 0x3a3340 stores state 2 with a complemented checksum. */
static const machine_eeprom_marker_repair_t guardians_pro_1_15_0_eeprom_marker_repairs[] = {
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

/* Event 0x32 at 0x21803c enters the root via 0x2fa9dc. The sole
 * return pops nine registers. 0x204c68 allocates (96 >> 3) + 1 bytes. */
static const machine_startup_profile_t guardians_pro_1_15_0_startup = {
    .game_sha256 = "bb060e1bb26f3e518492489c605e3ab50235bbd193cf7479c5e77dc6b61f606e",
    .initialization_entry_va = 0x150d10ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x1af534ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x214800ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x214a38ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x2fa9e4ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .node_flags_va = 0x61c41cULL,
    .node_state_va = 0x61c500ULL,
    .boot_complete_va = 0x5f38d4ULL,
    .factory_bitmap_pointer_va = 0x624de0ULL,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .bitmap_size = 13,
    .verified = 1,
};

/* Queue allocation 0x2f9364, insert 0x2f91bc, enqueue 0x2f9438. */
static const machine_event_queue_profile_t guardians_pro_1_15_0_event_queue = {
    .queue_state_va = 0x62ae70ULL,
    .queue_state_size = 0xd8,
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
    .verified = 1,
};

/* Six balls, four devices after INVALID. 0x216cd8 indexes the table
 * and 0x216d48 conditionally increments byte +0x17. Count rescans
 * replace the byte directly. There is no separate decrement hook. */
static const char *const guardians_pro_1_15_0_device_names[] = {
    "TROUGH", "AUTO PLUNGER", "RIGHT SCOOP", "GROOT LOCKUP",
};

static const machine_start_diag_profile_t guardians_pro_1_15_0_start_diag = {
    .phase_mask_va = 0x62f11eULL,
    .installed_balls_va = 0x5a3528ULL,
    .device_table_va = 0x5bfa1cULL,
    .device_stride = 0x28,
    .device_obj_off = 0,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 4,
    .device_names = guardians_pro_1_15_0_device_names,
    .device_name_count = sizeof(guardians_pro_1_15_0_device_names) /
                         sizeof(guardians_pro_1_15_0_device_names[0]),
    .device_update_va = 0x216cd8ULL,
    .device_tick_va = 0x21331cULL,
    .verified = 1,
};

const machine_profile_t guardians_pro_1_15_0_profile = {
    .profile_id = "GUARDIANS_PRO/1.15.0",
    .game_id = "GUARDIANS_PRO",
    .game_version = "1.15.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Guardians of the Galaxy Pro",
    .game_dir_name = "guardians",
    .stern_model_code = "L5",
    .stern_game_number = "500-55L5-01",
    .machine_configuration_code = "L5",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = guardians_pro_1_15_0_switches,
    .switch_count = sizeof(guardians_pro_1_15_0_switches) /
                    sizeof(guardians_pro_1_15_0_switches[0]),
    .rest_closed_switch_ids = guardians_pro_1_15_0_rest_closed_switch_ids,
    .rest_open_switch_ids = guardians_pro_1_15_0_rest_open_switch_ids,
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = guardians_pro_1_15_0_drivers,
    .driver_count = sizeof(guardians_pro_1_15_0_drivers) /
                    sizeof(guardians_pro_1_15_0_drivers[0]),
    .lamps = guardians_pro_1_15_0_lamps,
    .lamp_count = sizeof(guardians_pro_1_15_0_lamps) /
                  sizeof(guardians_pro_1_15_0_lamps[0]),
    .switch_anchors = &guardians_pro_1_15_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &guardians_pro_1_15_0_frame_timer,
    .radium_text = &guardians_pro_1_15_0_radium_text,
    .nodebus = &guardians_pro_1_15_0_nodebus,
    .patches = &guardians_pro_1_15_0_patch_profile,
    .eeprom_marker_repairs = guardians_pro_1_15_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(guardians_pro_1_15_0_eeprom_marker_repairs) /
                                  sizeof(guardians_pro_1_15_0_eeprom_marker_repairs[0]),
    .start_diag = &guardians_pro_1_15_0_start_diag,
    .event_queue = &guardians_pro_1_15_0_event_queue,
    .startup = &guardians_pro_1_15_0_startup,
    .motor_block_switch_targets = 0,
};
