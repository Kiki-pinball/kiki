/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

/* AEROSMITH_LE/1.16.0 — Spike-2 new-family profile (fail-closed).
 *
 * Every runtime VA here is an RVA (image base 0x0; runtime adds game_base).
 * Every derivation reproduced Godzilla LE 1.15.0's committed values as a
 * positive control before it was trusted on this binary.
 *
 * Static analysis plus the official LE/Premium manual provide identity,
 * inventories, switch/event, Radium-text and nodebus anchors. A live run
 * supplied the frame timer, corroborated driver addressing, commissioned the
 * declared topology, and reached a correctly rendered attract mode. Firmware
 * UI placement is unavailable: this older binary has no image labels or marker
 * coordinates. Runtime-only identity/version details remain fail-closed where
 * the available run did not emit them. */
#include "games/spike2/AEROSMITH_LE/1.16.0/machine_profile.h"

#include <stdint.h>

/* Firmware device-test inventory from the exact Aerosmith LE 1.16.0 ELF.
 * The manual's Switch Reference uses the same node/bit addresses, and the
 * active attract run independently emitted driver traffic on nodes 1/8/9/10
 * at these addresses, so this title needs no playfield-node correction. */
static const machine_switch_t aerosmith_le_1_16_0_switches[] = {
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
    {"C17", "0-SW-16", "Headphone Detect", 0, 16, 101},
    {"C18", "0-SW-17", "Headphone Kit Cable Detect", 0, 17, 102},
    {"C19", "0-SW-18", "VOLUME ENCODER 1", 0, 18, 103},
    {"C20", "0-SW-19", "VOLUME ENCODER 2", 0, 19, 104},
    {"C24", "0-SW-23", "COIN DOOR INTERLOCK", 0, 23, 29},
    {"70", "1-SW-2", "LOCKDOWN BUTTON", 1, 2, 30, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"83", "1-SW-8", "TICKET NOTCH", 1, 8, 31},
    {"73", "1-SW-11", "START BUTTON", 1, 11, 32, MACHINE_SWITCH_ROLE_START},
    {"74", "1-SW-12", "TOURNAMENT START BUTTON", 1, 12, 33, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"81", "1-SW-14", "TILT PENDULUM", 1, 14, 34, MACHINE_SWITCH_ROLE_TILT},
    {"76", "1-SW-16", "LEFT COIN", 1, 16, 35, MACHINE_SWITCH_ROLE_COIN_1},
    {"78", "1-SW-17", "CENTER COIN", 1, 17, 36, MACHINE_SWITCH_ROLE_COIN_2},
    {"77", "1-SW-18", "RIGHT COIN", 1, 18, 37, MACHINE_SWITCH_ROLE_COIN_3},
    {"79", "1-SW-19", "FOURTH COIN", 1, 19, 38, MACHINE_SWITCH_ROLE_COIN_4},
    {"80", "1-SW-20", "FIFTH COIN", 1, 20, 39, MACHINE_SWITCH_ROLE_COIN_5},
    {"82", "1-SW-21", "SIXTH COIN", 1, 21, 40, MACHINE_SWITCH_ROLE_COIN_6},
    {"84", "1-SW-22", "SLAM TILT", 1, 22, 41, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"38", "8-SW-0", "SPINNER", 8, 0, 42},
    {"39", "8-SW-1", "MOTOR HOME", 8, 1, 43},
    {"40", "8-SW-2", "MOTOR AWAY", 8, 2, 44},
    {"41", "8-SW-3", "TOP SCOOP", 8, 3, 45},
    {"14", "8-SW-7", "U/P LEFT FLIPPER EOS", 8, 7, 46},
    {"28", "8-SW-8", "LEFT SCOOP", 8, 8, 47},
    {"63", "8-SW-9", "RIGHT RAMP ENTER", 8, 9, 48},
    {"33", "8-SW-12", "AEROSMIT(H) TARGET", 8, 12, 49},
    {"34", "8-SW-13", "AEROSMI(T)H TARGET", 8, 13, 50},
    {"35", "8-SW-14", "AEROSM(I)TH TARGET", 8, 14, 51},
    {"36", "8-SW-15", "AEROS(M)ITH TARGET", 8, 15, 52},
    {"11", "8-SW-16", "LEFT FLIPPER EOS", 8, 16, 53},
    {"1", "8-SW-17", "LEFT OUTLANE", 8, 17, 54},
    {"2", "8-SW-18", "LEFT RETURN LANE-L.", 8, 18, 55},
    {"5", "8-SW-19", "RIGHT RETURN LANE", 8, 19, 56},
    {"6", "8-SW-20", "RIGHT OUTLANE", 8, 20, 57},
    {"3", "8-SW-21", "LEFT RETURN LANE-R.", 8, 21, 58},
    {"25", "8-SW-22", "A(E)ROSMITH TARGET", 8, 22, 59},
    {"26", "8-SW-23", "AE(R)OSMITH TARGET", 8, 23, 60},
    {"10", "8-SW-24", "RIGHT FLIPPER BUTTON", 8, 24, 61, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "LEFT FLIPPER BUTTON", 8, 25, 62, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"24", "8-SW-26", "(A)EROSMITH TARGET", 8, 26, 63},
    {"13", "8-SW-27", "U/P LEFT FLIPPER BUTTON", 8, 27, 64, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_LEFT},
    {"22", "8-SW-28", "SHOOTER LANE", 8, 28, 65},
    {"8", "8-SW-29", "RIGHT SLINGSHOT", 8, 29, 66},
    {"7", "8-SW-30", "LEFT SLINGSHOT", 8, 30, 67},
    {"12", "8-SW-31", "RIGHT FLIPPER EOS", 8, 31, 68},
    {"15", "8-SW-32", "TROUGH 6", 8, 32, 69},
    {"16", "8-SW-33", "TROUGH 5", 8, 33, 70},
    {"17", "8-SW-34", "TROUGH 4", 8, 34, 71},
    {"18", "8-SW-35", "TROUGH 3", 8, 35, 72},
    {"19", "8-SW-36", "TROUGH 2", 8, 36, 73},
    {"20", "8-SW-37", "TROUGH 1", 8, 37, 74},
    {"21", "8-SW-38", "TROUGH JAM", 8, 38, 75},
    {"29", "9-SW-0", "TOY BOX ENTER 1", 9, 0, 76},
    {"30", "9-SW-1", "TOY BOX ENTER 2", 9, 1, 77},
    {"31", "9-SW-2", "TOY BOX ENTER 3", 9, 2, 78},
    {"32", "9-SW-3", "TOY BOX LID", 9, 3, 79},
    {"56", "9-SW-16", "TOY BOX HIT", 9, 16, 80},
    {"49", "9-SW-17", "AER(O)SMITH TARGET", 9, 17, 81},
    {"50", "9-SW-18", "AERO(S)MITH TARGET", 9, 18, 82},
    {"61", "9-SW-19", "RIGHT EJECT", 9, 19, 83},
    {"62", "9-SW-20", "RIGHT ORBIT", 9, 20, 84},
    {"53", "9-SW-21", "LEFT RAMP EXIT", 9, 21, 85},
    {"57", "9-SW-26", "TOY BOX TARGET-LEFT", 9, 26, 86},
    {"58", "9-SW-27", "TOY BOX TARGET-RIGHT", 9, 27, 87},
    {"45", "9-SW-28", "LEFT POP BUMPER", 9, 28, 88},
    {"46", "9-SW-29", "RIGHT POP BUMPER", 9, 29, 89},
    {"47", "9-SW-30", "TOP POP BUMPER", 9, 30, 90},
    {"52", "9-SW-31", "LEFT ORBIT", 9, 31, 91},
    {"43", "10-SW-4", "U/P LEFT ORBIT", 10, 4, 92},
    {"44", "10-SW-5", "U/P RIGHT ORBIT", 10, 5, 93},
    {"64", "10-SW-6", "U/P TARGET 1 (L)", 10, 6, 94},
    {"65", "10-SW-7", "U/P TARGET 2", 10, 7, 95},
    {"66", "10-SW-8", "U/P TARGET 3", 10, 8, 96},
    {"67", "10-SW-9", "U/P TARGET 4", 10, 9, 97},
    {"68", "10-SW-10", "U/P TARGET 5 (R)", 10, 10, 98},
    {"55", "10-SW-11", "CENTER DROP TARGET", 10, 11, 99},
    {"60", "10-SW-12", "U/P EXIT", 10, 12, 100},
};

static const machine_driver_t aerosmith_le_1_16_0_drivers[] = {
    {"1", "8-DR-1", "TROUGH", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "AUTO PLUNGER", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "LEFT FLIPPER", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "RIGHT FLIPPER", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "LEFT SLINGSHOT", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "RIGHT SLINGSHOT", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "SHAKER MOTOR", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-7", "U/P LEFT FLIPPER", 8, 7, MACHINE_DRIVER_COIL},
    {"9", "8-DR-8", "LEFT SCOOP", 8, 8, MACHINE_DRIVER_COIL},
    {"10", "8-DR-6", "TOP SCOOP", 8, 6, MACHINE_DRIVER_COIL},
    {"11", "9-DR-6", "TOY BOX LID-POWER", 9, 6, MACHINE_DRIVER_COIL},
    {"12", "9-DR-7", "TOY BOX LID-HOLD", 9, 7, MACHINE_DRIVER_COIL},
    {"14", "9-DR-2", "LEFT POP BUMPER", 9, 2, MACHINE_DRIVER_COIL},
    {"15", "9-DR-3", "RIGHT POP BUMPER", 9, 3, MACHINE_DRIVER_COIL},
    {"16", "9-DR-4", "TOP POP BUMPER", 9, 4, MACHINE_DRIVER_COIL},
    {"19", "9-DR-1", "RIGHT EJECT", 9, 1, MACHINE_DRIVER_COIL},
    {"21", "9-DR-0", "TOY BOX MAGNET", 9, 0, MACHINE_DRIVER_MAGNET},
    {"23", "10-DR-0", "U/P CONTROL GATE", 10, 0, MACHINE_DRIVER_COIL},
    {"24", "10-DR-1", "CENTER DROP TARGET-DOWN", 10, 1, MACHINE_DRIVER_COIL},
    {"25", "10-DR-2", "CENTER DROP TARGET-UP", 10, 2, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2", "COIN METER", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "TICKET METER", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "TICKET DISPENSER", 1, 4, MACHINE_DRIVER_DIGITAL},
};

/* The 136 Light Reference rows below are present on the manual's installed
 * nodes. The binary also describes 45 RGB lines on absent node 11; those are
 * deliberately held out until that optional lighting board is observed. The
 * three Motor Reference lines are actuator outputs, not feature lamps. */
static const machine_lamp_t aerosmith_le_1_16_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "COIN ENABLE", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2", "START BUTTON", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "TOURNAMENT START", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5", "LOCKDOWN BUTTON-RED", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4", "LOCKDOWN BUTTON-GRN", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7", "LOCKDOWN BUTTON-BLU", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-3", "LEFT OUTLANE ", 8, 3, MACHINE_LAMP_FEATURE},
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
    {"48", "10-LP-37", "UP-ARROW-RED", 10, 37, MACHINE_LAMP_RGB_R},
    {"49", "10-LP-38", "UP-ARROW-GRN", 10, 38, MACHINE_LAMP_RGB_G},
    {"50", "10-LP-39", "UP-ARROW-BLU", 10, 39, MACHINE_LAMP_RGB_B},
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
    {"114", "10-LP-18", "U/P TARGET 1 (L)-RED", 10, 18, MACHINE_LAMP_RGB_R},
    {"115", "10-LP-17", "U/P TARGET 1 (L)-GRN", 10, 17, MACHINE_LAMP_RGB_G},
    {"116", "10-LP-16", "U/P TARGET 1 (L)-BLU", 10, 16, MACHINE_LAMP_RGB_B},
    {"117", "10-LP-30", "U/P TARGET 2-RED", 10, 30, MACHINE_LAMP_RGB_R},
    {"118", "10-LP-29", "U/P TARGET 2-GRN", 10, 29, MACHINE_LAMP_RGB_G},
    {"119", "10-LP-28", "U/P TARGET 2-BLU", 10, 28, MACHINE_LAMP_RGB_B},
    {"120", "10-LP-27", "U/P TARGET 3-RED", 10, 27, MACHINE_LAMP_RGB_R},
    {"121", "10-LP-26", "U/P TARGET 3-GRN", 10, 26, MACHINE_LAMP_RGB_G},
    {"122", "10-LP-25", "U/P TARGET 3-BLU", 10, 25, MACHINE_LAMP_RGB_B},
    {"123", "10-LP-33", "U/P TARGET 4-RED", 10, 33, MACHINE_LAMP_RGB_R},
    {"124", "10-LP-32", "U/P TARGET 4-GRN", 10, 32, MACHINE_LAMP_RGB_G},
    {"125", "10-LP-31", "U/P TARGET 4-BLU", 10, 31, MACHINE_LAMP_RGB_B},
    {"126", "10-LP-36", "U/P TARGET 5 (R)-RED", 10, 36, MACHINE_LAMP_RGB_R},
    {"127", "10-LP-35", "U/P TARGET 5 (R)-GRN", 10, 35, MACHINE_LAMP_RGB_G},
    {"128", "10-LP-34", "U/P TARGET 5 (R)-BLU", 10, 34, MACHINE_LAMP_RGB_B},
    {"130", "1-LP-1", "COIN DOOR GI", 1, 1, MACHINE_LAMP_GI},
    {"131", "8-LP-0", "PLAYFIELD GI-1", 8, 0, MACHINE_LAMP_GI},
    {"132", "8-LP-1", "PLAYFIELD GI-2", 8, 1, MACHINE_LAMP_GI},
    {"133", "9-LP-0", "PLAYFIELD GI-3", 9, 0, MACHINE_LAMP_GI},
    {"134", "9-LP-1", "GI-BACKPANEL", 9, 1, MACHINE_LAMP_GI},
    {"135", "10-LP-0", "GI-UPPER PLAYFIELD", 10, 0, MACHINE_LAMP_GI},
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
    {"149", "9-LP-23", "LEFT RAMP FLASH", 9, 23, MACHINE_LAMP_FLASHER},
    {"150", "9-LP-51", "L ORBIT-RECT", 9, 51, MACHINE_LAMP_FLASHER},
    {"151", "9-LP-6", "R ORBIT-RECT", 9, 6, MACHINE_LAMP_FLASHER},
    {"152", "8-LP-4", "LEFT RETURN LANE-LEFT", 8, 4, MACHINE_LAMP_FLASHER},
    {"153", "8-LP-7", "LEFT RETURN LANE-RIGHT", 8, 7, MACHINE_LAMP_FLASHER},
    {"154", "8-LP-5", "RIGHT RETURN LANE", 8, 5, MACHINE_LAMP_FLASHER},
    {"155", "10-LP-24", "U/P FLASH 1", 10, 24, MACHINE_LAMP_FLASHER},
    {"156", "10-LP-23", "U/P FLASH 2", 10, 23, MACHINE_LAMP_FLASHER},
    {"157", "10-LP-22", "U/P FLASH 3", 10, 22, MACHINE_LAMP_FLASHER},
    {"158", "10-LP-21", "U/P FLASH 4", 10, 21, MACHINE_LAMP_FLASHER},
    {"159", "10-LP-20", "U/P FLASH 5", 10, 20, MACHINE_LAMP_FLASHER},
    {"160", "10-LP-19", "U/P ELEVATOR FLASH ", 10, 19, MACHINE_LAMP_FLASHER},
    {"161", "9-LP-2", "UPPER LEFT RAMP FLASH", 9, 2, MACHINE_LAMP_FLASHER},
    {"1", "8-LP-48", "MOTOR A ENABLE", 8, 48, MACHINE_LAMP_MOTOR},
    {"2", "8-LP-49", "MOTOR A CONTROL 1A", 8, 49, MACHINE_LAMP_MOTOR},
    {"3", "8-LP-50", "MOTOR A CONTROL 2A", 8, 50, MACHINE_LAMP_MOTOR},
};

static const char *const aerosmith_le_1_16_0_rest_closed_switch_ids[] = {
    "C24", /* Coin Door Interlock / manual DC Sense. */
    NULL,
};

/* switch_anchors: read_switch_state/translate_switch are unique full-body twins
 * of Godzilla 0x432880/0x43341c; switch_array_ptr is the movw+movt address
 * formed in both, switch_count_ptr the one formed in read_switch_state only,
 * channel_idle_base = array + 0x24, stride 0xa0 / entry 0x20 / state +0x18. */
static const machine_switch_anchors_t aerosmith_le_1_16_0_switch_anchors = {
    .switch_array_ptr_va = 0x61f004ULL,
    .switch_count_ptr_va = 0x627f38ULL,
    .channel_idle_base_va = 0x61f028ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x13b03cULL,
    .translate_switch_va = 0x13bbd8ULL,
    .switch_ok_gate_va = 0,
    .switch_event_enqueue_va = 0x13bce4ULL,
    .switch_event_dispatch_va = 0x13b940ULL,
    .switch_event_schedule_va = 0x13b8acULL,
};

/* frame_timer: the guest's own timer_create request, captured live via
 * KIKI_ARM32_TIMER_TRACE (ground truth; not statically derivable). The ARM32
 * timer emulation refuses any SIGEV_THREAD whose callback/argument do not match. */
static const machine_frame_timer_profile_t aerosmith_le_1_16_0_frame_timer = {
    .callback_va = 0x1d62d4ULL,
    .callback_argument_va = 0x620dc8ULL,
    .proc_dispatch_va = 0x34b114ULL,
    .verified = 1,
};

/* _ZTVN6Radium4TextE @ 0x5c9998, address point + slot 39 resolves to
 * render 0x462328. The render body is a unique Godzilla control twin. */
static const machine_radium_text_profile_t aerosmith_le_1_16_0_radium_text = {
    .render_va = 0x462328ULL,
    .vtable_address_point_va = 0x5c99a0ULL,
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

/* nodebus: record/version-walk anchors were independently reproduced by three
 * unique full-body Godzilla control twins. lpc_chip_vtable was found by its
 * hardware chip-id column; node_status_ok_patch is the guarded status-7
 * classifier immediate rewritten to status 2. Per-slot serials and exact V0
 * bytes remain absent because they require live physical/version evidence. */

/* populated_slots: the official LE/Premium manual's SPIKE node-board table
 * identifies physical nodes 0, 1, 8, 9, and 10. Boards 8a-8e, 9a, and 10a
 * are serial extensions behind their parent nodes, not independent NodeBus
 * addresses. Live driver traffic corroborates nodes 1, 8, 9, and 10.
 * The emulated IC reader is node 4: this exact binary has the 16 active-high
 * QR status descriptors at RVA 0x604dfc and their handler at 0x14453c.
 * See protocol.md, "Spike 2 QR status inputs", for the cross-game audit. */
static const machine_nodebus_slot_t aerosmith_le_1_16_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
};

/* TODO(PROPAGATE nodebus.factory_blocks): added 2026-09-01 (d3ed5606);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t aerosmith_le_1_16_0_nodebus = {
    .node_record_base_va = 0x64c9d8ULL,
    .node_record_stride = 0xe0ULL,
    .node_send_counter_va = 0x6b6a04ULL,
    .node_status_ok_patch_va = 0x134dd8ULL,
    .firmware_list_head_va = 0x693344ULL,
    .lpc_chip_vtable_va = 0x57f404ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = aerosmith_le_1_16_0_nodebus_slots,
    .populated_slot_count = sizeof(aerosmith_le_1_16_0_nodebus_slots) /
                            sizeof(aerosmith_le_1_16_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-key DRM bypass. query twin of Godzilla 0x2d7ab8 = 0x30b270;
 * these are its BL callers with the live instruction word (bl_expected makes the
 * applier fail closed on any mismatch). Each is patched -> mov r0,#1. */
static const machine_bl_patch_t aerosmith_le_1_16_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x13c06cULL, 0xeb073c7fu},
    {"factory_key_site_2", 0x23a568ULL, 0xeb034340u},
    {"factory_key_site_3", 0x31bc94ULL, 0xebffbd75u},
    {"factory_key_site_4", 0x339034ULL, 0xebff488du},
    {"factory_key_site_5", 0x42e6ccULL, 0xebfb72e7u},
};

/* SD game-validation bypass. The error-latch accessor was pinned by boot-gate
 * chunkfind + its `ldr r0,[r0,#imm]; bx lr` shape, with 2-3 independent callers
 * agreeing; repair-seq sits at latch+0x9f4 (a push entry) and the game-start
 * setter at latch+0x10c0 (a `mov r3,#1`), matching the Godzilla/Beatles offsets.
 * expected words are read live from this binary; the applier fail-closes. */
static const machine_word_patch_t aerosmith_le_1_16_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x2db048ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x2dba3cULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x2dba40ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x2dc108ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Local-IC-only notification arms, derived by a unique 42-instruction
 * full-body twin of King Kong LE 0.97.0 game_base + 0x5ec69c. */
static const machine_word_patch_t aerosmith_le_1_16_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x32334cULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x323358ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t aerosmith_le_1_16_0_patch_profile = {
    .factory_config_bl_sites = aerosmith_le_1_16_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(aerosmith_le_1_16_0_factory_config_bl_sites) /
                                    sizeof(aerosmith_le_1_16_0_factory_config_bl_sites[0]),
    .runtime_word_patches = aerosmith_le_1_16_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(aerosmith_le_1_16_0_runtime_word_patches) /
                                sizeof(aerosmith_le_1_16_0_runtime_word_patches[0]),
    .local_ic_word_patches = aerosmith_le_1_16_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(aerosmith_le_1_16_0_local_ic_word_patches) /
                                 sizeof(aerosmith_le_1_16_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided-setup completion marker. The writer is a full-body twin of Godzilla's
 * (0x3ffcb4), so its slave 0x50 / offset 0x140 / {state,2,cksum16} shape carries
 * over verbatim. Repairs an existing incomplete marker only; a no-op on a virgin
 * 0xff EEPROM, so it never skips a genuinely-needed Guided Setup. */
static const machine_eeprom_marker_repair_t aerosmith_le_1_16_0_eeprom_marker_repairs[] = {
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

/* Read-only "why is Start blocked" diagnostics. The installed-ball byte has
 * two independent direct references; the table and six live rows reproduce
 * the ball-manager sum/compare consumer. Increment tracing is proven from the
 * count-byte commit. The row range should still be reconfirmed in a live dump
 * before treating a successful reconciliation as game-start acceptance. */
static const machine_start_diag_profile_t aerosmith_le_1_16_0_start_diag = {
    .phase_mask_va = 0,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x5cd970ULL,
    .device_table_va = 0x5eabc8ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 6,
    .device_update_va = 0x3840e4ULL,
    .device_increment_va = 0x384154ULL,
    .device_decrement_va = 0,
    .device_tick_va = 0x380728ULL,
    .verified = 1,
};

/* Exact-image startup witnesses; static proof in STARTUP_READINESS.md.
 * Native qualification remains pending. */
static const machine_startup_profile_t aerosmith_le_1_16_0_startup = {
    .game_sha256 = "1b8c0033a02eb150aaf4ea9275e4876f1696a52c4ece1348f34db77f9694da3b",
    .initialization_entry_va = 0x13c430ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x136968ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x381c0cULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x381e44ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x3777acULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x61ecdcULL,
    .node_state_va = 0x61edc0ULL,
    .boot_complete_va = 0x620550ULL,
    .factory_bitmap_pointer_va = 0x627f7cULL,
    .bitmap_size = 13,
    .verified = 1,
};

static const machine_event_queue_profile_t aerosmith_le_1_16_0_event_queue = {
    .queue_state_va = 0x64fb50ULL,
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

const machine_profile_t aerosmith_le_1_16_0_profile = {
    .profile_id = "AEROSMITH_LE/1.16.0",
    .startup = &aerosmith_le_1_16_0_startup,
    .event_queue = &aerosmith_le_1_16_0_event_queue,
    .game_id = "AEROSMITH_LE",
    .game_version = "1.16.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Aerosmith LE",
    .game_dir_name = "aerosmith_le",
    .stern_model_code = "I6",           /* Official LE cabinet/manual SKU. */
    .stern_game_number = "500-55I6-01",
    .machine_configuration_code = "I6", /* PROVISIONAL: confirm from boot broadcast. */
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = aerosmith_le_1_16_0_switches,
    .switch_count = sizeof(aerosmith_le_1_16_0_switches) /
                    sizeof(aerosmith_le_1_16_0_switches[0]),
    .rest_closed_switch_ids = aerosmith_le_1_16_0_rest_closed_switch_ids,
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = aerosmith_le_1_16_0_drivers,
    .driver_count = sizeof(aerosmith_le_1_16_0_drivers) /
                    sizeof(aerosmith_le_1_16_0_drivers[0]),
    .lamps = aerosmith_le_1_16_0_lamps,
    .lamp_count = sizeof(aerosmith_le_1_16_0_lamps) /
                  sizeof(aerosmith_le_1_16_0_lamps[0]),
    .switch_anchors = &aerosmith_le_1_16_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &aerosmith_le_1_16_0_frame_timer,
    .radium_text = &aerosmith_le_1_16_0_radium_text,
    .nodebus = &aerosmith_le_1_16_0_nodebus,
    .patches = &aerosmith_le_1_16_0_patch_profile,
    .eeprom_marker_repairs = aerosmith_le_1_16_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(aerosmith_le_1_16_0_eeprom_marker_repairs) /
                                  sizeof(aerosmith_le_1_16_0_eeprom_marker_repairs[0]),
    .start_diag = &aerosmith_le_1_16_0_start_diag,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
