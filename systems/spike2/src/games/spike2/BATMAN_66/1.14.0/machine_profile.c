/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

/* BATMAN_66/1.14.0 — Spike-2 new-family bring-up (fail-closed).
 *
 * Every runtime VA here is an RVA (image base 0x0; runtime adds game_base).
 * Every derivation reproduced Godzilla LE 1.15.0's committed values as a
 * positive control before it was trusted on this binary.
 *
 * DERIVED STATICALLY (this is the complete static-analysis set for this title):
 *   switch_anchors, factory-key BL sites, SD-validation word patches, nodebus
 *   lpc_chip_vtable + node_status_ok_patch, EEPROM guided-setup done-marker.
 * DERIVED AT RUNTIME: frame_timer (KIKI_ARM32_TIMER_TRACE ground truth),
 *   populated_slots, stern_model_code / machine_configuration_code "I2" (boot and
 *   factory-serial broadcasts, matching the manual's 500-55I2-01).
 * INVENTORY: build_inventory.py rows joined to the manual (see below).
 * LAYOUT: ui_profile_firmware.json from tools/profilegen/extract_device_layout.py.
 * STILL OPEN: machine_configuration_code reconfirmed on a registered run;
 *   start_diag; topper (12) and Villain Vision LCD-insert (24) nodes. */
#include "games/spike2/BATMAN_66/1.14.0/machine_profile.h"

#include <stdint.h>

/* Inventory: rows from tools/profilegen/build_inventory.py on games/batman/game
 * (sha256 8b333e74...3558; all 9 guarded patch words below match it), joined to
 * the Premium/LE manual 500-55I2-01 S3.2-S3.5: 19/19 drivers, 94/94 switches and
 * 125/125 Light+Motor Reference rows agree address-for-address with the tool's
 * default matrix-group map (4/5/6/7/8 -> nodes 0/1/8/9/10), i.e. NO board->node
 * shift (Beatles/SoR shape, not KK/D&D). Node-0 callouts use the manual's
 * C17-C20 (firmware stores C16-C19). sw_id_runtime = 1-based class-1 master
 * order (16 QR records first, as Beatles). Rest-closed needs no ids: Trough 1-6,
 * both EOS and Coin Door Power Interlock match the generic name rules. Played
 * under Kiki 2026-09-28 (boot, trough, flippers, locks, multiball); a full
 * service Switch Test pass is still open. */
static const machine_switch_t batman_66_1_14_0_switches[] = {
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
    {"79", "1-SW-2", "Action Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"92", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"82", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"83", "1-SW-12", "Tournament Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"90", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"85", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"87", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"86", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"88", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"89", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"91", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"93", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"25", "8-SW-8", "(G)ADGET Target", 8, 8, 46},
    {"26", "8-SW-9", "G(A)DGET Target", 8, 9, 47},
    {"27", "8-SW-10", "GA(D)GET Target", 8, 10, 48},
    {"28", "8-SW-11", "GAD(G)ET Target", 8, 11, 49},
    {"29", "8-SW-12", "GADG(E)T Target", 8, 12, 50},
    {"30", "8-SW-13", "GADGE(T) Target", 8, 13, 51},
    {"40", "8-SW-15", "Penguin VUK", 8, 15, 52},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 53},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 54},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 55},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 56},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 57},
    {"46", "8-SW-22", "TV Target-Mid", 8, 22, 58},
    {"47", "8-SW-23", "TV Target-Top", 8, 23, 59},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 60, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 61, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"23", "8-SW-26", "Skill Shot", 8, 26, 62},
    {"45", "8-SW-27", "TV Target-Bot", 8, 27, 63},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 64},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 65},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 66},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 67},
    {"15", "8-SW-32", "Trough 6", 8, 32, 68},
    {"16", "8-SW-33", "Trough 5", 8, 33, 69},
    {"17", "8-SW-34", "Trough 4", 8, 34, 70},
    {"18", "8-SW-35", "Trough 3", 8, 35, 71},
    {"19", "8-SW-36", "Trough 2", 8, 36, 72},
    {"20", "8-SW-37", "Trough 1", 8, 37, 73},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 74},
    {"52", "9-SW-0", "Top Eject", 9, 0, 75},
    {"63", "9-SW-1", "Turntable Motor Location", 9, 1, 76},
    {"64", "9-SW-2", "Turntable Pos. #1 Home", 9, 2, 77},
    {"65", "9-SW-3", "Turntable Pos. #2", 9, 3, 78},
    {"66", "9-SW-4", "Turntable Pos. #3 Away", 9, 4, 79},
    {"32", "9-SW-5", "Left Loop", 9, 5, 80},
    {"33", "9-SW-6", "Left Ramp Exit", 9, 6, 81},
    {"54", "9-SW-8", "Crane Pos. #6 (Away)", 9, 8, 82},
    {"55", "9-SW-9", "Crane Pos. #5", 9, 9, 83},
    {"56", "9-SW-10", "Crane Pos. #4", 9, 10, 84},
    {"57", "9-SW-11", "Crane Pos. #3", 9, 11, 85},
    {"58", "9-SW-12", "Crane Pos. #2", 9, 12, 86},
    {"59", "9-SW-13", "Crane Pos. #1 (Home)", 9, 13, 87},
    {"60", "9-SW-14", "Crane Hit", 9, 14, 88},
    {"39", "9-SW-16", "Spinner", 9, 16, 89},
    {"49", "9-SW-17", "Left Top Lane", 9, 17, 90},
    {"50", "9-SW-18", "Center Top Lane", 9, 18, 91},
    {"51", "9-SW-19", "Right Top Lane", 9, 19, 92},
    {"42", "9-SW-20", "Right Loop", 9, 20, 93},
    {"61", "9-SW-21", "Crane Target", 9, 21, 94},
    {"43", "9-SW-22", "Right Ramp Exit", 9, 22, 95},
    {"35", "9-SW-28", "Left Pop Bumper", 9, 28, 96},
    {"36", "9-SW-29", "Right Pop Bumper", 9, 29, 97},
    {"37", "9-SW-30", "Bottom Pop Bumper", 9, 30, 98},
    {"38", "9-SW-31", "Pop Bumper Target", 9, 31, 99},
    {"68", "10-SW-0", "Turntable Lock 1", 10, 0, 100},
    {"69", "10-SW-1", "Turntable Lock 2", 10, 1, 101},
    {"70", "10-SW-2", "Turntable Lock 3", 10, 2, 102},
    {"71", "10-SW-3", "Bat Computer Target", 10, 3, 103},
    {"72", "10-SW-4", "Crime Analyzer Target", 10, 4, 104},
    {"73", "10-SW-5", "Bat Spinner Opto 1", 10, 5, 105},
    {"74", "10-SW-6", "Bat Spinner Opto 2", 10, 6, 106},
    {"75", "10-SW-7", "Bat Phone Target (x2)", 10, 7, 107},
    {"76", "10-SW-8", "Bat Hit Target", 10, 8, 108},
    {"77", "10-SW-9", "Joker Target 1", 10, 9, 109},
    {"78", "10-SW-10", "Joker Target 2", 10, 10, 110},
};

static const machine_driver_t batman_66_1_14_0_drivers[] = {
    {"1", "8-DR-1", "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"10", "9-DR-8", "Top Eject", 9, 8, MACHINE_DRIVER_COIL},
    {"11", "8-DR-6", "Penguin VUK", 8, 6, MACHINE_DRIVER_COIL},
    {"14", "9-DR-4", "Left Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"15", "9-DR-2", "Right Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"16", "9-DR-3", "Bottom Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"18", "9-DR-6", "Diverter Power", 9, 6, MACHINE_DRIVER_COIL},
    {"20", "9-DR-0", "Magnet", 9, 0, MACHINE_DRIVER_MAGNET},
    {"21", "10-DR-0", "Turntable Lock Release", 10, 0, MACHINE_DRIVER_COIL},
    {"22", "9-DR-7", "Control Gate", 9, 7, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2", "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
    /* Motor-block mechs (manual S3.5 Motor A = Turntable, IDs 1-3; Motor B = Crane, IDs 4-6).
     * Selectors verified on the wire (KIKI_TRACE_MOTOR, 2026-09-28): each Configure
     * carries [home sw][away sw] as 0x40|node-9 switch index, then the motor's three
     * LP lines (enable|0x80, 1A, 2A).
     *   selector 1: 89 15 51 01 4d 48 .. b3 35 34 ..  home 9-SW-13 (59) away 9-SW-8 (54),
     *               LP 51/53/52 = Motor B = crane ("PENGUIN MOTOR" tech alert, test page)
     *   selector 2: 89 15 51 02 42 44 .. b0 31 32 ..  home 9-SW-2 (64) away 9-SW-4 (66),
     *               LP 48/49/50 = Motor A = turntable
     * Go's target is a switch too (boot: crane 0x48 = 54, turntable 0x43 = 65); see
     * motor_block_switch_targets below. */
    {"1", "9-MTR-A", "Turntable Motor", 9, 2, MACHINE_DRIVER_MOTOR},
    {"4", "9-MTR-B", "Crane Motor", 9, 1, MACHINE_DRIVER_MOTOR},
};

/* HELD OUT: matrix group 9 -> node 11 (13 rows: topper Bat Signal, Topper GI 1-2,
 * speaker lights; callouts 160-219, absent from the manual Light Reference) and matrix
 * group 10 (38 topper-kit records: Bat Signal, Logo, Beacons, Mars Lights, Robin/Batman GI,
 * speakers; unmapped by the tool). Neither node is in the manual's S3.1 board table. */
static const machine_lamp_t batman_66_1_14_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "Tournament Start Button", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5", "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4", "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7", "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"10", "8-LP-13", "Left Outlane", 8, 13, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-14", "Left Return Lane", 8, 14, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-18", "Right Return Lane", 8, 18, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-17", "Right Outlane", 8, 17, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-22", "Shoot Again", 8, 22, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-12", "Catwoman Status", 8, 12, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-11", "Joker Status", 8, 11, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-10", "Penguin Status", 8, 10, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-9", "Riddler Status", 8, 9, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-16", "Batman", 8, 16, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-8", "Season 1", 8, 8, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-23", "Season 2", 8, 23, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-21", "Season 3", 8, 21, MACHINE_LAMP_FEATURE},
    {"25", "9-LP-8", "(G)ADGET Target", 9, 8, MACHINE_LAMP_FEATURE},
    {"26", "9-LP-9", "G(A)DGET Target", 9, 9, MACHINE_LAMP_FEATURE},
    {"27", "9-LP-10", "GA(D)GET Target", 9, 10, MACHINE_LAMP_FEATURE},
    {"28", "9-LP-11", "GAD(G)ET Target", 9, 11, MACHINE_LAMP_FEATURE},
    {"29", "9-LP-12", "GADG(E)T Target", 9, 12, MACHINE_LAMP_FEATURE},
    {"30", "9-LP-13", "GADGE(T) Target", 9, 13, MACHINE_LAMP_FEATURE},
    {"32", "9-LP-28", "Left Loop Arrow-R", 9, 28, MACHINE_LAMP_RGB_R},
    {"33", "9-LP-29", "Left Loop Arrow-G", 9, 29, MACHINE_LAMP_RGB_G},
    {"34", "9-LP-30", "Left Loop Arrow-B", 9, 30, MACHINE_LAMP_RGB_B},
    {"35", "9-LP-31", "Left Loop Riddler", 9, 31, MACHINE_LAMP_FEATURE},
    {"36", "9-LP-19", "Mystery", 9, 19, MACHINE_LAMP_FEATURE},
    {"37", "9-LP-21", "Seasons", 9, 21, MACHINE_LAMP_FEATURE},
    {"38", "9-LP-22", "Extra Ball", 9, 22, MACHINE_LAMP_FEATURE},
    {"42", "9-LP-25", "Left Ramp Arrow-R", 9, 25, MACHINE_LAMP_RGB_R},
    {"43", "9-LP-26", "Left Ramp Arrow-G", 9, 26, MACHINE_LAMP_RGB_G},
    {"44", "9-LP-27", "Left Ramp Arrow-B", 9, 27, MACHINE_LAMP_RGB_B},
    {"46", "9-LP-37", "Catwoman Left Billboard", 9, 37, MACHINE_LAMP_FEATURE},
    {"47", "9-LP-38", "Catwoman Left Billboard", 9, 38, MACHINE_LAMP_FEATURE},
    {"48", "9-LP-39", "Catwoman Left Billboard", 9, 39, MACHINE_LAMP_FEATURE},
    {"50", "9-LP-34", "Bat Computer Target", 9, 34, MACHINE_LAMP_FEATURE},
    {"51", "9-LP-35", "Crime Analyzer Target", 9, 35, MACHINE_LAMP_FEATURE},
    {"53", "9-LP-36", "(J)OKER", 9, 36, MACHINE_LAMP_FEATURE},
    {"54", "9-LP-33", "J(O)KER", 9, 33, MACHINE_LAMP_FEATURE},
    {"55", "9-LP-32", "JO(K)ER", 9, 32, MACHINE_LAMP_FEATURE},
    {"56", "9-LP-41", "JOK(E)R", 9, 41, MACHINE_LAMP_FEATURE},
    {"57", "9-LP-40", "JOKE(R)", 9, 40, MACHINE_LAMP_FEATURE},
    {"58", "9-LP-45", "Turntable Arrow-R", 9, 45, MACHINE_LAMP_RGB_R},
    {"59", "9-LP-46", "Turntable Arrow-G", 9, 46, MACHINE_LAMP_RGB_G},
    {"60", "9-LP-47", "Turntable Arrow-B", 9, 47, MACHINE_LAMP_RGB_B},
    {"62", "8-LP-42", "Right Ramp Arrow-R", 8, 42, MACHINE_LAMP_RGB_R},
    {"63", "8-LP-43", "Right Ramp Arrow-G", 8, 43, MACHINE_LAMP_RGB_G},
    {"64", "8-LP-44", "Right Ramp Arrow-B", 8, 44, MACHINE_LAMP_RGB_B},
    {"66", "9-LP-42", "Catwoman Right Billboard", 9, 42, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-43", "Catwoman Right Billboard", 9, 43, MACHINE_LAMP_FEATURE},
    {"68", "9-LP-44", "Catwoman Right Billboard", 9, 44, MACHINE_LAMP_FEATURE},
    {"70", "8-LP-46", "Spinner Arrow", 8, 46, MACHINE_LAMP_FEATURE},
    {"71", "8-LP-47", "Commissioner Gordon", 8, 47, MACHINE_LAMP_FEATURE},
    {"72", "8-LP-27", "Crane Target", 8, 27, MACHINE_LAMP_FEATURE},
    {"74", "8-LP-49", "Penguin Arrow-R", 8, 49, MACHINE_LAMP_RGB_R},
    {"75", "8-LP-50", "Penguin Arrow-G", 8, 50, MACHINE_LAMP_RGB_G},
    {"76", "8-LP-51", "Penguin Arrow-B", 8, 51, MACHINE_LAMP_RGB_B},
    {"77", "8-LP-52", "Super Jackpot", 8, 52, MACHINE_LAMP_FEATURE},
    {"78", "8-LP-41", "The Penguin", 8, 41, MACHINE_LAMP_FEATURE},
    {"80", "8-LP-61", "Right Loop Arrow-R", 8, 61, MACHINE_LAMP_RGB_R},
    {"81", "8-LP-62", "Right Loop Arrow-G", 8, 62, MACHINE_LAMP_RGB_G},
    {"82", "8-LP-63", "Right Loop Arrow-B", 8, 63, MACHINE_LAMP_RGB_B},
    {"83", "8-LP-54", "Right Loop Riddler", 8, 54, MACHINE_LAMP_FEATURE},
    {"84", "8-LP-53", "Lock 3", 8, 53, MACHINE_LAMP_FEATURE},
    {"85", "8-LP-48", "Lock 2", 8, 48, MACHINE_LAMP_FEATURE},
    {"86", "8-LP-40", "Lock 1", 8, 40, MACHINE_LAMP_FEATURE},
    {"88", "8-LP-33", "TV Target-Top", 8, 33, MACHINE_LAMP_FEATURE},
    {"89", "8-LP-34", "TV Target-Mid", 8, 34, MACHINE_LAMP_FEATURE},
    {"90", "8-LP-35", "TV Target-Bot", 8, 35, MACHINE_LAMP_FEATURE},
    {"92", "8-LP-3", "Skill Shot 1", 8, 3, MACHINE_LAMP_FEATURE},
    {"93", "8-LP-4", "Skill Shot 2", 8, 4, MACHINE_LAMP_FEATURE},
    {"94", "8-LP-5", "Skill Shot 3", 8, 5, MACHINE_LAMP_FEATURE},
    {"100", "8-LP-32", "Crane Pos. #2", 8, 32, MACHINE_LAMP_FEATURE},
    {"101", "8-LP-38", "Crane Pos. #2 Mult.", 8, 38, MACHINE_LAMP_FEATURE},
    {"102", "8-LP-36", "Crane Pos. #3", 8, 36, MACHINE_LAMP_FEATURE},
    {"103", "8-LP-37", "Crane Pos. #3 Mult.", 8, 37, MACHINE_LAMP_FEATURE},
    {"104", "8-LP-28", "Crane Pos. #4", 8, 28, MACHINE_LAMP_FEATURE},
    {"105", "8-LP-31", "Crane Pos. #4 Mult.", 8, 31, MACHINE_LAMP_FEATURE},
    {"106", "8-LP-29", "Crane Pos. #5", 8, 29, MACHINE_LAMP_FEATURE},
    {"107", "8-LP-30", "Crane Pos. #5 Mult.", 8, 30, MACHINE_LAMP_FEATURE},
    {"108", "9-LP-16", "Crane Pos. #6 Away", 9, 16, MACHINE_LAMP_FEATURE},
    {"109", "9-LP-23", "Crane Pos. #6 Mult.", 9, 23, MACHINE_LAMP_FEATURE},
    {"111", "9-LP-3", "Left Top Lane", 9, 3, MACHINE_LAMP_FEATURE},
    {"112", "9-LP-4", "Center Top Lane", 9, 4, MACHINE_LAMP_FEATURE},
    {"113", "9-LP-5", "Right Top Lane", 9, 5, MACHINE_LAMP_FEATURE},
    {"115", "8-LP-55", "Left Pop Bumper", 8, 55, MACHINE_LAMP_FEATURE},
    {"116", "8-LP-56", "Right Pop Bumper", 8, 56, MACHINE_LAMP_FEATURE},
    {"117", "8-LP-57", "Bottom Pop Bumper", 8, 57, MACHINE_LAMP_FEATURE},
    {"118", "8-LP-58", "Pop Bumper Target", 8, 58, MACHINE_LAMP_FEATURE},
    {"120", "10-LP-0", "Bat Spinner 1", 10, 0, MACHINE_LAMP_FEATURE},
    {"121", "10-LP-1", "Bat Spinner 2", 10, 1, MACHINE_LAMP_FEATURE},
    {"122", "10-LP-2", "Bat Spinner 3", 10, 2, MACHINE_LAMP_FEATURE},
    {"123", "10-LP-3", "Bat Spinner 4", 10, 3, MACHINE_LAMP_FEATURE},
    {"124", "10-LP-4", "Bat Spinner 5", 10, 4, MACHINE_LAMP_FEATURE},
    {"125", "10-LP-5", "Bat Computer 1", 10, 5, MACHINE_LAMP_FEATURE},
    {"126", "10-LP-6", "Bat Computer 2", 10, 6, MACHINE_LAMP_FEATURE},
    {"127", "10-LP-7", "Bat Computer 3", 10, 7, MACHINE_LAMP_FEATURE},
    {"128", "10-LP-8", "Crime Analyzer 1", 10, 8, MACHINE_LAMP_FEATURE},
    {"129", "10-LP-9", "Crime Analyzer 2", 10, 9, MACHINE_LAMP_FEATURE},
    {"130", "10-LP-10", "Crime Analyzer 3", 10, 10, MACHINE_LAMP_FEATURE},
    {"131", "10-LP-12", "Turntable Batphone", 10, 12, MACHINE_LAMP_FEATURE},
    {"132", "8-LP-59", "Bat Signal (Optional)", 8, 59, MACHINE_LAMP_FEATURE},
    {"135", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"136", "8-LP-0", "Playfield GI-Lower", 8, 0, MACHINE_LAMP_GI},
    {"137", "8-LP-1", "Playfield GI-Shooter", 8, 1, MACHINE_LAMP_GI},
    {"138", "8-LP-2", "Playfield GI-Gadget", 8, 2, MACHINE_LAMP_GI},
    {"139", "9-LP-0", "Backpanel GI", 9, 0, MACHINE_LAMP_GI},
    {"140", "9-LP-1", "Playfield GI-Top", 9, 1, MACHINE_LAMP_GI},
    {"142", "8-LP-15", "Left Slingshot Flash", 8, 15, MACHINE_LAMP_FLASHER},
    {"143", "8-LP-19", "Right Slingshot Flash", 8, 19, MACHINE_LAMP_FLASHER},
    {"144", "8-LP-20", "Bat Symbol Flash", 8, 20, MACHINE_LAMP_FLASHER},
    {"146", "8-LP-6", "Crane Pos. #1 Home", 8, 6, MACHINE_LAMP_FEATURE},
    {"147", "8-LP-60", "Pop Bumper Flash", 8, 60, MACHINE_LAMP_FLASHER},
    {"148", "9-LP-2", "Back Panel Flash", 9, 2, MACHINE_LAMP_FLASHER},
    {"149", "9-LP-6", "Crane Flash", 9, 6, MACHINE_LAMP_FLASHER},
    {"150", "10-LP-11", "Turntable Reactor Flash", 10, 11, MACHINE_LAMP_FLASHER},
    {"", "9-LP-48", "Motor A Enable (Turntable)", 9, 48, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-49", "Motor A Control 1A (Turntable)", 9, 49, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-50", "Motor A Control 2A (Turntable)", 9, 50, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-51", "Motor B Enable (Crane)", 9, 51, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-52", "Motor B Control 1A (Crane)", 9, 52, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-53", "Motor B Control 2A (Crane)", 9, 53, MACHINE_LAMP_DIGITAL},
};

/* switch_anchors: read_switch_state/translate_switch are unique full-body twins
 * of Godzilla 0x432880/0x43341c; switch_array_ptr is the movw+movt address
 * formed in both, switch_count_ptr the one formed in read_switch_state only,
 * channel_idle_base = array + 0x24, stride 0xa0 / entry 0x20 / state +0x18. */
static const machine_switch_anchors_t batman_66_1_14_0_switch_anchors = {
    .switch_array_ptr_va = 0x86e364ULL,
    .switch_count_ptr_va = 0x824670ULL,
    .channel_idle_base_va = 0x86e388ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x44af68ULL,
    .translate_switch_va = 0x44bb04ULL,
    .switch_ok_gate_va = 0,
};

/* frame_timer: the guest's own timer_create request, captured live via
 * KIKI_ARM32_TIMER_TRACE (ground truth; not statically derivable). The ARM32
 * timer emulation refuses any SIGEV_THREAD whose callback/argument do not match. */
static const machine_frame_timer_profile_t batman_66_1_14_0_frame_timer = {
    .callback_va = 0x207b34ULL,
    .callback_argument_va = 0x86e1d8ULL,
    .verified = 1,
};

/* nodebus: lpc_chip_vtable located by scanning for Godzilla's HW-constant chip-id
 * column (stride 0x1c); node_status_ok_patch is the classifier's version-mismatch
 * `mov r3,#7` (str r3,[rN,#0x18] then a branch, guarded by a reg-reg cmp), the byte
 * the runtime rewrites 0x07->0x02. firmware_v = 01/21/00/00 (node fw 1.33.0).
 * Version-walk anchors stay fail-closed (runtime/.bss).
 * node_send_counter_va 0x88e644 (.bss, 32 x uint32 inside the node-sender
 * state at RVA 0x88e2c0, +0x384) is formed three ways in this binary, each a
 * full-body twin of the Beatles 1.29.0 function that yields its committed
 * 0x61c83c (state 0x61c4b8): the counter clear at RVA 0x5a6ef8 memsets the
 * literal 0x88e644 for 0x80 bytes (Beatles 0x453398); the per-send routine
 * at RVA 0x5a6074 increments state+0x384+node*4 (Beatles 0x452514); and the
 * 0xff status validator at RVA 0x5acc28 compares that cell with the reply,
 * then zeroes it (Beatles 0x4590c8). Left 0, every status poll (about 0.9 s
 * per node) mismatched and the ROM resent that node's setup, including the
 * node 8/9 flipper, sling and pop CoilConfigs (about 450 frames a minute);
 * with it the echoes are nonzero and CoilConfigs go out only on change. */

/* Nodes verified by commissioning in the ROM. The LE/Premium manual identifies
 * Villain Vision as node 24; Batman 66 1.14.0's chip table identifies its
 * LPC1113_302 as 0x2532102b, selecting lcdnode 1.33.0. Topper 12 and
 * pass-through 2/7 remain outside this populated-node set. */
static const machine_nodebus_slot_t batman_66_1_14_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
    {24, 0x2532102Bu, NODEBUS_SLOT_ROLE_LCD_INSERT},
};

/* TODO(PROPAGATE nodebus.factory_blocks): added 2026-09-01 (d3ed5606);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t batman_66_1_14_0_nodebus = {
    .node_send_counter_va = 0x88e644ULL,
    .node_status_ok_patch_va = 0x28ffd8ULL,
    .lpc_chip_vtable_va = 0x71b0acULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = batman_66_1_14_0_nodebus_slots,
    .populated_slot_count = sizeof(batman_66_1_14_0_nodebus_slots) /
                            sizeof(batman_66_1_14_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-key DRM bypass. query twin of Godzilla 0x2d7ab8 = 0x31384c;
 * these are its BL callers with the live instruction word (bl_expected makes the
 * applier fail closed on any mismatch). Each is patched -> mov r0,#1. */
static const machine_bl_patch_t batman_66_1_14_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x2da1bcULL, 0xeb00e5a2u},
    {"factory_key_site_2", 0x2dcaecULL, 0xeb00db56u},
    {"factory_key_site_3", 0x312d58ULL, 0xeb0002bbu},
    {"factory_key_site_4", 0x48937cULL, 0xebfa2932u},
    {"factory_key_site_5", 0x4df080ULL, 0xebf8d1f1u},
};

/* SD game-validation bypass. The error-latch accessor was pinned by boot-gate
 * chunkfind + its `ldr r0,[r0,#imm]; bx lr` shape, with 2-3 independent callers
 * agreeing; repair-seq sits at latch+0x9f4 (a push entry) and the game-start
 * setter at latch+0x10c0 (a `mov r3,#1`), matching the Godzilla/Beatles offsets.
 * expected words are read live from this binary; the applier fail-closes. */
static const machine_word_patch_t batman_66_1_14_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x487410ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x487e04ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x487e08ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x4884d0ULL, 0xe3a03001u, 0xe3a03000u},
};

/* TODO(PROPAGATE patches.local_ic_word_patches): added 2026-08-31 (spike2-insider-connected);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
static const machine_patch_profile_t batman_66_1_14_0_patch_profile = {
    .factory_config_bl_sites = batman_66_1_14_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(batman_66_1_14_0_factory_config_bl_sites) /
                                    sizeof(batman_66_1_14_0_factory_config_bl_sites[0]),
    .runtime_word_patches = batman_66_1_14_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(batman_66_1_14_0_runtime_word_patches) /
                                sizeof(batman_66_1_14_0_runtime_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided-setup completion marker. The writer is a full-body twin of Godzilla's
 * (0x3ffcb4), so its slave 0x50 / offset 0x140 / {state,2,cksum16} shape carries
 * over verbatim. Repairs an existing incomplete marker only; a no-op on a virgin
 * 0xff EEPROM, so it never skips a genuinely-needed Guided Setup. */
static const machine_eeprom_marker_repair_t batman_66_1_14_0_eeprom_marker_repairs[] = {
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

/* Batman 66 1.14.0 selects logical LCD 1, mapped to node 24 / hardware panel 0.
 * The 2.8-inch panel uses the lcdnode 1.33.0 320x240 controller branch. Media
 * resolution remains independent of this panel's host presentation geometry. */
static const machine_node_lcd_display_t batman_66_1_14_0_villain_vision = {
    .node = 24, .panel = 0, .width = 320, .height = 240,
    .label = "Villain Vision",
};

/* Exact ELF 8b333e74...453558: initializer 0x467040 allocates 64 entries of
 * 0xf0 bytes, followed by 0x5000-byte stacks. Links are written at 0x466e20;
 * getter 0x46787c walks the head and excludes current. Span is not sizeof. */
static const machine_event_queue_profile_t batman_66_1_14_0_event_queue = {
    .queue_state_va = 0x8703b8ULL,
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

/* Read-only initialization witnesses, not credit or physical Start eligibility.
 * Root entry/epilogue/continuation must be correlated; see STARTUP_READINESS.md.
 * The frequency bitmap has 99 flags, allocated as (99 >> 3) + 1 = 13 bytes. */
static const machine_startup_profile_t batman_66_1_14_0_startup = {
    .game_sha256 = "8b333e745ed329d426ca0809ac1c0785a736d2fb5b93a775e911208fdf453558",
    .initialization_entry_va = 0x31311cULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x291dd8ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x4d38d0ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x4d3b08ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x53579cULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x817d38ULL,
    .node_state_va = 0x817e1cULL,
    .boot_complete_va = 0x8236f0ULL,
    .factory_bitmap_pointer_va = 0x871198ULL,
    .bitmap_size = 13,
    .verified = 1,
};

const machine_profile_t batman_66_1_14_0_profile = {
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .profile_id = "BATMAN_66/1.14.0",
    .game_id = "BATMAN_66",
    .game_version = "1.14.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Batman 66 LE",
    .game_dir_name = "batman",
    .stern_model_code = "I2",           /* boot broadcast 000000-I2-...; manual 500-55I2-01 */
    .stern_game_number = "500-55I2-01",
    .machine_configuration_code = "I2", /* factory-serial broadcast; reconfirm on a registered run */
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = batman_66_1_14_0_switches,
    .switch_count = sizeof(batman_66_1_14_0_switches) / sizeof(batman_66_1_14_0_switches[0]),
    .drivers = batman_66_1_14_0_drivers,
    .driver_count = sizeof(batman_66_1_14_0_drivers) / sizeof(batman_66_1_14_0_drivers[0]),
    .lamps = batman_66_1_14_0_lamps,
    .lamp_count = sizeof(batman_66_1_14_0_lamps) / sizeof(batman_66_1_14_0_lamps[0]),
    .switch_anchors = &batman_66_1_14_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &batman_66_1_14_0_frame_timer,
    .nodebus = &batman_66_1_14_0_nodebus,
    .event_queue = &batman_66_1_14_0_event_queue,
    .startup = &batman_66_1_14_0_startup,
    .patches = &batman_66_1_14_0_patch_profile,
    .eeprom_marker_repairs = batman_66_1_14_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(batman_66_1_14_0_eeprom_marker_repairs) /
                                  sizeof(batman_66_1_14_0_eeprom_marker_repairs[0]),
    /* Turntable and crane Configure home/away switches and Go to a switch
     * (see the Motor-block rows above). */
    .motor_block_switch_targets = 1,
    .node_lcd_display = &batman_66_1_14_0_villain_vision,
};
