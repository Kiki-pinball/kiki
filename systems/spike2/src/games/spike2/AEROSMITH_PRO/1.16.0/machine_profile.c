#include "games/spike2/AEROSMITH_PRO/1.16.0/machine_profile.h"

/* Aerosmith Pro, Stern 500-55I5-01, sections 3.1-3.5. The wire map at
 * 0x28377c uses switch object indices from 0x5fd378. Scanner bits occupy
 * IDs 1-16, C17-C20 precede the C24 interlock, and Start is ID 36. */
static const machine_switch_t aerosmith_pro_1_16_0_switches[] = {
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
    {"C17", "0-SW-16", "Headphone Detect", 0, 16, 29},
    {"C18", "0-SW-17", "Headphone Kit Cable Detect", 0, 17, 30},
    {"C19", "0-SW-18", "VOLUME ENCODER 1", 0, 18, 31},
    {"C20", "0-SW-19", "VOLUME ENCODER 2", 0, 19, 32},
    {"C24", "0-SW-23", "COIN DOOR INTERLOCK", 0, 23, 33},
    {"70", "1-SW-2", "LOCKDOWN BUTTON", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"83", "1-SW-8", "TICKET NOTCH", 1, 8, 35},
    {"73", "1-SW-11", "START BUTTON", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"74", "1-SW-12", "TOURNAMENT START BUTTON", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"81", "1-SW-14", "TILT PENDULUM", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"76", "1-SW-16", "LEFT COIN", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"78", "1-SW-17", "CENTER COIN", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"77", "1-SW-18", "RIGHT COIN", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"79", "1-SW-19", "FOURTH COIN", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"80", "1-SW-20", "FIFTH COIN", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"82", "1-SW-21", "SIXTH COIN", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"84", "1-SW-22", "SLAM TILT", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"38", "8-SW-0", "SPINNER", 8, 0, 46},
    {"39", "8-SW-1", "MOTOR HOME", 8, 1, 47},
    {"40", "8-SW-2", "MOTOR AWAY", 8, 2, 48},
    {"41", "8-SW-3", "TOP SCOOP", 8, 3, 49},
    {"28", "8-SW-8", "LEFT SCOOP", 8, 8, 50},
    {"63", "8-SW-9", "RIGHT RAMP EXIT", 8, 9, 51},
    {"33", "8-SW-12", "AEROSMIT(H) TARGET", 8, 12, 52},
    {"34", "8-SW-13", "AEROSMI(T)H TARGET", 8, 13, 53},
    {"35", "8-SW-14", "AEROSM(I)TH TARGET", 8, 14, 54},
    {"36", "8-SW-15", "AEROS(M)ITH TARGET", 8, 15, 55},
    {"11", "8-SW-16", "LEFT FLIPPER EOS", 8, 16, 56},
    {"1", "8-SW-17", "LEFT OUTLANE", 8, 17, 57},
    {"2", "8-SW-18", "LEFT RETURN LANE-L.", 8, 18, 58},
    {"5", "8-SW-19", "RIGHT RETURN LANE", 8, 19, 59},
    {"6", "8-SW-20", "RIGHT OUTLANE", 8, 20, 60},
    {"3", "8-SW-21", "LEFT RETURN LANE-R.", 8, 21, 61},
    {"25", "8-SW-22", "A(E)ROSMITH TARGET", 8, 22, 62},
    {"26", "8-SW-23", "AE(R)OSMITH TARGET", 8, 23, 63},
    {"10", "8-SW-24", "RIGHT FLIPPER BUTTON", 8, 24, 64, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "LEFT FLIPPER BUTTON", 8, 25, 65, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"24", "8-SW-26", "(A)EROSMITH TARGET", 8, 26, 66},
    {"22", "8-SW-28", "SHOOTER LANE", 8, 28, 67},
    {"8", "8-SW-29", "RIGHT SLINGSHOT", 8, 29, 68},
    {"7", "8-SW-30", "LEFT SLINGSHOT", 8, 30, 69},
    {"12", "8-SW-31", "RIGHT FLIPPER EOS", 8, 31, 70},
    {"15", "8-SW-32", "TROUGH 6", 8, 32, 71},
    {"16", "8-SW-33", "TROUGH 5", 8, 33, 72},
    {"17", "8-SW-34", "TROUGH 4", 8, 34, 73},
    {"18", "8-SW-35", "TROUGH 3", 8, 35, 74},
    {"19", "8-SW-36", "TROUGH 2", 8, 36, 75},
    {"20", "8-SW-37", "TROUGH 1", 8, 37, 76},
    {"21", "8-SW-38", "TROUGH JAM", 8, 38, 77},
    {"29", "9-SW-0", "TOY BOX ENTER 1", 9, 0, 78},
    {"30", "9-SW-1", "TOY BOX ENTER 2", 9, 1, 79},
    {"31", "9-SW-2", "TOY BOX ENTER 3", 9, 2, 80},
    {"32", "9-SW-3", "TOY BOX LID", 9, 3, 81},
    {"56", "9-SW-16", "TOY BOX HIT", 9, 16, 82},
    {"49", "9-SW-17", "AER(O)SMITH TARGET", 9, 17, 83},
    {"50", "9-SW-18", "AERO(S)MITH TARGET", 9, 18, 84},
    {"61", "9-SW-19", "RIGHT EJECT", 9, 19, 85},
    {"62", "9-SW-20", "RIGHT ORBIT", 9, 20, 86},
    {"53", "9-SW-21", "LEFT RAMP EXIT", 9, 21, 87},
    {"57", "9-SW-26", "TOY BOX TARGET-LEFT", 9, 26, 88},
    {"58", "9-SW-27", "TOY BOX TARGET-RIGHT", 9, 27, 89},
    {"45", "9-SW-28", "LEFT POP BUMPER", 9, 28, 90},
    {"46", "9-SW-29", "RIGHT POP BUMPER", 9, 29, 91},
    {"47", "9-SW-30", "TOP POP BUMPER", 9, 30, 92},
    {"52", "9-SW-31", "LEFT ORBIT", 9, 31, 93},
};

static const machine_driver_t aerosmith_pro_1_16_0_drivers[] = {
    {"1", "8-DR-1", "TROUGH", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "AUTO PLUNGER", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "LEFT FLIPPER", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "RIGHT FLIPPER", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "LEFT SLINGSHOT", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "RIGHT SLINGSHOT", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "SHAKER MOTOR", 1, 0, MACHINE_DRIVER_MOTOR},
    {"9", "8-DR-8", "LEFT SCOOP", 8, 8, MACHINE_DRIVER_COIL},
    {"10", "8-DR-6", "TOP SCOOP", 8, 6, MACHINE_DRIVER_COIL},
    {"11", "9-DR-6", "TOY BOX LID-POWER", 9, 6, MACHINE_DRIVER_COIL},
    {"12", "9-DR-7", "TOY BOX LID-HOLD", 9, 7, MACHINE_DRIVER_COIL},
    {"14", "9-DR-2", "LEFT POP BUMPER", 9, 2, MACHINE_DRIVER_COIL},
    {"15", "9-DR-3", "RIGHT POP BUMPER", 9, 3, MACHINE_DRIVER_COIL},
    {"16", "9-DR-4", "TOP POP BUMPER", 9, 4, MACHINE_DRIVER_COIL},
    {"19", "9-DR-1", "RIGHT EJECT", 9, 1, MACHINE_DRIVER_COIL},
    {"21", "9-DR-0", "TOY BOX MAGNET", 9, 0, MACHINE_DRIVER_MAGNET},
    {"33", "1-DR-2", "COIN METER", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "TICKET METER", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "TICKET DISPENSER", 1, 4, MACHINE_DRIVER_DIGITAL},
};

/* 161 master lamp rows: backbox GI, QR backlight, 7 cabinet, 48 lower,
 * 59 upper and 45 optional topper channels. The QR reader owns its
 * backlight. Group 8 maps to topper node 12 (wings and logo), omitted
 * from the standard cabinet. No expression or speaker lighting groups.
 * Board 8e drives the toy box via LP 48-50. The host supplies Home and
 * Away on switches 39 and 40. Motor callouts have their own ID space. */
static const machine_lamp_t aerosmith_pro_1_16_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "COIN ENABLE", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2", "START BUTTON", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "TOURNAMENT START", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5", "LOCKDOWN BUTTON-RED", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4", "LOCKDOWN BUTTON-GRN", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7", "LOCKDOWN BUTTON-BLU", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-3", "LEFT OUTLANE", 8, 3, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-19", "SHOOT AGAIN", 8, 19, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-16", "LAST CHILD", 8, 16, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-14", "WALK THIS WAY", 8, 14, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-15", "SAME OLD SONG N DANCE", 8, 15, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-13", "SWEET EMOTION", 8, 13, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-11", "DUDE LOOKS LIKE A LADY", 8, 11, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-12", "BACK IN THE SADDLE", 8, 12, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-10", "RATS IN THE CELLAR", 8, 10, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-8", "TOYS IN THE ATTIC", 8, 8, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-23", "LOVE IN AN ELEVATOR-RED", 8, 23, MACHINE_LAMP_RGB_R},
    {"24", "8-LP-22", "LOVE IN AN ELEVATOR-GRN", 8, 22, MACHINE_LAMP_RGB_G},
    {"25", "8-LP-21", "LOVE IN AN ELEVATOR-BLU", 8, 21, MACHINE_LAMP_RGB_B},
    {"27", "8-LP-6", "RIGHT OUTLANE", 8, 6, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-38", "(A)EROSMITH", 8, 38, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-37", "A(E)ROSMITH", 8, 37, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-36", "AE(R)OSMITH", 8, 36, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-41", "LEFT SCOOP X", 8, 41, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-40", "EXTRA BALL", 8, 40, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-39", "LEFT SCOOP-3", 8, 39, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-34", "LEFT SCOOP ARROW-RED", 8, 34, MACHINE_LAMP_RGB_R},
    {"36", "8-LP-33", "LEFT SCOOP ARROW-GRN", 8, 33, MACHINE_LAMP_RGB_G},
    {"37", "8-LP-32", "LEFT SCOOP ARROW-BLU", 8, 32, MACHINE_LAMP_RGB_B},
    {"38", "8-LP-35", "LEFT SCOOP-RECT", 8, 35, MACHINE_LAMP_FEATURE},
    {"39", "8-LP-44", "BILBOARD-1", 8, 44, MACHINE_LAMP_FEATURE},
    {"40", "8-LP-45", "BILBOARD-2", 8, 45, MACHINE_LAMP_FEATURE},
    {"42", "8-LP-24", "AEROSMIT(H)", 8, 24, MACHINE_LAMP_FEATURE},
    {"43", "8-LP-25", "AEROSMI(T)H", 8, 25, MACHINE_LAMP_FEATURE},
    {"44", "8-LP-26", "AEROSM(I)TH", 8, 26, MACHINE_LAMP_FEATURE},
    {"45", "8-LP-27", "AEROS(M)ITH", 8, 27, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-30", "RIGHT RAMP X", 8, 30, MACHINE_LAMP_FEATURE},
    {"52", "9-LP-42", "LEFT POP BUMPER-RED", 9, 42, MACHINE_LAMP_RGB_R},
    {"53", "9-LP-41", "LEFT POP BUMPER-GRN", 9, 41, MACHINE_LAMP_RGB_G},
    {"54", "9-LP-40", "LEFT POP BUMPER-BLU", 9, 40, MACHINE_LAMP_RGB_B},
    {"55", "9-LP-45", "RIGHT POP BUMPER-RED", 9, 45, MACHINE_LAMP_RGB_R},
    {"56", "9-LP-44", "RIGHT POP BUMPER-GRN", 9, 44, MACHINE_LAMP_RGB_G},
    {"57", "9-LP-43", "RIGHT POP BUMPER-BLU", 9, 43, MACHINE_LAMP_RGB_B},
    {"58", "9-LP-48", "TOP POP BUMPER-RED", 9, 48, MACHINE_LAMP_RGB_R},
    {"59", "9-LP-47", "TOP POP BUMPER-GRN", 9, 47, MACHINE_LAMP_RGB_G},
    {"60", "9-LP-46", "TOP POP BUMPER-BLU", 9, 46, MACHINE_LAMP_RGB_B},
    {"62", "9-LP-54", "LEFT ORBIT ARROW-RED", 9, 54, MACHINE_LAMP_RGB_R},
    {"63", "9-LP-53", "LEFT ORBIT ARROW-GRN", 9, 53, MACHINE_LAMP_RGB_G},
    {"64", "9-LP-52", "LEFT ORBIT ARROW-BLU", 9, 52, MACHINE_LAMP_RGB_B},
    {"65", "8-LP-9", "LEFT ORBIT-ELEVATOR", 8, 9, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-50", "LEFT ORBIT X", 9, 50, MACHINE_LAMP_FEATURE},
    {"69", "9-LP-8", "AER(O)SMITH", 9, 8, MACHINE_LAMP_FEATURE},
    {"70", "9-LP-9", "AERO(S)MITH", 9, 9, MACHINE_LAMP_FEATURE},
    {"72", "9-LP-49", "TOY BOX TARGET-LEFT", 9, 49, MACHINE_LAMP_FEATURE},
    {"73", "9-LP-22", "TOY BOX TARGET-RIGHT", 9, 22, MACHINE_LAMP_FEATURE},
    {"75", "9-LP-17", "LOCK 1", 9, 17, MACHINE_LAMP_FEATURE},
    {"76", "9-LP-18", "LOCK 2", 9, 18, MACHINE_LAMP_FEATURE},
    {"77", "9-LP-19", "LOCK 3", 9, 19, MACHINE_LAMP_FEATURE},
    {"78", "9-LP-20", "LOCK 4", 9, 20, MACHINE_LAMP_FEATURE},
    {"79", "9-LP-21", "LOCK 5", 9, 21, MACHINE_LAMP_FEATURE},
    {"80", "9-LP-16", "LOCK 6", 9, 16, MACHINE_LAMP_FEATURE},
    {"81", "9-LP-32", "TOY BOX ARROW-RED", 9, 32, MACHINE_LAMP_RGB_R},
    {"82", "9-LP-31", "TOY BOX ARROW-GRN", 9, 31, MACHINE_LAMP_RGB_G},
    {"83", "9-LP-30", "TOY BOX ARROW-BLU", 9, 30, MACHINE_LAMP_RGB_B},
    {"84", "9-LP-10", "TOY BOX X", 9, 10, MACHINE_LAMP_FEATURE},
    {"86", "9-LP-38", "LEFT RAMP ARROW-RED", 9, 38, MACHINE_LAMP_RGB_R},
    {"87", "9-LP-37", "LEFT RAMP ARROW-GRN", 9, 37, MACHINE_LAMP_RGB_G},
    {"88", "9-LP-36", "LEFT RAMP ARROW-BLU", 9, 36, MACHINE_LAMP_RGB_B},
    {"89", "9-LP-15", "LEFT RAMP X", 9, 15, MACHINE_LAMP_FEATURE},
    {"91", "9-LP-35", "TOP SCOOP ARROW-RED", 9, 35, MACHINE_LAMP_RGB_R},
    {"92", "9-LP-34", "TOP SCOOP ARROW-GRN", 9, 34, MACHINE_LAMP_RGB_G},
    {"93", "9-LP-33", "TOP SCOOP ARROW-BLU", 9, 33, MACHINE_LAMP_RGB_B},
    {"94", "9-LP-14", "TOP SCOOP-RECT", 9, 14, MACHINE_LAMP_FEATURE},
    {"95", "9-LP-13", "TOP SCOOP X", 9, 13, MACHINE_LAMP_FEATURE},
    {"97", "9-LP-29", "RIGHT EJECT ARROW-RED", 9, 29, MACHINE_LAMP_RGB_R},
    {"98", "9-LP-28", "RIGHT EJECT ARROW-GRN", 9, 28, MACHINE_LAMP_RGB_G},
    {"99", "9-LP-27", "RIGHT EJECT ARROW-BLU", 9, 27, MACHINE_LAMP_RGB_B},
    {"100", "9-LP-12", "R EJECT-2", 9, 12, MACHINE_LAMP_FEATURE},
    {"101", "9-LP-11", "RIGHT EJECT X", 9, 11, MACHINE_LAMP_FEATURE},
    {"103", "9-LP-26", "RIGHT RAMP ARROW-RED", 9, 26, MACHINE_LAMP_RGB_R},
    {"104", "9-LP-25", "RIGHT RAMP ARROW-GRN", 9, 25, MACHINE_LAMP_RGB_G},
    {"105", "9-LP-24", "RIGHT RAMP ARROW-BLU", 9, 24, MACHINE_LAMP_RGB_B},
    {"107", "9-LP-3", "RIGHT ORBIT ARROW-RED", 9, 3, MACHINE_LAMP_RGB_R},
    {"108", "9-LP-4", "RIGHT ORBIT ARROW-GRN", 9, 4, MACHINE_LAMP_RGB_G},
    {"109", "9-LP-5", "RIGHT ORBIT ARROW-BLU", 9, 5, MACHINE_LAMP_RGB_B},
    {"110", "8-LP-20", "RIGHT ORBIT-ELEVATOR", 8, 20, MACHINE_LAMP_FEATURE},
    {"112", "9-LP-7", "RIGHT ORBIT X", 9, 7, MACHINE_LAMP_FEATURE},
    {"130", "1-LP-1", "COIN DOOR GI", 1, 1, MACHINE_LAMP_GI},
    {"131", "8-LP-0", "PLAYFIELD GI-1", 8, 0, MACHINE_LAMP_GI},
    {"132", "8-LP-1", "PLAYFIELD GI-2", 8, 1, MACHINE_LAMP_GI},
    {"133", "9-LP-0", "PLAYFIELD GI-3", 9, 0, MACHINE_LAMP_GI},
    {"134", "9-LP-1", "GI-BACKPANEL", 9, 1, MACHINE_LAMP_GI},
    {"137", "8-LP-18", "LEFT SLING FLASH", 8, 18, MACHINE_LAMP_FLASHER},
    {"138", "8-LP-17", "RIGHT SLING FLASH", 8, 17, MACHINE_LAMP_FLASHER},
    {"139", "8-LP-43", "LOWER LEFT FLASH", 8, 43, MACHINE_LAMP_FLASHER},
    {"140", "8-LP-42", "LEFT SCOOP FLASH", 8, 42, MACHINE_LAMP_FLASHER},
    {"141", "8-LP-28", "RIGHT ORBIT FLASH", 8, 28, MACHINE_LAMP_FLASHER},
    {"142", "8-LP-29", "SPINNER FLASH", 8, 29, MACHINE_LAMP_FLASHER},
    {"143", "8-LP-31", "RIGHT RAMP FLASH", 8, 31, MACHINE_LAMP_FLASHER},
    {"144", "9-LP-55", "POP BUMPERS FLASH", 9, 55, MACHINE_LAMP_FLASHER},
    {"145", "9-LP-56", "TOY BOX LID FLASH", 9, 56, MACHINE_LAMP_FLASHER},
    {"146", "9-LP-57", "TOY BOX ENTER FLASH (X2)", 9, 57, MACHINE_LAMP_FLASHER},
    {"147", "9-LP-39", "TOY BOX FLASH (X2)", 9, 39, MACHINE_LAMP_FLASHER},
    {"148", "9-LP-58", "TOP SCOOP FLASH", 9, 58, MACHINE_LAMP_FLASHER},
    {"149", "9-LP-23", "LEFT RAMP FLASH", 9, 23, MACHINE_LAMP_FLASHER},
    {"150", "9-LP-51", "L ORBIT-RECT", 9, 51, MACHINE_LAMP_FLASHER},
    {"151", "9-LP-6", "R ORBIT-RECT", 9, 6, MACHINE_LAMP_FLASHER},
    {"152", "8-LP-4", "LEFT RETURN LANE-LEFT", 8, 4, MACHINE_LAMP_FLASHER},
    {"153", "8-LP-7", "LEFT RETURN LANE-RIGHT", 8, 7, MACHINE_LAMP_FLASHER},
    {"154", "8-LP-5", "RIGHT RETURN LANE", 8, 5, MACHINE_LAMP_FLASHER},
    {"155", "9-LP-2", "UPPER RAMP FLASH (X2)", 9, 2, MACHINE_LAMP_FLASHER},
    {"1", "8-LP-48", "MOTOR A ENABLE", 8, 48, MACHINE_LAMP_MOTOR},
    {"2", "8-LP-49", "MOTOR A CONTROL 1A", 8, 49, MACHINE_LAMP_MOTOR},
    {"3", "8-LP-50", "MOTOR A CONTROL 2A", 8, 50, MACHINE_LAMP_MOTOR},
};

static const char *const aerosmith_pro_1_16_0_rest_closed_switch_ids[] = {
    "C24", /* Coin Door Interlock / manual DC Sense. */
    NULL,
};

/* 0x283958..0x283984 reads channel * 0xa0 + 0x24 and writes state +0x18. */
static const machine_switch_anchors_t aerosmith_pro_1_16_0_switch_anchors = {
    .switch_array_ptr_va = 0x67fce4ULL,
    .switch_count_ptr_va = 0x67e718ULL,
    .channel_idle_base_va = 0x67fd08ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x283080ULL,
    .translate_switch_va = 0x283c1cULL,
    .switch_ok_gate_va = 0,
    .switch_event_enqueue_va = 0x283d28ULL,
    .switch_event_dispatch_va = 0x283984ULL,
    .switch_event_schedule_va = 0x2838f0ULL,
};

/* 0x17562c..0x175640 installs the timer argument and callback.
 * Dispatch reads the same counter at 0x26f8f8. */
static const machine_frame_timer_profile_t aerosmith_pro_1_16_0_frame_timer = {
    .callback_va = 0x174024ULL,
    .callback_argument_va = 0x67e490ULL,
    .proc_dispatch_va = 0x26f8dcULL,
    .verified = 1,
};

/* N6Radium4TextE render occupies vtable slot 39 at 0x5c350c. */
static const machine_radium_text_profile_t aerosmith_pro_1_16_0_radium_text = {
    .render_va = 0x45c680ULL,
    .vtable_address_point_va = 0x5c3470ULL,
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

/* 0x23e224 loads the 16-byte board descriptors at 0x5fb738.
 * Groups 4-7 select the CPU, cabinet and two playfield boards. Group 2
 * is the scanner, with sixteen status inputs handled at 0x271e90. */
static const machine_nodebus_slot_t aerosmith_pro_1_16_0_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

static const machine_nodebus_slot_version_t aerosmith_pro_1_16_0_versions[] = {
    {1, 1, 33, 0, 1},
    {4, 1, 33, 0, 3},
    {8, 1, 33, 0, 1},
    {9, 1, 33, 0, 1},
};

/* LPC1112/101 covers channels 0-63. The highest used is 9-LP-58. */
static const machine_nodebus_lighting_application_t aerosmith_pro_1_16_0_lighting[] = {
    {1, "f6676a1150489fd8d2493ce0356cb5bf671d229d0a8d8ff58894c7704f5ff37b"},
    {8, "f6676a1150489fd8d2493ce0356cb5bf671d229d0a8d8ff58894c7704f5ff37b"},
    {9, "f6676a1150489fd8d2493ce0356cb5bf671d229d0a8d8ff58894c7704f5ff37b"},
};

/* 0x23e5e0 scans forward to the next active record. 0x395578 walks
 * the firmware list. The 128-byte clear at 0x49fff0, increment at 0x49f458
 * and compare/reset at 0x4a5dc8 use 0x6adc58 + 0x384 + 4 * slot. */
static const machine_nodebus_profile_t aerosmith_pro_1_16_0_nodebus = {
    .node_record_base_va = 0x67b4a0ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0c,
    .node_send_counter_va = 0x6adfdcULL,
    .node_status_ok_patch_va = 0x2503a0ULL,
    .firmware_list_head_va = 0x688e08ULL,
    .lpc_chip_vtable_va = 0x578b98ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = aerosmith_pro_1_16_0_slots,
    .populated_slot_count = sizeof(aerosmith_pro_1_16_0_slots) /
                            sizeof(aerosmith_pro_1_16_0_slots[0]),
    .slot_versions = aerosmith_pro_1_16_0_versions,
    .slot_version_count = sizeof(aerosmith_pro_1_16_0_versions) / sizeof(aerosmith_pro_1_16_0_versions[0]),
    .lighting_applications = aerosmith_pro_1_16_0_lighting,
    .lighting_application_count = sizeof(aerosmith_pro_1_16_0_lighting) / sizeof(aerosmith_pro_1_16_0_lighting[0]),
};

/* All direct callers of the configuration query at 0x3f2db0. */
static const machine_bl_patch_t aerosmith_pro_1_16_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x16505cULL, 0xeb0a3753u},
    {"factory_key_site_2", 0x279814ULL, 0xeb05e565u},
    {"factory_key_site_3", 0x3409f8ULL, 0xeb02c8ecu},
    {"factory_key_site_4", 0x3c1ed0ULL, 0xeb00c3b6u},
    {"factory_key_site_5", 0x3e505cULL, 0xeb003753u},
};

/* 0x15b088 checks the SD latch. The setter writes byte +5 at 0x1f1510. */
static const machine_word_patch_t aerosmith_pro_1_16_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x1f0448ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x1f0e3cULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x1f0e40ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x1f1508ULL, 0xe3a03001u, 0xe3a03000u},
};

/* The cache worker wakes on +0xe8. PNG code-length construction and
 * decode share 0x6ae414. Use r5 + 0x20 until the rebuild at 0x4bbc70.
 * Notification arguments 0 and 1 select bits 6 and 7. */
static const machine_word_patch_t aerosmith_pro_1_16_0_local_ic_word_patches[] = {
    {"image_cache_idle_retention", 0x1b9190ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x1bcc40ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error", 0x1bcc44ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker", 0x1b9e84ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf", 0x4bbb58ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf", 0x4bbb90ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x1f3bc8ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x1f3bd4ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t aerosmith_pro_1_16_0_patch_profile = {
    .factory_config_bl_sites = aerosmith_pro_1_16_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(aerosmith_pro_1_16_0_factory_config_bl_sites) /
                                    sizeof(aerosmith_pro_1_16_0_factory_config_bl_sites[0]),
    .runtime_word_patches = aerosmith_pro_1_16_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(aerosmith_pro_1_16_0_runtime_word_patches) /
                                sizeof(aerosmith_pro_1_16_0_runtime_word_patches[0]),
    .local_ic_word_patches = aerosmith_pro_1_16_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(aerosmith_pro_1_16_0_local_ic_word_patches) /
                                 sizeof(aerosmith_pro_1_16_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* 0x1c1264..0x1c129c writes language, state 2 and a complemented checksum. */
static const machine_eeprom_marker_repair_t aerosmith_pro_1_16_0_eeprom_marker_repairs[] = {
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

static const char *const aerosmith_pro_1_16_0_device_names[] = {
    "TROUGH", "AUTO PLUNGER", "LEFT SCOOP", "TOP SCOOP", "RIGHT EJECT", "TOY BOX",
};

/* Six installed balls. 0x338634 reads the phase halfword. The startup
 * flag bitmap is indirect, whereas the personality reader expects inline
 * bytes. The update routine has only an increment store to object +0x17. */
static const machine_start_diag_profile_t aerosmith_pro_1_16_0_start_diag = {
    .phase_mask_va = 0x6886b2ULL,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x5c73c8ULL,
    .device_table_va = 0x5e34b4ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 6,
    .device_names = aerosmith_pro_1_16_0_device_names,
    .device_name_count = sizeof(aerosmith_pro_1_16_0_device_names) / sizeof(aerosmith_pro_1_16_0_device_names[0]),
    .device_update_va = 0x3382bcULL,
    .device_increment_va = 0x33832cULL,
    .device_decrement_va = 0,
    .device_tick_va = 0x334900ULL,
    .verified = 1,
};

/* Boot sets its byte at 0x340ea0. Event 0x32 at 0x339620 enters the
 * root with the trampoline installed at 0x333b00. Node completion stores
 * state 2 at 0x252398 and clears busy at 0x2523a8. 0x20c34c allocates
 * (102 >> 3) + 1 flag bytes. 0x15adf8 sets the frequency-check bit. */
static const machine_startup_profile_t aerosmith_pro_1_16_0_startup = {
    .game_sha256 = "84a08487f327c5a44ec82a52786137dc1f1e0c3004b057127b08b35dddfbf30c",
    .initialization_entry_va = 0x340dbcULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x251f30ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x335de4ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x33601cULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x3339dcULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x67dcccULL,
    .node_state_va = 0x67ddb0ULL,
    .boot_complete_va = 0x683ed0ULL,
    .factory_bitmap_pointer_va = 0x67a40cULL,
    .bitmap_size = 13,
    .verified = 1,
};

/* 0x26fd40 initializes the pool. 0x26fe10 takes a free entry,
 * clears 0xf0 bytes and writes event ID and flags at offsets 0 and 2. */
static const machine_event_queue_profile_t aerosmith_pro_1_16_0_event_queue = {
    .queue_state_va = 0x67e720ULL,
    .queue_state_size = 0xd8, /* Consumed span through free pointer. */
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

const machine_profile_t aerosmith_pro_1_16_0_profile = {
    .profile_id = "AEROSMITH_PRO/1.16.0",
    .startup = &aerosmith_pro_1_16_0_startup,
    .event_queue = &aerosmith_pro_1_16_0_event_queue,
    .game_id = "AEROSMITH_PRO",
    .game_version = "1.16.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Aerosmith Pro",
    .game_dir_name = "aerosmith",
    .stern_model_code = "I5",
    .stern_game_number = "500-55I5-01",
    .machine_configuration_code = "I5",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = aerosmith_pro_1_16_0_switches,
    .switch_count = sizeof(aerosmith_pro_1_16_0_switches) /
                    sizeof(aerosmith_pro_1_16_0_switches[0]),
    .rest_closed_switch_ids = aerosmith_pro_1_16_0_rest_closed_switch_ids,
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = aerosmith_pro_1_16_0_drivers,
    .driver_count = sizeof(aerosmith_pro_1_16_0_drivers) /
                    sizeof(aerosmith_pro_1_16_0_drivers[0]),
    .lamps = aerosmith_pro_1_16_0_lamps,
    .lamp_count = sizeof(aerosmith_pro_1_16_0_lamps) /
                  sizeof(aerosmith_pro_1_16_0_lamps[0]),
    .switch_anchors = &aerosmith_pro_1_16_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &aerosmith_pro_1_16_0_frame_timer,
    .radium_text = &aerosmith_pro_1_16_0_radium_text,
    .nodebus = &aerosmith_pro_1_16_0_nodebus,
    .patches = &aerosmith_pro_1_16_0_patch_profile,
    .eeprom_marker_repairs = aerosmith_pro_1_16_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(aerosmith_pro_1_16_0_eeprom_marker_repairs) /
                                  sizeof(aerosmith_pro_1_16_0_eeprom_marker_repairs[0]),
    .start_diag = &aerosmith_pro_1_16_0_start_diag,
    .motor_block_switch_targets = 0,
};
