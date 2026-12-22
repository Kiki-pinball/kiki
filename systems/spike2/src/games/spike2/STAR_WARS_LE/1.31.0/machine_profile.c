/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

/* STAR_WARS_LE/1.31.0 — Spike-2 new-family bring-up (fail-closed).
 *
 * Every runtime VA here is an RVA (image base 0x0; runtime adds game_base).
 * Every derivation reproduced Godzilla LE 1.15.0's committed values as a
 * positive control before it was trusted on this binary.
 *
 * DERIVED STATICALLY (Binary Ninja on this ELF + twincheck against Godzilla LE
 *   1.15.0 / Deadpool LE 1.16.0): switch_anchors, factory-key BL sites,
 *   SD-validation word patches, local-IC notification patches, nodebus
 *   lpc_chip_vtable + node_status_ok_patch + node-record / firmware-list /
 *   send-counter anchors, radium_text, EEPROM guided-setup done-marker, and the
 *   switch/driver/lamp inventory (master table 0x64b044, 917 records,
 *   reconciled address-for-address against the LE/Premium service manual).
 * CAPTURED LIVE: frame_timer (KIKI_ARM32_TIMER_TRACE ground truth), nodebus
 *   populated_slots (census + the manual), the identity code (--debug
 *   machine_configuration_number broadcast).
 * STILL OPEN: start_diag (only if Start is ever blocked; find_ball_devices.py
 *   reports device_table_va 0x6297b4 = INVALID / TROUGH / AUTO PLUNGER / RIGHT
 *   EJECT), rest_closed_switch_ids (nothing beyond the generic name rule until
 *   a dump_switches pass says otherwise). */
#include "games/spike2/STAR_WARS_LE/1.31.0/machine_profile.h"

#include <stdint.h>

/* switch_anchors: read_switch_state/translate_switch are unique full-body twins
 * of Godzilla 0x432880/0x43341c; switch_array_ptr is the movw+movt address
 * formed in both, switch_count_ptr the one formed in read_switch_state only,
 * channel_idle_base = array + 0x24, stride 0xa0 / entry 0x20 / state +0x18. */
static const machine_switch_anchors_t star_wars_le_1_31_0_switch_anchors = {
    .switch_array_ptr_va = 0x6b9340ULL,
    .switch_count_ptr_va = 0x6c5f18ULL,
    .channel_idle_base_va = 0x6b9364ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x18faccULL,
    .translate_switch_va = 0x190668ULL,
    .switch_ok_gate_va = 0,
};

/* Inventory: build_inventory.py census of the master device table (0x64b044,
 * 917 records; stride 0x30) joined to the game's own Switch/Driver/Lamp Test
 * callouts, with the manual's 3.2 Driver, 3.3 Switch, 3.4 Light and 3.5 Motor
 * References settling the matrix-group -> node map statically: group 4 -> node
 * 0, 5 -> 1, 7 -> 8, 8 -> 9, 9 -> 10, 10 -> 11 (one lower than the tool's
 * default on every playfield group, the same shift D&D / Deadpool needed).
 * Manual join by wire address: switches 12/12 + 23/23 + 27/28 + 4/4, drivers
 * 3/4 + 8/9 + 8/9 + 3/4, lamps 6/7 + 40/41 + 37/41 + 51/51; every miss is a
 * row the OCR'd manual text dropped, not a disagreement. Accelerator Magnets
 * 1..4 are 11-DR-0..3 in the manual's CN5/CN7/CN9/CN11 order, callouts 26..29.
 * The three Fork Ramp Motor rows are the manual's 3.5 Motor Reference (Motor A
 * on the node-9d serial motor driver board 520-6996-00). They describe the
 * wiring of one motor-block channel. Publish signed drive on motor 1 only,
 * independently of the diverter coil at 9-DR-0. sw_id_runtime is the
 * Spike-2 rule (1-based row among every class-1 master record; the 16 QR
 * records take 1..16).
 *
 * Held out (real firmware records the populated topology cannot reach):
 *   switches: group 2 = 16 QR-reader status bits (node-4 wire, not physical);
 *     group 11 = R2-D2 Home/Mid/Away optos (optional R2-D2 accessory, node 12).
 *   drivers: group 12 = C-3PO topper Head Up/Down + Head Left/Right (optional
 *     topper, node 13).
 *   lamps: group 2 = QR scanner backlight; group 3 = 276 "ETopper" dome/strip
 *     RGB legs and group 13 = 285 "Topper ... Panel" RGB legs (optional topper);
 *     group 6 = 69 Speaker RGB legs (backbox strip that would land on absent
 *     node 7, the King Kong / Rush shape); group 11 = 13 R2-D2 lamps (node 12).
 *   The manual has no row for the firmware's BACKBOX GI (0-LP-0), so its
 *   callout stays empty. */
static const machine_switch_t star_wars_le_1_31_0_switches[] = {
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
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 46},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 47},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 48},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 49},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 50},
    {"32", "8-SW-21", "Left Orbit", 8, 21, 51},
    {"33", "8-SW-22", "Left Ramp Opto", 8, 22, 52},
    {"44", "8-SW-23", "Right Eject", 8, 23, 53},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 54, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 55, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"29", "8-SW-26", "Spinner", 8, 26, 56},
    {"38", "8-SW-27", "Mini Target 1", 8, 27, 57},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 58},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 59},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 60},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 61},
    {"15", "8-SW-32", "Trough 6", 8, 32, 62},
    {"16", "8-SW-33", "Trough 5", 8, 33, 63},
    {"17", "8-SW-34", "Trough 4", 8, 34, 64},
    {"18", "8-SW-35", "Trough 3", 8, 35, 65},
    {"19", "8-SW-36", "Trough 2", 8, 36, 66},
    {"20", "8-SW-37", "Trough 1", 8, 37, 67},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 68},
    {"24", "9-SW-0", "(F)ORCE Drop Target", 9, 0, 69},
    {"25", "9-SW-1", "F(O)RCE Drop Target", 9, 1, 70},
    {"26", "9-SW-2", "FO(R)CE Drop Target", 9, 2, 71},
    {"27", "9-SW-3", "FOR(C)E Drop Target", 9, 3, 72},
    {"28", "9-SW-4", "FORC(E) Drop Target", 9, 4, 73},
    {"61", "9-SW-5", "Fork Ramp Home", 9, 5, 74},
    {"62", "9-SW-6", "Fork Ramp Mid", 9, 6, 75},
    {"63", "9-SW-7", "Fork Ramp Up", 9, 7, 76},
    {"39", "9-SW-8", "Mini Target 2", 9, 8, 77},
    {"40", "9-SW-9", "Mini Target 3", 9, 9, 78},
    {"41", "9-SW-10", "Mini Target 4", 9, 10, 79},
    {"42", "9-SW-11", "Mini Target 5", 9, 11, 80},
    {"43", "9-SW-12", "Mini Target 6", 9, 12, 81},
    {"23", "9-SW-13", "Upper Shooter Lane", 9, 13, 82},
    {"58", "9-SW-16", "Right Orbit", 9, 16, 83},
    {"46", "9-SW-17", "3 Bank Target Left", 9, 17, 84},
    {"47", "9-SW-18", "3 Bank Target Center", 9, 18, 85},
    {"48", "9-SW-19", "3 Bank Target Right", 9, 19, 86},
    {"49", "9-SW-20", "10 Point Sw", 9, 20, 87},
    {"35", "9-SW-22", "Inner Loop Left", 9, 22, 88},
    {"36", "9-SW-23", "Inner Loop Right", 9, 23, 89},
    {"51", "9-SW-24", "Top Lane Left", 9, 24, 90},
    {"52", "9-SW-25", "Top Lane Center", 9, 25, 91},
    {"53", "9-SW-26", "Top Lane Right", 9, 26, 92},
    {"54", "9-SW-28", "Left Pop Bumper", 9, 28, 93},
    {"55", "9-SW-29", "Right Pop Bumper", 9, 29, 94},
    {"56", "9-SW-30", "Upper Sling", 9, 30, 95},
    {"57", "9-SW-31", "Right Ramp Opto", 9, 31, 96},
    {"64", "11-SW-4", "Accelerator Opto 1", 11, 4, 97},
    {"65", "11-SW-5", "Accelerator Opto 2", 11, 5, 98},
    {"66", "11-SW-6", "Accelerator Opto 3", 11, 6, 99},
    {"67", "11-SW-7", "Accelerator Opto 4", 11, 7, 100},
};

static const machine_driver_t star_wars_le_1_31_0_drivers[] = {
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
    {"19", "8-DR-6", "Right Eject", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7", "Lock Post", 8, 7, MACHINE_DRIVER_COIL},
    {"21", "8-DR-8", "Tie Fighter", 8, 8, MACHINE_DRIVER_COIL},
    {"20", "9-DR-0", "Diverter", 9, 0, MACHINE_DRIVER_COIL},
    {"8", "9-DR-1", "5 Bank Drop Reset", 9, 1, MACHINE_DRIVER_COIL},
    {"14", "9-DR-2", "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"15", "9-DR-3", "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"16", "9-DR-4", "Top Sling", 9, 4, MACHINE_DRIVER_COIL},
    {"12", "9-DR-5", "L/R Control Gates", 9, 5, MACHINE_DRIVER_COIL},
    {"10", "9-DR-6", "Up Post Loop", 9, 6, MACHINE_DRIVER_COIL},
    {"11", "9-DR-7", "Death Star", 9, 7, MACHINE_DRIVER_COIL},
    {"18", "9-DR-8", "Outlane Gate", 9, 8, MACHINE_DRIVER_COIL},
    {"26", "11-DR-0", "Accelerator Magnet 1", 11, 0, MACHINE_DRIVER_MAGNET},
    {"27", "11-DR-1", "Accelerator Magnet 2", 11, 1, MACHINE_DRIVER_MAGNET},
    {"28", "11-DR-2", "Accelerator Magnet 3", 11, 2, MACHINE_DRIVER_MAGNET},
    {"29", "11-DR-3", "Accelerator Magnet 4", 11, 3, MACHINE_DRIVER_MAGNET},
    {"1", "9-MTR-A", "Fork Ramp Motor", 9, 0, MACHINE_DRIVER_MOTOR},
};

/* The LE fork has no configured endpoints. Each Go specifies one of the
 * Home, Mid and Up optos. Host feedback stops the drive at that contact.
 * Wiring and command convention from VPMUnleashed/vpmu spike2_devices.cpp
 * (toy_rules), pending confirmation against a live LE trace. */
static const machine_motor_block_positions_t star_wars_le_1_31_0_motor_positions[] = {
    {.slot = 9, .motor = 0, .position_count = 3, .position_bits = {5, 6, 7}, .go_without_ends = 1},
};

static const machine_lamp_t star_wars_le_1_31_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"184", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"5", "1-LP-4", "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"4", "1-LP-5", "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"6", "1-LP-7", "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"185", "8-LP-0", "Left Red GI", 8, 0, MACHINE_LAMP_GI},
    {"186", "8-LP-1", "Left White GI", 8, 1, MACHINE_LAMP_GI},
    {"187", "8-LP-2", "Left Blue GI", 8, 2, MACHINE_LAMP_GI},
    {"45", "8-LP-3", "Shoot Again", 8, 3, MACHINE_LAMP_FEATURE},
    {"175", "8-LP-4", "Left Sling Fl", 8, 4, MACHINE_LAMP_FEATURE},
    {"176", "8-LP-5", "Right Sling Fl", 8, 5, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-8", "Endor Mini", 8, 8, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-9", "Endor Three", 8, 9, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-10", "Endor Two", 8, 10, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-11", "Endor One", 8, 11, MACHINE_LAMP_FEATURE},
    {"40", "8-LP-12", "Luke", 8, 12, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-13", "R2-D2", 8, 13, MACHINE_LAMP_FEATURE},
    {"42", "8-LP-14", "Leia", 8, 14, MACHINE_LAMP_FEATURE},
    {"43", "8-LP-15", "Han", 8, 15, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-16", "Tatooine Mini", 8, 16, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-17", "Tatooine One", 8, 17, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-18", "Tatooine Two", 8, 18, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-19", "Tatooine Three", 8, 19, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-20", "Victory Multi-Ball", 8, 20, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-21", "Skill Shot", 8, 21, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-22", "Right Outlane", 8, 22, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-23", "Right Return Lane", 8, 23, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-24", "Deathstar Mini", 8, 24, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-25", "Deathstar One", 8, 25, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-26", "Deathstar Two", 8, 26, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-27", "Deathstar Three", 8, 27, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-32", "Hoth Mini", 8, 32, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-33", "Hoth One", 8, 33, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-34", "Hoth Two", 8, 34, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-35", "Hoth Three", 8, 35, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-36", "Left Outlane", 8, 36, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-37", "Left Return Lane", 8, 37, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-38", "Jedi", 8, 38, MACHINE_LAMP_FEATURE},
    {"82", "8-LP-40", "Super Jackpot", 8, 40, MACHINE_LAMP_FEATURE},
    {"83", "8-LP-41", "Endor", 8, 41, MACHINE_LAMP_FEATURE},
    {"54", "8-LP-42", "FORC(E)", 8, 42, MACHINE_LAMP_FEATURE},
    {"53", "8-LP-43", "FOR(C)E", 8, 43, MACHINE_LAMP_FEATURE},
    {"52", "8-LP-44", "FO(R)CE", 8, 44, MACHINE_LAMP_FEATURE},
    {"51", "8-LP-45", "F(O)RCE", 8, 45, MACHINE_LAMP_FEATURE},
    {"50", "8-LP-46", "(F)ORCE", 8, 46, MACHINE_LAMP_FEATURE},
    {"55", "8-LP-47", "Light Saber Duel", 8, 47, MACHINE_LAMP_FEATURE},
    {"188", "9-LP-0", "Right Red GI", 9, 0, MACHINE_LAMP_GI},
    {"189", "9-LP-1", "Right White GI", 9, 1, MACHINE_LAMP_GI},
    {"190", "9-LP-2", "Right Blue GI", 9, 2, MACHINE_LAMP_GI},
    {"138", "9-LP-8", "X-Wing 8", 9, 8, MACHINE_LAMP_FEATURE},
    {"108", "9-LP-9", "Right Eject Arrow-R", 9, 9, MACHINE_LAMP_RGB_R},
    {"109", "9-LP-10", "Right Eject Arrow-G", 9, 10, MACHINE_LAMP_RGB_G},
    {"110", "9-LP-11", "Right Eject Arrow-B", 9, 11, MACHINE_LAMP_RGB_B},
    {"137", "9-LP-12", "Mini 4", 9, 12, MACHINE_LAMP_FEATURE},
    {"111", "9-LP-13", "Right Eject X-R", 9, 13, MACHINE_LAMP_RGB_R},
    {"112", "9-LP-14", "Right Eject X-G", 9, 14, MACHINE_LAMP_RGB_G},
    {"113", "9-LP-15", "Right Eject X-B", 9, 15, MACHINE_LAMP_RGB_B},
    {"140", "9-LP-16", "Mini 5", 9, 16, MACHINE_LAMP_FEATURE},
    {"115", "9-LP-17", "Tatooine", 9, 17, MACHINE_LAMP_FEATURE},
    {"114", "9-LP-18", "Mystery", 9, 18, MACHINE_LAMP_FEATURE},
    {"141", "9-LP-19", "X-Wing 9", 9, 19, MACHINE_LAMP_FEATURE},
    {"134", "9-LP-24", "Mini 3", 9, 24, MACHINE_LAMP_FEATURE},
    {"101", "9-LP-25", "Right Orbit Arrow-R", 9, 25, MACHINE_LAMP_RGB_R},
    {"102", "9-LP-26", "Right Orbit Arrow-G", 9, 26, MACHINE_LAMP_RGB_G},
    {"103", "9-LP-27", "Right Orbit Arrow-B", 9, 27, MACHINE_LAMP_RGB_B},
    {"135", "9-LP-28", "X-Wing 7", 9, 28, MACHINE_LAMP_FEATURE},
    {"94", "9-LP-29", "Right Ramp Arrow-R", 9, 29, MACHINE_LAMP_RGB_R},
    {"95", "9-LP-30", "Right Ramp Arrow-G", 9, 30, MACHINE_LAMP_RGB_G},
    {"96", "9-LP-31", "Right Ramp Arrow-B", 9, 31, MACHINE_LAMP_RGB_B},
    {"170", "9-LP-32", "Right Eject", 9, 32, MACHINE_LAMP_FEATURE},
    {"104", "9-LP-34", "Right Orbit X-R", 9, 34, MACHINE_LAMP_RGB_R},
    {"105", "9-LP-35", "Right Orbit X-G", 9, 35, MACHINE_LAMP_RGB_G},
    {"106", "9-LP-36", "Right Orbit X-B", 9, 36, MACHINE_LAMP_RGB_B},
    {"97", "9-LP-37", "Right Ramp X-R", 9, 37, MACHINE_LAMP_RGB_R},
    {"98", "9-LP-38", "Right Ramp X-G", 9, 38, MACHINE_LAMP_RGB_G},
    {"99", "9-LP-39", "Right Ramp X-B", 9, 39, MACHINE_LAMP_RGB_B},
    {"160", "9-LP-40", "Death Star Laser 1", 9, 40, MACHINE_LAMP_FEATURE},
    {"161", "9-LP-41", "Death Star Laser 2", 9, 41, MACHINE_LAMP_FEATURE},
    {"162", "9-LP-42", "Death Star Laser 3", 9, 42, MACHINE_LAMP_FEATURE},
    {"163", "9-LP-43", "Death Star Laser 4", 9, 43, MACHINE_LAMP_FEATURE},
    {"164", "9-LP-44", "Death Star Laser Center", 9, 44, MACHINE_LAMP_FEATURE},
    {"167", "9-LP-47", "Death Star Left", 9, 47, MACHINE_LAMP_FEATURE},
    {"168", "9-LP-48", "Death Star Center", 9, 48, MACHINE_LAMP_FEATURE},
    {"169", "9-LP-49", "Death Star Right", 9, 49, MACHINE_LAMP_FEATURE},
    {"", "9-LP-56", "Fork Ramp Motor Enable", 9, 56, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-57", "Fork Ramp Motor Forward", 9, 57, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-58", "Fork Ramp Motor Backward", 9, 58, MACHINE_LAMP_DIGITAL},
    {"73", "10-LP-0", "Death Star", 10, 0, MACHINE_LAMP_FEATURE},
    {"70", "10-LP-1", "Inner Loop Left X-R", 10, 1, MACHINE_LAMP_RGB_R},
    {"71", "10-LP-2", "Inner Loop Left X-G", 10, 2, MACHINE_LAMP_RGB_G},
    {"72", "10-LP-3", "Inner Loop Left X-B", 10, 3, MACHINE_LAMP_RGB_B},
    {"120", "10-LP-4", "Mini 1", 10, 4, MACHINE_LAMP_FEATURE},
    {"121", "10-LP-5", "X-Wing 1", 10, 5, MACHINE_LAMP_FEATURE},
    {"177", "10-LP-6", "Millennium Falcon Fl", 10, 6, MACHINE_LAMP_FEATURE},
    {"60", "10-LP-8", "Left Orbit Arrow-R", 10, 8, MACHINE_LAMP_RGB_R},
    {"61", "10-LP-9", "Left Orbit Arrow-G", 10, 9, MACHINE_LAMP_RGB_G},
    {"62", "10-LP-10", "Left Orbit Arrow-B", 10, 10, MACHINE_LAMP_RGB_B},
    {"63", "10-LP-11", "Left Orbit X-R", 10, 11, MACHINE_LAMP_RGB_R},
    {"64", "10-LP-12", "Left Orbit X-G", 10, 12, MACHINE_LAMP_RGB_G},
    {"65", "10-LP-13", "Left Orbit X-B", 10, 13, MACHINE_LAMP_RGB_B},
    {"173", "10-LP-14", "Spinner Fl", 10, 14, MACHINE_LAMP_FEATURE},
    {"172", "10-LP-15", "Left Side Fl", 10, 15, MACHINE_LAMP_FEATURE},
    {"81", "10-LP-16", "Extra Ball", 10, 16, MACHINE_LAMP_FEATURE},
    {"124", "10-LP-17", "X-Wing 2", 10, 17, MACHINE_LAMP_FEATURE},
    {"123", "10-LP-18", "Mini 2", 10, 18, MACHINE_LAMP_FEATURE},
    {"67", "10-LP-19", "Inner Loop Left Arrow-R", 10, 19, MACHINE_LAMP_RGB_R},
    {"68", "10-LP-20", "Inner Loop Left Arrow-G", 10, 20, MACHINE_LAMP_RGB_G},
    {"69", "10-LP-21", "Inner Loop Left Arrow-B", 10, 21, MACHINE_LAMP_RGB_B},
    {"78", "10-LP-22", "Left Ramp X-R", 10, 22, MACHINE_LAMP_RGB_R},
    {"79", "10-LP-23", "Left Ramp X-G", 10, 23, MACHINE_LAMP_RGB_G},
    {"80", "10-LP-24", "Left Ramp X-B", 10, 24, MACHINE_LAMP_RGB_B},
    {"91", "10-LP-25", "Video Mode", 10, 25, MACHINE_LAMP_FEATURE},
    {"85", "10-LP-26", "Inner Loop Right Arrow-R", 10, 26, MACHINE_LAMP_RGB_R},
    {"86", "10-LP-27", "Inner Loop Right Arrow-G", 10, 27, MACHINE_LAMP_RGB_G},
    {"87", "10-LP-28", "Inner Loop Right Arrow-B", 10, 28, MACHINE_LAMP_RGB_B},
    {"88", "10-LP-29", "Inner Loop Right X-R", 10, 29, MACHINE_LAMP_RGB_R},
    {"89", "10-LP-30", "Inner Loop Right X-G", 10, 30, MACHINE_LAMP_RGB_G},
    {"90", "10-LP-31", "Inner Loop Right X-B", 10, 31, MACHINE_LAMP_RGB_B},
    {"92", "10-LP-32", "Hoth", 10, 32, MACHINE_LAMP_FEATURE},
    {"130", "10-LP-33", "X-Wing 4", 10, 33, MACHINE_LAMP_FEATURE},
    {"126", "10-LP-34", "X-Wing 3-R", 10, 34, MACHINE_LAMP_RGB_R},
    {"127", "10-LP-35", "X-Wing 3-G", 10, 35, MACHINE_LAMP_RGB_G},
    {"128", "10-LP-36", "X-Wing 3-B", 10, 36, MACHINE_LAMP_RGB_B},
    {"75", "10-LP-37", "Left Ramp Arrow-R", 10, 37, MACHINE_LAMP_RGB_R},
    {"76", "10-LP-38", "Left Ramp Arrow-G", 10, 38, MACHINE_LAMP_RGB_G},
    {"77", "10-LP-39", "Left Ramp Arrow-B", 10, 39, MACHINE_LAMP_RGB_B},
    {"178", "10-LP-40", "Left Death Star Fl", 10, 40, MACHINE_LAMP_FEATURE},
    {"179", "10-LP-41", "Left Tie Fighter Fl", 10, 41, MACHINE_LAMP_FEATURE},
    {"180", "10-LP-42", "Right Death Star Fl", 10, 42, MACHINE_LAMP_FEATURE},
    {"181", "10-LP-43", "Right Tie Fighter Fl", 10, 43, MACHINE_LAMP_FEATURE},
    {"132", "10-LP-44", "X-Wing 6", 10, 44, MACHINE_LAMP_FEATURE},
    {"131", "10-LP-45", "X-Wing 5", 10, 45, MACHINE_LAMP_FEATURE},
    {"143", "10-LP-46", "Toplane Left", 10, 46, MACHINE_LAMP_FEATURE},
    {"144", "10-LP-47", "Toplane Center", 10, 47, MACHINE_LAMP_FEATURE},
    {"145", "10-LP-48", "Toplane Right", 10, 48, MACHINE_LAMP_FEATURE},
    {"147", "10-LP-49", "Left Pop Bumper", 10, 49, MACHINE_LAMP_FEATURE},
    {"148", "10-LP-50", "Right Pop Bumper", 10, 50, MACHINE_LAMP_FEATURE},
    {"174", "10-LP-51", "Pops Fl", 10, 51, MACHINE_LAMP_FEATURE},
};

/* frame_timer: the guest's own timer_create request, captured live via
 * KIKI_ARM32_TIMER_TRACE (ground truth; not statically derivable). The ARM32
 * timer emulation refuses any SIGEV_THREAD whose callback/argument do not match. */
static const machine_frame_timer_profile_t star_wars_le_1_31_0_frame_timer = {
    .callback_va = 0x109994ULL,
    .callback_argument_va = 0x70e0b8ULL,
    .verified = 1,
};

/* _ZTVN6Radium4TextE: typeinfo 0x6014e0, vtable address point 0x6014f8, the
 * render entry at slot 39 -> 0x4a29d8 (Godzilla: slot 41 -> 0x563810; the
 * 32-byte render prologue is byte-identical and twincheck finds 0x4a29d8
 * uniquely). BN decompile of this ELF: the Text constructor (0x4a21e4) seeds
 * the std::string at +0xc0 and the render entry tests the enabled byte at
 * +0xb2; the Character base constructor (0x47a70c) seeds the name at +0x10. */
static const machine_radium_text_profile_t star_wars_le_1_31_0_radium_text = {
    .render_va = 0x4a29d8ULL,
    .vtable_address_point_va = 0x6014f8ULL,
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
 * Version-walk anchors (BN decompile of this ELF): the node-record lookup
 * (0x361f50) indexes 0x6c3c90 + slot * 0xe0 and skips records whose active
 * word at +0xc is zero; the loaded-firmware list head is 0x711c98 (0x459ca0
 * walks key1/key2 at +0/+4, next at +0x3c); the per-node send counters are
 * the 0x80-byte array at 0x729c20 (function 0x4e5af8 is a byte-identical twin
 * of Godzilla 0x5a6890, whose literal at the same +0x900 is 0x84d6e4, the
 * committed Godzilla value). */

/* populated_slots: probed node set (KIKI_LOG_NODEBUS census) intersected
 * with the Spike-2 baseline {0,1,4,8,9,10}, then verified by a re-run where
 * the nodes commission (no reflash/locating loop). Slot 11 comes from the
 * Star Wars LE/Premium service manual (500-55J6-01, sections 3.1 and 4.18):
 * the backpanel "Playfield 48V 4-Driver Node" 520-6998-72 (DIP OFF-ON-ON-OFF)
 * that drives the hyperspace Accelerator Magnets 1-4 (11-DR-0..3), their LED
 * indicators and GI 11-LP-0 on the LE and Premium. Without it the game gets
 * absent-node replies to its node-11 probes and shows "NODE 11 NOT FOUND";
 * its chip_id 0x042D502B is entry 2 of this game's lpc_chip_vtable. Slots this
 * game probes that the manual does not list (topper 12, LCD-insert 24,
 * pass-through 2/7, 13/14/15) stay held out pending a manual entry or a
 * per-slot version record. */
static const machine_nodebus_slot_t star_wars_le_1_31_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
    {11, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* factory_blocks intentionally absent: node 10 is the "SPI Only Node"
 * (520-6976-72) that drives the Main LED assembly, not a 0xf2-calibrated
 * servo board; the fork ramp is a node-9d serial-motor-board bidirectional
 * motor (9-LP-56..58), and the C-3PO topper head servos live on the optional
 * topper node that this topology does not populate. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t star_wars_le_1_31_0_nodebus = {
    .node_record_base_va = 0x6c3c90ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0cULL,
    .node_send_counter_va = 0x729c20ULL,
    .node_status_ok_patch_va = 0x3a7798ULL,
    .firmware_list_head_va = 0x711c98ULL,
    .lpc_chip_vtable_va = 0x5bba04ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = star_wars_le_1_31_0_nodebus_slots,
    .populated_slot_count = sizeof(star_wars_le_1_31_0_nodebus_slots) /
                            sizeof(star_wars_le_1_31_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-key DRM bypass. query twin of Godzilla 0x2d7ab8 = 0x3001dc;
 * these are its BL callers with the live instruction word (bl_expected makes the
 * applier fail closed on any mismatch). Each is patched -> mov r0,#1. */
static const machine_bl_patch_t star_wars_le_1_31_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x152714ULL, 0xeb06b6b0u},
    {"factory_key_site_2", 0x37136cULL, 0xebfe3b9au},
    {"factory_key_site_3", 0x39a05cULL, 0xebfd985eu},
    {"factory_key_site_4", 0x41281cULL, 0xebfbb66eu},
    {"factory_key_site_5", 0x450ae0ULL, 0xebfabdbdu},
};

/* SD game-validation bypass. The error-latch accessor was pinned by boot-gate
 * chunkfind + its `ldr r0,[r0,#imm]; bx lr` shape, with 2-3 independent callers
 * agreeing; repair-seq sits at latch+0x9f4 (a push entry) and the game-start
 * setter at latch+0x10c0 (a `mov r3,#1`), matching the Godzilla/Beatles offsets.
 * expected words are read live from this binary; the applier fail-closes. */
static const machine_word_patch_t star_wars_le_1_31_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x3b92a0ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x3b9c94ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x3b9c98ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x3ba360ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Radium's shared NetInterlockSwitchOverlay can snapshot registration state
 * before conagent exists. Normal local-IC policy pins registration and
 * availability for the session, so suppress its arg-0 (not-registered) and
 * arg-1 (offline) notification arms; the explicit IC-offline runtime mode
 * skips these targeted patches. The overlay is the unique full-body twin of
 * Deadpool LE 1.16.0 game_base + 0x39b68c (twincheck -> 0x3901ec, 42 insns);
 * both words sit at func+0x60 / +0x6c and were read live from this ELF. */
static const machine_word_patch_t star_wars_le_1_31_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x39024cULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x390258ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t star_wars_le_1_31_0_patch_profile = {
    .factory_config_bl_sites = star_wars_le_1_31_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(star_wars_le_1_31_0_factory_config_bl_sites) /
                                    sizeof(star_wars_le_1_31_0_factory_config_bl_sites[0]),
    .runtime_word_patches = star_wars_le_1_31_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(star_wars_le_1_31_0_runtime_word_patches) /
                                sizeof(star_wars_le_1_31_0_runtime_word_patches[0]),
    .local_ic_word_patches = star_wars_le_1_31_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(star_wars_le_1_31_0_local_ic_word_patches) /
                                 sizeof(star_wars_le_1_31_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* The second screen: a 4.3" LCD in the playfield (manual 5.26 "LCD Display
 * Assembly" 500-2465-00, "4.3 LCD for donut", with the 5.27 HDMI cable) on the
 * CPU board's HDMI output. The display init (0x10be68) forces the HDMI hot
 * plug, then programs /dev/fb2 from the mode entry at 0x5bdd68 = 480x272@16bpp
 * (and /dev/fb0 from 0x5bdc60 = 1360x768); Radium's DisplayRenderer opens its
 * secondary glWindow on fbdev index 2 and swaps it every frame, showing decoded
 * video with text over it (attract logos over the galaxy animation, gameplay
 * information during a ball); TIE Fighter Multiball adds its own overlay
 * ("TieFighterMultiballSecondaryDisplayLayeredDisplayElement"). The runtime
 * captures the last scene render-to-texture, not the primary framebuffer. */
static const machine_secondary_display_t star_wars_le_1_31_0_playfield_lcd = {
    .fb_index = 2,
    .width = 480,
    .height = 272,
    .label = "Playfield LCD",
};

/* Guided-setup completion marker. The writer is a full-body twin of Godzilla's
 * (0x3ffcb4), so its slave 0x50 / offset 0x140 / {state,2,cksum16} shape carries
 * over verbatim. Repairs an existing incomplete marker only; a no-op on a virgin
 * 0xff EEPROM, so it never skips a genuinely-needed Guided Setup. */
static const machine_eeprom_marker_repair_t star_wars_le_1_31_0_eeprom_marker_repairs[] = {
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

/* Exact queue allocation/insert/remove/worker proof: STARTUP_READINESS.md. */
static const machine_event_queue_profile_t star_wars_le_1_31_0_event_queue = {
    .queue_state_va = 0x6bc3f8ULL,
    .queue_state_size = 0xd8, /* Minimum span through the free pointer. */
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

/* Exact-image static startup witnesses; qualification is recorded in STARTUP_READINESS.md.
 * See STARTUP_READINESS.md. Completion requires witnessed normal return. */
static const machine_startup_profile_t star_wars_le_1_31_0_startup = {
    .game_sha256 = "bca8f3575e750cd47991459850c3c1ac4c0ece6a69f86c54d37f1577a5d269c9",
    .initialization_entry_va = 0x412c04ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x3a9328ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x1b7df8ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x1b8030ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x413094ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x70b6c8ULL,
    .node_state_va = 0x70b7acULL,
    .boot_complete_va = 0x70ea18ULL,
    .factory_bitmap_pointer_va = 0x70a7d0ULL,
    .bitmap_size = 8,
    .verified = 1,
};

const machine_profile_t star_wars_le_1_31_0_profile = {
    .profile_id = "STAR_WARS_LE/1.31.0",
    .startup = &star_wars_le_1_31_0_startup,
    .event_queue = &star_wars_le_1_31_0_event_queue,
    .game_id = "STAR_WARS_LE",
    .game_version = "1.31.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Star Wars LE",
    .game_dir_name = "star_wars_le",
    /* "J7" is what this image broadcasts with a blank EEPROM
     * (machine_configuration_number=000000-J7-..., J7_manifest.json, run
     * 2026-09-03 16:11). The manual's SKU table reads LE = 500-55J6-01 and
     * Premium = 500-55J7-01, so the shared LE/Premium code image defaults to
     * the Premium code until a factory block says otherwise; the IC service
     * must answer with the code the game itself sends. */
    .stern_model_code = "J7",
    .stern_game_number = "500-55J7-01",
    .machine_configuration_code = "J7",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = star_wars_le_1_31_0_switches,
    .switch_count = sizeof(star_wars_le_1_31_0_switches) /
                    sizeof(star_wars_le_1_31_0_switches[0]),
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = star_wars_le_1_31_0_drivers,
    .driver_count = sizeof(star_wars_le_1_31_0_drivers) /
                    sizeof(star_wars_le_1_31_0_drivers[0]),
    .lamps = star_wars_le_1_31_0_lamps,
    .lamp_count = sizeof(star_wars_le_1_31_0_lamps) /
                  sizeof(star_wars_le_1_31_0_lamps[0]),
    .switch_anchors = &star_wars_le_1_31_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &star_wars_le_1_31_0_frame_timer,
    .radium_text = &star_wars_le_1_31_0_radium_text,
    .nodebus = &star_wars_le_1_31_0_nodebus,
    .patches = &star_wars_le_1_31_0_patch_profile,
    .eeprom_marker_repairs = star_wars_le_1_31_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(star_wars_le_1_31_0_eeprom_marker_repairs) /
                                  sizeof(star_wars_le_1_31_0_eeprom_marker_repairs[0]),
    .secondary_display = &star_wars_le_1_31_0_playfield_lcd,
    .motor_block_switch_targets = 1,
    .motor_block_positions = star_wars_le_1_31_0_motor_positions,
    .motor_block_position_count = sizeof(star_wars_le_1_31_0_motor_positions) /
                                  sizeof(star_wars_le_1_31_0_motor_positions[0]),
};
