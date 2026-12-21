/* IRON_MAIDEN_LE/1.18.0 — exact-image Spike-2 machine profile.
 *
 * Every runtime VA here is an RVA (image base 0x0; runtime adds game_base).
 * Data anchors are derived from this ELF's readers/writers, with Godzilla LE
 * 1.15.0 as a structural control. Its native ELF VAs already match profile
 * RVAs: the first PT_LOAD is 0x8000, not a Binary Ninja rebase delta.
 * The frame timer is runtime-verified; the physical inventory was reconciled
 * with the LE/Premium manual on 2026-10-02. */
#include "games/spike2/IRON_MAIDEN_LE/1.18.0/machine_profile.h"

#include <stdint.h>

/* Inventory: Iron Maiden LE/Premium manual 780-50N6-00, S3.2-S3.5
 * (printed pp. 12, 14-17, 18-24), reconciled with the 1.18.0 ELF master
 * device table at RVA 0x60c8fc: 85 physical switches, 22 drivers, 152
 * manual lamps, six motor lines and unnumbered backbox GI. Master groups
 * 4/5/6/7/8 map to nodes 0/1/8/9/10 for this exact title, verified against
 * the manual's physical addresses; this is not an architecture-wide rule.
 * Switch runtime IDs count all class-1 master records, including 16 QR
 * statuses preceding the cabinet records. Manual C17-C20 labels override
 * firmware C16-C19 callouts. Service Select/Plus/Minus/Back follow p.17 and
 * the firmware (0-SW-8..11), not the off-by-one pinout legend on p.25.
 * Unnumbered optional topper banks (matrix groups 9/10) remain unexposed.
 * Motor Reference A = 1/2/3, B = 5/6/7 describes the H-bridge wire ends.
 * Firmware commands motor-block selectors 0/1 (signed host motor IDs 1/5).
 * The table owns physical position contacts 62-67;
 * no runtime cam or stepper feedback is synthesized for those switches. */
static const machine_switch_t iron_maiden_le_1_18_0_switches[] = {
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
    {"66", "9-SW-0", "Diverter Motor Up", 9, 0, 76},
    {"67", "9-SW-1", "Diverter Motor Down", 9, 1, 77},
    {"48", "9-SW-2", "Top Eject", 9, 2, 78},
    {"41", "9-SW-3", "Top Ball Sense", 9, 3, 79},
    {"40", "9-SW-4", "Ball Lock", 9, 4, 80},
    {"42", "9-SW-5", "Load Ramp", 9, 5, 81},
    {"39", "9-SW-8", "Captive Ball Hit", 9, 8, 82},
    {"44", "9-SW-9", "Bulls Eye", 9, 9, 83},
    {"45", "9-SW-10", "Inner Ring", 9, 10, 84},
    {"46", "9-SW-11", "Outer Ring", 9, 11, 85},
    {"50", "9-SW-12", "Orbit Detect Opto", 9, 12, 86},
    {"29", "9-SW-16", "Pop Target", 9, 16, 87},
    {"28", "9-SW-18", "Clairvoyant Ball", 9, 18, 88},
    {"26", "9-SW-19", "Mystery Target", 9, 19, 89},
    {"27", "9-SW-20", "Left Spinner", 9, 20, 90},
    {"35", "9-SW-21", "Left Ramp Opto", 9, 21, 91},
    {"36", "9-SW-22", "Left Orbit Opto", 9, 22, 92},
    {"37", "9-SW-23", "Right Spinner", 9, 23, 93},
    {"62", "9-SW-24", "Ramp Motor CPU Unload", 9, 24, 94},
    {"63", "9-SW-25", "Ramp Motor Load", 9, 25, 95},
    {"64", "9-SW-26", "Ramp Motor Unload", 9, 26, 96},
    {"65", "9-SW-27", "Ramp Motor Flat", 9, 27, 97},
    {"31", "9-SW-28", "Left Pop Bumper", 9, 28, 98},
    {"32", "9-SW-29", "Right Pop Bumper", 9, 29, 99},
    {"33", "9-SW-30", "Bottom Pop Bumper", 9, 30, 100},
    {"30", "9-SW-31", "Skillshot Target", 9, 31, 101},
};

static const machine_driver_t iron_maiden_le_1_18_0_drivers[] = {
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
    {"15", "9-DR-6",  "Up/Down Ramp", 9, 6, MACHINE_DRIVER_COIL},
    {"16", "9-DR-7",  "Tomb Lock Gate", 9, 7, MACHINE_DRIVER_COIL},
    {"18", "9-DR-8",  "Top Eject", 9, 8, MACHINE_DRIVER_COIL},
    {"19", "9-DR-4",  "Bottom Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"20", "9-DR-1",  "Up/Down Ramp Release", 9, 1, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2",  "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3",  "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4",  "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
    /* Captured 1.18.0 Configure frames on 2026-10-02:
     * 89 15 51 00 58 59 .. b8 39 3a .. = sarcophagus, 9-SW-24/25, LP56/57/58.
     * 89 15 51 01 41 40 .. bb 3c 3d .. = tomb diverter, 9-SW-1/0, LP59/60/61.
     * The six LP rows below are wire references, not competing host outputs. */
    {"1", "9-MTR-A", "Sarcophagus Motor", 9, 0, MACHINE_DRIVER_MOTOR},
    {"5", "9-MTR-B", "Tomb Diverter Motor", 9, 1, MACHINE_DRIVER_MOTOR},
};

static const machine_lamp_t iron_maiden_le_1_18_0_lamps[] = {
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
    {"32", "8-LP-35",  "Clairvoyant Orb-R", 8, 35, MACHINE_LAMP_RGB_R},
    {"33", "8-LP-36",  "Clairvoyant Orb-G", 8, 36, MACHINE_LAMP_RGB_G},
    {"34", "8-LP-37",  "Clairvoyant Orb-B", 8, 37, MACHINE_LAMP_RGB_B},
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
    {"151", "8-LP-0",  "Bottom GI-Red", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1",  "Bottom GI-Wht", 8, 1, MACHINE_LAMP_GI},
    {"154", "9-LP-0",  "Top GI-Red", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1",  "Top GI-Wht", 9, 1, MACHINE_LAMP_GI},
    {"156", "9-LP-2",  "Backpanel GI", 9, 2, MACHINE_LAMP_GI},
    {"160", "8-LP-30",  "Left Lightning Flash", 8, 30, MACHINE_LAMP_FLASHER},
    {"161", "8-LP-19",  "Right Lightning Flash", 8, 19, MACHINE_LAMP_FLASHER},
    {"162", "8-LP-45",  "Left Spinner Flash", 8, 45, MACHINE_LAMP_FLASHER},
    {"163", "8-LP-4",  "Right Side Flash", 8, 4, MACHINE_LAMP_FLASHER},
    {"165", "9-LP-16",  "Spot Left", 9, 16, MACHINE_LAMP_FEATURE},
    {"166", "8-LP-3",  "Spot Right", 8, 3, MACHINE_LAMP_FEATURE},
    {"167", "9-LP-17",  "Right Spinner Flash", 9, 17, MACHINE_LAMP_FLASHER},
    {"168", "9-LP-33",  "Lock Flash", 9, 33, MACHINE_LAMP_FLASHER},
    {"169", "9-LP-44",  "Scoop Flash", 9, 44, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-5",  "Sarcophagus Flash", 9, 5, MACHINE_LAMP_FLASHER},
    {"171", "9-LP-3",  "Tomb Flash", 9, 3, MACHINE_LAMP_FLASHER},
    {"172", "9-LP-4",  "Pharaoh Flash", 9, 4, MACHINE_LAMP_FLASHER},
    {"173", "8-LP-57",  "Left Pop Bumper Flash", 8, 57, MACHINE_LAMP_FLASHER},
    {"180", "10-LP-1",  "Intelligent Dome 1-R", 10, 1, MACHINE_LAMP_RGB_R},
    {"181", "10-LP-0",  "Intelligent Dome 1-G", 10, 0, MACHINE_LAMP_RGB_G},
    {"182", "10-LP-2",  "Intelligent Dome 1-B", 10, 2, MACHINE_LAMP_RGB_B},
    {"183", "10-LP-4",  "Intelligent Dome 2-R", 10, 4, MACHINE_LAMP_RGB_R},
    {"184", "10-LP-3",  "Intelligent Dome 2-G", 10, 3, MACHINE_LAMP_RGB_G},
    {"185", "10-LP-5",  "Intelligent Dome 2-B", 10, 5, MACHINE_LAMP_RGB_B},
    {"186", "10-LP-7",  "Intelligent Dome 3-R", 10, 7, MACHINE_LAMP_RGB_R},
    {"187", "10-LP-6",  "Intelligent Dome 3-G", 10, 6, MACHINE_LAMP_RGB_G},
    {"188", "10-LP-8",  "Intelligent Dome 3-B", 10, 8, MACHINE_LAMP_RGB_B},
    {"189", "10-LP-10",  "Intelligent Dome 4-R", 10, 10, MACHINE_LAMP_RGB_R},
    {"190", "10-LP-9",  "Intelligent Dome 4-G", 10, 9, MACHINE_LAMP_RGB_G},
    {"191", "10-LP-11",  "Intelligent Dome 4-B", 10, 11, MACHINE_LAMP_RGB_B},
    {"192", "10-LP-13",  "Intelligent Dome 5-R", 10, 13, MACHINE_LAMP_RGB_R},
    {"193", "10-LP-12",  "Intelligent Dome 5-G", 10, 12, MACHINE_LAMP_RGB_G},
    {"194", "10-LP-14",  "Intelligent Dome 5-B", 10, 14, MACHINE_LAMP_RGB_B},
    {"195", "10-LP-16",  "Intelligent Dome 6-R", 10, 16, MACHINE_LAMP_RGB_R},
    {"196", "10-LP-15",  "Intelligent Dome 6-G", 10, 15, MACHINE_LAMP_RGB_G},
    {"197", "10-LP-17",  "Intelligent Dome 6-B", 10, 17, MACHINE_LAMP_RGB_B},
    {"198", "10-LP-19",  "Intelligent Dome 7-R", 10, 19, MACHINE_LAMP_RGB_R},
    {"199", "10-LP-18",  "Intelligent Dome 7-G", 10, 18, MACHINE_LAMP_RGB_G},
    {"200", "10-LP-20",  "Intelligent Dome 7-B", 10, 20, MACHINE_LAMP_RGB_B},
    {"201", "10-LP-22",  "Intelligent Dome 8-R", 10, 22, MACHINE_LAMP_RGB_R},
    {"202", "10-LP-21",  "Intelligent Dome 8-G", 10, 21, MACHINE_LAMP_RGB_G},
    {"203", "10-LP-23",  "Intelligent Dome 8-B", 10, 23, MACHINE_LAMP_RGB_B},
    {"204", "10-LP-25",  "Intelligent Dome 9-R", 10, 25, MACHINE_LAMP_RGB_R},
    {"205", "10-LP-24",  "Intelligent Dome 9-G", 10, 24, MACHINE_LAMP_RGB_G},
    {"206", "10-LP-26",  "Intelligent Dome 9-B", 10, 26, MACHINE_LAMP_RGB_B},
    {"207", "10-LP-28",  "Intelligent Dome 10-R", 10, 28, MACHINE_LAMP_RGB_R},
    {"208", "10-LP-27",  "Intelligent Dome 10-G", 10, 27, MACHINE_LAMP_RGB_G},
    {"209", "10-LP-29",  "Intelligent Dome 10-B", 10, 29, MACHINE_LAMP_RGB_B},
    {"210", "10-LP-31",  "Intelligent Dome 11-R", 10, 31, MACHINE_LAMP_RGB_R},
    {"211", "10-LP-30",  "Intelligent Dome 11-G", 10, 30, MACHINE_LAMP_RGB_G},
    {"212", "10-LP-32",  "Intelligent Dome 11-B", 10, 32, MACHINE_LAMP_RGB_B},
    {"213", "10-LP-34",  "Intelligent Dome 12-R", 10, 34, MACHINE_LAMP_RGB_R},
    {"214", "10-LP-33",  "Intelligent Dome 12-G", 10, 33, MACHINE_LAMP_RGB_G},
    {"215", "10-LP-35",  "Intelligent Dome 12-B", 10, 35, MACHINE_LAMP_RGB_B},
    {"", "9-LP-56",  "Motor A Enable-Lock", 9, 56, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-57",  "Motor A Control 1A-Lock", 9, 57, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-58",  "Motor A Control 2A-Lock", 9, 58, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-59",  "Motor B Enable-Diverter", 9, 59, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-60",  "Motor B Control 1A-Diverter", 9, 60, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-61",  "Motor B Control 2A-Diverter", 9, 61, MACHINE_LAMP_DIGITAL},
};

/* Captive Ball Hit is a momentary impact contact, not captive-ball presence.
 * Spoon contacts 28/41 are left to the host's physical mechanism model. */
static const char *const iron_maiden_le_1_18_0_rest_open[] = {"39", NULL};
static const char *const iron_maiden_le_1_18_0_rest_closed[] = {"C24", NULL};

/* switch_anchors: read_switch_state/translate_switch are unique full-body twins
 * of Godzilla 0x432880/0x43341c; switch_array_ptr is the movw+movt address
 * formed in both, switch_count_ptr the one formed in read_switch_state only,
 * channel_idle_base = array + 0x24, stride 0xa0 / entry 0x20 / state +0x18. */
static const machine_switch_anchors_t iron_maiden_le_1_18_0_switch_anchors = {
    .switch_array_ptr_va = 0x655908ULL,
    .switch_count_ptr_va = 0x65fc90ULL,
    .channel_idle_base_va = 0x65592cULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x2ff454ULL,
    .translate_switch_va = 0x2ffff0ULL,
    .switch_ok_gate_va = 0,
    /* Exact instruction twins: queued-edge strh [r0,#0x16], delivered-state
     * strb [r4,#0x18], and the scheduler consumer. Diagnostic hooks only. */
    .switch_event_enqueue_va = 0x3000fcULL,
    .switch_event_dispatch_va = 0x2ffd58ULL,
    .switch_event_schedule_va = 0x2ffcc4ULL,
};

/* frame_timer: the guest's own timer_create request, captured live via
 * KIKI_ARM32_TIMER_TRACE (ground truth; not statically derivable). The ARM32
 * timer emulation refuses any SIGEV_THREAD whose callback/argument do not match. */
static const machine_frame_timer_profile_t iron_maiden_le_1_18_0_frame_timer = {
    .callback_va = 0x2f2ea8ULL,
    .callback_argument_va = 0x62c018ULL,
    .proc_dispatch_va = 0x35b76cULL,
    .verified = 1,
};

/* Exact Radium::Text vtable _ZTVN6Radium4TextE at 0x5ce560:
 * address point + slot 39 points to 0x48fea8 (not Godzilla's slot 41).
 * Render reads enabled +0xb2 and the object strings at +0x10/+0xc0. */
static const machine_radium_text_profile_t iron_maiden_le_1_18_0_radium_text = {
    .render_va = 0x48fea8ULL,
    .vtable_address_point_va = 0x5ce568ULL,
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

/* nodebus: lpc_chip_vtable located by scanning for Godzilla's HW-constant chip-id
 * column (stride 0x1c); node_status_ok_patch is the classifier's version-mismatch
 * `mov r3,#7` (str r3,[rN,#0x18] then a branch, guarded by a reg-reg cmp), the byte
 * the runtime rewrites 0x07->0x02. firmware_v = 01/21/00/00 (node fw 1.33.0).
 * sub_1e3734 and sub_1e37a4 independently form the node-record base and
 * use slot * 0xe0. The classifier's accessor sub_1e3acc scans forward to
 * a nonzero +0x0c record. sub_3f0b10 builds the firmware list (next +0x3c),
 * independently read by the key-pair lookup sub_3f0dc4.
 * sub_4d3818 clears 0x80 bytes at 0x6c00bc; ExchangeData/sub_4d298c
 * increments [node & 31]; the 0xff validator/sub_4d9538 compares the
 * reply against that cell and clears it. A zero acknowledgement causes
 * repeated node configuration even when the classifier reports OK. */

/* LE/Premium manual S3.1 p.11 confirms CPU 0, cabinet 1, playfield 8/9
 * and SPI-only 10 (intelligent RGB domes). The firmware also includes the
 * node-4 IC reader; this is the existing commissioned configuration.
 * Passive serial LED/motor sub-boards 8a-e, 9a-c and 10a are not node slots. */
static const machine_nodebus_slot_t iron_maiden_le_1_18_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
};

/* Exact bundled HEX versions, independently read from the running loader's
 * records via guest-memory reads: pinnode 1.33.0/type 1, node4 type 3,
 * ws2812node type 5. The generic firmware probe cannot follow this title's
 * heap-allocated list through its ELF-only memory span; pin the wire replies
 * explicitly instead of silently advertising type 0 for every node. */
static const machine_nodebus_slot_version_t iron_maiden_le_1_18_0_node_versions[] = {
    {1, 1, 33, 0, 1},
    {4, 1, 33, 0, 3},
    {8, 1, 33, 0, 1},
    {9, 1, 33, 0, 1},
    {10, 1, 33, 0, 5},
};

/* factory_blocks intentionally absent: node 10 drives the intelligent RGB
 * domes, not a factory-calibrated servo mechanism. The two mechanical motors
 * are node-9 H-bridges with table-owned limit contacts. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t iron_maiden_le_1_18_0_nodebus = {
    .node_record_base_va = 0x62a178ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0cULL,
    .node_send_counter_va = 0x6c00bcULL,
    .firmware_list_head_va = 0x65f770ULL,
    .node_status_ok_patch_va = 0x37e93cULL,
    .lpc_chip_vtable_va = 0x57f428ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = iron_maiden_le_1_18_0_nodebus_slots,
    .populated_slot_count = sizeof(iron_maiden_le_1_18_0_nodebus_slots) /
                            sizeof(iron_maiden_le_1_18_0_nodebus_slots[0]),
    .slot_versions = iron_maiden_le_1_18_0_node_versions,
    .slot_version_count = sizeof(iron_maiden_le_1_18_0_node_versions) /
                          sizeof(iron_maiden_le_1_18_0_node_versions[0]),
    .runtime_offsets_verified = 0,
};

/* sub_1037bc scans four 12-byte rows at 0x545a88: runtime switch IDs
 * 94/97/96/95, i.e. 9-SW-24/27/26/25 (CPU Unload/Flat/Unload/Load).
 * sub_104764 resolves a requested row through sub_103bb0 into the motor Go
 * switch reference. Configure names only endpoints 24/25; the intermediate
 * targets 27/26 must also be admitted and reported by the node model.
 * Diverter selector 1 has the ordinary 9-SW-1..0 run and needs no override. */
static const machine_motor_block_positions_t iron_maiden_le_1_18_0_motor_positions[] = {
    {9, 0, 4, {24, 27, 26, 25}},
};

/* Exact ball-device table: four rows, TROUGH/AUTO PLUNGER/CENTER EJECT/
 * SARCOPHAGUS (row zero is INVALID). sub_11346c and sub_10fa90 form the
 * table independently; count writes are strb [object,#0x17]. The phase
 * word is consumed in sub_11346c; sub_110b80 reads the installed-ball byte.
 * No verified personality bitmap is needed for these read-only diagnostics. */
static const machine_start_diag_profile_t iron_maiden_le_1_18_0_start_diag = {
    .phase_mask_va = 0x65d67aULL,
    .installed_balls_va = 0x5d2f00ULL,
    .device_table_va = 0x5f31c0ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 4,
    .device_update_va = 0x11346cULL,
    .device_increment_va = 0x113884ULL,
    .device_decrement_va = 0x1138f0ULL,
    .device_tick_va = 0x10fa90ULL,
    .verified = 1,
};

/* sub_35bba4 allocates/initializes 0x100-byte entries (not the 0x140
 * used by newer games). sub_35b954 links +0x80/+0x84, sub_35b76c advances
 * the current entry, and sub_35c3e0 tests membership in this same queue. */
static const machine_event_queue_profile_t iron_maiden_le_1_18_0_event_queue = {
    .queue_state_va = 0x658c18ULL,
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

/* Factory-key DRM bypass. query twin of Godzilla 0x2d7ab8 = 0x391670;
 * these are its BL callers with the live instruction word (bl_expected makes the
 * applier fail closed on any mismatch). Each is patched -> mov r0,#1. */
static const machine_bl_patch_t iron_maiden_le_1_18_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x2dbb84ULL, 0xeb02d6b9u},
    {"factory_key_site_2", 0x2f173cULL, 0xeb027fcbu},
    {"factory_key_site_3", 0x351408ULL, 0xeb010098u},
    {"factory_key_site_4", 0x392a38ULL, 0xebfffb0cu},
    {"factory_key_site_5", 0x3c1a9cULL, 0xebff3ef3u},
};

/* SD game-validation bypass. The error-latch accessor was pinned by boot-gate
 * chunkfind + its `ldr r0,[r0,#imm]; bx lr` shape, with 2-3 independent callers
 * agreeing; repair-seq sits at latch+0x9f4 (a push entry) and the game-start
 * setter at latch+0x10c0 (a `mov r3,#1`), matching the Godzilla/Beatles offsets.
 * expected words are read live from this binary; the applier fail-closes. */
static const machine_word_patch_t iron_maiden_le_1_18_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x3bcfe0ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x3bd9d4ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x3bd9d8ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x3be0a0ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Local-IC notification raiser sub_416be8: unique 42-instruction twin of
 * Godzilla LE 1.15.0 sub_363a44; arg 0/1 raises bits 0x40/0x80.
 *
 * Image-cache prewarm follows Deadpool LE 1.16.0 with independently verified
 * twins: preload sub_3de040, worker sub_3db998, reclamation sub_3dac18.
 * Initialize entry pending/error together, wake the native worker, and retain
 * unused images for 8960 frame ticks. Keep normal mutex/refcount/shutdown
 * handling. Concurrent PNG decode requires the companion fix: sub_4ef2ec
 * uses shared code-length table 0x6c04f4. Its r5 is the zbuf; +0x20 is dead
 * z_length storage until code lengths have been decoded. Rebuild and read
 * the temporary table there, then let the original code rebuild z_length
 * and z_distance. Both literal-load instructions are verified below.
 * Forced-offline mode skips this entire local-IC-only list. */
static const machine_word_patch_t iron_maiden_le_1_18_0_local_ic_word_patches[] = {
    {"image_cache_idle_retention",       0x3dacf0ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x3de7a0ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error",     0x3de7a4ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker",  0x3db9e4ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf",    0x4ef380ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf",   0x4ef3b8ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification",   0x416c48ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification",          0x416c54ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t iron_maiden_le_1_18_0_patch_profile = {
    .factory_config_bl_sites = iron_maiden_le_1_18_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(iron_maiden_le_1_18_0_factory_config_bl_sites) /
                                    sizeof(iron_maiden_le_1_18_0_factory_config_bl_sites[0]),
    .runtime_word_patches = iron_maiden_le_1_18_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(iron_maiden_le_1_18_0_runtime_word_patches) /
                                sizeof(iron_maiden_le_1_18_0_runtime_word_patches[0]),
    .local_ic_word_patches = iron_maiden_le_1_18_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(iron_maiden_le_1_18_0_local_ic_word_patches) /
                                 sizeof(iron_maiden_le_1_18_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided-setup completion marker. The writer is a full-body twin of Godzilla's
 * (0x3ffcb4), so its slave 0x50 / offset 0x140 / {state,2,cksum16} shape carries
 * over verbatim. Repairs an existing incomplete marker only; a no-op on a virgin
 * 0xff EEPROM, so it never skips a genuinely-needed Guided Setup. */
static const machine_eeprom_marker_repair_t iron_maiden_le_1_18_0_eeprom_marker_repairs[] = {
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

/* Exact-image static startup proof: STARTUP_READINESS.md. Native pending. */
static const machine_startup_profile_t iron_maiden_le_1_18_0_startup = {
    .game_sha256 = "0b915bff0d924ebf6f8022bde6a64a66aa2784d446b2c1eb1655ab3dc9633434",
    .initialization_entry_va = 0x3c1e60ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x3804ccULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x110fc8ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x111200ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x45c614ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .node_flags_va = 0x659298ULL,
    .node_state_va = 0x65937cULL,
    .boot_complete_va = 0x65cac8ULL,
    .factory_bitmap_pointer_va = 0x656fc8ULL,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .bitmap_size = 5,
    .verified = 1,
};

const machine_profile_t iron_maiden_le_1_18_0_profile = {
    /* Both cam mechanisms use host-owned switches 62-67 and the motor-block
     * protocol below. Synthetic timed feedback would compete with the table's
     * physical contacts, so drivers.motor_position_feedback does not apply. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .switches = iron_maiden_le_1_18_0_switches,
    .switch_count = sizeof(iron_maiden_le_1_18_0_switches) / sizeof(iron_maiden_le_1_18_0_switches[0]),
    .drivers = iron_maiden_le_1_18_0_drivers,
    .driver_count = sizeof(iron_maiden_le_1_18_0_drivers) / sizeof(iron_maiden_le_1_18_0_drivers[0]),
    .lamps = iron_maiden_le_1_18_0_lamps,
    .lamp_count = sizeof(iron_maiden_le_1_18_0_lamps) / sizeof(iron_maiden_le_1_18_0_lamps[0]),
    .rest_open_switch_ids = iron_maiden_le_1_18_0_rest_open,
    .rest_closed_switch_ids = iron_maiden_le_1_18_0_rest_closed,
    .profile_id = "IRON_MAIDEN_LE/1.18.0",
    .startup = &iron_maiden_le_1_18_0_startup,
    .game_id = "IRON_MAIDEN_LE",
    .game_version = "1.18.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Iron Maiden LE",
    .game_dir_name = "iron_maiden_le",
    /* Confirmed by 1.18.0 machine_configuration_number broadcast. */
    .stern_model_code = "N7",
    .stern_game_number = "500-55N7-01",
    .machine_configuration_code = "N7",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switch_anchors = &iron_maiden_le_1_18_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &iron_maiden_le_1_18_0_frame_timer,
    .radium_text = &iron_maiden_le_1_18_0_radium_text,
    .start_diag = &iron_maiden_le_1_18_0_start_diag,
    .event_queue = &iron_maiden_le_1_18_0_event_queue,
    .nodebus = &iron_maiden_le_1_18_0_nodebus,
    .patches = &iron_maiden_le_1_18_0_patch_profile,
    .eeprom_marker_repairs = iron_maiden_le_1_18_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(iron_maiden_le_1_18_0_eeprom_marker_repairs) /
                                  sizeof(iron_maiden_le_1_18_0_eeprom_marker_repairs[0]),
    /* Captured Configure and Go name 0x40|switch targets; physical contacts
     * are supplied by the host table, never synthesized by the runtime. */
    .motor_block_switch_targets = 1,
    .motor_block_positions = iron_maiden_le_1_18_0_motor_positions,
    .motor_block_position_count = sizeof(iron_maiden_le_1_18_0_motor_positions) /
                                 sizeof(iron_maiden_le_1_18_0_motor_positions[0]),
};
