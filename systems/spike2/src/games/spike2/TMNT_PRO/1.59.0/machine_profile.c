#include "games/spike2/TMNT_PRO/1.59.0/machine_profile.h"

/* TMNT_PRO/1.59.0 reviewed inventory; qualification remains in progress.
 * Source ELF master RVA0x6278ac; retained inventory/master-census.json.
 * Pro service manual780-50Q5-00 / game500-55Q5-01:
 * drivers p12, switches pp14-16, lamps pp18-21. All manual addresses agree.
 * Physical node census0,1,8,9 (p11); extension boards are not separate nodes.
 * 2026-10-09 exact-image census confirms F9/FC and 11 traffic at 1,4,8,9.
 * Headless runs reach saved attract, video/audio and offline Ball 1 scoring.
 * Nonzero FF send-count echoes retained for nodes 1,8,9 before/after Start.
 * Per-slot firmware readback and physical VPX mechanisms remain separate gates.
 * Excluded14 topper lamps (candidate node10 and duplicate ID200) and Eyeball
 * Servo30 until optional topology/wire mapping is proven.
 * No rest_closed_switch_ids derived: no dedicated home/position inputs identified.
 */

static const machine_switch_t tmnt_pro_1_59_0_switches[] = {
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
    {"93", "1-SW-8", "TICKET NOTCH", 1, 8, 35},
    {"83", "1-SW-11", "START BUTTON", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"84", "1-SW-12", "TOURNAMENT START BUTTON", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"91", "1-SW-14", "TILT PENDULUM", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"86", "1-SW-16", "LEFT COIN", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"88", "1-SW-17", "CENTER COIN", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"87", "1-SW-18", "RIGHT COIN", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"89", "1-SW-19", "FOURTH COIN", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"90", "1-SW-20", "FIFTH COIN", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"92", "1-SW-21", "SIXTH COIN", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"94", "1-SW-22", "SLAM TILT", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"41", "8-SW-0", "CENTER RAMP TARGET", 8, 0, 46},
    {"55", "8-SW-1", "RIGHT RAMP ENTER", 8, 1, 47},
    {"36", "8-SW-2", "LEFT RAMP LEFT TARGET", 8, 2, 48},
    {"37", "8-SW-3", "LEFT RAMP RIGHT TARGET", 8, 3, 49},
    {"29", "8-SW-8", "LOWER LOCK 1", 8, 8, 50},
    {"46", "8-SW-10", "UPPER LOCK 1", 8, 10, 51},
    {"47", "8-SW-11", "UPPER LOCK 2", 8, 11, 52},
    {"48", "8-SW-12", "UPPER LOCK 3", 8, 12, 53},
    {"23", "8-SW-14", "UP LEFT FLIPPER EOS", 8, 14, 54},
    {"43", "8-SW-15", "SPINNER", 8, 15, 55},
    {"11", "8-SW-16", "LEFT FLIPPER EOS", 8, 16, 56},
    {"1", "8-SW-17", "LEFT OUTLANE", 8, 17, 57},
    {"2", "8-SW-18", "LEFT RETURN LANE-LEFT", 8, 18, 58},
    {"5", "8-SW-19", "RIGHT RETURN LANE", 8, 19, 59},
    {"6", "8-SW-20", "RIGHT OUTLANE", 8, 20, 60},
    {"3", "8-SW-21", "LEFT RETURN LANE-RIGHT", 8, 21, 61},
    {"28", "8-SW-22", "LEFT BANK TARGET (2X)", 8, 22, 62},
    {"31", "8-SW-23", "RIGHT BANK TARGET (2X)", 8, 23, 63},
    {"10", "8-SW-24", "RIGHT FLIPPER BUTTON", 8, 24, 64, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "LEFT FLIPPER BUTTON", 8, 25, 65, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "9-SW-27", "UPPER SHOOTER LANE", 9, 27, 66},
    {"13", "8-SW-27", "UP LEFT FLIPPER BUTTON", 8, 27, 67, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_LEFT},
    {"22", "8-SW-28", "SHOOTER LANE", 8, 28, 68},
    {"8", "8-SW-29", "RIGHT SLINGSHOT", 8, 29, 69},
    {"7", "8-SW-30", "LEFT SLINGSHOT", 8, 30, 70},
    {"12", "8-SW-31", "RIGHT FLIPPER EOS", 8, 31, 71},
    {"15", "8-SW-32", "TROUGH 6", 8, 32, 72},
    {"16", "8-SW-33", "TROUGH 5", 8, 33, 73},
    {"17", "8-SW-34", "TROUGH 4", 8, 34, 74},
    {"18", "8-SW-35", "TROUGH 3", 8, 35, 75},
    {"19", "8-SW-36", "TROUGH 2", 8, 36, 76},
    {"20", "8-SW-37", "TROUGH 1", 8, 37, 77},
    {"21", "8-SW-38", "TROUGH JAM", 8, 38, 78},
    {"40", "9-SW-16", "LOWER POP TARGET", 9, 16, 79},
    {"62", "9-SW-17", "LEFT ORBIT", 9, 17, 80},
    {"63", "9-SW-18", "RIGHT ORBIT", 9, 18, 81},
    {"56", "9-SW-19", "RAMP RIGHT EXIT", 9, 19, 82},
    {"66", "9-SW-21", "LEFT TOP LANE", 9, 21, 83},
    {"67", "9-SW-22", "RIGHT TOP LANE", 9, 22, 84},
    {"64", "9-SW-23", "CENTER LOOP", 9, 23, 85},
    {"50", "9-SW-24", "LEFT RAMP ENTER OPTO", 9, 24, 86},
    {"51", "9-SW-25", "LEFT RAMP EXIT OPTO", 9, 25, 87},
    {"53", "9-SW-26", "CENTER RAMP EXIT OPTO", 9, 26, 88},
    {"69", "9-SW-28", "LEFT POP BUMPER", 9, 28, 89},
    {"70", "9-SW-29", "RIGHT POP BUMPER", 9, 29, 90},
    {"71", "9-SW-30", "BOTTOM POP BUMPER", 9, 30, 91},
    {"39", "9-SW-31", "UPPER POP TARGET", 9, 31, 92},
    /* Firmware-only callout100, type5: not in 2020 Pro manual; no rest-closed claim. */
    {"100", "9-SW-3", "RAMP STOPPER CB", 9, 3, 93},
};

static const machine_driver_t tmnt_pro_1_59_0_drivers[] = {
    {"1", "8-DR-1",  "TROUGH", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4",  "AUTO PLUNGER", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5",  "LEFT FLIPPER", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0",  "RIGHT FLIPPER", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3",  "LEFT SLINGSHOT", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2",  "RIGHT SLINGSHOT", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0",  "SHAKER MOTOR", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6",  "UPPER LEFT FLIPPER", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7",  "LOWER LOCK", 8, 7, MACHINE_DRIVER_COIL},
    {"10", "8-DR-8",  "UPPER LOCK", 8, 8, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2",  "LEFT POP BUMPER", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3",  "RIGHT POP BUMPER", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-4",  "BOTTOM POP BUMPER", 9, 4, MACHINE_DRIVER_COIL},
    {"14", "9-DR-5",  "PIZZA MOTOR", 9, 5, MACHINE_DRIVER_MOTOR},
    {"15", "9-DR-6",  "PIZZA MAGNET", 9, 6, MACHINE_DRIVER_MAGNET},
    {"19", "9-DR-1",  "UP POST", 9, 1, MACHINE_DRIVER_COIL},
    {"20", "9-DR-8",  "VAN POST", 9, 8, MACHINE_DRIVER_COIL},
    {"23", "9-DR-0",  "RAMP LOCK", 9, 0, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2",  "COIN METER", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3",  "TICKET METER", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4",  "TICKET DISPENSER", 1, 4, MACHINE_DRIVER_DIGITAL},
};

static const machine_lamp_t tmnt_pro_1_59_0_lamps[] = {
    /* Firmware backbox GI, group4/position0; manual has no output callout. */
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "COIN ENABLE", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "START BUTTON", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "TOURNAMENT START", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "LOCKDOWN BUTTON-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "LOCKDOWN BUTTON-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "LOCKDOWN BUTTON-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-3",  "LEFT OUTLANE", 8, 3, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-6",  "LEFT RETURN LANE LEFT-R", 8, 6, MACHINE_LAMP_RGB_R},
    {"13", "8-LP-5",  "LEFT RETURN LANE LEFT-G", 8, 5, MACHINE_LAMP_RGB_G},
    {"14", "8-LP-4",  "LEFT RETURN LANE LEFT-B", 8, 4, MACHINE_LAMP_RGB_B},
    {"15", "9-LP-20",  "LEFT RETURN LANE RIGHT", 9, 20, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-55",  "RIGHT RETURN LANE-R", 8, 55, MACHINE_LAMP_RGB_R},
    {"17", "8-LP-56",  "RIGHT RETURN LANE-G", 8, 56, MACHINE_LAMP_RGB_G},
    {"18", "8-LP-57",  "RIGHT RETURN LANE-B", 8, 57, MACHINE_LAMP_RGB_B},
    {"19", "8-LP-58",  "RIGHT OUTLANE", 8, 58, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-11",  "TEAM UP-R", 8, 11, MACHINE_LAMP_RGB_R},
    {"23", "8-LP-12",  "TEAM UP-G", 8, 12, MACHINE_LAMP_RGB_G},
    {"24", "8-LP-13",  "TEAM UP-B", 8, 13, MACHINE_LAMP_RGB_B},
    {"25", "8-LP-14",  "SHOOT AGAIN", 8, 14, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-10",  "EPISODE 6", 8, 10, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-8",  "EPISODE 2", 8, 8, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-16",  "EPISODE 4", 8, 16, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-17",  "EPISODE 3", 8, 17, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-18",  "EPISODE 1", 8, 18, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-19",  "EPISODE 8", 8, 19, MACHINE_LAMP_FEATURE},
    {"34", "9-LP-53",  "EPISODE 5", 9, 53, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-20",  "EPISODE 7", 8, 20, MACHINE_LAMP_FEATURE},
    {"36", "9-LP-54",  "FINAL BATTLE", 9, 54, MACHINE_LAMP_FEATURE},
    {"39", "9-LP-8",  "SPLINTER-R", 9, 8, MACHINE_LAMP_RGB_R},
    {"40", "9-LP-9",  "SPLINTER-G", 9, 9, MACHINE_LAMP_RGB_G},
    {"41", "9-LP-10",  "SPLINTER-B", 9, 10, MACHINE_LAMP_RGB_B},
    {"42", "9-LP-16",  "(L)AIR", 9, 16, MACHINE_LAMP_FEATURE},
    {"43", "9-LP-17",  "L(A)IR", 9, 17, MACHINE_LAMP_FEATURE},
    {"44", "9-LP-18",  "LA(I)R", 9, 18, MACHINE_LAMP_FEATURE},
    {"45", "9-LP-19",  "LAI(R)", 9, 19, MACHINE_LAMP_FEATURE},
    {"48", "9-LP-13",  "LEONARDO-R", 9, 13, MACHINE_LAMP_RGB_R},
    {"49", "9-LP-14",  "LEONARDO-G", 9, 14, MACHINE_LAMP_RGB_G},
    {"50", "9-LP-15",  "LEONARDO-B", 9, 15, MACHINE_LAMP_RGB_B},
    {"51", "9-LP-12",  "TRAINING", 9, 12, MACHINE_LAMP_FEATURE},
    {"52", "9-LP-11",  "JACKPOTO GRANDE", 9, 11, MACHINE_LAMP_FEATURE},
    {"55", "8-LP-21",  "SHREDDER-R", 8, 21, MACHINE_LAMP_RGB_R},
    {"56", "8-LP-22",  "SHREDDER-G", 8, 22, MACHINE_LAMP_RGB_G},
    {"57", "8-LP-23",  "SHREDDER-B", 8, 23, MACHINE_LAMP_RGB_B},
    {"58", "8-LP-24",  "FOOT COMBO 1", 8, 24, MACHINE_LAMP_FEATURE},
    {"59", "8-LP-25",  "TURTLE POWER MULTIBALL", 8, 25, MACHINE_LAMP_FEATURE},
    {"62", "8-LP-40",  "APRIL-R", 8, 40, MACHINE_LAMP_RGB_R},
    {"63", "8-LP-41",  "APRIL-G", 8, 41, MACHINE_LAMP_RGB_G},
    {"64", "8-LP-42",  "APRIL-B", 8, 42, MACHINE_LAMP_RGB_B},
    {"65", "8-LP-47",  "(A)PRIL", 8, 47, MACHINE_LAMP_FEATURE},
    {"66", "8-LP-46",  "A(P)RIL", 8, 46, MACHINE_LAMP_FEATURE},
    {"67", "8-LP-45",  "AP(R)IL", 8, 45, MACHINE_LAMP_FEATURE},
    {"68", "8-LP-44",  "APR(I)L", 8, 44, MACHINE_LAMP_FEATURE},
    {"69", "8-LP-43",  "APRI(L)", 8, 43, MACHINE_LAMP_FEATURE},
    {"75", "8-LP-62",  "TURTLE LEONARDO", 8, 62, MACHINE_LAMP_FEATURE},
    {"74", "8-LP-61",  "TURTLE DONATELLO", 8, 61, MACHINE_LAMP_FEATURE},
    {"73", "8-LP-60",  "TURTLE RAPHEAL", 8, 60, MACHINE_LAMP_FEATURE},
    {"72", "8-LP-59",  "TURTLE MICHEALANGELO", 8, 59, MACHINE_LAMP_FEATURE},
    {"78", "9-LP-55",  "BEBOP-R", 9, 55, MACHINE_LAMP_RGB_R},
    {"79", "9-LP-56",  "BEBOP-G", 9, 56, MACHINE_LAMP_RGB_G},
    {"80", "9-LP-57",  "BEBOP-B", 9, 57, MACHINE_LAMP_RGB_B},
    {"81", "9-LP-58",  "LEFT ORBIT TRAINING", 9, 58, MACHINE_LAMP_FEATURE},
    {"82", "9-LP-59",  "LEFT ORBIT WEAPON-R", 9, 59, MACHINE_LAMP_RGB_R},
    {"83", "9-LP-60",  "LEFT ORBIT WEAPON-G", 9, 60, MACHINE_LAMP_RGB_G},
    {"84", "9-LP-61",  "LEFT ORBIT WEAPON-B", 9, 61, MACHINE_LAMP_RGB_B},
    {"87", "9-LP-21",  "LEFT RAMP LEFT X", 9, 21, MACHINE_LAMP_FEATURE},
    {"88", "9-LP-25",  "LEFT RAMP RIGHT X", 9, 25, MACHINE_LAMP_FEATURE},
    {"91", "9-LP-22",  "RAPHAEL-R", 9, 22, MACHINE_LAMP_RGB_R},
    {"92", "9-LP-23",  "RAPHAEL-G", 9, 23, MACHINE_LAMP_RGB_G},
    {"93", "9-LP-24",  "RAPHAEL-B", 9, 24, MACHINE_LAMP_RGB_B},
    {"96", "9-LP-32",  "MICHAEL-R", 9, 32, MACHINE_LAMP_RGB_R},
    {"97", "9-LP-33",  "MICHAEL-G", 9, 33, MACHINE_LAMP_RGB_G},
    {"98", "9-LP-34",  "MICHAEL-B", 9, 34, MACHINE_LAMP_RGB_B},
    {"99", "9-LP-35",  "EXTRA BALL", 9, 35, MACHINE_LAMP_FEATURE},
    {"100", "9-LP-6",  "PIZZA TOPPING", 9, 6, MACHINE_LAMP_FEATURE},
    {"101", "9-LP-36",  "NINJA PIZZA PARLOR", 9, 36, MACHINE_LAMP_FEATURE},
    {"102", "9-LP-26",  "START EPISODE-R", 9, 26, MACHINE_LAMP_RGB_R},
    {"103", "9-LP-27",  "START EPISODE-G", 9, 27, MACHINE_LAMP_RGB_G},
    {"104", "9-LP-28",  "START EPISODE-B", 9, 28, MACHINE_LAMP_RGB_B},
    {"105", "9-LP-29",  "2X PLAYFIELD", 9, 29, MACHINE_LAMP_FEATURE},
    {"108", "8-LP-29",  "DONATELLO-R", 8, 29, MACHINE_LAMP_RGB_R},
    {"109", "8-LP-30",  "DONATELLO-G", 8, 30, MACHINE_LAMP_RGB_G},
    {"110", "8-LP-31",  "DONATELLO-B", 8, 31, MACHINE_LAMP_RGB_B},
    {"111", "8-LP-32",  "FOOT COMBO 2", 8, 32, MACHINE_LAMP_FEATURE},
    {"112", "8-LP-33",  "FOOT COMBO 3", 8, 33, MACHINE_LAMP_FEATURE},
    {"113", "8-LP-34",  "WEAPON-R", 8, 34, MACHINE_LAMP_RGB_R},
    {"114", "8-LP-35",  "WEAPON-G", 8, 35, MACHINE_LAMP_RGB_G},
    {"115", "8-LP-36",  "WEAPON-B", 8, 36, MACHINE_LAMP_RGB_B},
    {"118", "8-LP-26",  "PIZZA SLICE", 8, 26, MACHINE_LAMP_FEATURE},
    {"119", "8-LP-27",  "ADD TIME", 8, 27, MACHINE_LAMP_FEATURE},
    {"122", "9-LP-40",  "KRANG-R", 9, 40, MACHINE_LAMP_RGB_R},
    {"123", "9-LP-41",  "KRANG-G", 9, 41, MACHINE_LAMP_RGB_G},
    {"124", "9-LP-42",  "KRANG-B", 9, 42, MACHINE_LAMP_RGB_B},
    {"125", "9-LP-43",  "FOOT COMBO 2 LOOP", 9, 43, MACHINE_LAMP_FEATURE},
    {"126", "9-LP-44",  "MONDO JACKPOT-R", 9, 44, MACHINE_LAMP_RGB_R},
    {"127", "9-LP-45",  "MONDO JACKPOT-G", 9, 45, MACHINE_LAMP_RGB_G},
    {"128", "9-LP-46",  "MONDO JACKPOT-B", 9, 46, MACHINE_LAMP_RGB_B},
    {"131", "8-LP-48",  "ROCKSTEADY-R", 8, 48, MACHINE_LAMP_RGB_R},
    {"132", "8-LP-49",  "ROCKSTEADY-G", 8, 49, MACHINE_LAMP_RGB_G},
    {"133", "8-LP-50",  "ROCKSTEADY-B", 8, 50, MACHINE_LAMP_RGB_B},
    {"134", "8-LP-51",  "RIGHT ORBIT TRAINING", 8, 51, MACHINE_LAMP_FEATURE},
    {"135", "8-LP-52",  "RIGHT ORBIT WEAPON-R", 8, 52, MACHINE_LAMP_RGB_R},
    {"136", "8-LP-53",  "RIGHT ORBIT WEAPON-G", 8, 53, MACHINE_LAMP_RGB_G},
    {"137", "8-LP-54",  "RIGHT ORBIT WEAPON-B", 8, 54, MACHINE_LAMP_RGB_B},
    {"140", "9-LP-38",  "TOP LANE LEFT", 9, 38, MACHINE_LAMP_FEATURE},
    {"141", "9-LP-39",  "TOP LANE RIGHT", 9, 39, MACHINE_LAMP_FEATURE},
    {"150", "1-LP-1",  "COIN DOOR GI", 1, 1, MACHINE_LAMP_GI},
    {"151", "8-LP-0",  "BOTTOM GI-RED(X6)", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1",  "BOTTOM GI-WHT(X11)", 8, 1, MACHINE_LAMP_GI},
    {"153", "8-LP-2",  "BOTTOM GI-GRN(X6)", 8, 2, MACHINE_LAMP_GI},
    {"154", "9-LP-0",  "TOP GI-RED(X7)", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1",  "TOP GI-WHT(X15)", 9, 1, MACHINE_LAMP_GI},
    {"156", "9-LP-2",  "TOP GI-GRN(X5)", 9, 2, MACHINE_LAMP_GI},
    {"160", "9-LP-3",  "LEFT POP BUMPER", 9, 3, MACHINE_LAMP_FEATURE},
    {"161", "9-LP-4",  "RIGHT POP BUMPER", 9, 4, MACHINE_LAMP_FEATURE},
    {"162", "9-LP-5",  "BOTTOM POP BUMPER", 9, 5, MACHINE_LAMP_FEATURE},
    {"163", "9-LP-7",  "POP FLASH", 9, 7, MACHINE_LAMP_FLASHER},
    {"165", "9-LP-30",  "LEFT RAMP FLASH", 9, 30, MACHINE_LAMP_FLASHER},
    {"168", "8-LP-39",  "RIGHT RAMP FLASH", 8, 39, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-37",  "VAN FLASH", 9, 37, MACHINE_LAMP_FLASHER},
    {"172", "9-LP-47",  "LEFT ORBIT FLASH", 9, 47, MACHINE_LAMP_FLASHER},
    {"173", "8-LP-63",  "RIGHT ORBIT FLASH", 8, 63, MACHINE_LAMP_FLASHER},
    {"174", "8-LP-37",  "PIZZA FLASH LEFT", 8, 37, MACHINE_LAMP_FLASHER},
    {"175", "8-LP-38",  "PIZZA FLASH RIGHT", 8, 38, MACHINE_LAMP_FLASHER},
    {"176", "8-LP-28",  "COWABUNGA DUDE FLASH", 8, 28, MACHINE_LAMP_FLASHER},
    {"177", "8-LP-7",  "LAIR FLASH", 8, 7, MACHINE_LAMP_FLASHER},
    {"178", "8-LP-9",  "UPPER FLIPPER FLASH", 8, 9, MACHINE_LAMP_FLASHER},
    {"179", "8-LP-15",  "RIGHT SLING FLASH", 8, 15, MACHINE_LAMP_FLASHER},
    {"182", "9-LP-49",  "LEFT RAMP TRAINING", 9, 49, MACHINE_LAMP_FEATURE},
    {"184", "9-LP-62",  "RIGHT RAMP TRAINING", 9, 62, MACHINE_LAMP_FEATURE},
};

/* TMNT_PRO/1.59.0 static derivation, exact ELF SHA256
 * 1ef5f146275ede3cfff2d0d884a2f1a98ef0099703a8a3b418b22367a4423f91.
 * All addresses are native ELF RVAs, not file offsets or BN rebased VAs.
 * Independently controlled against GODZILLA_LE/1.15.0 and (timer/switches)
 * TMNT_LE/1.59.0. This is static evidence, not boot/qualification evidence. */
static const machine_switch_anchors_t tmnt_pro_1_59_0_switch_anchors = {
    .switch_array_ptr_va = 0x64f0a4ULL,
    .switch_count_ptr_va = 0x653940ULL,
    .channel_idle_base_va = 0x64f0c8ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x15fd84ULL,
    .translate_switch_va = 0x160920ULL,
    .switch_ok_gate_va = 0,
    .switch_event_enqueue_va = 0x160a2cULL,
    .switch_event_dispatch_va = 0x160688ULL,
    .switch_event_schedule_va = 0x1605f4ULL,
};

/* Unique callback twin; exact target timer_create setup stores this callback
 * and argument in sigevent at 0x200ef4..0x200f14. Dispatcher independently
 * materializes the same argument. Confirm again through TIMER_TRACE at boot. */
static const machine_frame_timer_profile_t tmnt_pro_1_59_0_frame_timer = {
    .callback_va = 0x1ff8f0ULL,
    .callback_argument_va = 0x650ed0ULL,
    .proc_dispatch_va = 0x32e184ULL,
    .verified = 1,
};

/* _ZTVN6Radium4TextE symbol is 0x5ea248; address point +8.
 * Slot 41 measured from symbol (39 from address point) is 0x4865a8.
 * Whole 0x468-byte render body matches Godzilla's masked body, including
 * both branches beyond its first early return. */
static const machine_radium_text_profile_t tmnt_pro_1_59_0_radium_text = {
    .render_va = 0x4865a8ULL,
    .vtable_address_point_va = 0x5ea250ULL,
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

/* State pointer agrees in four independent SDK twins. Allocator at
 * 0x32e5bc explicitly advances entries by 0xf0, unlike Godzilla's 0x140.
 * dc is the diagnostic state read extent, not sizeof the whole SDK object. */
static const machine_event_queue_profile_t tmnt_pro_1_59_0_event_queue = {
    .queue_state_va = 0x6c49b8ULL,
    .queue_state_size = 0xdc,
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

/* Phase address independently reconstructed from 105 unique instruction
 * windows; installed count from two SDK getter/cap twins. Device table uses
 * stride0x28 and bound cell0x510c0c=5: row0 INVALID, rows1..4 TROUGH,
 * AUTO PLUNGER, UPPER LOCK, LOWER LOCK. Update body changed versus Godzilla;
 * its entry and count commits are identified from shared control-flow blocks
 * and exact +0x17 increment/decrement stores, not an assumed global delta. */
static const machine_start_diag_profile_t tmnt_pro_1_59_0_start_diag = {
    .phase_mask_va = 0x6c77daULL,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x5eeef0ULL,
    .device_table_va = 0x60ab30ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 4,
    .device_update_va = 0x16c594ULL,
    .device_increment_va = 0x16c9c4ULL,
    .device_decrement_va = 0x16ca30ULL,
    .device_tick_va = 0x168bd8ULL,
    .verified = 1,
};

/* Pro manual nodes plus IC QR reader. Exact guest addresses 1,4,8,9 with
 * F9/FC and normal 11 traffic; all other slots receive probes only.
 * Nodes 1,8,9 classify as status 2 with chip 042d502b. */
static const machine_nodebus_slot_t tmnt_pro_1_59_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042d502bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042d502bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042d502bu, NODEBUS_SLOT_ROLE_PINNODE},
};
/* Exact loaded HEX metadata, read through the public guest-memory API:
 * pinnode-LPC1112_101 type1/version1.33.0; node4-LPC1124_303 type3/1.33.0.
 * The same reader reproduced all five committed Maiden1.18 slot versions.
 * The generic ELF-span reader stops at stage4 because these linked records
 * live on the guest heap; pin the measured replies without changing that
 * shared reader. CPU0 keeps its separate netbridge/global fallback. */
static const machine_nodebus_slot_version_t tmnt_pro_1_59_0_node_versions[] = {
    {1, 1, 33, 0, 1},
    {4, 1, 33, 0, 3},
    {8, 1, 33, 0, 1},
    {9, 1, 33, 0, 1},
};
/* TMNT_PRO/1.59.0 exact ELF SHA256
 * 1ef5f146275ede3cfff2d0d884a2f1a98ef0099703a8a3b418b22367a4423f91.
 * Static derivation controls: GODZILLA_LE/1.15.0 and TMNT_LE/1.59.0.
 * Topology/firmware/serial fields intentionally supplied by separate evidence.
 * This fragment is not a complete profile or proof of successful runtime boot. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t tmnt_pro_1_59_0_nodebus = {
    /* Two reader twins and live nodes 1,8,9 agree with base+slot*e0. */
    .node_record_base_va = 0x6c7b88ULL,
    .node_record_stride = 0xe0ULL,
    /* Accessor413f7c skips inactive +0xc records up to slot32; complete
     * 6c-byte body matches Maiden1.18 accessor1e3acc and its committed base. */
    .node_record_active_off = 0x0cULL,
    /* 0x80-byte clear at 0x4c9f18 resolves directly to this RVA; the
     * send loop at 0x4c9380 increments base 0x6e6d58 + slot*4 + 0x384.
     * Status validator compares/reset this same entry at 0x4cfcf8/0x4cfd08.
     * Godzilla control reproduces committed 0x84d6e4. Live FF replies carry
     * nonzero counts after attract/Start without continual CoilConfig resends. */
    .node_send_counter_va = 0x6e70dcULL,
    /* Full classifier through all branches, 0x320 masked bytes from
     * 0x420458, equals Godzilla 0x3b91ac and TMNT_LE 0x1a1440. */
    .node_status_ok_patch_va = 0x420708ULL,
    .firmware_list_head_va = 0x6ceef8ULL,
    /* All 28 chip-id/key2 columns and the following sentinel match controls. */
    .lpc_chip_vtable_va = 0x59b928ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21,
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = tmnt_pro_1_59_0_nodebus_slots,
    .populated_slot_count = sizeof(tmnt_pro_1_59_0_nodebus_slots) /
                            sizeof(tmnt_pro_1_59_0_nodebus_slots[0]),
    .slot_versions = tmnt_pro_1_59_0_node_versions,
    .slot_version_count = sizeof(tmnt_pro_1_59_0_node_versions) /
                          sizeof(tmnt_pro_1_59_0_node_versions[0]),
    .runtime_offsets_verified = 1,
};

/* Public query 0x302900: unique 20-instruction twin of Godzilla 0x2d7ab8
 * and TMNT_LE 0x433cc4, EEPROM read slave0x50/offset0x40/length0xc0.
 * Full executable-segment BL scan reproduces both committed reference sets
 * before enumerating these five exact-target callers. */
static const machine_bl_patch_t tmnt_pro_1_59_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x1e5814ULL, 0xeb047439u},
    {"factory_key_site_2", 0x26d564ULL, 0xeb0254e5u},
    {"factory_key_site_3", 0x2812e4ULL, 0xeb020585u},
    {"factory_key_site_4", 0x2cf890ULL, 0xeb00cc1au},
    {"factory_key_site_5", 0x30d6f4ULL, 0xebffd481u},
};

/* Boot gate 0x3e9540 is a unique 44-insn twin of TMNT_LE 0x3b02d4;
 * its countdown loop calls latch0x272b58 at +0x18, not one of three same-shape
 * decoys. Sequence and setter cross-checked from that owner's call graph;
 * setter0x273984 has an edited tail (6/7 chunk windows,130/174 head insns).
 * Actual failing path has mov r3,#1; strb r3,[r4,#5] at 0x273c18/0x273c20. */
static const machine_word_patch_t tmnt_pro_1_59_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x272b58ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x27354cULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x273550ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x273c18ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Full 0xb0-byte query body matches the Godzilla control. These notification
 * changes apply only to a locally connected session, never forced offline. */
static const machine_word_patch_t tmnt_pro_1_59_0_local_ic_word_patches[] = {
    /* Complete preload/worker/reclaim bodies (ab0/6d4/214 bytes) match both
     * Deadpool1.16 and Maiden1.18; all internal branch destinations agree.
     * Publish pending=1,error=0, wake through normal shutdown/mutex handling,
     * and retain unused cache entries for 8960 frame ticks.
     * Concurrent PNG workers must use per-zbuf code-length scratch: the full
     * 210-byte compute_huffman_codes body uses global6e7514 twice; r5+20 is
     * dead until final z_length/z_distance construction. Keep all six together.
     * These rows only apply to local-IC mode; forced offline preserves code. */
    {"image_cache_idle_retention",       0x304670ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x308120ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error",     0x308124ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker",  0x305364ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf",    0x4e5a80ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf",   0x4e5ab8ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x42b820ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x42b82cULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t tmnt_pro_1_59_0_patch_profile = {
    .factory_config_bl_sites = tmnt_pro_1_59_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(tmnt_pro_1_59_0_factory_config_bl_sites) /
                                    sizeof(tmnt_pro_1_59_0_factory_config_bl_sites[0]),
    .runtime_word_patches = tmnt_pro_1_59_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(tmnt_pro_1_59_0_runtime_word_patches) /
                                sizeof(tmnt_pro_1_59_0_runtime_word_patches[0]),
    .local_ic_word_patches = tmnt_pro_1_59_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(tmnt_pro_1_59_0_local_ic_word_patches) /
                                sizeof(tmnt_pro_1_59_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* EEPROM writer 0x30e698: unique 35-insn twin of Godzilla0x3ffcb4.
 * Target explicitly writes slave0x50/offset0x140/length4, second payload
 * byte2 and complement of uint16 sum of first two bytes. Repairs an existing
 * incomplete marker only; does not mark virgin state commissioned. */
static const machine_eeprom_marker_repair_t tmnt_pro_1_59_0_eeprom_marker_repairs[] = {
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

/* Exact-image static startup witnesses; qualification is recorded in STARTUP_READINESS.md.
 * See STARTUP_READINESS.md. Completion requires witnessed normal return. */
static const machine_startup_profile_t tmnt_pro_1_59_0_startup = {
    .game_sha256 = "1ef5f146275ede3cfff2d0d884a2f1a98ef0099703a8a3b418b22367a4423f91",
    .initialization_entry_va = 0x30dab8ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x422298ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x16a0bcULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x16a2f4ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x3f4344ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x6cb7c0ULL,
    .node_state_va = 0x6cb8a4ULL,
    .boot_complete_va = 0x6c3da0ULL,
    .factory_bitmap_pointer_va = 0x6c73c4ULL,
    .bitmap_size = 6,
    .verified = 1,
};

const machine_profile_t tmnt_pro_1_59_0_profile = {
    .profile_id = "TMNT_PRO/1.59.0",
    .startup = &tmnt_pro_1_59_0_startup,
    .game_id = "TMNT_PRO",
    .game_version = "1.59.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Teenage Mutant Ninja Turtles Pro",
    .game_dir_name = "turtles_pro",
    /* Pro manual identity agrees with exact-game Q5 IC broadcast. */
    .stern_model_code = "Q5",
    .stern_game_number = "500-55Q5-01",
    .machine_configuration_code = "Q5",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = tmnt_pro_1_59_0_switches,
    .switch_count = sizeof(tmnt_pro_1_59_0_switches) / sizeof(tmnt_pro_1_59_0_switches[0]),
    .drivers = tmnt_pro_1_59_0_drivers,
    .driver_count = sizeof(tmnt_pro_1_59_0_drivers) / sizeof(tmnt_pro_1_59_0_drivers[0]),
    .lamps = tmnt_pro_1_59_0_lamps,
    .lamp_count = sizeof(tmnt_pro_1_59_0_lamps) / sizeof(tmnt_pro_1_59_0_lamps[0]),
    .switch_anchors = &tmnt_pro_1_59_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &tmnt_pro_1_59_0_frame_timer,
    .radium_text = &tmnt_pro_1_59_0_radium_text,
    .nodebus = &tmnt_pro_1_59_0_nodebus,
    .patches = &tmnt_pro_1_59_0_patch_profile,
    .eeprom_marker_repairs = tmnt_pro_1_59_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(tmnt_pro_1_59_0_eeprom_marker_repairs) /
                                sizeof(tmnt_pro_1_59_0_eeprom_marker_repairs[0]),
    .start_diag = &tmnt_pro_1_59_0_start_diag,
    .event_queue = &tmnt_pro_1_59_0_event_queue,
};
