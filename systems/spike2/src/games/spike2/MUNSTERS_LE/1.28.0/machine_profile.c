#include "games/spike2/MUNSTERS_LE/1.28.0/machine_profile.h"

/* The Munsters Premium/LE, manual 500-55L2-01 pp. 12-22. Master 0x5879dc
 * joins switch/driver/lamp objects at 0x5869c4, 0x58570c and 0x585c4c.
 * The switch initializer at 0x36d5c4 uses the 40-byte object index for
 * each 32-byte runtime entry. The 16 scanner bits occupy IDs 1..16.
 * Right spinner (master 214) has no object. Target 3 is ID 49. The four
 * unwired Herman inputs retain object IDs 75, 76, 82 and 83 (p. 29).
 * The low playfield buttons use separate flipper contacts.
 *
 * The 142 lamp records cover scanner backlight, backbox GI, 7 cabinet,
 * 55 lower, 62 middle and 16 topper outputs. No expression or speaker
 * pixels. Group 8 is the optional slot 12 topper (two switches, Raven
 * coil, motor and 15 lights), excluded from the standard cabinet.
 * Preserve the game's RGB channel names on the lower ramp. The digit
 * suffixes b and g on the white seven-segment lamps denote segments. */
static const machine_switch_t munsters_le_1_28_0_switches[] = {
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
    {"90", "1-SW-2", "LOCKDOWN BUTTON", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"103", "1-SW-8", "TICKET NOTCH", 1, 8, 35},
    {"93", "1-SW-11", "START BUTTON", 1, 11, 38, MACHINE_SWITCH_ROLE_START},
    {"94", "1-SW-12", "TOURNAMENT START BUTTON", 1, 12, 39, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"101", "1-SW-14", "TILT PENDULUM", 1, 14, 40, MACHINE_SWITCH_ROLE_TILT},
    {"96", "1-SW-16", "LEFT COIN", 1, 16, 41, MACHINE_SWITCH_ROLE_COIN_1},
    {"98", "1-SW-17", "CENTER COIN", 1, 17, 42, MACHINE_SWITCH_ROLE_COIN_2},
    {"97", "1-SW-18", "RIGHT COIN", 1, 18, 43, MACHINE_SWITCH_ROLE_COIN_3},
    {"99", "1-SW-19", "FOURTH COIN", 1, 19, 44, MACHINE_SWITCH_ROLE_COIN_4},
    {"100", "1-SW-20", "FIFTH COIN", 1, 20, 45, MACHINE_SWITCH_ROLE_COIN_5},
    {"102", "1-SW-21", "SIXTH COIN", 1, 21, 46, MACHINE_SWITCH_ROLE_COIN_6},
    {"104", "1-SW-22", "SLAM TILT", 1, 22, 47, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"32", "8-SW-8", "SHOOTER LANE-UPPER", 8, 8, 48},
    {"40", "8-SW-10", "TARGET 3", 8, 10, 49},
    {"41", "8-SW-11", "TARGET 4", 8, 11, 50},
    {"31", "8-SW-12", "LILY TARGET (X2)", 8, 12, 51},
    {"11", "8-SW-16", "LEFT FLIPPER EOS", 8, 16, 52},
    {"1", "8-SW-17", "LEFT OUTLANE", 8, 17, 53},
    {"2", "8-SW-18", "LEFT RETURN LANE-LEFT", 8, 18, 54},
    {"5", "8-SW-19", "RIGHT RETURN LANE", 8, 19, 55},
    {"6", "8-SW-20", "RIGHT OUTLANE", 8, 20, 56},
    {"3", "8-SW-21", "LEFT RETURN LANE-RIGHT", 8, 21, 57},
    {"28", "8-SW-22", "DRAGULA TARGET (X2)", 8, 22, 58},
    {"29", "8-SW-23", "DRAGULA KICKER", 8, 23, 59},
    {"10", "8-SW-24", "RIGHT FLIPPER BUTTON", 8, 24, 60, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "LEFT FLIPPER BUTTON", 8, 25, 61, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "LOW P/F RIGHT FLIPPER BUTTON", 8, 26, 62},
    {"13", "8-SW-27", "LOW P/F LEFT FLIPPER BUTTON", 8, 27, 63},
    {"22", "8-SW-28", "SHOOTER LANE", 8, 28, 64},
    {"8", "8-SW-29", "RIGHT SLINGSHOT", 8, 29, 65},
    {"7", "8-SW-30", "LEFT SLINGSHOT", 8, 30, 66},
    {"12", "8-SW-31", "RIGHT FLIPPER EOS", 8, 31, 67},
    {"15", "8-SW-32", "TROUGH 6", 8, 32, 68},
    {"16", "8-SW-33", "TROUGH 5", 8, 33, 69},
    {"17", "8-SW-34", "TROUGH 4", 8, 34, 70},
    {"18", "8-SW-35", "TROUGH 3", 8, 35, 71},
    {"19", "8-SW-36", "TROUGH 2", 8, 36, 72},
    {"20", "8-SW-37", "TROUGH 1", 8, 37, 73},
    {"21", "8-SW-38", "TROUGH JAM", 8, 38, 74},
    {"39", "9-SW-8", "KITTY TARGET", 9, 8, 77},
    {"70", "9-SW-9", "RIGHT RAMP MADE", 9, 9, 78},
    {"59", "9-SW-10", "GRANDPA EJECT", 9, 10, 79},
    {"68", "9-SW-11", "SPOT OPTO", 9, 11, 80},
    {"69", "9-SW-12", "LEFT RAMP MADE", 9, 12, 81},
    {"54", "9-SW-16", "RIGHT TOP LANE", 9, 16, 84},
    {"34", "9-SW-18", "LEFT SPINNER", 9, 18, 85},
    {"37", "9-SW-19", "TARGET 1", 9, 19, 86},
    {"38", "9-SW-20", "TARGET 2", 9, 20, 87},
    {"45", "9-SW-21", "HERMAN OPTO", 9, 21, 88},
    {"64", "9-SW-22", "LEFT ORBIT", 9, 22, 89},
    {"65", "9-SW-23", "RIGHT ORBIT", 9, 23, 90},
    {"50", "9-SW-28", "LEFT POP BUMPER", 9, 28, 91},
    {"51", "9-SW-29", "RIGHT POP BUMPER", 9, 29, 92},
    {"52", "9-SW-30", "BOTTOM POP BUMPER", 9, 30, 93},
    {"53", "9-SW-31", "LEFT TOP LANE", 9, 31, 94},
    {"79", "9-SW-32", "LOWER P/F LEFT ORBIT OPTO", 9, 32, 95},
    {"80", "9-SW-33", "LOWER P/F RIGHT ORBIT OPTO", 9, 33, 96},
    {"81", "9-SW-34", "LOWER P/F VUK", 9, 34, 97},
    {"82", "9-SW-35", "LOWER P/F RIGHT RAMP", 9, 35, 98},
    {"83", "9-SW-36", "LOWER P/F MACHINE TARGET", 9, 36, 99},
    {"84", "9-SW-37", "LOWER P/F TROUGH JAM", 9, 37, 100},
    {"85", "9-SW-38", "LOWER P/F TROUGH 1", 9, 38, 101},
    {"86", "9-SW-39", "LOWER P/F TROUGH 2", 9, 39, 102},
};

static const machine_driver_t munsters_le_1_28_0_drivers[] = {
    {"1", "8-DR-1", "TROUGH", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "AUTO PLUNGER", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "LEFT FLIPPER", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "RIGHT FLIPPER", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "LEFT SLINGSHOT", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "RIGHT SLINGSHOT", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "SHAKER MOTOR", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6", "LOW P/F LEFT FLIP", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7", "LOW P/F RIGHT FLIP", 8, 7, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2", "LEFT POP BUMPER", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3", "RIGHT POP BUMPER", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-0", "UP POST", 9, 0, MACHINE_DRIVER_COIL},
    {"14", "9-DR-1", "GRANDPA EJECT", 9, 1, MACHINE_DRIVER_COIL},
    {"15", "9-DR-6", "TRAP DOOR-SPOT", 9, 6, MACHINE_DRIVER_COIL},
    {"16", "9-DR-7", "MAGNET", 9, 7, MACHINE_DRIVER_MAGNET},
    {"17", "8-DR-8", "DRAGULA KICKER", 8, 8, MACHINE_DRIVER_COIL},
    {"19", "9-DR-4", "BOTTOM POP BUMPER", 9, 4, MACHINE_DRIVER_COIL},
    {"27", "9-DR-8", "LOW P/F VUK", 9, 8, MACHINE_DRIVER_COIL},
    {"28", "9-DR-5", "LOW P/F TROUGH", 9, 5, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2", "COIN METER", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "TICKET METER", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "TICKET DISPENSER", 1, 4, MACHINE_DRIVER_DIGITAL},
};

static const machine_lamp_t munsters_le_1_28_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "COIN ENABLE", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2", "START BUTTON", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "TOURNAMENT START", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5", "LOCKDOWN BUTTON-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4", "LOCKDOWN BUTTON-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7", "LOCKDOWN BUTTON-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-31", "LEFT OUTLANE", 8, 31, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-32", "LEFT RETURN LANE-LEFT", 8, 32, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-33", "LEFT RETURN LANE-RIGHT", 8, 33, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-4", "RIGHT RETURN LANE", 8, 4, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-5", "RIGHT OUTLANE", 8, 5, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-9", "MUNSTER MADNESS", 8, 9, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-10", "HERMAN COMPLETE", 8, 10, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-15", "RAVEN COMPLETE", 8, 15, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-8", "LILY COMPLETE", 8, 8, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-11", "SPOT COMPLETE", 8, 11, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-14", "GRANDPA COMPLETE", 8, 14, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-12", "2X", 8, 12, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-13", "3X", 8, 13, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-3", "SHOOT AGAIN", 8, 3, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-24", "ADD-A-BALL", 8, 24, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-30", "5X DRAGULA", 8, 30, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-16", "SUPER JACKPOT", 8, 16, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-17", "(D)RAGULA", 8, 17, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-18", "D(R)AGULA", 8, 18, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-19", "DR(A)GULA", 8, 19, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-20", "DRA(G)ULA", 8, 20, MACHINE_LAMP_FEATURE},
    {"36", "8-LP-21", "DRAG(U)LA", 8, 21, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-22", "DRAGU(L)A", 8, 22, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-23", "DRAGUL(A)", 8, 23, MACHINE_LAMP_FEATURE},
    {"40", "9-LP-11", "(L)ILY", 9, 11, MACHINE_LAMP_FEATURE},
    {"41", "9-LP-10", "L(I)LY", 9, 10, MACHINE_LAMP_FEATURE},
    {"42", "9-LP-9", "LI(L)Y", 9, 9, MACHINE_LAMP_FEATURE},
    {"43", "9-LP-8", "LIL(Y)", 9, 8, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-26", "EDDIE LEFT ORBIT", 8, 26, MACHINE_LAMP_FEATURE},
    {"47", "8-LP-27", "LEFT ORBIT JACKPOT-R", 8, 27, MACHINE_LAMP_RGB_R},
    {"48", "8-LP-28", "LEFT ORBIT JACKPOT-G", 8, 28, MACHINE_LAMP_RGB_G},
    {"49", "8-LP-29", "LEFT ORBIT JACKPOT-B", 8, 29, MACHINE_LAMP_RGB_B},
    {"51", "8-LP-38", "LEFT RAMP JACKPOT-R", 8, 38, MACHINE_LAMP_RGB_R},
    {"52", "8-LP-39", "LEFT RAMP JACKPOT-G", 8, 39, MACHINE_LAMP_RGB_G},
    {"53", "8-LP-40", "LEFT RAMP JACKPOT-B", 8, 40, MACHINE_LAMP_RGB_B},
    {"55", "8-LP-42", "HERMAN JACKPOT-R", 8, 42, MACHINE_LAMP_RGB_R},
    {"56", "8-LP-43", "HERMAN JACKPOT-G", 8, 43, MACHINE_LAMP_RGB_G},
    {"57", "8-LP-44", "HERMAN JACKPOT-B", 8, 44, MACHINE_LAMP_RGB_B},
    {"58", "8-LP-45", "HERMAN 1", 8, 45, MACHINE_LAMP_FEATURE},
    {"59", "8-LP-46", "HERMAN 2", 8, 46, MACHINE_LAMP_FEATURE},
    {"60", "8-LP-47", "HERMAN 3", 8, 47, MACHINE_LAMP_FEATURE},
    {"62", "9-LP-12", "EXTRA BALL", 9, 12, MACHINE_LAMP_FEATURE},
    {"63", "9-LP-13", "GRANDPA'S LAB", 9, 13, MACHINE_LAMP_FEATURE},
    {"64", "9-LP-14", "MUNSTER MADNESS ARROW", 9, 14, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-16", "RIGHT RAMP JACKPOT-R", 9, 16, MACHINE_LAMP_RGB_R},
    {"68", "9-LP-17", "RIGHT RAMP JACKPOT-G", 9, 17, MACHINE_LAMP_RGB_G},
    {"69", "9-LP-18", "RIGHT RAMP JACKPOT-B", 9, 18, MACHINE_LAMP_RGB_B},
    {"72", "9-LP-30", "EDDIE RIGHT ORBIT", 9, 30, MACHINE_LAMP_FEATURE},
    {"73", "9-LP-27", "RIGHT ORBIT JACKPOT-R", 9, 27, MACHINE_LAMP_RGB_R},
    {"74", "9-LP-28", "RIGHT ORBIT JACKPOT-G", 9, 28, MACHINE_LAMP_RGB_G},
    {"75", "9-LP-29", "RIGHT ORBIT JACKPOT-B", 9, 29, MACHINE_LAMP_RGB_B},
    {"78", "8-LP-25", "TARGET 1", 8, 25, MACHINE_LAMP_FEATURE},
    {"79", "8-LP-41", "TARGET 2", 8, 41, MACHINE_LAMP_FEATURE},
    {"80", "9-LP-23", "KITTY", 9, 23, MACHINE_LAMP_FEATURE},
    {"81", "9-LP-15", "TARGET 3", 9, 15, MACHINE_LAMP_FEATURE},
    {"82", "9-LP-31", "TARGET 4", 9, 31, MACHINE_LAMP_FEATURE},
    {"86", "8-LP-54", "TOP LANE LEFT", 8, 54, MACHINE_LAMP_FEATURE},
    {"87", "8-LP-55", "TOP LANE RIGHT", 8, 55, MACHINE_LAMP_FEATURE},
    {"89", "8-LP-50", "(S)POT", 8, 50, MACHINE_LAMP_FEATURE},
    {"90", "8-LP-51", "S(P)OT", 8, 51, MACHINE_LAMP_FEATURE},
    {"91", "8-LP-52", "SP(O)T", 8, 52, MACHINE_LAMP_FEATURE},
    {"92", "8-LP-53", "SPO(T)", 8, 53, MACHINE_LAMP_FEATURE},
    {"95", "8-LP-34", "BB ADV RAVEN 1", 8, 34, MACHINE_LAMP_FEATURE},
    {"96", "8-LP-35", "BB ADV RAVEN 2", 8, 35, MACHINE_LAMP_FEATURE},
    {"97", "8-LP-36", "BB ADV RAVEN 3", 8, 36, MACHINE_LAMP_FEATURE},
    {"98", "8-LP-37", "LEFT RAMP BB SPOT", 8, 37, MACHINE_LAMP_FEATURE},
    {"101", "9-LP-25", "RIGHT RAMP SPOT", 9, 25, MACHINE_LAMP_FEATURE},
    {"102", "9-LP-26", "RIGHT RAMP MARILYN", 9, 26, MACHINE_LAMP_FEATURE},
    {"110", "9-LP-46", "LOWER P/F LEFT ORBIT ARROW-R", 9, 46, MACHINE_LAMP_RGB_R},
    {"111", "9-LP-47", "LOWER P/F LEFT ORBIT ARROW-G", 9, 47, MACHINE_LAMP_RGB_G},
    {"112", "9-LP-48", "LOWER P/F LEFT ORBIT ARROW-B", 9, 48, MACHINE_LAMP_RGB_B},
    {"113", "9-LP-49", "LOWER P/F LEFT ORBIT CIRCLE", 9, 49, MACHINE_LAMP_FEATURE},
    {"114", "9-LP-42", "LOWER P/F VUK ARROW-R", 9, 42, MACHINE_LAMP_RGB_R},
    {"115", "9-LP-43", "LOWER P/F VUK ARROW-G", 9, 43, MACHINE_LAMP_RGB_G},
    {"116", "9-LP-44", "LOWER P/F VUK ARROW-B", 9, 44, MACHINE_LAMP_RGB_B},
    {"117", "9-LP-45", "LOWER P/F VUK CIRCLE", 9, 45, MACHINE_LAMP_FEATURE},
    {"118", "9-LP-36", "LOWER P/F RIGHT RAMP ARROW-R", 9, 36, MACHINE_LAMP_RGB_R},
    {"119", "9-LP-37", "LOWER P/F RIGHT RAMP ARROW-G", 9, 37, MACHINE_LAMP_RGB_G},
    {"120", "9-LP-38", "LOWER P/F RIGHT RAMP ARROW-B", 9, 38, MACHINE_LAMP_RGB_B},
    {"121", "9-LP-39", "LOWER P/F RIGHT RAMP CIRCLE", 9, 39, MACHINE_LAMP_FEATURE},
    {"122", "9-LP-33", "LOWER P/F RIGHT ORBIT ARROW-R", 9, 33, MACHINE_LAMP_RGB_R},
    {"123", "9-LP-34", "LOWER P/F RIGHT ORBIT ARROW-G", 9, 34, MACHINE_LAMP_RGB_G},
    {"124", "9-LP-35", "LOWER P/F RIGHT ORBIT ARROW-B", 9, 35, MACHINE_LAMP_RGB_B},
    {"125", "9-LP-32", "LOWER P/F RIGHT ORBIT CIRCLE", 9, 32, MACHINE_LAMP_FEATURE},
    {"129", "9-LP-54", "LOWER P/F LEFT DIGIT-A", 9, 54, MACHINE_LAMP_FEATURE},
    {"130", "9-LP-56", "LOWER P/F LEFT DIGIT-B", 9, 56, MACHINE_LAMP_FEATURE},
    {"131", "9-LP-55", "LOWER P/F LEFT DIGIT-C", 9, 55, MACHINE_LAMP_FEATURE},
    {"132", "9-LP-53", "LOWER P/F LEFT DIGIT-D", 9, 53, MACHINE_LAMP_FEATURE},
    {"133", "9-LP-51", "LOWER P/F LEFT DIGIT-E", 9, 51, MACHINE_LAMP_FEATURE},
    {"134", "9-LP-52", "LOWER P/F LEFT DIGIT-F", 9, 52, MACHINE_LAMP_FEATURE},
    {"135", "9-LP-50", "LOWER P/F LEFT DIGIT-G", 9, 50, MACHINE_LAMP_FEATURE},
    {"137", "9-LP-61", "LOWER P/F RIGHT DIGIT-A", 9, 61, MACHINE_LAMP_FEATURE},
    {"138", "9-LP-63", "LOWER P/F RIGHT DIGIT-B", 9, 63, MACHINE_LAMP_FEATURE},
    {"139", "9-LP-62", "LOWER P/F RIGHT DIGIT-C", 9, 62, MACHINE_LAMP_FEATURE},
    {"140", "9-LP-60", "LOWER P/F RIGHT DIGIT-D", 9, 60, MACHINE_LAMP_FEATURE},
    {"141", "9-LP-58", "LOWER P/F RIGHT DIGIT-E", 9, 58, MACHINE_LAMP_FEATURE},
    {"142", "9-LP-59", "LOWER P/F RIGHT DIGIT-F", 9, 59, MACHINE_LAMP_FEATURE},
    {"143", "9-LP-57", "LOWER P/F RIGHT DIGIT-G", 9, 57, MACHINE_LAMP_FEATURE},
    {"150", "1-LP-1", "COIN DOOR GI", 1, 1, MACHINE_LAMP_GI},
    {"151", "8-LP-0", "BOTTOM GI-WHT", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1", "BOTTOM GI-GRN", 8, 1, MACHINE_LAMP_GI},
    {"154", "9-LP-0", "TOP GI-WHT", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1", "TOP GI-GRN", 9, 1, MACHINE_LAMP_GI},
    {"157", "9-LP-41", "LOWER P/F GI", 9, 41, MACHINE_LAMP_GI},
    {"160", "9-LP-3", "DRAGULA FLASH", 9, 3, MACHINE_LAMP_FLASHER},
    {"161", "9-LP-4", "LILY FLASH", 9, 4, MACHINE_LAMP_FLASHER},
    {"162", "8-LP-49", "SPOT RAMP FLASH", 8, 49, MACHINE_LAMP_FLASHER},
    {"163", "9-LP-6", "GRANDPA FLASH", 9, 6, MACHINE_LAMP_FLASHER},
    {"164", "9-LP-24", "GRANDPA EJECT FLASH", 9, 24, MACHINE_LAMP_FLASHER},
    {"165", "9-LP-5", "HERMAN FLASH", 9, 5, MACHINE_LAMP_FLASHER},
    {"166", "8-LP-48", "HERMAN SPOTLIGHT FLASH", 8, 48, MACHINE_LAMP_FLASHER},
    {"168", "9-LP-19", "LEFT POP FLASH", 9, 19, MACHINE_LAMP_FLASHER},
    {"169", "9-LP-20", "RIGHT POP FLASH", 9, 20, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-21", "BOTTOM POP FLASH", 9, 21, MACHINE_LAMP_FLASHER},
    {"171", "9-LP-22", "POP FLASH", 9, 22, MACHINE_LAMP_FLASHER},
    {"175", "8-LP-6", "LOWER P/F FLASH LEFT", 8, 6, MACHINE_LAMP_FLASHER},
    {"176", "8-LP-7", "LOWER P/F FLASH RIGHT", 8, 7, MACHINE_LAMP_FLASHER},
    {"177", "9-LP-40", "LOWER P/F MACHINE FLASH (X2)", 9, 40, MACHINE_LAMP_FLASHER},
};

/* The coin door rests shut. The two troughs have separate jam optos. */
static const char *const munsters_le_1_28_0_rest_closed[] = {"C24", NULL};

/* Flat 32-byte switch rows. Translation reads the idle byte at
 * array cell + 0x10 + 0xa0 * channel + 0x14. */
static const machine_switch_anchors_t munsters_le_1_28_0_switch_anchors = {
    .switch_array_ptr_va = 0x62029cULL,
    .switch_count_ptr_va = 0x5fbdccULL,
    .channel_idle_base_va = 0x6202c0ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x36cffcULL,
    .translate_switch_va = 0x36db98ULL,
    .switch_ok_gate_va = 0,
    .switch_event_enqueue_va = 0x36dca4ULL,
    .switch_event_dispatch_va = 0x36d900ULL,
    .switch_event_schedule_va = 0x36d86cULL,
};

/* 0x2c37a4 builds the sigevent. Dispatch loads the argument at 0x18eac8. */
static const machine_frame_timer_profile_t munsters_le_1_28_0_frame_timer = {
    .callback_va = 0x2c21a0ULL,
    .callback_argument_va = 0x5fb728ULL,
    .proc_dispatch_va = 0x18eaacULL,
    .verified = 1,
};

/* N6Radium4TextE address point + 39 * 4 references the renderer. */
static const machine_radium_text_profile_t munsters_le_1_28_0_radium_text = {
    .render_va = 0x414310ULL,
    .vtable_address_point_va = 0x54eb70ULL,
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

/* 0x13dfe4 indexes the descriptor array at 0x584e6c. Families 2/4/4
 * resolve through 0x584fd4 to the 520-5319 and 520-6985 pin boards.
 * Group 2 is a 520-5790 QR scanner. The optional cabinet and topper
 * WS descriptors have no master pixels. */
static const machine_nodebus_slot_t munsters_le_1_28_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

static const machine_nodebus_slot_version_t munsters_le_1_28_0_node_versions[] = {
    {1, 1, 33, 0, 1},
    {4, 1, 33, 0, 3},
    {8, 1, 33, 0, 1},
    {9, 1, 33, 0, 1},
};

static const machine_nodebus_lighting_application_t munsters_le_1_28_0_lighting[] = {
    {1, "e68df2dfac4565aa8f51c6686251e96bbd7257bec048a7fcbe19c5ca6d91cec6"},
    {8, "e68df2dfac4565aa8f51c6686251e96bbd7257bec048a7fcbe19c5ca6d91cec6"},
    {9, "e68df2dfac4565aa8f51c6686251e96bbd7257bec048a7fcbe19c5ca6d91cec6"},
};

/* Version transform 0x461428 and reader 0x461c14 return 1.33.0 with
 * type 1 (pin) or 3 (QR). Use the slot tuples for heap-backed records.
 * 0x457c80 clears 32 counters. The increment at 0x4570e8 and status
 * comparison/reset at 0x45da58 use 0x63fda8 + 0x384 + 4 * (slot & 31). */
static const machine_nodebus_profile_t munsters_le_1_28_0_nodebus = {
    .node_record_base_va = 0x5a92c8ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0cULL,
    .node_send_counter_va = 0x64012cULL,
    .firmware_list_head_va = 0x5fce64ULL,
    .node_status_ok_patch_va = 0x239ee8ULL,
    .lpc_chip_vtable_va = 0x508324ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21,
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = munsters_le_1_28_0_nodebus_slots,
    .populated_slot_count = sizeof(munsters_le_1_28_0_nodebus_slots) /
                            sizeof(munsters_le_1_28_0_nodebus_slots[0]),
    .slot_versions = munsters_le_1_28_0_node_versions,
    .slot_version_count = sizeof(munsters_le_1_28_0_node_versions) /
                          sizeof(munsters_le_1_28_0_node_versions[0]),
    .lighting_applications = munsters_le_1_28_0_lighting,
    .lighting_application_count = sizeof(munsters_le_1_28_0_lighting) / sizeof(munsters_le_1_28_0_lighting[0]),
};

/* Row 0 is INVALID. Count writes at 0x3800b0 and 0x38011c use +0x17. */
static const char *const munsters_le_1_28_0_device_names[] = {
    "TROUGH", "AUTO PLUNGER", "TRAP DOOR", "DRAGULA KICKER",
};

static const machine_start_diag_profile_t munsters_le_1_28_0_start_diag = {
    .phase_mask_va = 0x5b2b9eULL,
    .installed_balls_va = 0x553470ULL,
    .device_table_va = 0x56d588ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 4,
    .device_names = munsters_le_1_28_0_device_names,
    .device_name_count = sizeof(munsters_le_1_28_0_device_names) / sizeof(munsters_le_1_28_0_device_names[0]),
    .device_update_va = 0x37fc80ULL,
    .device_increment_va = 0x3800b0ULL,
    .device_decrement_va = 0x38011cULL,
    .device_tick_va = 0x37c2c4ULL,
    .verified = 1,
};

/* 0x18eee4 reserves 0x5a00 bytes for 96 entries with 0x5000-byte
 * stacks. Insertion 0x18ec94 links +0x80/+0x84. The queue header
 * extends through the free-list pointer at +0xd4. */
static const machine_event_queue_profile_t munsters_le_1_28_0_event_queue = {
    .queue_state_va = 0x5b0618ULL,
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

/* All ARM BL callers of the EEPROM query at 0x3ca950. */
static const machine_bl_patch_t munsters_le_1_28_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x206910ULL, 0xeb07100eu},
    {"factory_key_site_2", 0x23ef78ULL, 0xeb062e74u},
    {"factory_key_site_3", 0x27bc1cULL, 0xeb053b4bu},
    {"factory_key_site_4", 0x365f30ULL, 0xeb019286u},
    {"factory_key_site_5", 0x3ae008ULL, 0xeb007250u},
};

/* Three latch callers read +5. The setter stores to +5 at 0x3b57b0. */
static const machine_word_patch_t munsters_le_1_28_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x3b46e8ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x3b50dcULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x3b50e0ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x3b57a8ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Both PNG code-length loads reference 0x640564. Use each decoder's
 * own scratch space for concurrent local-IC image loads. */
static const machine_word_patch_t munsters_le_1_28_0_local_ic_word_patches[] = {
    {"image_cache_idle_retention", 0x21e854ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x222304ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error", 0x222308ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker", 0x21f548ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf", 0x4737e8ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf", 0x473820ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x20cdd0ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x20cddcULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t munsters_le_1_28_0_patch_profile = {
    .factory_config_bl_sites = munsters_le_1_28_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(munsters_le_1_28_0_factory_config_bl_sites) /
                                    sizeof(munsters_le_1_28_0_factory_config_bl_sites[0]),
    .runtime_word_patches = munsters_le_1_28_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(munsters_le_1_28_0_runtime_word_patches) /
                                sizeof(munsters_le_1_28_0_runtime_word_patches[0]),
    .local_ic_word_patches = munsters_le_1_28_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(munsters_le_1_28_0_local_ic_word_patches) /
                                 sizeof(munsters_le_1_28_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* The setup writer at 0x12c520 stores language, state and checksum. */
static const machine_eeprom_marker_repair_t munsters_le_1_28_0_eeprom_marker_repairs[] = {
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

/* Boot 0x206ffc calls the event 0x32 wrapper at 0x381084. Enqueue
 * installs 0x3aae58 via 0x3aaf80. The root tests node completion at
 * 0x23bf30 and scans 0x35..0x44. 0x22cd68 allocates (39 >> 3) + 1
 * bitmap bytes. 0x2a4f18 sets the CHECKED bit. */
static const machine_startup_profile_t munsters_le_1_28_0_startup = {
    .game_sha256 = "5b9e20a5227f31ccaac249ab1a57b18e3a6713c35dffac1b9d15b98d2915b4fd",
    .initialization_entry_va = 0x206cd4ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x23ba78ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x37d7a8ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x37d9e0ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x3aae60ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .node_flags_va = 0x5f3ce0ULL,
    .node_state_va = 0x5f3dc4ULL,
    .boot_complete_va = 0x5b2d78ULL,
    .factory_bitmap_pointer_va = 0x5f3878ULL,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .bitmap_size = 5,
    .verified = 1,
};

const machine_profile_t munsters_le_1_28_0_profile = {
    .switches = munsters_le_1_28_0_switches,
    .switch_count = sizeof(munsters_le_1_28_0_switches) / sizeof(munsters_le_1_28_0_switches[0]),
    .drivers = munsters_le_1_28_0_drivers,
    .driver_count = sizeof(munsters_le_1_28_0_drivers) / sizeof(munsters_le_1_28_0_drivers[0]),
    .lamps = munsters_le_1_28_0_lamps,
    .lamp_count = sizeof(munsters_le_1_28_0_lamps) / sizeof(munsters_le_1_28_0_lamps[0]),
    .rest_closed_switch_ids = munsters_le_1_28_0_rest_closed,
    .profile_id = "MUNSTERS_LE/1.28.0",
    .startup = &munsters_le_1_28_0_startup,
    .game_id = "MUNSTERS_LE",
    .game_version = "1.28.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "The Munsters Premium/LE",
    .game_dir_name = "munsters_le",
    .stern_model_code = "L2",
    .stern_game_number = "500-55L2-01",
    .machine_configuration_code = "L2",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switch_anchors = &munsters_le_1_28_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &munsters_le_1_28_0_frame_timer,
    .radium_text = &munsters_le_1_28_0_radium_text,
    .start_diag = &munsters_le_1_28_0_start_diag,
    .event_queue = &munsters_le_1_28_0_event_queue,
    .nodebus = &munsters_le_1_28_0_nodebus,
    .patches = &munsters_le_1_28_0_patch_profile,
    .eeprom_marker_repairs = munsters_le_1_28_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(munsters_le_1_28_0_eeprom_marker_repairs) /
                                  sizeof(munsters_le_1_28_0_eeprom_marker_repairs[0]),
};
