/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

/* GUARDIANS_LE/1.15.0 — Spike-2 new-family bring-up.
 *
 * Every runtime VA here is an RVA (image base 0x0; runtime adds game_base).
 * Every derivation reproduced Godzilla LE 1.15.0's committed values as a
 * positive control before it was trusted on this binary.
 *
 * DERIVED STATICALLY (this ELF + twincheck/anchscan against Star Wars LE
 *   1.31.0 and Godzilla LE 1.15.0, Binary Ninja for the decompiles):
 *   switch_anchors, factory-key BL sites, SD-validation word patches, local-IC
 *   notification patches, nodebus lpc_chip_vtable + node_status_ok_patch +
 *   node-record / firmware-list / send-counter anchors, radium_text, EEPROM
 *   guided-setup done-marker, and the switch/driver/lamp inventory (master
 *   table 0x5da14c, 405 records, reconciled address-for-address against the
 *   LE/Premium service manual 500-55L7-01).
 * CAPTURED LIVE: frame_timer (KIKI_ARM32_TIMER_TRACE ground truth), nodebus
 *   populated_slots (census + the manual), the identity code (the game's own
 *   machine_configuration_number broadcast, Gadget run 2026-09-04 01:02).
 * STILL OPEN: start_diag (only if Start is ever blocked); the firmware
 *   device-test layout (this 2017 title ships no device-test image and its
 *   master records carry no image label, so ui_profile_firmware.json is not
 *   generated). */
#include "games/spike2/GUARDIANS_LE/1.15.0/machine_profile.h"

#include <stdint.h>

/* switch_anchors: read_switch_state/translate_switch are unique full-body twins
 * of Godzilla 0x432880/0x43341c; switch_array_ptr is the movw+movt address
 * formed in both, switch_count_ptr the one formed in read_switch_state only,
 * channel_idle_base = array + 0x24, stride 0xa0 / entry 0x20 / state +0x18. */
static const machine_switch_anchors_t guardians_le_1_15_0_switch_anchors = {
    .switch_array_ptr_va = 0x667048ULL,
    .switch_count_ptr_va = 0x6010e0ULL,
    .channel_idle_base_va = 0x66706cULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x3a9f74ULL,
    .translate_switch_va = 0x3aab10ULL,
    .switch_ok_gate_va = 0,
};

/* Inventory: build_inventory.py census of the master device table (0x5da14c,
 * 405 records; stride 0x30) joined to the game's own Switch/Driver Test callout
 * arrays, with the manual's 3.2 Driver, 3.3 Switch, 3.4 Light and 3.5 Motor
 * References settling the matrix-group -> node map statically: group 4 -> node
 * 0, 5 -> 1, 6 -> 8, 7 -> 9, 8 -> 10, 9 -> 11 (the tool's default map; no
 * shift on this title, unlike Star Wars / D&D / Deadpool). Manual join by wire
 * address: 83/83 switches, 23/23 drivers, 226/226 Light Reference rows plus
 * 6/6 Motor Reference rows, every callout number agreeing; the one lamp
 * record the manual has no row for is the firmware's BACKBOX GI (0-LP-0), so
 * its callout stays empty. The lamp callouts come from the manual (the lamp
 * object array was not needed): the firmware labels callouts 119..121
 * "ROCKET RAMPAGE" where the manual prints "Rocket Multiball"; the manual
 * name is kept. Names are the manual's, except C24, which the manual calls
 * "DC Sense" and the firmware "COIN DOOR INTERLOCK". The six Orb / Groot Jaw
 * motor lines are the manual's 3.5 Motor Reference (Motor A / Motor B on the
 * node-9b serial motor driver board 520-6996-00 driven straight off LP
 * lines), so they are MACHINE_LAMP_MOTOR and publish into the motor ID space.
 * sw_id_runtime is the Spike-2 rule (1-based row among every class-1 master
 * record; the 16 QR records take 1..16).
 *
 * Held out (real firmware records the populated topology cannot reach):
 *   switches: group 2 = 16 QR-reader status bits (node-4 wire, not physical).
 *   lamps: group 2 = QR scanner backlight; group 10 = 48 legs named FRONT LED,
 *     CENTER 1..5-R/G/B, LEFT/RIGHT LED1..7 and LEFT/RIGHT RGB1..3 (an
 *     addressable strip with no Light Reference row and no node in the map;
 *     the LE backbox/speaker lighting shape King Kong and Rush hold out too). */
static const machine_switch_t guardians_le_1_15_0_switches[] = {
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
    {"C24", "0-SW-23", "Coin Door Interlock", 0, 23, 33},
    {"80", "1-SW-2", "Lockdown Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"97", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"84", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"85", "1-SW-12", "Tournament Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"95", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"90", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"92", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"91", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"93", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"94", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"96", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"98", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"71", "8-SW-8", "Right Scoop", 8, 8, 46},
    {"49", "8-SW-9", "Center Drop Target", 8, 9, 47},
    {"50", "8-SW-12", "Orb Standup Target", 8, 12, 48},
    {"54", "8-SW-13", "Right Spinner", 8, 13, 49},
    {"68", "8-SW-14", "Hadron Enforcer Target 4", 8, 14, 50},
    {"69", "8-SW-15", "Hadron Enforcer Target 5", 8, 15, 51},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 52},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 53},
    {"2", "8-SW-18", "Left Return Lane-Left", 8, 18, 54},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 55},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 56},
    {"3", "8-SW-21", "Left Return Lane-Right", 8, 21, 57},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 58, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 59, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 60},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 61},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 62},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 63},
    {"15", "8-SW-32", "Trough 6", 8, 32, 64},
    {"16", "8-SW-33", "Trough 5", 8, 33, 65},
    {"17", "8-SW-34", "Trough 4", 8, 34, 66},
    {"18", "8-SW-35", "Trough 3", 8, 35, 67},
    {"19", "8-SW-36", "Trough 2", 8, 36, 68},
    {"20", "8-SW-37", "Trough 1", 8, 37, 69},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 70},
    {"41", "9-SW-0", "Groot Opto", 9, 0, 71},
    {"42", "9-SW-1", "Groot Trough 1", 9, 1, 72},
    {"43", "9-SW-2", "Groot Trough 2", 9, 2, 73},
    {"44", "9-SW-3", "Groot Trough 3", 9, 3, 74},
    {"45", "9-SW-4", "Groot Trough 4", 9, 4, 75},
    {"46", "9-SW-5", "Groot Motor Away", 9, 5, 76},
    {"47", "9-SW-6", "Groot Motor Home", 9, 6, 77},
    {"35", "9-SW-8", "Left Orbit", 9, 8, 78},
    {"55", "9-SW-9", "Right Orbit", 9, 9, 79},
    {"39", "9-SW-10", "Groot Target-Left", 9, 10, 80},
    {"40", "9-SW-11", "Groot Target-Right", 9, 11, 81},
    {"37", "9-SW-12", "Left Ramp Exit", 9, 12, 82},
    {"56", "9-SW-13", "Right Ramp Exit", 9, 13, 83},
    {"51", "9-SW-14", "Orb Motor Home", 9, 14, 84},
    {"52", "9-SW-15", "Orb Motor Away", 9, 15, 85},
    {"63", "9-SW-16", "Top Lane-Right", 9, 16, 86},
    {"65", "9-SW-17", "Hadron Enforcer Target 1", 9, 17, 87},
    {"66", "9-SW-18", "Hadron Enforcer Target 2", 9, 18, 88},
    {"67", "9-SW-19", "Hadron Enforcer Target 3", 9, 19, 89},
    {"30", "9-SW-20", "Guardians Target-Top", 9, 20, 90},
    {"31", "9-SW-21", "Guardians Target-Bottom", 9, 21, 91},
    {"34", "9-SW-22", "Left Spinner", 9, 22, 92},
    {"36", "9-SW-23", "Kickback Opto", 9, 23, 93},
    {"28", "9-SW-26", "Left Lane", 9, 26, 94},
    {"29", "9-SW-27", "Left Lane Target", 9, 27, 95},
    {"58", "9-SW-28", "Left Pop Bumper", 9, 28, 96},
    {"59", "9-SW-29", "Right Pop Bumper", 9, 29, 97},
    {"60", "9-SW-30", "Bottom Pop Bumper", 9, 30, 98},
    {"62", "9-SW-31", "Top Lane-Left", 9, 31, 99},
};

static const machine_driver_t guardians_le_1_15_0_drivers[] = {
    {"7", "1-DR-0", "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"33", "1-DR-2", "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
    {"4", "8-DR-0", "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"1", "8-DR-1", "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"11", "8-DR-6", "Center Drop Target-Up", 8, 6, MACHINE_DRIVER_COIL},
    {"10", "8-DR-7", "Center Drop Target-Down", 8, 7, MACHINE_DRIVER_COIL},
    {"9", "8-DR-8", "Right Scoop", 8, 8, MACHINE_DRIVER_COIL},
    {"17", "9-DR-0", "Orbit Control Gates-L/R", 9, 0, MACHINE_DRIVER_COIL},
    {"20", "9-DR-1", "Groot-Trough Eject", 9, 1, MACHINE_DRIVER_COIL},
    {"13", "9-DR-2", "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"14", "9-DR-3", "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"15", "9-DR-4", "Bottom Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"19", "9-DR-5", "Left Magnet", 9, 5, MACHINE_DRIVER_MAGNET},
    {"21", "9-DR-6", "Top Magnet", 9, 6, MACHINE_DRIVER_MAGNET},
    {"25", "9-DR-7", "Rocket Raccoon", 9, 7, MACHINE_DRIVER_COIL},
    {"24", "9-DR-8", "Kickback", 9, 8, MACHINE_DRIVER_COIL},
    {"22", "11-DR-0", "Right Magnet", 11, 0, MACHINE_DRIVER_MAGNET},
};

static const machine_lamp_t guardians_le_1_15_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"275", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"5", "1-LP-4", "Lockdown Button-GRN", 1, 4, MACHINE_LAMP_RGB_G},
    {"4", "1-LP-5", "Lockdown Button-RED", 1, 5, MACHINE_LAMP_RGB_R},
    {"6", "1-LP-7", "Lockdown Button-BLU", 1, 7, MACHINE_LAMP_RGB_B},
    {"276", "8-LP-0", "Bottom RED GI", 8, 0, MACHINE_LAMP_GI},
    {"277", "8-LP-1", "Bottom WHITE GI", 8, 1, MACHINE_LAMP_GI},
    {"278", "8-LP-2", "Bottom BLUE GI", 8, 2, MACHINE_LAMP_GI},
    {"289", "8-LP-3", "Left Ramp Bottom", 8, 3, MACHINE_LAMP_FEATURE},
    {"291", "8-LP-4", "Right Ramp Bottom", 8, 4, MACHINE_LAMP_FEATURE},
    {"287", "8-LP-5", "Yondu", 8, 5, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-8", "Left Return Lane-Left-RED", 8, 8, MACHINE_LAMP_RGB_R},
    {"15", "8-LP-9", "Left Return Lane-Left-GRN", 8, 9, MACHINE_LAMP_RGB_G},
    {"16", "8-LP-10", "Left Return Lane-Left-BLU", 8, 10, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-11", "Left Outlane-RED", 8, 11, MACHINE_LAMP_RGB_R},
    {"12", "8-LP-12", "Left Outlane-GRN", 8, 12, MACHINE_LAMP_RGB_G},
    {"13", "8-LP-13", "Left Outlane-BLU", 8, 13, MACHINE_LAMP_RGB_B},
    {"293", "8-LP-14", "Magnet", 8, 14, MACHINE_LAMP_FEATURE},
    {"71", "8-LP-16", "Left Lane Arrow-RED", 8, 16, MACHINE_LAMP_RGB_R},
    {"72", "8-LP-17", "Left Lane Arrow-GRN", 8, 17, MACHINE_LAMP_RGB_G},
    {"73", "8-LP-18", "Left Lane Arrow-BLU", 8, 18, MACHINE_LAMP_RGB_B},
    {"17", "8-LP-19", "Left Return Lane-Right-RED", 8, 19, MACHINE_LAMP_RGB_R},
    {"18", "8-LP-20", "Left Return Lane-Right-GRN", 8, 20, MACHINE_LAMP_RGB_G},
    {"19", "8-LP-21", "Left Return Lane-Right-BLU", 8, 21, MACHINE_LAMP_RGB_B},
    {"77", "8-LP-23", "Left Lane Rectangle-RED", 8, 23, MACHINE_LAMP_RGB_R},
    {"78", "8-LP-24", "Left Lane Rectangle-GRN", 8, 24, MACHINE_LAMP_RGB_G},
    {"79", "8-LP-25", "Left Lane Rectangle-BLU", 8, 25, MACHINE_LAMP_RGB_B},
    {"74", "8-LP-26", "Left Lane X-RED", 8, 26, MACHINE_LAMP_RGB_R},
    {"75", "8-LP-27", "Left Lane X-GRN", 8, 27, MACHINE_LAMP_RGB_G},
    {"76", "8-LP-28", "Left Lane X-BLU", 8, 28, MACHINE_LAMP_RGB_B},
    {"220", "8-LP-29", "Hadron Enforcer 1-RED", 8, 29, MACHINE_LAMP_RGB_R},
    {"221", "8-LP-30", "Hadron Enforcer 1-GRN", 8, 30, MACHINE_LAMP_RGB_G},
    {"222", "8-LP-31", "Hadron Enforcer 1-BLU", 8, 31, MACHINE_LAMP_RGB_B},
    {"295", "8-LP-33", "Rocket Spot Light", 8, 33, MACHINE_LAMP_FEATURE},
    {"81", "8-LP-34", "Guardians-RED", 8, 34, MACHINE_LAMP_RGB_R},
    {"82", "8-LP-35", "Guardians-GRN", 8, 35, MACHINE_LAMP_RGB_G},
    {"83", "8-LP-36", "Guardians-BLU", 8, 36, MACHINE_LAMP_RGB_B},
    {"223", "8-LP-37", "Hadron Enforcer 2-RED", 8, 37, MACHINE_LAMP_RGB_R},
    {"224", "8-LP-38", "Hadron Enforcer 2-GRN", 8, 38, MACHINE_LAMP_RGB_G},
    {"225", "8-LP-39", "Hadron Enforcer 2-BLU", 8, 39, MACHINE_LAMP_RGB_B},
    {"100", "8-LP-40", "Left Orbit Arrow-RED", 8, 40, MACHINE_LAMP_RGB_R},
    {"101", "8-LP-41", "Left Orbit Arrow-GRN", 8, 41, MACHINE_LAMP_RGB_G},
    {"102", "8-LP-42", "Left Orbit Arrow-BLU", 8, 42, MACHINE_LAMP_RGB_B},
    {"103", "8-LP-43", "Left Orbit X-RED", 8, 43, MACHINE_LAMP_RGB_R},
    {"104", "8-LP-44", "Left Orbit X-GRN", 8, 44, MACHINE_LAMP_RGB_G},
    {"105", "8-LP-45", "Left Orbit X-BLU", 8, 45, MACHINE_LAMP_RGB_B},
    {"106", "8-LP-46", "Left Orbit Rectangle-RED", 8, 46, MACHINE_LAMP_RGB_R},
    {"107", "8-LP-47", "Left Orbit Rectangle-GRN", 8, 47, MACHINE_LAMP_RGB_G},
    {"108", "8-LP-48", "Left Orbit Rectangle-BLU", 8, 48, MACHINE_LAMP_RGB_B},
    {"116", "8-LP-49", "Rocket Rectangle-RED", 8, 49, MACHINE_LAMP_RGB_R},
    {"117", "8-LP-50", "Rocket Rectangle-GRN", 8, 50, MACHINE_LAMP_RGB_G},
    {"118", "8-LP-51", "Rocket Rectangle-BLU", 8, 51, MACHINE_LAMP_RGB_B},
    {"226", "8-LP-52", "Hadron Enforcer 3-RED", 8, 52, MACHINE_LAMP_RGB_R},
    {"227", "8-LP-53", "Hadron Enforcer 3-GRN", 8, 53, MACHINE_LAMP_RGB_G},
    {"228", "8-LP-54", "Hadron Enforcer 3-BLU", 8, 54, MACHINE_LAMP_RGB_B},
    {"119", "8-LP-55", "Rocket Multiball-RED", 8, 55, MACHINE_LAMP_RGB_R},
    {"120", "8-LP-56", "Rocket Multiball-GRN", 8, 56, MACHINE_LAMP_RGB_G},
    {"121", "8-LP-57", "Rocket Multiball-BLU", 8, 57, MACHINE_LAMP_RGB_B},
    {"113", "8-LP-58", "Rocket X-RED", 8, 58, MACHINE_LAMP_RGB_R},
    {"114", "8-LP-59", "Rocket X-GRN", 8, 59, MACHINE_LAMP_RGB_G},
    {"115", "8-LP-60", "Rocket X-BLU", 8, 60, MACHINE_LAMP_RGB_B},
    {"110", "8-LP-61", "Rocket Arrow-RED", 8, 61, MACHINE_LAMP_RGB_R},
    {"111", "8-LP-62", "Rocket Arrow-GRN", 8, 62, MACHINE_LAMP_RGB_G},
    {"112", "8-LP-63", "Rocket Arrow-BLU", 8, 63, MACHINE_LAMP_RGB_B},
    {"279", "9-LP-0", "Top RED GI", 9, 0, MACHINE_LAMP_GI},
    {"280", "9-LP-1", "Top WHITE GI", 9, 1, MACHINE_LAMP_GI},
    {"281", "9-LP-2", "Top BLUE GI", 9, 2, MACHINE_LAMP_GI},
    {"288", "9-LP-3", "Left Ramp Top", 9, 3, MACHINE_LAMP_FEATURE},
    {"290", "9-LP-4", "Right Ramp Top", 9, 4, MACHINE_LAMP_FEATURE},
    {"292", "9-LP-5", "Pop Bumper", 9, 5, MACHINE_LAMP_FEATURE},
    {"294", "9-LP-6", "Drop Target", 9, 6, MACHINE_LAMP_FEATURE},
    {"197", "9-LP-8", "Right Orbit X-RED", 9, 8, MACHINE_LAMP_RGB_R},
    {"198", "9-LP-9", "Right Orbit X-GRN", 9, 9, MACHINE_LAMP_RGB_G},
    {"199", "9-LP-10", "Right Orbit X-BLU", 9, 10, MACHINE_LAMP_RGB_B},
    {"215", "9-LP-11", "Billboard 1", 9, 11, MACHINE_LAMP_FEATURE},
    {"216", "9-LP-12", "Billboard 2", 9, 12, MACHINE_LAMP_FEATURE},
    {"217", "9-LP-13", "Billboard 3", 9, 13, MACHINE_LAMP_FEATURE},
    {"218", "9-LP-14", "Billboard 4", 9, 14, MACHINE_LAMP_FEATURE},
    {"194", "9-LP-15", "Right Orbit Arrow-RED", 9, 15, MACHINE_LAMP_RGB_R},
    {"195", "9-LP-16", "Right Orbit Arrow-GRN", 9, 16, MACHINE_LAMP_RGB_G},
    {"196", "9-LP-17", "Right Orbit Arrow-BLU", 9, 17, MACHINE_LAMP_RGB_B},
    {"229", "9-LP-18", "Hadron Enforcer 4-RED", 9, 18, MACHINE_LAMP_RGB_R},
    {"230", "9-LP-19", "Hadron Enforcer 4-GRN", 9, 19, MACHINE_LAMP_RGB_G},
    {"231", "9-LP-20", "Hadron Enforcer 4-BLU", 9, 20, MACHINE_LAMP_RGB_B},
    {"200", "9-LP-21", "Right Orbit Rectangle-RED", 9, 21, MACHINE_LAMP_RGB_R},
    {"201", "9-LP-22", "Right Orbit Rectangle-GRN", 9, 22, MACHINE_LAMP_RGB_G},
    {"202", "9-LP-23", "Right Orbit Rectangle-BLU", 9, 23, MACHINE_LAMP_RGB_B},
    {"184", "9-LP-24", "Right Ramp Arrow-RED", 9, 24, MACHINE_LAMP_RGB_R},
    {"185", "9-LP-25", "Right Ramp Arrow-GRN", 9, 25, MACHINE_LAMP_RGB_G},
    {"186", "9-LP-26", "Right Ramp Arrow-BLU", 9, 26, MACHINE_LAMP_RGB_B},
    {"187", "9-LP-27", "Right Ramp X-RED", 9, 27, MACHINE_LAMP_RGB_R},
    {"188", "9-LP-28", "Right Ramp X-GRN", 9, 28, MACHINE_LAMP_RGB_G},
    {"189", "9-LP-29", "Right Ramp X-BLU", 9, 29, MACHINE_LAMP_RGB_B},
    {"190", "9-LP-30", "Right Ramp Rectangle-RED", 9, 30, MACHINE_LAMP_RGB_R},
    {"191", "9-LP-31", "Right Ramp Rectangle-GRN", 9, 31, MACHINE_LAMP_RGB_G},
    {"192", "9-LP-32", "Right Ramp Rectangle-BLU", 9, 32, MACHINE_LAMP_RGB_B},
    {"171", "9-LP-33", "Orb Arrow-RED", 9, 33, MACHINE_LAMP_RGB_R},
    {"172", "9-LP-34", "Orb Arrow-GRN", 9, 34, MACHINE_LAMP_RGB_G},
    {"173", "9-LP-35", "Orb Arrow-BLU", 9, 35, MACHINE_LAMP_RGB_B},
    {"174", "9-LP-36", "Orb X-RED", 9, 36, MACHINE_LAMP_RGB_R},
    {"175", "9-LP-37", "Orb X-GRN", 9, 37, MACHINE_LAMP_RGB_G},
    {"176", "9-LP-38", "Orb X-BLU", 9, 38, MACHINE_LAMP_RGB_B},
    {"177", "9-LP-39", "Orb Rectangle-RED", 9, 39, MACHINE_LAMP_RGB_R},
    {"178", "9-LP-40", "Orb Rectangle-GRN", 9, 40, MACHINE_LAMP_RGB_G},
    {"179", "9-LP-41", "Orb Rectangle-BLU", 9, 41, MACHINE_LAMP_RGB_B},
    {"180", "9-LP-42", "Orb Multiball-RED", 9, 42, MACHINE_LAMP_RGB_R},
    {"181", "9-LP-43", "Orb Multiball-GRN", 9, 43, MACHINE_LAMP_RGB_G},
    {"182", "9-LP-44", "Orb Multiball-BLU", 9, 44, MACHINE_LAMP_RGB_B},
    {"256", "9-LP-45", "Orb-RED", 9, 45, MACHINE_LAMP_RGB_R},
    {"257", "9-LP-46", "Orb-GRN", 9, 46, MACHINE_LAMP_RGB_G},
    {"258", "9-LP-47", "Orb-BLU", 9, 47, MACHINE_LAMP_RGB_B},
    {"1", "9-LP-48", "Motor A Enable-Orb", 9, 48, MACHINE_LAMP_MOTOR},
    {"2", "9-LP-49", "Motor A Control 1A-Orb", 9, 49, MACHINE_LAMP_MOTOR},
    {"3", "9-LP-50", "Motor A Control 2A-Orb", 9, 50, MACHINE_LAMP_MOTOR},
    {"5", "9-LP-51", "Motor B Enable-Groot Jaw", 9, 51, MACHINE_LAMP_MOTOR},
    {"6", "9-LP-52", "Motor B Control 1A-Groot Jaw", 9, 52, MACHINE_LAMP_MOTOR},
    {"7", "9-LP-53", "Motor B Control 2A-Groot Jaw", 9, 53, MACHINE_LAMP_MOTOR},
    {"210", "10-LP-0", "Right Scoop Rectangle-RED", 10, 0, MACHINE_LAMP_RGB_R},
    {"211", "10-LP-1", "Right Scoop Rectangle-GRN", 10, 1, MACHINE_LAMP_RGB_G},
    {"212", "10-LP-2", "Right Scoop Rectangle-BLU", 10, 2, MACHINE_LAMP_RGB_B},
    {"59", "10-LP-7", "Right Return Lane-RED", 10, 7, MACHINE_LAMP_RGB_R},
    {"60", "10-LP-8", "Right Return Lane-GRN", 10, 8, MACHINE_LAMP_RGB_G},
    {"61", "10-LP-9", "Right Return Lane-BLU", 10, 9, MACHINE_LAMP_RGB_B},
    {"62", "10-LP-10", "Right Outlane-RED", 10, 10, MACHINE_LAMP_RGB_R},
    {"63", "10-LP-11", "Right Outlane-GRN", 10, 11, MACHINE_LAMP_RGB_G},
    {"64", "10-LP-12", "Right Outlane-BLU", 10, 12, MACHINE_LAMP_RGB_B},
    {"207", "10-LP-15", "Right Scoop X-RED", 10, 15, MACHINE_LAMP_RGB_R},
    {"208", "10-LP-16", "Right Scoop X-GRN", 10, 16, MACHINE_LAMP_RGB_G},
    {"209", "10-LP-17", "Right Scoop X-BLU", 10, 17, MACHINE_LAMP_RGB_B},
    {"204", "10-LP-18", "Right Scoop Arrow-RED", 10, 18, MACHINE_LAMP_RGB_R},
    {"205", "10-LP-19", "Right Scoop Arrow-GRN", 10, 19, MACHINE_LAMP_RGB_G},
    {"206", "10-LP-20", "Right Scoop Arrow-BLU", 10, 20, MACHINE_LAMP_RGB_B},
    {"232", "10-LP-21", "Hadron Enforcer 5-RED", 10, 21, MACHINE_LAMP_RGB_R},
    {"233", "10-LP-22", "Hadron Enforcer 5-GRN", 10, 22, MACHINE_LAMP_RGB_G},
    {"234", "10-LP-23", "Hadron Enforcer 5-BLU", 10, 23, MACHINE_LAMP_RGB_B},
    {"50", "10-LP-24", "Save Xandar-RED", 10, 24, MACHINE_LAMP_RGB_R},
    {"51", "10-LP-25", "Save Xandar-GRN", 10, 25, MACHINE_LAMP_RGB_G},
    {"52", "10-LP-26", "Save Xandar-BLU", 10, 26, MACHINE_LAMP_RGB_B},
    {"56", "10-LP-28", "Shoot Again (x2)", 10, 28, MACHINE_LAMP_FEATURE},
    {"286", "10-LP-29", "Right Sling", 10, 29, MACHINE_LAMP_FEATURE},
    {"285", "10-LP-30", "Left Sling", 10, 30, MACHINE_LAMP_FEATURE},
    {"53", "10-LP-31", "Groot Multiball-Bottom-RED", 10, 31, MACHINE_LAMP_RGB_R},
    {"54", "10-LP-32", "Groot Multiball-Bottom-GRN", 10, 32, MACHINE_LAMP_RGB_G},
    {"55", "10-LP-33", "Groot Multiball-Bottom-BLU", 10, 33, MACHINE_LAMP_RGB_B},
    {"29", "10-LP-34", "Yaka Arrow-RED", 10, 34, MACHINE_LAMP_RGB_R},
    {"30", "10-LP-35", "Yaka Arrow-GRN", 10, 35, MACHINE_LAMP_RGB_G},
    {"31", "10-LP-36", "Yaka Arrow-BLU", 10, 36, MACHINE_LAMP_RGB_B},
    {"47", "10-LP-37", "Orb Multiball-Bottom-RED", 10, 37, MACHINE_LAMP_RGB_R},
    {"48", "10-LP-38", "Orb Multiball-Bottom-GRN", 10, 38, MACHINE_LAMP_RGB_G},
    {"49", "10-LP-39", "Orb Multiball-Bottom-BLU", 10, 39, MACHINE_LAMP_RGB_B},
    {"26", "10-LP-40", "Sanctuary-RED", 10, 40, MACHINE_LAMP_RGB_R},
    {"27", "10-LP-41", "Sanctuary-GRN", 10, 41, MACHINE_LAMP_RGB_G},
    {"28", "10-LP-42", "Sanctuary-BLU", 10, 42, MACHINE_LAMP_RGB_B},
    {"41", "10-LP-43", "Quills Quest-RED", 10, 43, MACHINE_LAMP_RGB_R},
    {"42", "10-LP-44", "Quills Quest-GRN", 10, 44, MACHINE_LAMP_RGB_G},
    {"43", "10-LP-45", "Quills Quest-BLU", 10, 45, MACHINE_LAMP_RGB_B},
    {"44", "10-LP-46", "Immolation Initiative-RED", 10, 46, MACHINE_LAMP_RGB_R},
    {"45", "10-LP-47", "Immolation Initiative-GRN", 10, 47, MACHINE_LAMP_RGB_G},
    {"46", "10-LP-48", "Immolation Initiative-BLU", 10, 48, MACHINE_LAMP_RGB_B},
    {"23", "10-LP-49", "Pod Chase-RED", 10, 49, MACHINE_LAMP_RGB_R},
    {"24", "10-LP-50", "Pod Chase-GRN", 10, 50, MACHINE_LAMP_RGB_G},
    {"25", "10-LP-51", "Pod Chase-BLU", 10, 51, MACHINE_LAMP_RGB_B},
    {"20", "10-LP-52", "Antiquities Shop-RED", 10, 52, MACHINE_LAMP_RGB_R},
    {"21", "10-LP-53", "Antiquities Shop-GRN", 10, 53, MACHINE_LAMP_RGB_G},
    {"22", "10-LP-54", "Antiquities Shop-BLU", 10, 54, MACHINE_LAMP_RGB_B},
    {"32", "10-LP-55", "Sibling Rivalry-RED", 10, 55, MACHINE_LAMP_RGB_R},
    {"33", "10-LP-56", "Sibling Rivalry-GRN", 10, 56, MACHINE_LAMP_RGB_G},
    {"34", "10-LP-57", "Sibling Rivalry-BLU", 10, 57, MACHINE_LAMP_RGB_B},
    {"38", "10-LP-58", "Knowhere-RED", 10, 58, MACHINE_LAMP_RGB_R},
    {"39", "10-LP-59", "Knowhere-GRN", 10, 59, MACHINE_LAMP_RGB_G},
    {"40", "10-LP-60", "Knowhere-BLU", 10, 60, MACHINE_LAMP_RGB_B},
    {"35", "10-LP-61", "Escape Kyln-RED", 10, 61, MACHINE_LAMP_RGB_R},
    {"36", "10-LP-62", "Escape Kyln-GRN", 10, 62, MACHINE_LAMP_RGB_G},
    {"37", "10-LP-63", "Escape Kyln-BLU", 10, 63, MACHINE_LAMP_RGB_B},
    {"282", "11-LP-0", "Backpanel GI", 11, 0, MACHINE_LAMP_GI},
    {"249", "11-LP-1", "Top Lane-Left-RED", 11, 1, MACHINE_LAMP_RGB_R},
    {"250", "11-LP-2", "Top Lane-Left-GRN", 11, 2, MACHINE_LAMP_RGB_G},
    {"251", "11-LP-3", "Top Lane-Left-BLU", 11, 3, MACHINE_LAMP_RGB_B},
    {"252", "11-LP-4", "Top Lane-Right-RED", 11, 4, MACHINE_LAMP_RGB_R},
    {"253", "11-LP-5", "Top Lane-Right-GRN", 11, 5, MACHINE_LAMP_RGB_G},
    {"254", "11-LP-6", "Top Lane-Right-BLU", 11, 6, MACHINE_LAMP_RGB_B},
    {"239", "11-LP-7", "Left Pop Bumper-RED", 11, 7, MACHINE_LAMP_RGB_R},
    {"240", "11-LP-8", "Left Pop Bumper-GRN", 11, 8, MACHINE_LAMP_RGB_G},
    {"241", "11-LP-9", "Left Pop Bumper-BLU", 11, 9, MACHINE_LAMP_RGB_B},
    {"242", "11-LP-10", "Right Pop Bumper-RED", 11, 10, MACHINE_LAMP_RGB_R},
    {"243", "11-LP-11", "Right Pop Bumper-GRN", 11, 11, MACHINE_LAMP_RGB_G},
    {"244", "11-LP-12", "Right Pop Bumper-BLU", 11, 12, MACHINE_LAMP_RGB_B},
    {"245", "11-LP-13", "Bottom Pop Bumper-RED", 11, 13, MACHINE_LAMP_RGB_R},
    {"246", "11-LP-14", "Bottom Pop Bumper-GRN", 11, 14, MACHINE_LAMP_RGB_G},
    {"247", "11-LP-15", "Bottom Pop Bumper-BLU", 11, 15, MACHINE_LAMP_RGB_B},
    {"296", "11-LP-16", "Groot Spot Light", 11, 16, MACHINE_LAMP_FEATURE},
    {"136", "11-LP-17", "Groot Target-Right-RED", 11, 17, MACHINE_LAMP_RGB_R},
    {"137", "11-LP-18", "Groot Target-Right-GRN", 11, 18, MACHINE_LAMP_RGB_G},
    {"138", "11-LP-19", "Groot Target-Right-BLU", 11, 19, MACHINE_LAMP_RGB_B},
    {"139", "11-LP-20", "Groot Multiball-RED", 11, 20, MACHINE_LAMP_RGB_R},
    {"140", "11-LP-21", "Groot Multiball-GRN", 11, 21, MACHINE_LAMP_RGB_G},
    {"141", "11-LP-22", "Groot Multiball-BLU", 11, 22, MACHINE_LAMP_RGB_B},
    {"133", "11-LP-23", "Groot Target-Left-RED", 11, 23, MACHINE_LAMP_RGB_R},
    {"134", "11-LP-24", "Groot Target-Left-GRN", 11, 24, MACHINE_LAMP_RGB_G},
    {"135", "11-LP-25", "Groot Target-Left-BLU", 11, 25, MACHINE_LAMP_RGB_B},
    {"142", "11-LP-26", "Groot Arrow-RED", 11, 26, MACHINE_LAMP_RGB_R},
    {"143", "11-LP-27", "Groot Arrow-GRN", 11, 27, MACHINE_LAMP_RGB_G},
    {"144", "11-LP-28", "Groot Arrow-BLU", 11, 28, MACHINE_LAMP_RGB_B},
    {"123", "11-LP-29", "Left Ramp Arrow-RED", 11, 29, MACHINE_LAMP_RGB_R},
    {"124", "11-LP-30", "Left Ramp Arrow-GRN", 11, 30, MACHINE_LAMP_RGB_G},
    {"125", "11-LP-31", "Left Ramp Arrow-BLU", 11, 31, MACHINE_LAMP_RGB_B},
    {"126", "11-LP-32", "Left Ramp X-RED", 11, 32, MACHINE_LAMP_RGB_R},
    {"127", "11-LP-33", "Left Ramp X-GRN", 11, 33, MACHINE_LAMP_RGB_G},
    {"128", "11-LP-34", "Left Ramp X-BLU", 11, 34, MACHINE_LAMP_RGB_B},
    {"129", "11-LP-35", "Left Ramp Rectangle-RED", 11, 35, MACHINE_LAMP_RGB_R},
    {"130", "11-LP-36", "Left Ramp Rectangle-GRN", 11, 36, MACHINE_LAMP_RGB_G},
    {"131", "11-LP-37", "Left Ramp Rectangle-BLU", 11, 37, MACHINE_LAMP_RGB_B},
    {"145", "11-LP-38", "Groot X-RED", 11, 38, MACHINE_LAMP_RGB_R},
    {"146", "11-LP-39", "Groot X-GRN", 11, 39, MACHINE_LAMP_RGB_G},
    {"147", "11-LP-40", "Groot X-BLU", 11, 40, MACHINE_LAMP_RGB_B},
    {"148", "11-LP-41", "Groot Rectangle-RED", 11, 41, MACHINE_LAMP_RGB_R},
    {"149", "11-LP-42", "Groot Rectangle-GRN", 11, 42, MACHINE_LAMP_RGB_G},
    {"150", "11-LP-43", "Groot Rectangle-BLU", 11, 43, MACHINE_LAMP_RGB_B},
    {"158", "11-LP-44", "Lock 1-RED", 11, 44, MACHINE_LAMP_RGB_R},
    {"159", "11-LP-45", "Lock 1-GRN", 11, 45, MACHINE_LAMP_RGB_G},
    {"160", "11-LP-46", "Lock 1-BLU", 11, 46, MACHINE_LAMP_RGB_B},
    {"161", "11-LP-47", "Lock 2-RED", 11, 47, MACHINE_LAMP_RGB_R},
    {"162", "11-LP-48", "Lock 2-GRN", 11, 48, MACHINE_LAMP_RGB_G},
    {"163", "11-LP-49", "Lock 2-BLU", 11, 49, MACHINE_LAMP_RGB_B},
    {"164", "11-LP-50", "Lock 3-RED", 11, 50, MACHINE_LAMP_RGB_R},
    {"165", "11-LP-51", "Lock 3-GRN", 11, 51, MACHINE_LAMP_RGB_G},
    {"166", "11-LP-52", "Lock 3-BLU", 11, 52, MACHINE_LAMP_RGB_B},
    {"167", "11-LP-53", "Lock 4-RED", 11, 53, MACHINE_LAMP_RGB_R},
    {"168", "11-LP-54", "Lock 4-GRN", 11, 54, MACHINE_LAMP_RGB_G},
    {"169", "11-LP-55", "Lock 4-BLU", 11, 55, MACHINE_LAMP_RGB_B},
};

/* Rest states beyond the generic name rule. The Groot lock's four "Groot
 * Trough" optos (42..45, 9-SW-1..4) match the Trough<n> hold rule but rest
 * EMPTY: all six balls sit in the main trough (15..20) at power-on. The coin
 * door interlock (C24) must read closed or the game shows "* 48V DISABLED *";
 * this firmware names it COIN DOOR INTERLOCK, which the "Power Interlock"
 * name rule does not match (the Munsters LE precedent). */
static const char *const guardians_le_1_15_0_rest_open_switch_ids[] = {
    "42", "43", "44", "45", NULL};
static const char *const guardians_le_1_15_0_rest_closed_switch_ids[] = {"C24", NULL};

/* frame_timer: the guest's own timer_create request, captured live via
 * KIKI_ARM32_TIMER_TRACE (ground truth; not statically derivable). The ARM32
 * timer emulation refuses any SIGEV_THREAD whose callback/argument do not match. */
static const machine_frame_timer_profile_t guardians_le_1_15_0_frame_timer = {
    .callback_va = 0x29090cULL,
    .callback_argument_va = 0x600328ULL,
    .verified = 1,
};

/* _ZTVN6Radium4TextE: this ELF keeps the vtable in .dynsym at 0x59d478
 * (typeinfo 0x59d468), address point 0x59d478 + 8 = 0x59d480, the render
 * entry at slot 39 -> 0x44f448 (the same slot as Star Wars LE 1.31.0; the
 * 32-byte render prologue is byte-identical to Godzilla's 0x563810 and the
 * signature search finds 0x44f448 uniquely in this ELF, 0x563810 uniquely in
 * Godzilla's). BN decompile of this ELF: the Text default constructor
 * (0x44ec54) sets the enabled byte at +0xb2 and seeds the std::string at
 * +0xc0 (the copy constructor 0x453ca4 copies the same +0xc0 string); the
 * Character base constructor (0x42717c) seeds the name string at +0x10. */
static const machine_radium_text_profile_t guardians_le_1_15_0_radium_text = {
    .render_va = 0x44f448ULL,
    .vtable_address_point_va = 0x59d480ULL,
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
 * Version-walk anchors (unique full-body twins of the Star Wars LE 1.31.0
 * functions, read with anchscan at the same instruction offset; the same
 * derivation reproduces Godzilla's committed 0x7dfde8 / 0x7e233c / 0x84d6e4):
 * the node-record lookup (0x3f599c, twin of Star Wars 0x361f50) indexes
 * 0x672680 + slot * 0xe0 for 32 slots and skips records whose active word at
 * +0xc is zero; the loaded-firmware list head is 0x621ea8 (0x2f7ee4, twin of
 * 0x459ca0, walks key1/key2 at +0/+4, next at +0x3c); the per-node send
 * counters are the 0x80-byte array at 0x68d1bc (the literal at +0x900 of
 * 0x4924c8, twin of Godzilla 0x5a6890 / Star Wars 0x4e5af8). */

/* populated_slots: probed node set (KIKI_LOG_NODEBUS census) intersected
 * with the Spike-2 baseline {0,1,4,8,9,10}, then verified by a re-run where
 * the nodes commission (no reflash/locating loop). Slot 11 comes from the
 * LE/Premium service manual (500-55L7-01, section 3.1): the "Playfield 48V 4
 * Coil Node" 520-6998-72 (DIP OFF-ON-ON) with its 11a lamp board 520-7076-00,
 * which drives the Right Magnet (11-DR-0), the Backpanel GI (11-LP-0) and
 * the top-lane, pop-bumper, Groot and Lock inserts (11-LP-1..55). The Gadget
 * run of 2026-09-04 01:02 shows the game probing slot 11 and being answered
 * absent_node twice, the Star Wars "NODE 11 NOT FOUND" shape; its chip_id
 * 0x042D502B is entry 2 of this game's lpc_chip_vtable. Slots this game
 * probes that the manual does not list (topper 12, 14, pass-through 2) stay
 * held out pending a manual entry or a per-slot version record. */
static const machine_nodebus_slot_t guardians_le_1_15_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
    {11, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* factory_blocks intentionally absent: node 10 is the "SPI Only Node"
 * (520-6976-72) that drives the 10a/10b lamp boards, not a 0xf2-calibrated
 * servo board; the Orb and the Groot jaw are node-9b serial-motor-board
 * bidirectional motors (9-LP-48..53, Motor Reference A and B), and the
 * manual lists no servo anywhere on this machine. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t guardians_le_1_15_0_nodebus = {
    .node_record_base_va = 0x672680ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0cULL,
    .node_send_counter_va = 0x68d1bcULL,
    .node_status_ok_patch_va = 0x1e8ab0ULL,
    .firmware_list_head_va = 0x621ea8ULL,
    .lpc_chip_vtable_va = 0x553ad8ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = guardians_le_1_15_0_nodebus_slots,
    .populated_slot_count = sizeof(guardians_le_1_15_0_nodebus_slots) /
                            sizeof(guardians_le_1_15_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-key DRM bypass. query twin of Godzilla 0x2d7ab8 = 0x361538;
 * these are its BL callers with the live instruction word (bl_expected makes the
 * applier fail closed on any mismatch). Each is patched -> mov r0,#1. */
static const machine_bl_patch_t guardians_le_1_15_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x1f93ecULL, 0xeb05a051u},
    {"factory_key_site_2", 0x203e7cULL, 0xeb0575adu},
    {"factory_key_site_3", 0x240114ULL, 0xeb048507u},
    {"factory_key_site_4", 0x34d444ULL, 0xeb00503bu},
    {"factory_key_site_5", 0x3eccb0ULL, 0xebfdd220u},
};

/* SD game-validation bypass. The error-latch accessor was pinned by boot-gate
 * chunkfind + its `ldr r0,[r0,#imm]; bx lr` shape, with 2-3 independent callers
 * agreeing; repair-seq sits at latch+0x9f4 (a push entry) and the game-start
 * setter at latch+0x10c0 (a `mov r3,#1`), matching the Godzilla/Beatles offsets.
 * expected words are read live from this binary; the applier fail-closes. */
static const machine_word_patch_t guardians_le_1_15_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x1feee8ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x1ff8dcULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x1ff8e0ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x1fffa8ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Radium's shared NetInterlockSwitchOverlay can snapshot registration state
 * before conagent exists. Normal local-IC policy pins registration and
 * availability for the session, so suppress its arg-0 (not-registered) and
 * arg-1 (offline) notification arms; the explicit IC-offline runtime mode
 * skips these targeted patches. The overlay is the unique full-body twin of
 * Godzilla LE 1.15.0 game_base + 0x363a44 (twincheck -> 0x378a74, 42 insns;
 * the same search lands on Star Wars' committed 0x3901ec); both words sit at
 * func+0x60 / +0x6c and were read live from this ELF. */
static const machine_word_patch_t guardians_le_1_15_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x378ad4ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x378ae0ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t guardians_le_1_15_0_patch_profile = {
    .factory_config_bl_sites = guardians_le_1_15_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(guardians_le_1_15_0_factory_config_bl_sites) /
                                    sizeof(guardians_le_1_15_0_factory_config_bl_sites[0]),
    .runtime_word_patches = guardians_le_1_15_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(guardians_le_1_15_0_runtime_word_patches) /
                                sizeof(guardians_le_1_15_0_runtime_word_patches[0]),
    .local_ic_word_patches = guardians_le_1_15_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(guardians_le_1_15_0_local_ic_word_patches) /
                                 sizeof(guardians_le_1_15_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided-setup completion marker. The writer is a full-body twin of Godzilla's
 * (0x3ffcb4), so its slave 0x50 / offset 0x140 / {state,2,cksum16} shape carries
 * over verbatim. Repairs an existing incomplete marker only; a no-op on a virgin
 * 0xff EEPROM, so it never skips a genuinely-needed Guided Setup. */
static const machine_eeprom_marker_repair_t guardians_le_1_15_0_eeprom_marker_repairs[] = {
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
static const machine_startup_profile_t guardians_le_1_15_0_startup = {
    .game_sha256 = "164c33eafe9184c73f331579738e93746c688401d1fb253b35cbb2064f8e34be",
    .initialization_entry_va = 0x2404d8ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x1ea640ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x2f9a8cULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x2f9cc4ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x3fb548ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .node_flags_va = 0x5f85a0ULL,
    .node_state_va = 0x5f8684ULL,
    .boot_complete_va = 0x5fe760ULL,
    .factory_bitmap_pointer_va = 0x5f5e40ULL,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .bitmap_size = 13,
    .verified = 1,
};

static const machine_event_queue_profile_t guardians_le_1_15_0_event_queue = {
    .queue_state_va = 0x671788ULL,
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

const machine_profile_t guardians_le_1_15_0_profile = {
    .profile_id = "GUARDIANS_LE/1.15.0",
    .startup = &guardians_le_1_15_0_startup,
    .event_queue = &guardians_le_1_15_0_event_queue,
    .game_id = "GUARDIANS_LE",
    .game_version = "1.15.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Guardians of the Galaxy LE",
    .game_dir_name = "guardians_le",
    /* "L7" is what this image broadcasts with a blank EEPROM
     * (machine_configuration_number=000000-L7-..., Gadget run 2026-09-04
     * 01:02). The manual's cover reads LE = 500-55L6-01 and Premium =
     * 500-55L7-01, so the shared LE/Premium code image defaults to the
     * Premium code until a factory block says otherwise (the Star Wars LE
     * J6/J7 shape); the IC service must answer with the code the game sends. */
    .stern_model_code = "L7",
    .stern_game_number = "500-55L7-01",
    .machine_configuration_code = "L7",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = guardians_le_1_15_0_switches,
    .switch_count = sizeof(guardians_le_1_15_0_switches) /
                    sizeof(guardians_le_1_15_0_switches[0]),
    .rest_closed_switch_ids = guardians_le_1_15_0_rest_closed_switch_ids,
    .rest_open_switch_ids = guardians_le_1_15_0_rest_open_switch_ids,
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = guardians_le_1_15_0_drivers,
    .driver_count = sizeof(guardians_le_1_15_0_drivers) /
                    sizeof(guardians_le_1_15_0_drivers[0]),
    .lamps = guardians_le_1_15_0_lamps,
    .lamp_count = sizeof(guardians_le_1_15_0_lamps) /
                  sizeof(guardians_le_1_15_0_lamps[0]),
    .switch_anchors = &guardians_le_1_15_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &guardians_le_1_15_0_frame_timer,
    .radium_text = &guardians_le_1_15_0_radium_text,
    .nodebus = &guardians_le_1_15_0_nodebus,
    .patches = &guardians_le_1_15_0_patch_profile,
    .eeprom_marker_repairs = guardians_le_1_15_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(guardians_le_1_15_0_eeprom_marker_repairs) /
                                  sizeof(guardians_le_1_15_0_eeprom_marker_repairs[0]),
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
