#include "games/spike2/JURASSIC_PARK_PRO/1.16.0/machine_profile.h"

/* Switch constructor 0x322b78 follows the master index at +0x16 to
 * group +0x1c and position +0x1e. Directory 0x6bcacc has 94 switch
 * objects in class-1 order, including 16 internal scanner states.
 * Stern Pro manual 500-55M1-01 sections 3.1-3.5 confirm the wires.
 * The guest labels CPU bit 23 C25 (manual DC Sense C24). The last
 * two entries acknowledge post fires and have no host callouts. */
static const machine_switch_t jurassic_park_pro_1_16_0_switches[] = {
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
    {"74", "1-SW-12", "Tournament Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"81", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"76", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"78", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"77", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"79", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"80", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"82", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"84", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"52", "8-SW-8", "Right Orbit Enter Opto", 8, 8, 46},
    {"53", "8-SW-9", "Right Orbit Exit", 8, 9, 47},
    {"54", "8-SW-10", "Right Ramp Exit", 8, 10, 48},
    {"24", "8-SW-15", "Up Right Flipper EOS", 8, 15, 49},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 50},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 51},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 52},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 53},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 54},
    {"29", "8-SW-21", "Right Half Pipe", 8, 21, 55},
    {"28", "8-SW-22", "Target-Bottom Right", 8, 22, 56},
    {"27", "8-SW-23", "Target-Lite Escape", 8, 23, 57},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 58, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 59, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "Up Right Flipper Button", 8, 26, 60, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 61},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 62},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 63},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 64},
    {"15", "8-SW-32", "Trough 6", 8, 32, 65},
    {"16", "8-SW-33", "Trough 5", 8, 33, 66},
    {"17", "8-SW-34", "Trough 4", 8, 34, 67},
    {"18", "8-SW-35", "Trough 3", 8, 35, 68},
    {"19", "8-SW-36", "Trough 2", 8, 36, 69},
    {"20", "8-SW-37", "Trough 1", 8, 37, 70},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 71},
    {"60", "9-SW-0", "Left Halfpipe Opto", 9, 0, 72},
    {"61", "9-SW-1", "Target Top Left", 9, 1, 73},
    {"62", "9-SW-2", "Left Orbit Enter", 9, 2, 74},
    {"63", "9-SW-3", "Left Orbit Exit Opto", 9, 3, 75},
    {"55", "9-SW-11", "4x4 Target Right", 9, 11, 76},
    {"56", "9-SW-12", "4x4 Target Left", 9, 12, 77},
    {"57", "9-SW-13", "Spinner", 9, 13, 78},
    {"59", "9-SW-15", "Left Ramp Exit Opto", 9, 15, 79},
    {"35", "9-SW-16", "Pops Enter", 9, 16, 80},
    {"39", "9-SW-17", "Target Raptor Pit-Up L", 9, 17, 81},
    {"40", "9-SW-18", "Target Raptor Pit-Low L", 9, 18, 82},
    {"41", "9-SW-19", "Target Raptor Pit-Right", 9, 19, 83},
    {"42", "9-SW-20", "Target Bottom Left", 9, 20, 84},
    {"31", "9-SW-24", "Newton Ball-Left Opto", 9, 24, 85},
    {"32", "9-SW-25", "Newton Ball-Right Opto", 9, 25, 86},
    {"37", "9-SW-26", "Target Control Room", 9, 26, 87},
    {"38", "9-SW-27", "Target Raptor Pit-Top", 9, 27, 88},
    {"48", "9-SW-28", "Left Pop Bumper", 9, 28, 89},
    {"49", "9-SW-29", "Right Pop Bumper", 9, 29, 90},
    {"50", "9-SW-30", "Top Pop Bumper", 9, 30, 91},
    {"34", "9-SW-31", "Target-Pops", 9, 31, 92},
    {"", "9-SW-32", "Cr Up Post Fired Virt", 9, 32, 93},
    {"", "8-SW-39", "Left Return Lane Fired Virtual", 8, 39, 94},
};

/* Pro driver directory 0x6bca9c contains 17 outputs. */
static const machine_driver_t jurassic_park_pro_1_16_0_drivers[] = {
    {"1", "8-DR-1",  "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4",  "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5",  "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0",  "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3",  "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2",  "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0",  "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6",  "Up Post-L Return Lane", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7",  "Up Right Flipper", 8, 7, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2",  "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3",  "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-4",  "Top Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"14", "9-DR-8",  "Up Post-Top", 9, 8, MACHINE_DRIVER_COIL},
    {"15", "9-DR-6",  "Up Post-Control Room", 9, 6, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2",  "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3",  "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4",  "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
};

/* Board-owned post acknowledgements, using the same driver and
 * virtual contact pairs as the LE and its 120 ms feedback pulse. */
static const machine_driver_switch_feedback_t jurassic_park_pro_1_16_0_driver_switch_feedback[] = {
    {8, 6, 8, 39, 120}, /* Left Return Lane */
    {9, 6, 9, 32, 120}, /* Control Room */
};

/* All 221 class-3 objects join the master. QR backlight is local
 * to the reader. Group 6 on WS slot 7 maps 23 speaker pixels in GRB
 * order on channels 0..68. No cabinet expression group. Group 9
 * uses topper pin slot 12, positions 0..14 and 16..27. */
static const machine_lamp_t jurassic_park_pro_1_16_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-7",  "Left Outlane", 8, 7, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-6",  "Left Return Lane", 8, 6, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-5",  "Shoot Again", 8, 5, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-4",  "Right Return Lane", 8, 4, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-3",  "Right Outlane", 8, 3, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-14",  "Main Gate", 8, 14, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-15",  "Brachiosaurus", 8, 15, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-13",  "Gallimimus", 8, 13, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-17",  "Ankylosaurus", 8, 17, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-16",  "Spitter", 8, 16, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-12",  "Triceritops", 8, 12, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-21",  "T-Rex Paddock", 8, 21, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-18",  "Compsognathus", 8, 18, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-11",  "Stegosaurus", 8, 11, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-22",  "Spinosaurus", 8, 22, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-19",  "Raptor", 8, 19, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-23",  "Pteranodon", 8, 23, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-20",  "Visitor Center", 8, 20, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-24",  "Museum Mayhem", 8, 24, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-9",  "Secure Control Room", 8, 9, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-8",  "Escape Nublar", 8, 8, MACHINE_LAMP_FEATURE},
    {"36", "9-LP-50",  "Control Room", 9, 50, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-34",  "(C)HAOS", 8, 34, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-31",  "Control Room Arrow-R", 8, 31, MACHINE_LAMP_RGB_R},
    {"39", "8-LP-32",  "Control Room Arrow-G", 8, 32, MACHINE_LAMP_RGB_G},
    {"40", "8-LP-33",  "Control Room Arrow-B", 8, 33, MACHINE_LAMP_RGB_B},
    {"41", "8-LP-29",  "Control Room Rescue", 8, 29, MACHINE_LAMP_FEATURE},
    {"43", "8-LP-35",  "Lite Escape", 8, 35, MACHINE_LAMP_FEATURE},
    {"44", "8-LP-10",  "2x Playfield", 8, 10, MACHINE_LAMP_FEATURE},
    {"47", "9-LP-44",  "Raptor Pit Arrow-R", 9, 44, MACHINE_LAMP_RGB_R},
    {"48", "9-LP-45",  "Raptor Pit Arrow-G", 9, 45, MACHINE_LAMP_RGB_G},
    {"49", "9-LP-46",  "Raptor Pit Arrow-B", 9, 46, MACHINE_LAMP_RGB_B},
    {"50", "9-LP-47",  "Raptor Pit Upper Left Target", 9, 47, MACHINE_LAMP_FEATURE},
    {"51", "9-LP-48",  "Raptor Pit Lower Left Target", 9, 48, MACHINE_LAMP_FEATURE},
    {"52", "9-LP-49",  "Raptor Pit Right Target", 9, 49, MACHINE_LAMP_FEATURE},
    {"53", "8-LP-28",  "Raptor Pit Electric Fence", 8, 28, MACHINE_LAMP_FEATURE},
    {"54", "8-LP-27",  "Raptor Pit Capture", 8, 27, MACHINE_LAMP_FEATURE},
    {"55", "8-LP-26",  "Raptor Pit Gate", 8, 26, MACHINE_LAMP_FEATURE},
    {"58", "9-LP-53",  "Supply Drop", 9, 53, MACHINE_LAMP_FEATURE},
    {"61", "9-LP-37",  "Left Halfpipe Arrow-R", 9, 37, MACHINE_LAMP_RGB_R},
    {"62", "9-LP-38",  "Left Halfpipe Arrow-G", 9, 38, MACHINE_LAMP_RGB_G},
    {"63", "9-LP-39",  "Left Halfpipe Arrow-B", 9, 39, MACHINE_LAMP_RGB_B},
    {"64", "9-LP-43",  "Left Halfpipe Rescue", 9, 43, MACHINE_LAMP_FEATURE},
    {"66", "9-LP-32",  "Left Halfpipe Target", 9, 32, MACHINE_LAMP_FEATURE},
    {"68", "9-LP-20",  "Left Loop Arrow-R", 9, 20, MACHINE_LAMP_RGB_R},
    {"69", "9-LP-21",  "Left Loop Arrow-G", 9, 21, MACHINE_LAMP_RGB_G},
    {"70", "9-LP-22",  "Left Loop Arrow-B", 9, 22, MACHINE_LAMP_RGB_B},
    {"73", "9-LP-17",  "Left Ramp Arrow-R", 9, 17, MACHINE_LAMP_RGB_R},
    {"74", "9-LP-18",  "Left Ramp Arrow-G", 9, 18, MACHINE_LAMP_RGB_G},
    {"75", "9-LP-19",  "Left Ramp Arrow-B", 9, 19, MACHINE_LAMP_RGB_B},
    {"76", "9-LP-23",  "C(H)AOS", 9, 23, MACHINE_LAMP_FEATURE},
    {"77", "9-LP-16",  "Left Ramp Rescue", 9, 16, MACHINE_LAMP_FEATURE},
    {"80", "9-LP-31",  "Spinner 100K", 9, 31, MACHINE_LAMP_FEATURE},
    {"81", "9-LP-10",  "Spinner 50K", 9, 10, MACHINE_LAMP_FEATURE},
    {"82", "9-LP-11",  "Spinner 30K", 9, 11, MACHINE_LAMP_FEATURE},
    {"83", "9-LP-12",  "Spinner 15K", 9, 12, MACHINE_LAMP_FEATURE},
    {"84", "9-LP-13",  "Spinner Rescue", 9, 13, MACHINE_LAMP_FEATURE},
    {"85", "9-LP-40",  "Spinner Arrow-R", 9, 40, MACHINE_LAMP_RGB_R},
    {"86", "9-LP-41",  "Spinner Arrow-G", 9, 41, MACHINE_LAMP_RGB_G},
    {"87", "9-LP-42",  "Spinner Arrow-B", 9, 42, MACHINE_LAMP_RGB_B},
    {"90", "9-LP-8",  "4x4 Left Target", 9, 8, MACHINE_LAMP_FEATURE},
    {"91", "9-LP-9",  "4x4 Left Target Arrow", 9, 9, MACHINE_LAMP_FEATURE},
    {"93", "9-LP-15",  "4x4 Left Direction", 9, 15, MACHINE_LAMP_FEATURE},
    {"94", "9-LP-14",  "4x4 Turn", 9, 14, MACHINE_LAMP_FEATURE},
    {"96", "8-LP-41",  "4x4 Right Direction", 8, 41, MACHINE_LAMP_FEATURE},
    {"97", "8-LP-42",  "Advance T-Rex", 8, 42, MACHINE_LAMP_FEATURE},
    {"98", "8-LP-39",  "4x4 Right Target", 8, 39, MACHINE_LAMP_FEATURE},
    {"99", "8-LP-40",  "4x4 Right Target Arrow", 8, 40, MACHINE_LAMP_FEATURE},
    {"102", "8-LP-36",  "Amber Bonus", 8, 36, MACHINE_LAMP_FEATURE},
    {"103", "8-LP-37",  "Smart Missile", 8, 37, MACHINE_LAMP_FEATURE},
    {"104", "8-LP-38",  "CHAOS", 8, 38, MACHINE_LAMP_FEATURE},
    {"107", "8-LP-45",  "Right Ramp Arrow-R", 8, 45, MACHINE_LAMP_RGB_R},
    {"108", "8-LP-46",  "Right Ramp Arrow-G", 8, 46, MACHINE_LAMP_RGB_G},
    {"109", "8-LP-47",  "Right Ramp Arrow-B", 8, 47, MACHINE_LAMP_RGB_B},
    {"110", "8-LP-44",  "CH(A)OS", 8, 44, MACHINE_LAMP_FEATURE},
    {"111", "8-LP-43",  "Right Ramp Rescue", 8, 43, MACHINE_LAMP_FEATURE},
    {"114", "8-LP-52",  "Right Loop Arrow-R", 8, 52, MACHINE_LAMP_RGB_R},
    {"115", "8-LP-53",  "Right Loop Arrow-G", 8, 53, MACHINE_LAMP_RGB_G},
    {"116", "8-LP-54",  "Right Loop Arrow-B", 8, 54, MACHINE_LAMP_RGB_B},
    {"117", "8-LP-50",  "CHA(O)S", 8, 50, MACHINE_LAMP_FEATURE},
    {"118", "8-LP-48",  "Right Orbit Rescue", 8, 48, MACHINE_LAMP_FEATURE},
    {"120", "8-LP-57",  "Right Halfpipe Arrow-R", 8, 57, MACHINE_LAMP_RGB_R},
    {"121", "8-LP-58",  "Right Halfpipe Arrow-G", 8, 58, MACHINE_LAMP_RGB_G},
    {"122", "8-LP-59",  "Right Halfpipe Arrow-B", 8, 59, MACHINE_LAMP_RGB_B},
    {"123", "8-LP-60",  "CHAO(S)", 8, 60, MACHINE_LAMP_FEATURE},
    {"124", "8-LP-61",  "Right Halfpipe Rescue", 8, 61, MACHINE_LAMP_FEATURE},
    {"127", "8-LP-62",  "Lite 2x", 8, 62, MACHINE_LAMP_FEATURE},
    {"130", "9-LP-4",  "Left Ramp Sign 1", 9, 4, MACHINE_LAMP_FEATURE},
    {"131", "9-LP-3",  "Left Ramp Sign 2", 9, 3, MACHINE_LAMP_FEATURE},
    {"133", "8-LP-55",  "Right Ramp Sign 1", 8, 55, MACHINE_LAMP_FEATURE},
    {"134", "8-LP-56",  "Right Ramp Sign 2", 8, 56, MACHINE_LAMP_FEATURE},
    {"136", "8-LP-51",  "Right Halfpipe Sign", 8, 51, MACHINE_LAMP_FEATURE},
    {"139", "9-LP-54",  "(M)AP", 9, 54, MACHINE_LAMP_FEATURE},
    {"140", "9-LP-55",  "M(A)P", 9, 55, MACHINE_LAMP_FEATURE},
    {"141", "9-LP-28",  "MA(P)", 9, 28, MACHINE_LAMP_FEATURE},
    {"150", "1-LP-1",  "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"151", "8-LP-0",  "Bottom GI-Right", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1",  "Bottom GI-Left", 8, 1, MACHINE_LAMP_GI},
    {"153", "9-LP-0",  "Top GI-Right", 9, 0, MACHINE_LAMP_GI},
    {"154", "9-LP-1",  "Top GI-Left", 9, 1, MACHINE_LAMP_GI},
    {"160", "8-LP-30",  "Escape Flash", 8, 30, MACHINE_LAMP_FLASHER},
    {"161", "8-LP-25",  "Raptor Pit Enter Flash x2", 8, 25, MACHINE_LAMP_FLASHER},
    {"162", "8-LP-63",  "Lite 2x Target Flash", 8, 63, MACHINE_LAMP_FLASHER},
    {"163", "9-LP-51",  "Raptor Pit Flash", 9, 51, MACHINE_LAMP_FLASHER},
    {"164", "9-LP-52",  "Left Halfpipe Spotlight", 9, 52, MACHINE_LAMP_FEATURE},
    {"166", "8-LP-49",  "Right Halfpipe Spotlight", 8, 49, MACHINE_LAMP_FEATURE},
    {"171", "9-LP-30",  "Spinner Jackpot Flash", 9, 30, MACHINE_LAMP_FLASHER},
    {"172", "9-LP-29",  "Left Ramp Flash", 9, 29, MACHINE_LAMP_FLASHER},
    {"174", "9-LP-26",  "Top Pop Bumper", 9, 26, MACHINE_LAMP_FEATURE},
    {"175", "9-LP-24",  "Left Pop Bumper", 9, 24, MACHINE_LAMP_FEATURE},
    {"176", "9-LP-25",  "Right Pop Bumper", 9, 25, MACHINE_LAMP_FEATURE},
    {"178", "9-LP-33",  "Backpanel Flash 1 (L)", 9, 33, MACHINE_LAMP_FLASHER},
    {"179", "9-LP-34",  "Backpanel Flash 2", 9, 34, MACHINE_LAMP_FLASHER},
    {"180", "9-LP-35",  "Backpanel Flash 3", 9, 35, MACHINE_LAMP_FLASHER},
    {"181", "9-LP-36",  "Backpanel Flash 4 (R)", 9, 36, MACHINE_LAMP_FLASHER},
    {"190", "1-LP-9",  "Shooter Illum. 1 (Optional)", 1, 9, MACHINE_LAMP_FEATURE},
    {"191", "1-LP-10",  "Shooter Illum. 2 (Optional)", 1, 10, MACHINE_LAMP_FEATURE},
    {"200", "12-LP-0",  "Left Strip", 12, 0, MACHINE_LAMP_FEATURE},
    {"201", "12-LP-1",  "Cent Strip", 12, 1, MACHINE_LAMP_FEATURE},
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
    {"227", "7-LP-1",  "Speaker 1-R", 7, 1, MACHINE_LAMP_RGB_R},
    {"228", "7-LP-0",  "Speaker 1-G", 7, 0, MACHINE_LAMP_RGB_G},
    {"229", "7-LP-2",  "Speaker 1-B", 7, 2, MACHINE_LAMP_RGB_B},
    {"230", "7-LP-4",  "Speaker 2-R", 7, 4, MACHINE_LAMP_RGB_R},
    {"231", "7-LP-3",  "Speaker 2-G", 7, 3, MACHINE_LAMP_RGB_G},
    {"232", "7-LP-5",  "Speaker 2-B", 7, 5, MACHINE_LAMP_RGB_B},
    {"233", "7-LP-7",  "Speaker 3-R", 7, 7, MACHINE_LAMP_RGB_R},
    {"234", "7-LP-6",  "Speaker 3-G", 7, 6, MACHINE_LAMP_RGB_G},
    {"235", "7-LP-8",  "Speaker 3-B", 7, 8, MACHINE_LAMP_RGB_B},
    {"236", "7-LP-10",  "Speaker 4-R", 7, 10, MACHINE_LAMP_RGB_R},
    {"237", "7-LP-9",  "Speaker 4-G", 7, 9, MACHINE_LAMP_RGB_G},
    {"238", "7-LP-11",  "Speaker 4-B", 7, 11, MACHINE_LAMP_RGB_B},
    {"239", "7-LP-13",  "Speaker 5-R", 7, 13, MACHINE_LAMP_RGB_R},
    {"240", "7-LP-12",  "Speaker 5-G", 7, 12, MACHINE_LAMP_RGB_G},
    {"241", "7-LP-14",  "Speaker 5-B", 7, 14, MACHINE_LAMP_RGB_B},
    {"242", "7-LP-16",  "Speaker 6-R", 7, 16, MACHINE_LAMP_RGB_R},
    {"243", "7-LP-15",  "Speaker 6-G", 7, 15, MACHINE_LAMP_RGB_G},
    {"244", "7-LP-17",  "Speaker 6-B", 7, 17, MACHINE_LAMP_RGB_B},
    {"245", "7-LP-19",  "Speaker 7-R", 7, 19, MACHINE_LAMP_RGB_R},
    {"246", "7-LP-18",  "Speaker 7-G", 7, 18, MACHINE_LAMP_RGB_G},
    {"247", "7-LP-20",  "Speaker 7-B", 7, 20, MACHINE_LAMP_RGB_B},
    {"248", "7-LP-22",  "Speaker 8-R", 7, 22, MACHINE_LAMP_RGB_R},
    {"249", "7-LP-21",  "Speaker 8-G", 7, 21, MACHINE_LAMP_RGB_G},
    {"250", "7-LP-23",  "Speaker 8-B", 7, 23, MACHINE_LAMP_RGB_B},
    {"251", "7-LP-25",  "Speaker 9-R", 7, 25, MACHINE_LAMP_RGB_R},
    {"252", "7-LP-24",  "Speaker 9-G", 7, 24, MACHINE_LAMP_RGB_G},
    {"253", "7-LP-26",  "Speaker 9-B", 7, 26, MACHINE_LAMP_RGB_B},
    {"254", "7-LP-28",  "Speaker 10-R", 7, 28, MACHINE_LAMP_RGB_R},
    {"255", "7-LP-27",  "Speaker 10-G", 7, 27, MACHINE_LAMP_RGB_G},
    {"256", "7-LP-29",  "Speaker 10-B", 7, 29, MACHINE_LAMP_RGB_B},
    {"257", "7-LP-31",  "Speaker 11-R", 7, 31, MACHINE_LAMP_RGB_R},
    {"258", "7-LP-30",  "Speaker 11-G", 7, 30, MACHINE_LAMP_RGB_G},
    {"259", "7-LP-32",  "Speaker 11-B", 7, 32, MACHINE_LAMP_RGB_B},
    {"260", "7-LP-34",  "Speaker 12-R", 7, 34, MACHINE_LAMP_RGB_R},
    {"261", "7-LP-33",  "Speaker 12-G", 7, 33, MACHINE_LAMP_RGB_G},
    {"262", "7-LP-35",  "Speaker 12-B", 7, 35, MACHINE_LAMP_RGB_B},
    {"263", "7-LP-37",  "Speaker 13-R", 7, 37, MACHINE_LAMP_RGB_R},
    {"264", "7-LP-36",  "Speaker 13-G", 7, 36, MACHINE_LAMP_RGB_G},
    {"265", "7-LP-38",  "Speaker 13-B", 7, 38, MACHINE_LAMP_RGB_B},
    {"266", "7-LP-40",  "Speaker 14-R", 7, 40, MACHINE_LAMP_RGB_R},
    {"267", "7-LP-39",  "Speaker 14-G", 7, 39, MACHINE_LAMP_RGB_G},
    {"268", "7-LP-41",  "Speaker 14-B", 7, 41, MACHINE_LAMP_RGB_B},
    {"269", "7-LP-43",  "Speaker 15-R", 7, 43, MACHINE_LAMP_RGB_R},
    {"270", "7-LP-42",  "Speaker 15-G", 7, 42, MACHINE_LAMP_RGB_G},
    {"271", "7-LP-44",  "Speaker 15-B", 7, 44, MACHINE_LAMP_RGB_B},
    {"272", "7-LP-46",  "Speaker 16-R", 7, 46, MACHINE_LAMP_RGB_R},
    {"273", "7-LP-45",  "Speaker 16-G", 7, 45, MACHINE_LAMP_RGB_G},
    {"274", "7-LP-47",  "Speaker 16-B", 7, 47, MACHINE_LAMP_RGB_B},
    {"275", "7-LP-49",  "Speaker 17-R", 7, 49, MACHINE_LAMP_RGB_R},
    {"276", "7-LP-48",  "Speaker 17-G", 7, 48, MACHINE_LAMP_RGB_G},
    {"277", "7-LP-50",  "Speaker 17-B", 7, 50, MACHINE_LAMP_RGB_B},
    {"278", "7-LP-52",  "Speaker 18-R", 7, 52, MACHINE_LAMP_RGB_R},
    {"279", "7-LP-51",  "Speaker 18-G", 7, 51, MACHINE_LAMP_RGB_G},
    {"280", "7-LP-53",  "Speaker 18-B", 7, 53, MACHINE_LAMP_RGB_B},
    {"281", "7-LP-55",  "Speaker 19-R", 7, 55, MACHINE_LAMP_RGB_R},
    {"282", "7-LP-54",  "Speaker 19-G", 7, 54, MACHINE_LAMP_RGB_G},
    {"283", "7-LP-56",  "Speaker 19-B", 7, 56, MACHINE_LAMP_RGB_B},
    {"284", "7-LP-58",  "Speaker 20-R", 7, 58, MACHINE_LAMP_RGB_R},
    {"285", "7-LP-57",  "Speaker 20-G", 7, 57, MACHINE_LAMP_RGB_G},
    {"286", "7-LP-59",  "Speaker 20-B", 7, 59, MACHINE_LAMP_RGB_B},
    {"287", "7-LP-61",  "Speaker 21-R", 7, 61, MACHINE_LAMP_RGB_R},
    {"288", "7-LP-60",  "Speaker 21-G", 7, 60, MACHINE_LAMP_RGB_G},
    {"289", "7-LP-62",  "Speaker 21-B", 7, 62, MACHINE_LAMP_RGB_B},
    {"290", "7-LP-64",  "Speaker 22-R", 7, 64, MACHINE_LAMP_RGB_R},
    {"291", "7-LP-63",  "Speaker 22-G", 7, 63, MACHINE_LAMP_RGB_G},
    {"292", "7-LP-65",  "Speaker 22-B", 7, 65, MACHINE_LAMP_RGB_B},
    {"293", "7-LP-67",  "Speaker 23-R", 7, 67, MACHINE_LAMP_RGB_R},
    {"294", "7-LP-66",  "Speaker 23-G", 7, 66, MACHINE_LAMP_RGB_G},
    {"295", "7-LP-68",  "Speaker 23-B", 7, 68, MACHINE_LAMP_RGB_B},
};

/* The state reader and translator use the same array pointer.
 * The last three anchors observe enqueue, dispatch and scheduling. */
static const machine_switch_anchors_t jurassic_park_pro_1_16_0_switch_anchors = {
    .switch_array_ptr_va = 0x73b294ULL,
    .switch_count_ptr_va = 0x7abf38ULL,
    .channel_idle_base_va = 0x73b2b8ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x322530ULL,
    .translate_switch_va = 0x3230ccULL,
    .switch_ok_gate_va = 0,
    .switch_event_enqueue_va = 0x3231d8ULL,
    .switch_event_dispatch_va = 0x322e34ULL,
    .switch_event_schedule_va = 0x322da0ULL,
};

/* 0x4637a8 installs the sigevent argument and callback. */
static const machine_frame_timer_profile_t jurassic_park_pro_1_16_0_frame_timer = {
    .callback_va = 0x4621a4ULL,
    .callback_argument_va = 0x789308ULL,
    .proc_dispatch_va = 0x408630ULL,
    .verified = 1,
};

/* N6Radium4TextE address point + 0x9c resolves to Render. */
static const machine_radium_text_profile_t jurassic_park_pro_1_16_0_radium_text = {
    .render_va = 0x5471f0ULL,
    .vtable_address_point_va = 0x6b85c8ULL,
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

/* Group lookup 0x22e070 uses descriptors 0x70378c and registry
 * 0x70391c. The 520-7017 playfield boards advertise 96 channels.
 * The 520-5319 cabinet and optional 520-6976 topper use compatible
 * LPC1112/101 pin applications. Slots 2 and 14 have no devices. */
static const machine_nodebus_slot_t jurassic_park_pro_1_16_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042d502bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {7, 0x2c40102bu, NODEBUS_SLOT_ROLE_WS2812NODE},
    {8, 0x2c40102bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x2c40102bu, NODEBUS_SLOT_ROLE_PINNODE},
};

static const machine_nodebus_optional_slot_t jurassic_park_pro_1_16_0_optional_slots[] = {
    {
        .slot = {12, 0x042d502bu, NODEBUS_SLOT_ROLE_PINNODE},
        .package_id = "jurassic_park_topper",
        .label = "Jurassic Park Topper",
        .enable_config_key = "nodebus_jurassic_park_topper",
        .enabled_by_default = 0,
        .feature = NODEBUS_OPTIONAL_FEATURE_TOPPER,
        .identity = NODEBUS_OPTIONAL_IDENTITY_NONE,
        .factory = NODEBUS_OPTIONAL_FACTORY_NONE,
        .signing = NODEBUS_OPTIONAL_SIGNING_ZERO,
        .output_index_mask = 0x00ffu,
    },
};

static const machine_nodebus_slot_version_t jurassic_park_pro_1_16_0_slot_versions[] = {
    {1, 1, 33, 0, 1},
    {4, 1, 33, 0, 3},
    {7, 1, 33, 0, 5},
    {8, 1, 33, 0, 1},
    {9, 1, 33, 0, 1},
    {12, 1, 33, 0, 1},
};

static const machine_nodebus_lighting_application_t jurassic_park_pro_1_16_0_lighting[] = {
    {1, "b6f61a8b76a94d64f20ce727fc1d4a765ec7771b9552a5a33e302b0301f1f409"},
    {7, "b757f22aef66f6409b2c2c30e67a66b7a46a51b4af4e31681ab8d0a84183c70d"},
    {8, "908d20cddb355ce6845dacbd9c2c371ff2c02e72a14e3892c3c1377d093297d7"},
    {9, "908d20cddb355ce6845dacbd9c2c371ff2c02e72a14e3892c3c1377d093297d7"},
    {12, "b6f61a8b76a94d64f20ce727fc1d4a765ec7771b9552a5a33e302b0301f1f409"},
};

/* 0x22e44c scans records for the next active slot. Firmware lookup
 * 0x4dc774 follows links at +0x3c. The 32 send counters cleared at
 * 0x58ab60 are incremented at 0x589fd4 and compared and reset at
 * 0x590938..0x590950 (0x7c4e60 + 0x384 + 4 * slot). */
static const machine_nodebus_profile_t jurassic_park_pro_1_16_0_nodebus = {
    .node_record_base_va = 0x730430ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0cULL,
    .node_status_ok_patch_va = 0x2529acULL,
    .node_send_counter_va = 0x7c51e4ULL,
    .firmware_list_head_va = 0x7ab54cULL,
    .lpc_chip_vtable_va = 0x65bfbcULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21,
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .slot_versions = jurassic_park_pro_1_16_0_slot_versions,
    .slot_version_count = sizeof(jurassic_park_pro_1_16_0_slot_versions) /
                          sizeof(jurassic_park_pro_1_16_0_slot_versions[0]),
    .populated_slots = jurassic_park_pro_1_16_0_nodebus_slots,
    .populated_slot_count = sizeof(jurassic_park_pro_1_16_0_nodebus_slots) /
                            sizeof(jurassic_park_pro_1_16_0_nodebus_slots[0]),
    .lighting_applications = jurassic_park_pro_1_16_0_lighting,
    .lighting_application_count = sizeof(jurassic_park_pro_1_16_0_lighting) /
                                  sizeof(jurassic_park_pro_1_16_0_lighting[0]),
    .optional_slots = jurassic_park_pro_1_16_0_optional_slots,
    .optional_slot_count = sizeof(jurassic_park_pro_1_16_0_optional_slots) /
                           sizeof(jurassic_park_pro_1_16_0_optional_slots[0]),
};

/* Directory 0x6bca54 includes INVALID, TROUGH and AUTO PLUNGER.
 * 0x20dcc0 loads the six-ball limit. The five-byte personality bitmap
 * is indirect, so the direct two-word diagnostic is unused. */
static const machine_start_diag_profile_t jurassic_park_pro_1_16_0_start_diag = {
    .phase_mask_va = 0x788492ULL,
    .installed_balls_va = 0x6bdefcULL,
    .device_table_va = 0x6e98e8ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 2,
    .device_update_va = 0x210580ULL,
    .device_increment_va = 0x210998ULL,
    .device_decrement_va = 0x210a04ULL,
    .device_tick_va = 0x20cba4ULL,
    .verified = 1,
};

/* 0x408a68 allocates 64 descriptors with stacks. Event creation
 * 0x408b64 clears 0xf0 bytes and installs the context via 0x4def88. */
static const machine_event_queue_profile_t jurassic_park_pro_1_16_0_event_queue = {
    .queue_state_va = 0x7880d8ULL,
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
    .verified = 0x1,
};

/* All direct callers of the factory query at 0x3366a0. */
static const machine_bl_patch_t jurassic_park_pro_1_16_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x49e2f0ULL, 0xebfa60eau},
    {"factory_key_site_2", 0x40c680ULL, 0xebfca806u},
    {"factory_key_site_3", 0x4ce580ULL, 0xebf9a046u},
    {"factory_key_site_4", 0x3f56c8ULL, 0xebfd03f4u},
    {"factory_key_site_5", 0x23b998ULL, 0xeb03eb40u},
};

/* SD latch read by 0x4b1754, 0x4b1c50 and 0x5003e4. */
static const machine_word_patch_t jurassic_park_pro_1_16_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x4f9f38ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x4fa92cULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x4fa930ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x4faff8ULL, 0xe3a03001u, 0xe3a03000u},
};

/* The initial worker and retention changes require decoder-local
 * PNG scratch. Both literal loads resolve to 0x7c561c. */
static const machine_word_patch_t jurassic_park_pro_1_16_0_local_ic_word_patches[] = {
    {"image_cache_idle_retention", 0x41b7b8ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x41f268ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error", 0x41f26cULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker", 0x41c4acULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf", 0x5a66c8ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf", 0x5a6700ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x4b5e10ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x4b5e1cULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t jurassic_park_pro_1_16_0_patch_profile = {
    .factory_config_bl_sites = jurassic_park_pro_1_16_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(jurassic_park_pro_1_16_0_factory_config_bl_sites) /
                                    sizeof(jurassic_park_pro_1_16_0_factory_config_bl_sites[0]),
    .runtime_word_patches = jurassic_park_pro_1_16_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(jurassic_park_pro_1_16_0_runtime_word_patches) /
                                sizeof(jurassic_park_pro_1_16_0_runtime_word_patches[0]),
    .local_ic_word_patches = jurassic_park_pro_1_16_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(jurassic_park_pro_1_16_0_local_ic_word_patches) /
                                 sizeof(jurassic_park_pro_1_16_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* 0x25246c writes language, state 2 and complemented checksum. */
static const machine_eeprom_marker_repair_t jurassic_park_pro_1_16_0_eeprom_marker_repairs[] = {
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

/* Boot calls 0x21191c to enqueue event 0x32. The sole normal POP
 * restores nine registers to the trampoline at 0x4dee60. Node getter
 * 0x2549f4 reads +0x80/+0x164. Bitmap allocator 0x214164 uses
 * (34 >> 3) + 1 bytes. */
static const machine_startup_profile_t jurassic_park_pro_1_16_0_startup = {
    .game_sha256 = "b4994e63951f6ef3c2353b02395533e866a847b5008bbdf47f1f81c09872dd44",
    .initialization_entry_va = 0x23bd5cULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x25453cULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x20e0dcULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x20e314ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x4dee68ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x73292cULL,
    .node_state_va = 0x732a10ULL,
    .boot_complete_va = 0x7323b0ULL,
    .factory_bitmap_pointer_va = 0x72dedcULL,
    .bitmap_size = 5,
    .verified = 1,
};

/* 0x45ae8 constructs the RuleMap singleton at 0x724564. Its constructor
 * 0x186100 sets the RuleMap address point and allocates 13 node rows
 * and two rows each for active, cleared and mask routes. Player 1 is
 * one-based. The probe reader rejects absent vector storage. */
#define JP_RULEMAP_PROBE_CAPACITY 32u /* KIKI_PROFILE_PROBE_CAPACITY ABI bound. */
#define JP_RULEMAP_DIRECT(tag_, offset_) \
    { .tag = tag_, .root_va = 0x724564ULL, .offsets = {offset_}, .width = 4u }
#define JP_RULEMAP_POINTER(tag_, pointer_offset_, value_offset_, width_) \
    { \
        .tag = tag_, \
        .root_va = 0x724564ULL, \
        .offsets = {pointer_offset_, value_offset_}, \
        .dereference_count = 1u, \
        .width = width_, \
    }

static const machine_profile_probe_value_label_t
jurassic_park_pro_1_16_0_rulemap_vtable_label[] = {
    { .value = 0x00614110u, .label = "RuleMap vtable" },
};

static const machine_profile_probe_t jurassic_park_pro_1_16_0_profile_probe_values[] = {
    {
        .tag = "rulemap-vtable",
        .root_va = 0x724564ULL,
        .offsets = {0},
        .width = 4u,
        .value_labels = jurassic_park_pro_1_16_0_rulemap_vtable_label,
        .value_label_count =
            sizeof(jurassic_park_pro_1_16_0_rulemap_vtable_label) /
            sizeof(jurassic_park_pro_1_16_0_rulemap_vtable_label[0]),
    },
    JP_RULEMAP_DIRECT("rulemap-p1-phase", 0x60),
    JP_RULEMAP_DIRECT("rulemap-p1-node", 0x70),
    JP_RULEMAP_DIRECT("rulemap-p1-o0a4", 0xa4),
    JP_RULEMAP_DIRECT("rulemap-p1-o0b4", 0xb4),
    JP_RULEMAP_DIRECT("rulemap-p1-rescue-mask", 0xc4),
    JP_RULEMAP_DIRECT("rulemap-p1-mode-flags", 0x114),
    JP_RULEMAP_DIRECT("rulemap-p1-o138", 0x138),
    JP_RULEMAP_DIRECT("rulemap-p1-o150", 0x150),
    JP_RULEMAP_DIRECT("rulemap-p1-o160", 0x160),
    JP_RULEMAP_DIRECT("rulemap-p1-o180", 0x180),
    JP_RULEMAP_DIRECT("rulemap-p1-o1a0", 0x1a0),
    JP_RULEMAP_DIRECT("rulemap-p1-path-index", 0x1b0),
    JP_RULEMAP_POINTER("rulemap-node-00-state", 0x80, 0x00, 4u),
    JP_RULEMAP_POINTER("rulemap-node-01-state", 0x80, 0x10, 4u),
    JP_RULEMAP_POINTER("rulemap-node-02-state", 0x80, 0x20, 4u),
    JP_RULEMAP_POINTER("rulemap-node-03-state", 0x80, 0x30, 4u),
    JP_RULEMAP_POINTER("rulemap-node-04-state", 0x80, 0x40, 4u),
    JP_RULEMAP_POINTER("rulemap-node-05-state", 0x80, 0x50, 4u),
    JP_RULEMAP_POINTER("rulemap-node-06-state", 0x80, 0x60, 4u),
    JP_RULEMAP_POINTER("rulemap-node-07-state", 0x80, 0x70, 4u),
    JP_RULEMAP_POINTER("rulemap-node-08-state", 0x80, 0x80, 4u),
    JP_RULEMAP_POINTER("rulemap-node-09-state", 0x80, 0x90, 4u),
    JP_RULEMAP_POINTER("rulemap-node-10-state", 0x80, 0xa0, 4u),
    JP_RULEMAP_POINTER("rulemap-node-11-state", 0x80, 0xb0, 4u),
    JP_RULEMAP_POINTER("rulemap-node-12-state", 0x80, 0xc0, 4u),
    JP_RULEMAP_POINTER("rulemap-route-0-active", 0xd8, 0x00, 1u),
    JP_RULEMAP_POINTER("rulemap-route-1-active", 0xd8, 0x04, 1u),
    JP_RULEMAP_POINTER("rulemap-route-0-cleared", 0xe4, 0x00, 1u),
    JP_RULEMAP_POINTER("rulemap-route-1-cleared", 0xe4, 0x04, 1u),
    JP_RULEMAP_POINTER("rulemap-route-0-mask", 0xf0, 0x00, 4u),
    JP_RULEMAP_POINTER("rulemap-route-1-mask", 0xf0, 0x10, 4u),
};

enum {
    JP_RULEMAP_PROBE_COUNT =
        sizeof(jurassic_park_pro_1_16_0_profile_probe_values) /
        sizeof(jurassic_park_pro_1_16_0_profile_probe_values[0]),
};

typedef char jurassic_park_pro_1_16_0_rulemap_probe_capacity_guard[
    JP_RULEMAP_PROBE_COUNT <= JP_RULEMAP_PROBE_CAPACITY ? 1 : -1];

static const machine_profile_probe_profile_t
jurassic_park_pro_1_16_0_profile_probes = {
    .probes = jurassic_park_pro_1_16_0_profile_probe_values,
    .probe_count = JP_RULEMAP_PROBE_COUNT,
    .verified = 1,
};

#undef JP_RULEMAP_POINTER
#undef JP_RULEMAP_DIRECT
#undef JP_RULEMAP_PROBE_CAPACITY

/* Observe transport, normal classification and the mismatch exit
 * independently of the node compatibility patch. */
static const machine_guest_trace_point_t jurassic_park_pro_1_16_0_guest_trace_points[] = {
    {"node_classifier_first_result", 0x252738ULL, 0u, 0u, 0u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
    {"node_classifier_normal_status_ok", 0x2529fcULL, 0u, 0u, 0u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
    {"node_classifier_patched_mismatch", 0x2529acULL, 0u, 0u, 0u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
    {"node_classifier_firmware_lookup", 0x2528c0ULL, 0u, 0u, 0u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
    {"logical_switch_read_result", 0x3225a8ULL, 0u, 0u, 0u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
};

static const machine_guest_trace_profile_t jurassic_park_pro_1_16_0_guest_trace = {
    .points = jurassic_park_pro_1_16_0_guest_trace_points,
    .point_count = sizeof(jurassic_park_pro_1_16_0_guest_trace_points) /
                   sizeof(jurassic_park_pro_1_16_0_guest_trace_points[0]),
    .verified = 1,
};

const machine_profile_t jurassic_park_pro_1_16_0_profile = {
    .profile_id = "JURASSIC_PARK_PRO/1.16.0",
    .startup = &jurassic_park_pro_1_16_0_startup,
    .event_queue = &jurassic_park_pro_1_16_0_event_queue,
    .game_id = "JURASSIC_PARK_PRO",
    .game_version = "1.16.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Jurassic Park Pro",
    .game_dir_name = "jurassic_park_pro",
    .stern_model_code = "M1",
    .stern_game_number = "500-55M1-01",
    .machine_configuration_code = "M1",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = jurassic_park_pro_1_16_0_switches,
    .switch_count = sizeof(jurassic_park_pro_1_16_0_switches) /
                    sizeof(jurassic_park_pro_1_16_0_switches[0]),
    .drivers = jurassic_park_pro_1_16_0_drivers,
    .driver_count = sizeof(jurassic_park_pro_1_16_0_drivers) /
                    sizeof(jurassic_park_pro_1_16_0_drivers[0]),
    .driver_switch_feedback =
        jurassic_park_pro_1_16_0_driver_switch_feedback,
    .driver_switch_feedback_count =
        sizeof(jurassic_park_pro_1_16_0_driver_switch_feedback) /
        sizeof(jurassic_park_pro_1_16_0_driver_switch_feedback[0]),
    .topper_lamp_slot = 12,
    .lamps = jurassic_park_pro_1_16_0_lamps,
    .lamp_count = sizeof(jurassic_park_pro_1_16_0_lamps) /
                  sizeof(jurassic_park_pro_1_16_0_lamps[0]),
    .switch_anchors = &jurassic_park_pro_1_16_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &jurassic_park_pro_1_16_0_frame_timer,
    .radium_text = &jurassic_park_pro_1_16_0_radium_text,
    .nodebus = &jurassic_park_pro_1_16_0_nodebus,
    .patches = &jurassic_park_pro_1_16_0_patch_profile,
    .start_diag = &jurassic_park_pro_1_16_0_start_diag,
    .profile_probes = &jurassic_park_pro_1_16_0_profile_probes,
    .guest_trace = &jurassic_park_pro_1_16_0_guest_trace,
    .eeprom_marker_repairs = jurassic_park_pro_1_16_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(jurassic_park_pro_1_16_0_eeprom_marker_repairs) /
                                  sizeof(jurassic_park_pro_1_16_0_eeprom_marker_repairs[0]),
};
