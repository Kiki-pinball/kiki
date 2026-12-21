#include "games/spike2/AVENGERS_INFINITY_LE/1.12.0/machine_profile.h"

/* Avengers: Infinity Quest Premium/LE. The 315 master records at 0x6ce61c
 * match 1.10.0, including the 20 drivers reconciled with 500-55R2-01.
 * Object arrays: switches 0x6cd4e8, drivers 0x6cbf0c, lamps 0x6cc374.
 * Class-1 enumeration includes all 16 scanner status bits before DIP 1.
 * Callout 42 belongs to Back Ramp Exit Opto, not the virtual magnet event.
 *
 * The 184 class-3 records include the QR backlight, backbox GI, 10 cabinet,
 * 63 lower, 91 upper and 18 topper lamps. No expression or speaker pixels.
 * Group 8 resolves to descriptor 0x6cb66c (slot 12, 520-6976-XX), not 10.
 * Preserve the placed test markers without enabling an optional board. */
static const machine_switch_t avengers_infinity_le_1_12_0_switches[] = {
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
    {"C25", "0-SW-23", "Coin Door Power Interlock", 0, 23, 33},
    {"70", "1-SW-2", "Action Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"83", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"73", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"74", "1-SW-12", "Tourn. Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"81", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"76", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"78", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"77", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"79", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"80", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"82", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"84", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"32", "8-SW-8", "Loop Ramp Exit", 8, 8, 46},
    {"33", "8-SW-9", "Subway VUK", 8, 9, 47},
    {"34", "8-SW-10", "Right Bullseye Target", 8, 10, 48},
    {"23", "8-SW-14", "Up Left Flipper EOS", 8, 14, 49},
    {"26", "8-SW-15", "Left Spinner", 8, 15, 50},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 51},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 52},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 53},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 54},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 55},
    {"28", "8-SW-21", "3 Bank Drop-Bottom", 8, 21, 56},
    {"29", "8-SW-22", "3 Bank Drop-Mid", 8, 22, 57},
    {"30", "8-SW-23", "3 Bank Drop-Top", 8, 23, 58},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 59, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 60, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"13", "8-SW-27", "Up L. Flipper Button", 8, 27, 61, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_LEFT},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 62},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 63},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 64},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 65},
    {"15", "8-SW-32", "Trough 6", 8, 32, 66},
    {"16", "8-SW-33", "Trough 5", 8, 33, 67},
    {"17", "8-SW-34", "Trough 4", 8, 34, 68},
    {"18", "8-SW-35", "Trough 3", 8, 35, 69},
    {"19", "8-SW-36", "Trough 2", 8, 36, 70},
    {"20", "8-SW-37", "Trough 1", 8, 37, 71},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 72},
    {"88", "8-SW-40", "Angle Sensor 0", 8, 40, 73},
    {"89", "8-SW-41", "Angle Sensor 1", 8, 41, 74},
    {"90", "8-SW-42", "Angle Sensor 2", 8, 42, 75},
    {"91", "8-SW-43", "Angle Sensor 3", 8, 43, 76},
    {"92", "8-SW-44", "Angle Sensor 4", 8, 44, 77},
    {"93", "8-SW-45", "Angle Sensor 5", 8, 45, 78},
    {"94", "8-SW-46", "Angle Sensor 6", 8, 46, 79},
    {"95", "8-SW-47", "Angle Sensor 7", 8, 47, 80},
    {"96", "8-SW-48", "Angle Sensor 8", 8, 48, 81},
    {"97", "8-SW-49", "Angle Sensor 9", 8, 49, 82},
    {"98", "8-SW-50", "Angle Sensor Weak", 8, 50, 83},
    {"99", "8-SW-51", "Angle Sensor Threshold", 8, 51, 84},
    {"86", "9-SW-0", "Disc Scoop Up", 9, 0, 85},
    {"87", "9-SW-1", "Disc Scoop Down", 9, 1, 86},
    {"46", "9-SW-2", "Subway Enter Opto", 9, 2, 87},
    {"47", "9-SW-3", "Subway Lock 1 Opto", 9, 3, 88},
    {"48", "9-SW-4", "Subway Lock 2 Opto", 9, 4, 89},
    {"49", "9-SW-5", "Subway Lock 3 Opto", 9, 5, 90},
    {"57", "9-SW-8", "Skill Shot Rollover", 9, 8, 91},
    {"58", "9-SW-9", "Right Ramp Exit Opto", 9, 9, 92},
    {"59", "9-SW-10", "Inner Loop Opto", 9, 10, 93},
    {"60", "9-SW-11", "Captive Ball Target", 9, 11, 94},
    {"61", "9-SW-12", "Loop Ramp Enter Opto", 9, 12, 95},
    {"62", "9-SW-13", "Right Orbit Enter", 9, 13, 96},
    {"51", "9-SW-14", "Left Bullseye Target", 9, 14, 97},
    {"52", "9-SW-15", "Mid Bullseye Target", 9, 15, 98},
    {"42", "9-SW-16", "Back Ramp Exit Opto", 9, 16, 99},
    {"39", "9-SW-21", "Hulk Lane-Top", 9, 21, 100},
    {"40", "9-SW-22", "Hulk Lane-Bottom", 9, 22, 101},
    {"50", "9-SW-23", "Sanctum Target", 9, 23, 102},
    {"36", "9-SW-24", "Tower Opto 1", 9, 24, 103},
    {"37", "9-SW-25", "Tower Opto 2", 9, 25, 104},
    {"38", "9-SW-26", "Tower Opto 3", 9, 26, 105},
    {"53", "9-SW-28", "Left Pop Bumper", 9, 28, 106},
    {"54", "9-SW-29", "Right Pop Bumper", 9, 29, 107},
    {"55", "9-SW-30", "Bottom Pop Bumper", 9, 30, 108},
    {"41", "9-SW-31", "Left Ramp Exit Opto", 9, 31, 109},
    {"", "9-SW-32", "Tower Magnet Fired Virtual", 9, 32, 110},
};

/* StrangeMotor derives from SingleDirectionMotor (RTTI 0x5e1c9c).
 * Start with the scoop down. The table drives 86/87 as motor 9-DR-6 moves. */
static const char *const avengers_infinity_le_1_12_0_rest_closed_switch_ids[] = {
    "87", NULL,
};

static const machine_driver_t avengers_infinity_le_1_12_0_drivers[] = {
    {"1", "8-DR-1",  "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4",  "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5",  "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0",  "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3",  "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2",  "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0",  "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6",  "Up Left Flip", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7",  "Subway VUK", 8, 7, MACHINE_DRIVER_COIL},
    {"10", "8-DR-8",  "3 Bank Drop", 8, 8, MACHINE_DRIVER_COIL},
    {"12", "9-DR-5",  "Up Post Left", 9, 5, MACHINE_DRIVER_COIL},
    {"13", "9-DR-0",  "Tower Magnet", 9, 0, MACHINE_DRIVER_MAGNET},
    {"14", "9-DR-6",  "Motor-Disc Up/Down", 9, 6, MACHINE_DRIVER_MOTOR},
    {"16", "9-DR-8",  "Subway Lock", 9, 8, MACHINE_DRIVER_COIL},
    {"18", "9-DR-2",  "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"19", "9-DR-3",  "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"20", "9-DR-4",  "Bot Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2",  "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3",  "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4",  "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
};

static const machine_lamp_t avengers_infinity_le_1_12_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-22",  "Left Outlane", 8, 22, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-23",  "Left Return Lane", 8, 23, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-9",  "Right Return Lane", 8, 9, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-10",  "Right Outlane", 8, 10, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-3",  "Shoot Again", 8, 3, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-19",  "Drops Gem-R", 8, 19, MACHINE_LAMP_RGB_R},
    {"19", "8-LP-20",  "Drops Gem-G", 8, 20, MACHINE_LAMP_RGB_G},
    {"20", "8-LP-21",  "Drops Gem-B", 8, 21, MACHINE_LAMP_RGB_B},
    {"21", "8-LP-18",  "Hulk-Collect", 8, 18, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-17",  "Iron Man-Collect", 8, 17, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-16",  "Captain America-Collect", 8, 16, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-15",  "Black Widow-Collect", 8, 15, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-14",  "Thor-Collect", 8, 14, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-8",  "Black Panther-Collect", 8, 8, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-67",  "Drop Target Grid 1", 8, 67, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-65",  "Drop Target Grid 2", 8, 65, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-63",  "Drop Target Grid 3", 8, 63, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-66",  "Drop Target Grid 4", 8, 66, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-64",  "Drop Target Grid 5", 8, 64, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-62",  "Drop Target Grid 6", 8, 62, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-58",  "Drop Target Grid 7", 8, 58, MACHINE_LAMP_FEATURE},
    {"36", "8-LP-57",  "Drop Target Grid 8", 8, 57, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-56",  "Drop Target Grid 9", 8, 56, MACHINE_LAMP_FEATURE},
    {"40", "8-LP-34",  "Soul Gem", 8, 34, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-35",  "Black Order", 8, 35, MACHINE_LAMP_FEATURE},
    {"42", "8-LP-43",  "Thanos Battle", 8, 43, MACHINE_LAMP_FEATURE},
    {"45", "8-LP-11",  "Right Bullseye", 8, 11, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-12",  "Scoop Arrow", 8, 12, MACHINE_LAMP_FEATURE},
    {"47", "8-LP-13",  "Change Gem", 8, 13, MACHINE_LAMP_FEATURE},
    {"50", "8-LP-59",  "Left Spinner-R", 8, 59, MACHINE_LAMP_RGB_R},
    {"51", "8-LP-60",  "Left Spinner-G", 8, 60, MACHINE_LAMP_RGB_G},
    {"52", "8-LP-61",  "Left Spinner-B", 8, 61, MACHINE_LAMP_RGB_B},
    {"53", "9-LP-19",  "Left Orbit Gem-R", 9, 19, MACHINE_LAMP_RGB_R},
    {"54", "9-LP-20",  "Left Orbit Gem-G", 9, 20, MACHINE_LAMP_RGB_G},
    {"55", "9-LP-21",  "Left Orbit Gem-B", 9, 21, MACHINE_LAMP_RGB_B},
    {"56", "9-LP-22",  "Hulk", 9, 22, MACHINE_LAMP_FEATURE},
    {"59", "9-LP-23",  "Tower-R", 9, 23, MACHINE_LAMP_RGB_R},
    {"60", "9-LP-24",  "Tower-G", 9, 24, MACHINE_LAMP_RGB_G},
    {"61", "9-LP-25",  "Tower-B", 9, 25, MACHINE_LAMP_RGB_B},
    {"62", "9-LP-26",  "Hawkeye Challenge", 9, 26, MACHINE_LAMP_FEATURE},
    {"63", "9-LP-27",  "Iron Man", 9, 27, MACHINE_LAMP_FEATURE},
    {"64", "9-LP-7",  "Tower Lock 1", 9, 7, MACHINE_LAMP_FEATURE},
    {"65", "9-LP-6",  "Tower Lock 2", 9, 6, MACHINE_LAMP_FEATURE},
    {"66", "9-LP-5",  "Tower Lock 3", 9, 5, MACHINE_LAMP_FEATURE},
    {"69", "9-LP-84",  "Disc Spin CCW", 9, 84, MACHINE_LAMP_FEATURE},
    {"70", "9-LP-73",  "Disc-R", 9, 73, MACHINE_LAMP_RGB_R},
    {"71", "9-LP-74",  "Disc-G", 9, 74, MACHINE_LAMP_RGB_G},
    {"72", "9-LP-75",  "Disc-B", 9, 75, MACHINE_LAMP_RGB_B},
    {"73", "9-LP-79",  "Disc Spin CW", 9, 79, MACHINE_LAMP_FEATURE},
    {"74", "9-LP-93",  "(S)TRANGE-R", 9, 93, MACHINE_LAMP_RGB_R},
    {"75", "9-LP-94",  "(S)TRANGE-G", 9, 94, MACHINE_LAMP_RGB_G},
    {"76", "9-LP-95",  "(S)TRANGE-B", 9, 95, MACHINE_LAMP_RGB_B},
    {"77", "9-LP-81",  "S(T)RANGE-R", 9, 81, MACHINE_LAMP_RGB_R},
    {"78", "9-LP-82",  "S(T)RANGE-G", 9, 82, MACHINE_LAMP_RGB_G},
    {"79", "9-LP-83",  "S(T)RANGE-B", 9, 83, MACHINE_LAMP_RGB_B},
    {"80", "9-LP-85",  "ST(R)ANGE-R", 9, 85, MACHINE_LAMP_RGB_R},
    {"81", "9-LP-86",  "ST(R)ANGE-G", 9, 86, MACHINE_LAMP_RGB_G},
    {"82", "9-LP-87",  "ST(R)ANGE-B", 9, 87, MACHINE_LAMP_RGB_B},
    {"83", "9-LP-76",  "STR(A)NGE-R", 9, 76, MACHINE_LAMP_RGB_R},
    {"84", "9-LP-77",  "STR(A)NGE-G", 9, 77, MACHINE_LAMP_RGB_G},
    {"85", "9-LP-78",  "STR(A)NGE-B", 9, 78, MACHINE_LAMP_RGB_B},
    {"86", "9-LP-66",  "STRA(N)GE-R", 9, 66, MACHINE_LAMP_RGB_R},
    {"87", "9-LP-67",  "STRA(N)GE-G", 9, 67, MACHINE_LAMP_RGB_G},
    {"88", "9-LP-68",  "STRA(N)GE-B", 9, 68, MACHINE_LAMP_RGB_B},
    {"89", "9-LP-69",  "STRAN(G)E-R", 9, 69, MACHINE_LAMP_RGB_R},
    {"90", "9-LP-70",  "STRAN(G)E-G", 9, 70, MACHINE_LAMP_RGB_G},
    {"91", "9-LP-71",  "STRAN(G)E-B", 9, 71, MACHINE_LAMP_RGB_B},
    {"92", "9-LP-63",  "STRANG(E)-R", 9, 63, MACHINE_LAMP_RGB_R},
    {"93", "9-LP-64",  "STRANG(E)-G", 9, 64, MACHINE_LAMP_RGB_G},
    {"94", "9-LP-65",  "STRANG(E)-B", 9, 65, MACHINE_LAMP_RGB_B},
    {"95", "9-LP-88",  "Open Portal", 9, 88, MACHINE_LAMP_FEATURE},
    {"96", "9-LP-80",  "Portal Lock", 9, 80, MACHINE_LAMP_FEATURE},
    {"97", "9-LP-72",  "Eye Of Agamotto", 9, 72, MACHINE_LAMP_FEATURE},
    {"100", "9-LP-29",  "Left Ramp Gem-R", 9, 29, MACHINE_LAMP_RGB_R},
    {"101", "9-LP-30",  "Left Ramp Gem-G", 9, 30, MACHINE_LAMP_RGB_G},
    {"102", "9-LP-31",  "Left Ramp Gem-B", 9, 31, MACHINE_LAMP_RGB_B},
    {"103", "9-LP-36",  "Inner Loop-R", 9, 36, MACHINE_LAMP_RGB_R},
    {"104", "9-LP-37",  "Inner Loop-G", 9, 37, MACHINE_LAMP_RGB_G},
    {"105", "9-LP-38",  "Inner Loop-B", 9, 38, MACHINE_LAMP_RGB_B},
    {"106", "9-LP-39",  "Center Bullseye", 9, 39, MACHINE_LAMP_FEATURE},
    {"107", "9-LP-28",  "Black Widow", 9, 28, MACHINE_LAMP_FEATURE},
    {"108", "9-LP-16",  "Left Ramp-R", 9, 16, MACHINE_LAMP_RGB_R},
    {"109", "9-LP-17",  "Left Ramp-G", 9, 17, MACHINE_LAMP_RGB_G},
    {"110", "9-LP-18",  "Left Ramp-B", 9, 18, MACHINE_LAMP_RGB_B},
    {"111", "9-LP-33",  "Right Ramp-R", 9, 33, MACHINE_LAMP_RGB_R},
    {"112", "9-LP-34",  "Right Ramp-G", 9, 34, MACHINE_LAMP_RGB_G},
    {"113", "9-LP-35",  "Right Ramp-B", 9, 35, MACHINE_LAMP_RGB_B},
    {"114", "9-LP-32",  "Collect Gem", 9, 32, MACHINE_LAMP_FEATURE},
    {"115", "9-LP-8",  "Left Bullseye", 9, 8, MACHINE_LAMP_FEATURE},
    {"119", "9-LP-45",  "Extra Ball", 9, 45, MACHINE_LAMP_FEATURE},
    {"120", "9-LP-46",  "Add-A-Ball", 9, 46, MACHINE_LAMP_FEATURE},
    {"121", "9-LP-47",  "Spot Iron", 9, 47, MACHINE_LAMP_FEATURE},
    {"124", "9-LP-9",  "Pops Gem-R", 9, 9, MACHINE_LAMP_RGB_R},
    {"125", "9-LP-10",  "Pops Gem-G", 9, 10, MACHINE_LAMP_RGB_G},
    {"126", "9-LP-11",  "Pops Gem-B", 9, 11, MACHINE_LAMP_RGB_B},
    {"127", "9-LP-12",  "Captain America", 9, 12, MACHINE_LAMP_FEATURE},
    {"128", "9-LP-13",  "Pops-R", 9, 13, MACHINE_LAMP_RGB_R},
    {"129", "9-LP-14",  "Pops-G", 9, 14, MACHINE_LAMP_RGB_G},
    {"130", "9-LP-15",  "Pops-B", 9, 15, MACHINE_LAMP_RGB_B},
    {"131", "9-LP-3",  "Skill Shot Rollover", 9, 3, MACHINE_LAMP_FEATURE},
    {"134", "8-LP-36",  "Marvel Gem-R", 8, 36, MACHINE_LAMP_RGB_R},
    {"135", "8-LP-37",  "Marvel Gem-G", 8, 37, MACHINE_LAMP_RGB_G},
    {"136", "8-LP-38",  "Marvel Gem-B", 8, 38, MACHINE_LAMP_RGB_B},
    {"137", "9-LP-51",  "(T)HOR", 9, 51, MACHINE_LAMP_FEATURE},
    {"138", "9-LP-52",  "T(H)OR", 9, 52, MACHINE_LAMP_FEATURE},
    {"139", "9-LP-53",  "TH(O)R", 9, 53, MACHINE_LAMP_FEATURE},
    {"140", "9-LP-54",  "THO(R)", 9, 54, MACHINE_LAMP_FEATURE},
    {"143", "8-LP-44",  "Marvel-R", 8, 44, MACHINE_LAMP_RGB_R},
    {"144", "8-LP-45",  "Marvel-G", 8, 45, MACHINE_LAMP_RGB_G},
    {"145", "8-LP-46",  "Marvel-B", 8, 46, MACHINE_LAMP_RGB_B},
    {"148", "8-LP-39",  "Thor Power Up", 8, 39, MACHINE_LAMP_FEATURE},
    {"149", "8-LP-40",  "Thor Multiball", 8, 40, MACHINE_LAMP_FEATURE},
    {"153", "9-LP-56",  "Right Orbit Gem-R", 9, 56, MACHINE_LAMP_RGB_R},
    {"154", "9-LP-57",  "Right Orbit Gem-G", 9, 57, MACHINE_LAMP_RGB_G},
    {"155", "9-LP-58",  "Right Orbit Gem-B", 9, 58, MACHINE_LAMP_RGB_B},
    {"156", "9-LP-59",  "Black Panther", 9, 59, MACHINE_LAMP_FEATURE},
    {"157", "9-LP-60",  "Right Orbit-R", 9, 60, MACHINE_LAMP_RGB_R},
    {"158", "9-LP-61",  "Right Orbit-G", 9, 61, MACHINE_LAMP_RGB_G},
    {"159", "9-LP-62",  "Right Orbit-B", 9, 62, MACHINE_LAMP_RGB_B},
    {"162", "8-LP-47",  "Left Subway-R", 8, 47, MACHINE_LAMP_RGB_R},
    {"163", "8-LP-48",  "Left Subway-G", 8, 48, MACHINE_LAMP_RGB_G},
    {"164", "8-LP-49",  "Left Subway-B", 8, 49, MACHINE_LAMP_RGB_B},
    {"165", "8-LP-50",  "Center Subway-R", 8, 50, MACHINE_LAMP_RGB_R},
    {"166", "8-LP-51",  "Center Subway-G", 8, 51, MACHINE_LAMP_RGB_G},
    {"167", "8-LP-52",  "Center Subway-B", 8, 52, MACHINE_LAMP_RGB_B},
    {"168", "8-LP-53",  "Right Subway-R", 8, 53, MACHINE_LAMP_RGB_R},
    {"169", "8-LP-54",  "Right Subway-G", 8, 54, MACHINE_LAMP_RGB_G},
    {"170", "8-LP-55",  "Right Subway-B", 8, 55, MACHINE_LAMP_RGB_B},
    {"173", "8-LP-28",  "Glove Gem 1", 8, 28, MACHINE_LAMP_FEATURE},
    {"174", "8-LP-29",  "Glove Gem 2", 8, 29, MACHINE_LAMP_FEATURE},
    {"175", "8-LP-30",  "Glove Gem 3", 8, 30, MACHINE_LAMP_FEATURE},
    {"176", "8-LP-31",  "Glove Gem 4", 8, 31, MACHINE_LAMP_FEATURE},
    {"177", "8-LP-32",  "Glove Gem 5", 8, 32, MACHINE_LAMP_FEATURE},
    {"178", "8-LP-33",  "Glove Gem 6", 8, 33, MACHINE_LAMP_FEATURE},
    {"181", "8-LP-24",  "Angle Sensor XYZ0", 8, 24, MACHINE_LAMP_FEATURE},
    {"182", "8-LP-25",  "Angle Sensor XYZ1", 8, 25, MACHINE_LAMP_FEATURE},
    {"183", "8-LP-26",  "Angle Sensor FS", 8, 26, MACHINE_LAMP_FEATURE},
    {"184", "8-LP-27",  "Angle Sensor Enable", 8, 27, MACHINE_LAMP_FEATURE},
    {"187", "1-LP-1",  "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"188", "8-LP-0",  "Bottom GI-Left (X8)", 8, 0, MACHINE_LAMP_GI},
    {"189", "8-LP-1",  "Bottom GI-Right (X8)", 8, 1, MACHINE_LAMP_GI},
    {"190", "9-LP-0",  "Top GI-Left (X6)", 9, 0, MACHINE_LAMP_GI},
    {"191", "9-LP-1",  "Top GI-Right (X6)", 9, 1, MACHINE_LAMP_GI},
    {"198", "8-LP-4",  "Left Spinner Flash", 8, 4, MACHINE_LAMP_FLASHER},
    {"199", "8-LP-5",  "VUK Flash", 8, 5, MACHINE_LAMP_FLASHER},
    {"200", "9-LP-43",  "Tower Flash", 9, 43, MACHINE_LAMP_FLASHER},
    {"201", "9-LP-40",  "Left Pop Bumper", 9, 40, MACHINE_LAMP_FEATURE},
    {"202", "9-LP-41",  "Right Pop Bumper", 9, 41, MACHINE_LAMP_FEATURE},
    {"203", "9-LP-42",  "Bottom Pop Bumper", 9, 42, MACHINE_LAMP_FEATURE},
    {"204", "9-LP-55",  "Glove Spotlight", 9, 55, MACHINE_LAMP_FEATURE},
    {"206", "9-LP-48",  "Backpanel Flash 1 (L)", 9, 48, MACHINE_LAMP_FLASHER},
    {"207", "9-LP-49",  "Backpanel Flash 2", 9, 49, MACHINE_LAMP_FLASHER},
    {"208", "9-LP-50",  "Backpanel Flash 3 (R)", 9, 50, MACHINE_LAMP_FLASHER},
    {"209", "9-LP-44",  "Sanctum Flash", 9, 44, MACHINE_LAMP_FLASHER},
    {"210", "9-LP-89",  "Disc Flash", 9, 89, MACHINE_LAMP_FLASHER},
    {"213", "1-LP-9",  "Shooter Illum. (Optional) -R", 1, 9, MACHINE_LAMP_RGB_R},
    {"214", "1-LP-10",  "Shooter Illum. (Optional) -G", 1, 10, MACHINE_LAMP_RGB_G},
    {"215", "1-LP-11",  "Shooter Illum. (Optional) -B", 1, 11, MACHINE_LAMP_RGB_B},
    {"220", "12-LP-0",  "Dr Strange Hands-Left", 12, 0, MACHINE_LAMP_FEATURE},
    {"221", "12-LP-1",  "Dr Strange Hands-Right", 12, 1, MACHINE_LAMP_FEATURE},
    {"227", "12-LP-7",  "Back LED 1", 12, 7, MACHINE_LAMP_FEATURE},
    {"228", "12-LP-8",  "Back LED 2", 12, 8, MACHINE_LAMP_FEATURE},
    {"229", "12-LP-9",  "Back LED 3", 12, 9, MACHINE_LAMP_FEATURE},
    {"230", "12-LP-10",  "Back LED 4", 12, 10, MACHINE_LAMP_FEATURE},
    {"231", "12-LP-11",  "Back LED 5", 12, 11, MACHINE_LAMP_FEATURE},
    {"232", "12-LP-12",  "Back LED 6", 12, 12, MACHINE_LAMP_FEATURE},
    {"233", "12-LP-13",  "Back LED 7", 12, 13, MACHINE_LAMP_FEATURE},
    {"234", "12-LP-14",  "Back LED 8", 12, 14, MACHINE_LAMP_FEATURE},
    {"242", "12-LP-23",  "Left GI Strip", 12, 23, MACHINE_LAMP_GI},
    {"243", "12-LP-24",  "Right GI Strip", 12, 24, MACHINE_LAMP_GI},
    {"244", "12-LP-25",  "Infinity Stone 1", 12, 25, MACHINE_LAMP_FEATURE},
    {"245", "12-LP-26",  "Infinity Stone 2", 12, 26, MACHINE_LAMP_FEATURE},
    {"246", "12-LP-27",  "Infinity Stone 3", 12, 27, MACHINE_LAMP_FEATURE},
    {"247", "12-LP-28",  "Infinity Stone 4", 12, 28, MACHINE_LAMP_FEATURE},
    {"248", "12-LP-29",  "Infinity Stone 5", 12, 29, MACHINE_LAMP_FEATURE},
    {"249", "12-LP-30",  "Infinity Stone 6", 12, 30, MACHINE_LAMP_FEATURE},
};

/* read_switch_state indexes 32-byte entries. Translation computes the
 * channel idle byte at the pointer cell + 0x10 + channel * 0xa0 + 0x14.
 * The A32 fault result is not a boolean switch-OK gate. */
static const machine_switch_anchors_t avengers_infinity_le_1_12_0_switch_anchors = {
    .switch_array_ptr_va = 0x71917cULL,
    .switch_count_ptr_va = 0x6f8c84ULL,
    .channel_idle_base_va = 0x7191a0ULL,
    .channel_idle_stride = 0xa0,
    .read_switch_state_va = 0x235848ULL,
    .translate_switch_va = 0x2363e4ULL,
    .switch_event_enqueue_va = 0x2364f0ULL,
    .switch_event_dispatch_va = 0x23614cULL,
    .switch_event_schedule_va = 0x2360b8ULL,
};

/* The sigevent builder at 0x1feed0 stores the argument and callback at
 * SP+24 and SP+36. Dispatch reads the same argument cell at 0x378cc8. */
static const machine_frame_timer_profile_t avengers_infinity_le_1_12_0_frame_timer = {
    .callback_va = 0x1fd838ULL,
    .callback_argument_va = 0x720df8ULL,
    .proc_dispatch_va = 0x378cacULL,
    .verified = 1,
};

/* N6Radium4TextE RTTI at 0x66b5f8. The render slot is at +0x9c. */
static const machine_radium_text_profile_t avengers_infinity_le_1_12_0_radium_text = {
    .render_va = 0x5121b8ULL,
    .vtable_address_point_va = 0x66b610ULL,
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

/* Descriptor base 0x6cb5ec through the pointer at 0x67a4b4, board
 * registry 0x6cb754. Both playfield banks use channels above 63.
 * No stepper or calibrated servo board is selected.
 * The only callers of the 64-byte factory reader 0x2625a4 are board-test
 * menus (0x46834c, 0x4c7db0). Both inspect validity only, so leave missing
 * board data visible and supply no synthetic calibration records. */
static const machine_nodebus_slot_t avengers_infinity_le_1_12_0_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042d502bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x2c40102bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x2c40102bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* HEX header transform 0x55feb8 and reader 0x560794 select bytes 4/6/8/14.
 * The last is the image type. The loaded list can extend outside the ELF. */
static const machine_nodebus_slot_version_t avengers_infinity_le_1_12_0_versions[] = {
    {1, 1, 42, 0, 1},
    {4, 1, 42, 0, 3},
    {8, 1, 42, 0, 1},
    {9, 1, 42, 0, 1},
};

/* Decoded 1.42.0 applications for the cabinet and both playfield boards. */
static const machine_nodebus_lighting_application_t avengers_infinity_le_1_12_0_lighting[] = {
    {1, "3ac06a8426735a13a29d7c4a750525f74cf8a6d709590329483ea3e8efd51b57"},
    {8, "2649f4e141fc35a7c836742e04a427a56cdec46910efbe7d2afe8285b8216e88"},
    {9, "2649f4e141fc35a7c836742e04a427a56cdec46910efbe7d2afe8285b8216e88"},
};

/* Slot walk 0x257c24, firmware lookup 0x3b4f74. The chip lookup at
 * 0x555e44 now scans 27 rows with a 32-byte stride. Send counters are
 * cleared at 0x555bf0, incremented at 0x555020 and checked/reset at
 * 0x55bec0..0x55bed8 using 0x78c698 + 0x388 + 4 * (slot & 31). */
static const machine_nodebus_profile_t avengers_infinity_le_1_12_0_nodebus = {
    .node_record_base_va = 0x71ac98ULL,
    .node_record_stride = 0xe0,
    .node_record_active_off = 0x0c,
    .node_send_counter_va = 0x78ca20ULL,
    .node_status_ok_patch_va = 0x26089cULL,
    .firmware_list_head_va = 0x725c60ULL,
    .lpc_chip_vtable_va = 0x614aa0ULL,
    .lpc_chip_vtable_count = 27,
    .lpc_chip_vtable_stride = 0x20,
    .lpc_chip_vtable_chip_id_off = 0,
    .lpc_chip_vtable_key2_off = 8,
    .firmware_v1 = 1,
    .firmware_v2 = 42,
    .firmware_v3 = 0,
    .slot_versions = avengers_infinity_le_1_12_0_versions,
    .slot_version_count = sizeof(avengers_infinity_le_1_12_0_versions) / sizeof(avengers_infinity_le_1_12_0_versions[0]),
    .lighting_applications = avengers_infinity_le_1_12_0_lighting,
    .lighting_application_count = sizeof(avengers_infinity_le_1_12_0_lighting) /
                                  sizeof(avengers_infinity_le_1_12_0_lighting[0]),
    .populated_slots = avengers_infinity_le_1_12_0_slots,
    .populated_slot_count = sizeof(avengers_infinity_le_1_12_0_slots) / sizeof(avengers_infinity_le_1_12_0_slots[0]),
};

/* The marker writer at 0x3c6e4c stores language/state and checksum. */
static const machine_eeprom_marker_repair_t
avengers_infinity_le_1_12_0_eeprom_marker_repairs[] = {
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

/* All direct calls to the factory query at 0x46a190. */
static const machine_bl_patch_t avengers_infinity_le_1_12_0_factory[] = {
    {"factory_key_gate_1", 0x1a2b18ULL, 0xeb0b1d9cu},
    {"factory_key_gate_2", 0x236f7cULL, 0xeb08cc83u},
    {"factory_key_gate_3", 0x4376e8ULL, 0xeb00caa8u},
    {"factory_key_gate_4", 0x4abc9cULL, 0xebfef93bu},
    {"factory_key_gate_5", 0x4ad6a4ULL, 0xebfef2b9u},
};

/* Boot gate 0x3f38d8 reads the byte at +5. The setter at 0x4c2098
 * stores to the same field at 0x4c2128. */
static const machine_word_patch_t avengers_infinity_le_1_12_0_words[] = {
    {"game_sd_validation_error_latch", 0x4c1060ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x4c1a54ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x4c1a58ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x4c2120ULL, 0xe3a03001u, 0xe3a03000u},
};

/* The local image worker and reclamation paths use the same cache layout.
 * Both PNG code-length loads address 0x78ce58. Move this scratch table
 * into each zbuf at +0x20 for concurrent decode during prewarm. */
static const machine_word_patch_t avengers_infinity_le_1_12_0_local_ic[] = {
    {"image_cache_idle_retention", 0x2688fcULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x26c3acULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error", 0x26c3b0ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker", 0x2695f0ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf", 0x5723d0ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf", 0x572408ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x3ee934ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x3ee940ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t avengers_infinity_le_1_12_0_patches = {
    .factory_config_bl_sites = avengers_infinity_le_1_12_0_factory,
    .factory_config_bl_site_count = sizeof(avengers_infinity_le_1_12_0_factory) / sizeof(avengers_infinity_le_1_12_0_factory[0]),
    .runtime_word_patches = avengers_infinity_le_1_12_0_words,
    .runtime_word_patch_count = sizeof(avengers_infinity_le_1_12_0_words) / sizeof(avengers_infinity_le_1_12_0_words[0]),
    .local_ic_word_patches = avengers_infinity_le_1_12_0_local_ic,
    .local_ic_word_patch_count = sizeof(avengers_infinity_le_1_12_0_local_ic) / sizeof(avengers_infinity_le_1_12_0_local_ic[0]),
    .runtime_patches_verified = 1,
};

/* INVALID occupies index 0. Increment and decrement write object byte 0x17. */
static const char *const avengers_infinity_le_1_12_0_device_names[] = {
    "TROUGH", "AUTO PLUNGER", "SUBWAY VUK", "SUBWAY LOCK",
};

static const machine_start_diag_profile_t avengers_infinity_le_1_12_0_start_diag = {
    .phase_mask_va = 0x730b62ULL,
    /* The six-byte startup bitmap is indirect. This diagnostic reads eight inline bytes. */
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x6708d4ULL,
    .device_table_va = 0x6b0b24ULL,
    .device_stride = 0x28,
    .device_obj_off = 0,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 4,
    .device_names = avengers_infinity_le_1_12_0_device_names,
    .device_name_count = sizeof(avengers_infinity_le_1_12_0_device_names) /
                         sizeof(avengers_infinity_le_1_12_0_device_names[0]),
    .device_update_va = 0x19fd54ULL,
    .device_increment_va = 0x1a016cULL,
    .device_decrement_va = 0x1a01d8ULL,
    .device_tick_va = 0x19c364ULL,
    .verified = 1,
};

/* 0x37910c initializes the queue. Enqueue 0x3791e0 installs the task
 * context via 0x3c369c, then links the entry through 0x378e94. */
static const machine_event_queue_profile_t avengers_infinity_le_1_12_0_event_queue = {
    .queue_state_va = 0x71ffe8ULL,
    .queue_state_size = 0xd8, /* Consumed span through free pointer. */
    .head_ptr_off = 0x0,
    .current_ptr_off = 0x4,
    .tail_ptr_off = 0xd0,
    .free_ptr_off = 0xd4,
    .entry_size = 0x140,
    .entry_id_off = 0x0,
    .entry_flags_off = 0x2,
    .entry_previous_off = 0x80,
    .entry_next_off = 0x84,
    .entry_ticks_off = 0x88,
    .verified = 1,
};

/* Boot calls 0x1a10f0 for event 0x32. The callback waits on 0x262428
 * (flags +0x80 and state +0x160) and scans events 0x35..0x44.
 * The sole root pop restores nine registers to the BLX continuation.
 * 0x1d4650 allocates (42 >> 3) + 1 bytes. 0x443c60 sets CHECKED bit 2. */
static const machine_startup_profile_t avengers_infinity_le_1_12_0_startup = {
    .game_sha256 = "60b34adb52bad5589ff6c4e3578df7dd59060f085a476b055048041c2ad9f053",
    .initialization_entry_va = 0x1a2edcULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x261f70ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x19d89cULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x19dad4ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x3c357cULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x71cd98ULL,
    .node_state_va = 0x71ce78ULL,
    .boot_complete_va = 0x6f4194ULL,
    .factory_bitmap_pointer_va = 0x6f8548ULL,
    .bitmap_size = 6,
    .verified = 1,
};

const machine_profile_t avengers_infinity_le_1_12_0_profile = {
    .profile_id = "AVENGERS_INFINITY_LE/1.12.0",
    .game_id = "AVENGERS_INFINITY_LE",
    .game_version = "1.12.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "AVENGERS_INFINITY_LE 1.12.0",
    .game_dir_name = "avengers_infinity_le",
    .stern_model_code = "R2",
    .stern_game_number = "500-55R2-01",
    .machine_configuration_code = "R2",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.42.0",
    .switches = avengers_infinity_le_1_12_0_switches,
    .switch_count = sizeof(avengers_infinity_le_1_12_0_switches) / sizeof(avengers_infinity_le_1_12_0_switches[0]),
    .rest_closed_switch_ids = avengers_infinity_le_1_12_0_rest_closed_switch_ids,
    .drivers = avengers_infinity_le_1_12_0_drivers,
    .driver_count = sizeof(avengers_infinity_le_1_12_0_drivers) / sizeof(avengers_infinity_le_1_12_0_drivers[0]),
    .lamps = avengers_infinity_le_1_12_0_lamps,
    .lamp_count = sizeof(avengers_infinity_le_1_12_0_lamps) / sizeof(avengers_infinity_le_1_12_0_lamps[0]),
    .switch_anchors = &avengers_infinity_le_1_12_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &avengers_infinity_le_1_12_0_frame_timer,
    .radium_text = &avengers_infinity_le_1_12_0_radium_text,
    .nodebus = &avengers_infinity_le_1_12_0_nodebus,
    .patches = &avengers_infinity_le_1_12_0_patches,
    .eeprom_marker_repairs = avengers_infinity_le_1_12_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(avengers_infinity_le_1_12_0_eeprom_marker_repairs) /
                                 sizeof(avengers_infinity_le_1_12_0_eeprom_marker_repairs[0]),
    .start_diag = &avengers_infinity_le_1_12_0_start_diag,
    .event_queue = &avengers_infinity_le_1_12_0_event_queue,
    .startup = &avengers_infinity_le_1_12_0_startup,
};
