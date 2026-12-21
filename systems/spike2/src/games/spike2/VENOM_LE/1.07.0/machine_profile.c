/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

/* VENOM_LE/1.07.0 — Spike-2 new-family bring-up.
 *
 * Every runtime VA here is an RVA (image base 0x0; runtime adds game_base).
 * Every derivation reproduced Godzilla LE 1.15.0's or Star Wars LE 1.31.0's
 * committed values as a positive control before it was trusted on this binary.
 *
 * DERIVED STATICALLY (this ELF + twincheck/anchscan/dxref against Star Wars LE
 *   1.31.0 and Godzilla LE 1.15.0, Binary Ninja decompiles of this ELF):
 *   switch_anchors, factory-key BL sites, SD-validation word patches, local-IC
 *   notification patches, nodebus lpc_chip_vtable + node_status_ok_patch +
 *   node-record / firmware-list / send-counter anchors, radium_text, EEPROM
 *   guided-setup done-marker, the switch/driver/lamp inventory (master table
 *   0x6d1688, 474 records, reconciled address-for-address against the
 *   LE/Premium service manual 780-50U2-00), and the display topology (the
 *   DisplayRenderer factory 0x43c428, see the display note below).
 * CAPTURED LIVE: frame_timer (KIKI_ARM32_TIMER_TRACE ground truth), nodebus
 *   populated_slots (census + the manual), the identity code (the game's own
 *   machine_configuration_number broadcast, Gadget run 2026-09-07 12:51).
 * STILL OPEN: start_diag (only if Start is ever blocked); the rest state of
 *   the Carnage ratchet home switch (72), which no dump_switches pass has
 *   read yet; the scoop cam's leave / travel times; game_held_driver_addresses (the Fly Away target coil 8-DR-7 may be a
 *   held driver; the wire decides). This 2023 title ships cabinet, speaker
 *   and topper device-test images but no playfield image and no device-image
 *   labels in its master records, so ui_profile_firmware.json is not
 *   generated (the Guardians / James Bond 60th shape).
 *
 * DISPLAY TOPOLOGY: this build drives the topper's LCD. The DisplayRenderer
 *   factory (0x43c428) forces the HDMI hot plug (ioctl 0x4803 on
 *   /dev/mxc_hdmi, so the output is live whether or not a panel is attached),
 *   unblanks /dev/fb2, programs fb2 from the mode entry at 0x638d04 (800x480,
 *   16 bpp) and fb0 from 0x638c28 (1360x768), and constructs the renderer
 *   (0x2c71e0) with the secondary window descriptor 0x7b26e8, so the renderer
 *   thread (0x2c743c) opens a second glWindow on fbdev index 2 the way Star
 *   Wars LE 1.31.0 does for its playfield LCD (Godzilla's factory passes a
 *   NULL descriptor instead: mov r2,#0 at 0x313104). The service manual lists
 *   no LCD anywhere: its optional topper node 12 is only the topper's LED
 *   board, and the screen itself hangs off the CPU's HDMI Out (CN10). The
 *   panel is the beaker screen in the centre of the Venom LE topper, mounted
 *   portrait (the user's observation of the real machine, 2026-09-07): the
 *   playtest harness read display 1 at 800x480 showing the boot version page
 *   and then the attract symbiote animation drawn sideways, 256 distinct
 *   frames, with no topper node answering. */
#include "games/spike2/VENOM_LE/1.07.0/machine_profile.h"

#include <stdint.h>

/* switch_anchors: read_switch_state/translate_switch are unique full-body twins
 * of Godzilla 0x432880/0x43341c; switch_array_ptr is the movw+movt address
 * formed in both, switch_count_ptr the one formed in read_switch_state only,
 * channel_idle_base = array + 0x24, stride 0xa0 / entry 0x20 / state +0x18. */
static const machine_switch_anchors_t venom_le_1_07_0_switch_anchors = {
    .switch_array_ptr_va = 0x746210ULL,
    .switch_count_ptr_va = 0x7bf994ULL,
    .channel_idle_base_va = 0x746234ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x2d1c20ULL,
    .translate_switch_va = 0x2d27bcULL,
    .switch_ok_gate_va = 0,
};

/* Inventory: build_inventory.py census of the master device table (0x6d1688,
 * 474 records; stride 0x30) joined to the game's own Switch/Driver/Lamp Test
 * callout arrays, with the manual's 3.2 Driver, 3.3 Switch and 3.4 Light
 * References settling the matrix-group -> node map statically: group 4 ->
 * node 0, 5 -> 1, 7 -> 8, 8 -> 9 (one lower than the tool's default on both
 * playfield groups, the Star Wars / D&D / Deadpool shift; the manual's 3.1
 * node list is nodes 0, 1, 4, 8, 9 and the optional topper node 12). Manual
 * join by wire address: 87/87 switch rows, 22/22 driver rows, 187/187 Light
 * Reference rows; every switch and driver callout agrees with the manual.
 * Names are the manual's, with two exceptions recorded row by row here:
 *   - the firmware's Lamp Test assigns callouts 101 (4X) / 99 (1X) to 8-LP-12
 *     / 8-LP-14 and 227 (SPECIAL ATTACK) / 226 (HOST HURRY UP) to 9-LP-80 /
 *     9-LP-81, the reverse of the manual's rows; the firmware callout and
 *     name are kept because that is what the game's own test menu prints;
 *   - where the manual prints a billboard placeholder ("Host BB 1..7", "Scoop
 *     BB Mystery 1..5" / "Battle 1..3", "Team Up 1..3", "Venomized 1..3",
 *     "Down 3 Bank ..." and "Carnage 2 / 3", plus "Mystery" at 9-LP-53 where
 *     the firmware's MYSTERY sits at 9-LP-82) the firmware's insert text is
 *     kept (Eddie Brock .. Wolverine, Special Attack .. Toxin - Mayhem,
 *     Hybrid / Sleeper / Miles, Hulk / Captain America / Wolverine,
 *     Doppelganger arrows and Doppel Progress, Blood Lust, Hurry Up, Super
 *     Jackpot); the callouts stay the manual's. The "(x6)" bulb counts of the
 *     GI rows are dropped from the names.
 * The three "Virtual ... Reflex" switches (9-SW-61..63) are firmware records
 * with no manual row; they keep their firmware names and an empty callout
 * (the James Bond 60th precedent). The manual has no row for the firmware's
 * BACKBOX GI (0-LP-0), so its callout stays empty. The Shaker Motor (1-DR-0)
 * and the 180-degree scoop motor (9-DR-0, the manual's "Left Mech Motor") are
 * MACHINE_DRIVER_MOTOR; the manual has no Motor Reference section, so no lamp
 * row is a MACHINE_LAMP_MOTOR. sw_id_runtime is the Spike-2 rule (1-based row
 * among every class-1 master record; the 16 QR records take 1..16).
 *
 * Held out (real firmware records the populated topology cannot reach):
 *   switches: group 2 = 16 QR-reader status bits (node-4 wire, not physical).
 *   lamps: group 2 = QR scanner backlight; group 6 = 69 "SPEAKER n-R/G/B" legs
 *     (the backbox speaker strip that would land on node 7, which the manual
 *     does not list and the game probes without an answer, the King Kong /
 *     Rush / Star Wars shape); group 9 = 87 "TOPPER ..." / "GHOST RIDER
 *     STANDEE" legs of the optional topper (manual 3.1: Node 12,
 *     520-1057-00 / 520-7017-72). */
static const machine_switch_t venom_le_1_07_0_switches[] = {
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
    {"100", "1-SW-2", "Lockdown Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"113", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"103", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"104", "1-SW-12", "Tournament Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"111", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"106", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"108", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"107", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"109", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"110", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"112", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"114", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"47", "8-SW-0", "Down 3 Bank-Left", 8, 0, 46},
    {"48", "8-SW-1", "Down 3 Bank-Center", 8, 1, 47},
    {"49", "8-SW-2", "Down 3 Bank-Right", 8, 2, 48},
    {"42", "8-SW-3", "Right Lock 1 Opto", 8, 3, 49},
    {"43", "8-SW-4", "Right Lock 2 Opto", 8, 4, 50},
    {"44", "8-SW-5", "Right Lock 3 Opto", 8, 5, 51},
    {"28", "8-SW-8", "Left Target", 8, 8, 52},
    {"32", "8-SW-11", "Left Lock 1 Opto", 8, 11, 53},
    {"33", "8-SW-12", "Left Lock 2 Opto", 8, 12, 54},
    {"34", "8-SW-13", "Left Lock 3 Opto", 8, 13, 55},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 56},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 57},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 58},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 59},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 60},
    {"25", "8-SW-21", "Upper Shooter Lane", 8, 21, 61},
    {"39", "8-SW-22", "Right Target", 8, 22, 62},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 63, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 64, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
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
    {"72", "9-SW-0", "Carnage Ball Home", 9, 0, 76},
    {"73", "9-SW-1", "Carnage 50% Opto", 9, 1, 77},
    {"74", "9-SW-2", "Carnage 75% Opto", 9, 2, 78},
    {"75", "9-SW-3", "Carnage Away", 9, 3, 79},
    {"76", "9-SW-4", "Scoop Made Opto", 9, 4, 80},
    {"79", "9-SW-5", "VUK Opto", 9, 5, 81},
    {"80", "9-SW-6", "Loop Hole Entrance Opto", 9, 6, 82},
    {"81", "9-SW-7", "Subway Left Opto", 9, 7, 83},
    {"65", "9-SW-8", "180 Scoop Made", 9, 8, 84},
    {"66", "9-SW-9", "R Ramp Made Opto", 9, 9, 85},
    {"55", "9-SW-10", "Right Orbit", 9, 10, 86},
    {"63", "9-SW-11", "Left Mini Target", 9, 11, 87},
    {"64", "9-SW-12", "Right Mini Target", 9, 12, 88},
    {"60", "9-SW-14", "Left Loop Enter Opto", 9, 14, 89},
    {"90", "9-SW-15", "Right Loop Entrance", 9, 15, 90},
    {"62", "9-SW-16", "Bell Tower Target", 9, 16, 91},
    {"52", "9-SW-17", "Top Post Opto", 9, 17, 92},
    {"70", "9-SW-19", "Center Ramp Made", 9, 19, 93},
    {"84", "9-SW-21", "Scoop Motor 1", 9, 21, 94},
    {"85", "9-SW-22", "Scoop Motor 2", 9, 22, 95},
    {"87", "9-SW-23", "Scoop Motor 3", 9, 23, 96},
    {"59", "9-SW-24", "10 Pt Sw", 9, 24, 97},
    {"68", "9-SW-25", "Left Ramp Made", 9, 25, 98},
    {"51", "9-SW-27", "Left Orbit", 9, 27, 99},
    {"57", "9-SW-28", "Left Pop Bumper", 9, 28, 100},
    {"58", "9-SW-29", "Right Pop Bumper", 9, 29, 101},
    {"53", "9-SW-30", "Top Lane-Left", 9, 30, 102},
    {"54", "9-SW-31", "Top Lane-Right", 9, 31, 103},
    {"", "9-SW-61", "Virtual Up Post Coil CCW Reflex", 9, 61, 104},
    {"", "9-SW-62", "Virtual Up Post Coil CW Reflex", 9, 62, 105},
    {"", "9-SW-63", "Virtual VUK Coil Reflex", 9, 63, 106},
};

static const machine_driver_t venom_le_1_07_0_drivers[] = {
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
    {"8", "8-DR-6", "Left Lock", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7", "Down 3 Bank", 8, 7, MACHINE_DRIVER_COIL},
    {"10", "8-DR-8", "Right Lock", 8, 8, MACHINE_DRIVER_COIL},
    {"22", "9-DR-0", "Left Mech Motor", 9, 0, MACHINE_DRIVER_MOTOR},
    {"24", "9-DR-1", "Up Post", 9, 1, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2", "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3", "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"19", "9-DR-4", "VUK", 9, 4, MACHINE_DRIVER_COIL},
    {"23", "9-DR-5", "Right Up Ramp", 9, 5, MACHINE_DRIVER_COIL},
    {"21", "9-DR-6", "Loop Diverter", 9, 6, MACHINE_DRIVER_COIL},
    {"16", "9-DR-7", "Top Post", 9, 7, MACHINE_DRIVER_COIL},
    {"15", "9-DR-8", "Carnage", 9, 8, MACHINE_DRIVER_COIL},
};

static const machine_lamp_t venom_le_1_07_0_lamps[] = {
    {"", "0-LP-0", "Backbox Gi", 0, 0, MACHINE_LAMP_FEATURE},
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"245", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"5", "1-LP-4", "Lockdown Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"4", "1-LP-5", "Lockdown Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"6", "1-LP-7", "Lockdown Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"246", "8-LP-0", "Left GI-1", 8, 0, MACHINE_LAMP_GI},
    {"247", "8-LP-1", "Left GI-RED", 8, 1, MACHINE_LAMP_GI},
    {"248", "8-LP-2", "Left GI-2", 8, 2, MACHINE_LAMP_GI},
    {"255", "8-LP-3", "Lower Left Flash", 8, 3, MACHINE_LAMP_FLASHER},
    {"256", "8-LP-4", "Lower Right Flash", 8, 4, MACHINE_LAMP_FLASHER},
    {"15", "8-LP-5", "Shoot Again", 8, 5, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-8", "Left Outlane", 8, 8, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-9", "Left Return Lane", 8, 9, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-10", "Right Return Lane", 8, 10, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-11", "Right Outlane", 8, 11, MACHINE_LAMP_FEATURE},
    {"101", "8-LP-12", "4X", 8, 12, MACHINE_LAMP_FEATURE},
    {"100", "8-LP-13", "2X", 8, 13, MACHINE_LAMP_FEATURE},
    {"99", "8-LP-14", "1X", 8, 14, MACHINE_LAMP_FEATURE},
    {"105", "8-LP-15", "Right Target", 8, 15, MACHINE_LAMP_FEATURE},
    {"83", "8-LP-16", "Hybrid", 8, 16, MACHINE_LAMP_FEATURE},
    {"84", "8-LP-17", "Sleeper", 8, 17, MACHINE_LAMP_FEATURE},
    {"85", "8-LP-18", "Miles", 8, 18, MACHINE_LAMP_FEATURE},
    {"104", "8-LP-19", "Left Target", 8, 19, MACHINE_LAMP_FEATURE},
    {"108", "8-LP-20", "Left Orbit-R", 8, 20, MACHINE_LAMP_RGB_R},
    {"109", "8-LP-21", "Left Orbit-G", 8, 21, MACHINE_LAMP_RGB_G},
    {"110", "8-LP-22", "Left Orbit-B", 8, 22, MACHINE_LAMP_RGB_B},
    {"111", "8-LP-23", "Left Orbit Web", 8, 23, MACHINE_LAMP_FEATURE},
    {"94", "8-LP-24", "Grendel-R", 8, 24, MACHINE_LAMP_RGB_R},
    {"95", "8-LP-25", "Grendel-G", 8, 25, MACHINE_LAMP_RGB_G},
    {"96", "8-LP-26", "Grendel-B", 8, 26, MACHINE_LAMP_RGB_B},
    {"91", "8-LP-27", "Knull-R", 8, 27, MACHINE_LAMP_RGB_R},
    {"92", "8-LP-28", "Knull-G", 8, 28, MACHINE_LAMP_RGB_G},
    {"93", "8-LP-29", "Knull-B", 8, 29, MACHINE_LAMP_RGB_B},
    {"89", "8-LP-30", "Captain America", 8, 30, MACHINE_LAMP_FEATURE},
    {"90", "8-LP-31", "Wolverine", 8, 31, MACHINE_LAMP_FEATURE},
    {"88", "8-LP-32", "Hulk", 8, 32, MACHINE_LAMP_FEATURE},
    {"192", "8-LP-33", "Doppelganger Left Arrow", 8, 33, MACHINE_LAMP_FEATURE},
    {"193", "8-LP-34", "Doppelganger Center Arrow", 8, 34, MACHINE_LAMP_FEATURE},
    {"194", "8-LP-35", "Doppelganger Right Arrow", 8, 35, MACHINE_LAMP_FEATURE},
    {"195", "8-LP-36", "Doppel Progress Left", 8, 36, MACHINE_LAMP_FEATURE},
    {"196", "8-LP-37", "Doppel Progress Center", 8, 37, MACHINE_LAMP_FEATURE},
    {"197", "8-LP-38", "Doppel Progress Right", 8, 38, MACHINE_LAMP_FEATURE},
    {"198", "8-LP-39", "Rampage", 8, 39, MACHINE_LAMP_FEATURE},
    {"207", "8-LP-40", "Eddie Brock", 8, 40, MACHINE_LAMP_FEATURE},
    {"208", "8-LP-41", "Flash Thompson", 8, 41, MACHINE_LAMP_FLASHER},
    {"209", "8-LP-42", "Gwen Stacy", 8, 42, MACHINE_LAMP_FEATURE},
    {"210", "8-LP-43", "Peter Parker", 8, 43, MACHINE_LAMP_FEATURE},
    {"211", "8-LP-44", "Hulk", 8, 44, MACHINE_LAMP_FEATURE},
    {"212", "8-LP-45", "Captain America", 8, 45, MACHINE_LAMP_FEATURE},
    {"213", "8-LP-46", "Wolverine", 8, 46, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-48", "Riot-R", 8, 48, MACHINE_LAMP_RGB_R},
    {"19", "8-LP-49", "Riot-G", 8, 49, MACHINE_LAMP_RGB_G},
    {"20", "8-LP-50", "Riot-B", 8, 50, MACHINE_LAMP_RGB_B},
    {"22", "8-LP-51", "Riot 1-R", 8, 51, MACHINE_LAMP_RGB_R},
    {"23", "8-LP-52", "Riot 1-G", 8, 52, MACHINE_LAMP_RGB_G},
    {"24", "8-LP-53", "Riot 1-B", 8, 53, MACHINE_LAMP_RGB_B},
    {"26", "8-LP-54", "Riot 2-R", 8, 54, MACHINE_LAMP_RGB_R},
    {"27", "8-LP-55", "Riot 2-G", 8, 55, MACHINE_LAMP_RGB_G},
    {"28", "8-LP-56", "Riot 2-B", 8, 56, MACHINE_LAMP_RGB_B},
    {"30", "8-LP-57", "Riot 3-R", 8, 57, MACHINE_LAMP_RGB_R},
    {"31", "8-LP-58", "Riot 3-G", 8, 58, MACHINE_LAMP_RGB_G},
    {"32", "8-LP-59", "Riot 3-B", 8, 59, MACHINE_LAMP_RGB_B},
    {"34", "8-LP-60", "Agony-R", 8, 60, MACHINE_LAMP_RGB_R},
    {"35", "8-LP-61", "Agony-G", 8, 61, MACHINE_LAMP_RGB_G},
    {"36", "8-LP-62", "Agony-B", 8, 62, MACHINE_LAMP_RGB_B},
    {"38", "8-LP-63", "Agony 1-R", 8, 63, MACHINE_LAMP_RGB_R},
    {"39", "8-LP-64", "Agony 1-G", 8, 64, MACHINE_LAMP_RGB_G},
    {"40", "8-LP-65", "Agony 1-B", 8, 65, MACHINE_LAMP_RGB_B},
    {"42", "8-LP-66", "Agony 2-R", 8, 66, MACHINE_LAMP_RGB_R},
    {"43", "8-LP-67", "Agony 2-G", 8, 67, MACHINE_LAMP_RGB_G},
    {"44", "8-LP-68", "Agony 2-B", 8, 68, MACHINE_LAMP_RGB_B},
    {"46", "8-LP-69", "Agony 3-R", 8, 69, MACHINE_LAMP_RGB_R},
    {"47", "8-LP-70", "Agony 3-G", 8, 70, MACHINE_LAMP_RGB_G},
    {"48", "8-LP-71", "Agony 3-B", 8, 71, MACHINE_LAMP_RGB_B},
    {"62", "8-LP-72", "Phage 3-R", 8, 72, MACHINE_LAMP_RGB_R},
    {"63", "8-LP-73", "Phage 3-G", 8, 73, MACHINE_LAMP_RGB_G},
    {"64", "8-LP-74", "Phage 3-B", 8, 74, MACHINE_LAMP_RGB_B},
    {"58", "8-LP-75", "Phage 2-R", 8, 75, MACHINE_LAMP_RGB_R},
    {"59", "8-LP-76", "Phage 2-G", 8, 76, MACHINE_LAMP_RGB_G},
    {"60", "8-LP-77", "Phage 2-B", 8, 77, MACHINE_LAMP_RGB_B},
    {"54", "8-LP-78", "Phage 1-R", 8, 78, MACHINE_LAMP_RGB_R},
    {"55", "8-LP-79", "Phage 1-G", 8, 79, MACHINE_LAMP_RGB_G},
    {"56", "8-LP-80", "Phage 1-B", 8, 80, MACHINE_LAMP_RGB_B},
    {"50", "8-LP-81", "Phage-R", 8, 81, MACHINE_LAMP_RGB_R},
    {"51", "8-LP-82", "Phage-G", 8, 82, MACHINE_LAMP_RGB_G},
    {"52", "8-LP-83", "Phage-B", 8, 83, MACHINE_LAMP_RGB_B},
    {"66", "8-LP-84", "Lasher-R", 8, 84, MACHINE_LAMP_RGB_R},
    {"67", "8-LP-85", "Lasher-G", 8, 85, MACHINE_LAMP_RGB_G},
    {"68", "8-LP-86", "Lasher-B", 8, 86, MACHINE_LAMP_RGB_B},
    {"70", "8-LP-87", "Lasher 1-R", 8, 87, MACHINE_LAMP_RGB_R},
    {"71", "8-LP-88", "Lasher 1-G", 8, 88, MACHINE_LAMP_RGB_G},
    {"72", "8-LP-89", "Lasher 1-B", 8, 89, MACHINE_LAMP_RGB_B},
    {"74", "8-LP-90", "Lasher 2-R", 8, 90, MACHINE_LAMP_RGB_R},
    {"75", "8-LP-91", "Lasher 2-G", 8, 91, MACHINE_LAMP_RGB_G},
    {"76", "8-LP-92", "Lasher 2-B", 8, 92, MACHINE_LAMP_RGB_B},
    {"78", "8-LP-93", "Lasher 3-R", 8, 93, MACHINE_LAMP_RGB_R},
    {"79", "8-LP-94", "Lasher 3-G", 8, 94, MACHINE_LAMP_RGB_G},
    {"80", "8-LP-95", "Lasher 3-B", 8, 95, MACHINE_LAMP_RGB_B},
    {"249", "9-LP-0", "Right GI-1", 9, 0, MACHINE_LAMP_GI},
    {"250", "9-LP-1", "Right GI-RED", 9, 1, MACHINE_LAMP_GI},
    {"251", "9-LP-2", "Right GI-2/Backpanel", 9, 2, MACHINE_LAMP_GI},
    {"258", "9-LP-3", "Left Pop Flash", 9, 3, MACHINE_LAMP_FLASHER},
    {"259", "9-LP-4", "Right Pop Flash", 9, 4, MACHINE_LAMP_FLASHER},
    {"260", "9-LP-5", "Up Left Flash", 9, 5, MACHINE_LAMP_FLASHER},
    {"261", "9-LP-6", "Up Right Flash", 9, 6, MACHINE_LAMP_FLASHER},
    {"128", "9-LP-8", "Blood Lust", 9, 8, MACHINE_LAMP_FEATURE},
    {"129", "9-LP-9", "Carnage Inf", 9, 9, MACHINE_LAMP_FEATURE},
    {"139", "9-LP-10", "Start-R", 9, 10, MACHINE_LAMP_RGB_R},
    {"140", "9-LP-11", "Start-G", 9, 11, MACHINE_LAMP_RGB_G},
    {"141", "9-LP-12", "Start-B", 9, 12, MACHINE_LAMP_RGB_B},
    {"136", "9-LP-13", "Center Ramp Lock-R", 9, 13, MACHINE_LAMP_RGB_R},
    {"137", "9-LP-14", "Center Ramp Lock-G", 9, 14, MACHINE_LAMP_RGB_G},
    {"138", "9-LP-15", "Center Ramp Lock-B", 9, 15, MACHINE_LAMP_RGB_B},
    {"127", "9-LP-16", "Hurry Up", 9, 16, MACHINE_LAMP_FEATURE},
    {"135", "9-LP-17", "Center Ramp Web", 9, 17, MACHINE_LAMP_FEATURE},
    {"132", "9-LP-18", "Center Ramp-R", 9, 18, MACHINE_LAMP_RGB_R},
    {"133", "9-LP-19", "Center Ramp-G", 9, 19, MACHINE_LAMP_RGB_G},
    {"134", "9-LP-20", "Center Ramp-B", 9, 20, MACHINE_LAMP_RGB_B},
    {"163", "9-LP-21", "Scoop-R", 9, 21, MACHINE_LAMP_RGB_R},
    {"164", "9-LP-22", "Scoop-G", 9, 22, MACHINE_LAMP_RGB_G},
    {"165", "9-LP-23", "Scoop-B", 9, 23, MACHINE_LAMP_RGB_B},
    {"166", "9-LP-24", "Scoop Web", 9, 24, MACHINE_LAMP_FEATURE},
    {"201", "9-LP-25", "Top Lane Left", 9, 25, MACHINE_LAMP_FEATURE},
    {"202", "9-LP-26", "Top Lane Right", 9, 26, MACHINE_LAMP_FEATURE},
    {"203", "9-LP-27", "Ravencroft 1", 9, 27, MACHINE_LAMP_FEATURE},
    {"204", "9-LP-28", "Ravencroft 2", 9, 28, MACHINE_LAMP_FEATURE},
    {"124", "9-LP-29", "Carnage 1-R", 9, 29, MACHINE_LAMP_RGB_R},
    {"125", "9-LP-30", "Carnage 1-G", 9, 30, MACHINE_LAMP_RGB_G},
    {"126", "9-LP-31", "Carnage 1-B", 9, 31, MACHINE_LAMP_RGB_B},
    {"216", "9-LP-32", "Left BB Lock 1", 9, 32, MACHINE_LAMP_FEATURE},
    {"217", "9-LP-33", "Left BB Lock 2", 9, 33, MACHINE_LAMP_FEATURE},
    {"218", "9-LP-34", "Left BB Lock 3", 9, 34, MACHINE_LAMP_FEATURE},
    {"221", "9-LP-35", "Right BB Lock 1", 9, 35, MACHINE_LAMP_FEATURE},
    {"222", "9-LP-36", "Right BB Lock 2", 9, 36, MACHINE_LAMP_FEATURE},
    {"223", "9-LP-37", "Right BB Lock 3", 9, 37, MACHINE_LAMP_FEATURE},
    {"262", "9-LP-38", "Ravencroft Flash-WHT", 9, 38, MACHINE_LAMP_FLASHER},
    {"263", "9-LP-39", "Ravencroft Flash-RED", 9, 39, MACHINE_LAMP_FLASHER},
    {"114", "9-LP-40", "Left Ramp-R", 9, 40, MACHINE_LAMP_RGB_R},
    {"115", "9-LP-41", "Left Ramp-G", 9, 41, MACHINE_LAMP_RGB_G},
    {"116", "9-LP-42", "Left Ramp-B", 9, 42, MACHINE_LAMP_RGB_B},
    {"117", "9-LP-43", "Left Ramp Web", 9, 43, MACHINE_LAMP_FEATURE},
    {"118", "9-LP-44", "Left Ramp Lock-R", 9, 44, MACHINE_LAMP_RGB_R},
    {"119", "9-LP-45", "Left Ramp Lock-G", 9, 45, MACHINE_LAMP_RGB_G},
    {"120", "9-LP-46", "Left Ramp Lock-B", 9, 46, MACHINE_LAMP_RGB_B},
    {"121", "9-LP-47", "Change Host", 9, 47, MACHINE_LAMP_FEATURE},
    {"186", "9-LP-48", "Right Orbit Web", 9, 48, MACHINE_LAMP_FEATURE},
    {"159", "9-LP-49", "Mini Target Left", 9, 49, MACHINE_LAMP_FEATURE},
    {"160", "9-LP-50", "Mini Target Right", 9, 50, MACHINE_LAMP_FEATURE},
    {"147", "9-LP-51", "Bell Tower INF", 9, 51, MACHINE_LAMP_FEATURE},
    {"153", "9-LP-52", "Left Loop Web", 9, 52, MACHINE_LAMP_FEATURE},
    {"170", "9-LP-53", "Super Jackpot", 9, 53, MACHINE_LAMP_FEATURE},
    {"171", "9-LP-54", "Extra Ball", 9, 54, MACHINE_LAMP_FEATURE},
    {"177", "9-LP-55", "Right Loop Web", 9, 55, MACHINE_LAMP_FEATURE},
    {"174", "9-LP-56", "Right Loop-R", 9, 56, MACHINE_LAMP_RGB_R},
    {"175", "9-LP-57", "Right Loop-G", 9, 57, MACHINE_LAMP_RGB_G},
    {"176", "9-LP-58", "Right Loop-B", 9, 58, MACHINE_LAMP_RGB_B},
    {"183", "9-LP-59", "Right Orbit-R", 9, 59, MACHINE_LAMP_RGB_R},
    {"184", "9-LP-60", "Right Orbit-G", 9, 60, MACHINE_LAMP_RGB_G},
    {"185", "9-LP-61", "Right Orbit-B", 9, 61, MACHINE_LAMP_RGB_B},
    {"187", "9-LP-62", "Right Orbit Lock-R", 9, 62, MACHINE_LAMP_RGB_R},
    {"188", "9-LP-63", "Right Orbit Lock-G", 9, 63, MACHINE_LAMP_RGB_G},
    {"189", "9-LP-64", "Right Orbit Lock-B", 9, 64, MACHINE_LAMP_RGB_B},
    {"178", "9-LP-65", "Right Loop Lock-R", 9, 65, MACHINE_LAMP_RGB_R},
    {"179", "9-LP-66", "Right Loop Lock-G", 9, 66, MACHINE_LAMP_RGB_G},
    {"180", "9-LP-67", "Right Loop Lock-B", 9, 67, MACHINE_LAMP_RGB_B},
    {"167", "9-LP-68", "Scoop Lock-R", 9, 68, MACHINE_LAMP_RGB_R},
    {"168", "9-LP-69", "Scoop Lock-G", 9, 69, MACHINE_LAMP_RGB_G},
    {"169", "9-LP-70", "Scoop Lock-B", 9, 70, MACHINE_LAMP_RGB_B},
    {"154", "9-LP-71", "Left Loop Lock-R", 9, 71, MACHINE_LAMP_RGB_R},
    {"155", "9-LP-72", "Left Loop Lock-G", 9, 72, MACHINE_LAMP_RGB_G},
    {"156", "9-LP-73", "Left Loop Lock-B", 9, 73, MACHINE_LAMP_RGB_B},
    {"150", "9-LP-74", "Left Loop-R", 9, 74, MACHINE_LAMP_RGB_R},
    {"151", "9-LP-75", "Left Loop-G", 9, 75, MACHINE_LAMP_RGB_G},
    {"152", "9-LP-76", "Left Loop-B", 9, 76, MACHINE_LAMP_RGB_B},
    {"144", "9-LP-77", "Bell Tower-R", 9, 77, MACHINE_LAMP_RGB_R},
    {"145", "9-LP-78", "Bell Tower-G", 9, 78, MACHINE_LAMP_RGB_G},
    {"146", "9-LP-79", "Bell Tower-B", 9, 79, MACHINE_LAMP_RGB_B},
    {"227", "9-LP-80", "Special Attack", 9, 80, MACHINE_LAMP_FEATURE},
    {"226", "9-LP-81", "Host Hurry Up", 9, 81, MACHINE_LAMP_FEATURE},
    {"228", "9-LP-82", "Mystery", 9, 82, MACHINE_LAMP_FEATURE},
    {"229", "9-LP-83", "Scream", 9, 83, MACHINE_LAMP_FEATURE},
    {"230", "9-LP-84", "Klyntar Multiball", 9, 84, MACHINE_LAMP_FEATURE},
    {"231", "9-LP-85", "Toxin - Carnage", 9, 85, MACHINE_LAMP_FEATURE},
    {"232", "9-LP-86", "Toxin - Doppelganger", 9, 86, MACHINE_LAMP_FEATURE},
    {"233", "9-LP-87", "Toxin - Mayhem", 9, 87, MACHINE_LAMP_FEATURE},
};

/* Rest states beyond the generic name rule. The coin door interlock (C24) must
 * read closed or the game shows "* 48V DISABLED *"; the row carries the
 * manual's name "Coin Door Interlock", which the "Power Interlock" name rule
 * does not match (the firmware says COIN DOOR INTERLOCK). The six trough
 * switches rest closed by the name rule; the six lock optos (32..34, 42..44)
 * rest open. */
static const char *const venom_le_1_07_0_rest_closed_switch_ids[] = {"C24", NULL};

/* The Transform Mech (manual 5.58-5.61) is a DC motor on 9-DR-0,
 * with cam switches 84/85/87 (runtime 94/95/96). Venom LE 1.07.0
 * game_base + 0x1768f4 starts the drive and +0x176718 configures its stop
 * reference. The captured 20000-tick kick is nominally 15.625 s, but the
 * configured raw switch edge stops it earlier on the node. Firmware probes
 * and runtime validation: docs/platforms/spike2/hardware/node-driver-stop.md.
 * Geometry is approximate: leave_ms, travel_ms and the one-way ring have
 * not been measured on a physical machine. Do not infer a detent from drive
 * expiry or force another switch closed when the motor stops. */
static const machine_motor_position_feedback_t venom_le_1_07_0_motor_positions[] = {
    {9, 0, 9, 3, {21, 22, 23, 0}, 0, 1, 150, 500},
};

/* frame_timer: the guest's own timer_create request, captured live via
 * KIKI_ARM32_TIMER_TRACE (ground truth; not statically derivable). The ARM32
 * timer emulation refuses any SIGEV_THREAD whose callback/argument do not match. */
static const machine_frame_timer_profile_t venom_le_1_07_0_frame_timer = {
    .callback_va = 0x439f84ULL,
    .callback_argument_va = 0x78ad08ULL,
    .verified = 1,
};

/* _ZTVN6Radium4TextE: this ELF keeps the vtable in .dynsym at 0x68c5f0
 * (typeinfo 0x68c5e0), address point 0x68c5f0 + 8 = 0x68c5f8, the render
 * entry at slot 39 -> 0x51a070 (the same slot as Star Wars LE 1.31.0 and
 * Guardians LE 1.15.0; the 32-byte render prologue is byte-identical to
 * Godzilla's 0x563810 and the signature search finds 0x51a070 uniquely in
 * this ELF, 0x4a29d8 uniquely in Star Wars', 0x563810 uniquely in
 * Godzilla's; the relocated slot was read back through Binary Ninja). The
 * render entry tests the enabled byte at +0xb2 (ldrb r3,[r0,#0xb2] is the
 * signature's second word); the Text constructor (0x51987c, twin of Star
 * Wars 0x4a21e4) stores the enabled byte at +0xb2 and seeds the std::string
 * at +0xc0; the Character base constructor (0x4f1da8, twin of Star Wars
 * 0x47a70c) seeds the name string at +0x10. */
static const machine_radium_text_profile_t venom_le_1_07_0_radium_text = {
    .render_va = 0x51a070ULL,
    .vtable_address_point_va = 0x68c5f8ULL,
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
 * derivation reproduces Godzilla's committed 0x7dfde8 / 0x7e233c / 0x84d6e4
 * and Star Wars' 0x6c3c90 / 0x711c98 / 0x729c20): the node-record lookup
 * (0x444558, twin of Star Wars 0x361f50; BN decompile of this ELF) indexes
 * 0x7b4340 + slot * 0xe0 for 32 slots and skips records whose active word at
 * +0xc is zero; the loaded-firmware list head is 0x7c1630 (0x4e7c68, twin of
 * 0x459ca0, walks key1/key2 at +0/+4, next at +0x3c); the per-node send
 * counters are the 0x80-byte array at 0x7d8dac (the literal at +0x900 of
 * 0x55d1f8, twin of Godzilla 0x5a6890 / Star Wars 0x4e5af8). */

/* populated_slots: probed node set (KIKI_LOG_NODEBUS census) intersected
 * with the Spike-2 baseline {0,1,4,8,9,10}, then verified by a re-run where
 * the nodes commission (no reflash/locating loop). The LE/Premium service
 * manual (780-50U2-00, section 3.1) lists exactly these boards: the SPIKE 2
 * CPU Node 0, the Cabinet Node 1, the QR Reader Node 4, and the two
 * playfield "Core - Driver Node" boards 520-1057-00 / 520-7017-72 at node 8
 * (DIP OFF-OFF-OFF-OFF, lower playfield) and node 9 (DIP OFF-OFF-ON-OFF), plus
 * the optional topper node 12 (DIP ON-OFF-OFF-OFF). The Gadget run of
 * 2026-09-07 12:51 shows the game probing slots 7, 12 and 14 a thousand times
 * each and being answered absent_node: 12 is the topper this machine does not
 * have, 7 would be the backbox speaker LED strip (lamp group 6) and 14 has no
 * manual entry; all three stay held out pending a manual entry or a per-slot
 * version record. Nodes 1, 4, 8 and 9 receive the game's 0x11 polls and 0x70
 * output frames in that run. */
static const machine_nodebus_slot_t venom_le_1_07_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* factory_blocks intentionally absent: this machine has no SPI servo or
 * stepper node (the manual's node list is two Core Driver Nodes and the
 * cabinet, CPU and QR nodes), its motors are the cabinet shaker (1-DR-0) and
 * the 180-degree scoop motor on a plain driver line (9-DR-0), the Carnage
 * ratchet is a coil (9-DR-8) with home / away micro switches, and the manual
 * lists no servo and no 0xf2-calibrated board anywhere on this machine. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t venom_le_1_07_0_nodebus = {
    .node_record_base_va = 0x7b4340ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0cULL,
    .node_send_counter_va = 0x7d8dacULL,
    .node_status_ok_patch_va = 0x4238a4ULL,
    .firmware_list_head_va = 0x7c1630ULL,
    .lpc_chip_vtable_va = 0x6369ccULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = venom_le_1_07_0_nodebus_slots,
    .populated_slot_count = sizeof(venom_le_1_07_0_nodebus_slots) /
                            sizeof(venom_le_1_07_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-key DRM bypass. query twin of Godzilla 0x2d7ab8 = 0x4611e0;
 * these are its BL callers with the live instruction word (bl_expected makes the
 * applier fail closed on any mismatch). Each is patched -> mov r0,#1. */
static const machine_bl_patch_t venom_le_1_07_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x1f208cULL, 0xeb09bc53u},
    {"factory_key_site_2", 0x22aff4ULL, 0xeb08d879u},
    {"factory_key_site_3", 0x39b42cULL, 0xeb03176bu},
    {"factory_key_site_4", 0x4095f0ULL, 0xeb015efau},
    {"factory_key_site_5", 0x49c440ULL, 0xebff1366u},
};

/* SD game-validation bypass. The error-latch accessor was pinned by boot-gate
 * chunkfind + its `ldr r0,[r0,#imm]; bx lr` shape, with 2-3 independent callers
 * agreeing; repair-seq sits at latch+0x9f4 (a push entry) and the game-start
 * setter at latch+0x10c0 (a `mov r3,#1`), matching the Godzilla/Beatles offsets.
 * expected words are read live from this binary; the applier fail-closes. */
static const machine_word_patch_t venom_le_1_07_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x48cad8ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x48d4ccULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x48d4d0ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x48db98ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Radium's shared NetInterlockSwitchOverlay can snapshot registration state
 * before conagent exists. Normal local-IC policy pins registration and
 * availability for the session, so suppress its arg-0 (not-registered) and
 * arg-1 (offline) notification arms; the explicit IC-offline runtime mode
 * skips these targeted patches. The overlay is the unique full-body twin of
 * Godzilla LE 1.15.0 game_base + 0x363a44 (twincheck -> 0x4057d4, 42 insns;
 * the same search lands on Star Wars' committed 0x3901ec); both words sit at
 * func+0x60 / +0x6c and were read live from this ELF. */
static const machine_word_patch_t venom_le_1_07_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x405834ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x405840ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t venom_le_1_07_0_patch_profile = {
    .factory_config_bl_sites = venom_le_1_07_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(venom_le_1_07_0_factory_config_bl_sites) /
                                    sizeof(venom_le_1_07_0_factory_config_bl_sites[0]),
    .runtime_word_patches = venom_le_1_07_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(venom_le_1_07_0_runtime_word_patches) /
                                sizeof(venom_le_1_07_0_runtime_word_patches[0]),
    .local_ic_word_patches = venom_le_1_07_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(venom_le_1_07_0_local_ic_word_patches) /
                                 sizeof(venom_le_1_07_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* The topper LCD (see the display note at the top of this file): the
 * DisplayRenderer factory (0x43c428) programs /dev/fb2 from the mode entry at
 * 0x638d04 = 800x480 @ 16 bpp and hands the renderer the secondary window
 * descriptor, so Radium swaps a second glWindow on fbdev index 2 every frame
 * whether or not the topper is fitted. Verified live: the runtime publishes
 * its frames as display 1 (the boot version page, then the attract symbiote
 * animation). The panel sits portrait in the topper's beaker, so a host
 * rotates the frame 90 degrees to show it upright. */
static const machine_secondary_display_t venom_le_1_07_0_secondary_display = {
    .fb_index = 2,
    .width = 800,
    .height = 480,
    .label = "Topper LCD",
};

/* Guided-setup completion marker. The writer is a full-body twin of Godzilla's
 * (0x3ffcb4), so its slave 0x50 / offset 0x140 / {state,2,cksum16} shape carries
 * over verbatim. Repairs an existing incomplete marker only; a no-op on a virgin
 * 0xff EEPROM, so it never skips a genuinely-needed Guided Setup. */
static const machine_eeprom_marker_repair_t venom_le_1_07_0_eeprom_marker_repairs[] = {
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
static const machine_event_queue_profile_t venom_le_1_07_0_event_queue = {
    .queue_state_va = 0x7403f8ULL,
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
static const machine_startup_profile_t venom_le_1_07_0_startup = {
    .game_sha256 = "5c61019f7628793bf5334eb046e03f3686159f7af04d7affa01508718682eeaa",
    .initialization_entry_va = 0x22b3b8ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x425434ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x28905cULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x289294ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x2a5570ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x793c84ULL,
    .node_state_va = 0x793d68ULL,
    .boot_complete_va = 0x7423c0ULL,
    .factory_bitmap_pointer_va = 0x7b60fcULL,
    .bitmap_size = 5,
    .verified = 1,
};

const machine_profile_t venom_le_1_07_0_profile = {
    .profile_id = "VENOM_LE/1.07.0",
    .startup = &venom_le_1_07_0_startup,
    .event_queue = &venom_le_1_07_0_event_queue,
    .game_id = "VENOM_LE",
    .game_version = "1.07.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "Venom LE",
    .game_dir_name = "venom_le",
    /* "U3" is what this image broadcasts with a blank EEPROM
     * (machine_configuration_number=000000-U3-..., Gadget run 2026-09-07
     * 12:51). The manual's cover reads LE = 500-55U2-01 and Premium =
     * 500-55U3-01, so the shared LE/Premium code image defaults to the
     * Premium code until a factory block says otherwise (the Star Wars LE
     * J6/J7 and Guardians L6/L7 shape); the IC service must answer with the
     * code the game itself sends. */
    .stern_model_code = "U3",
    .stern_game_number = "500-55U3-01",
    .machine_configuration_code = "U3",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = venom_le_1_07_0_switches,
    .switch_count = sizeof(venom_le_1_07_0_switches) /
                    sizeof(venom_le_1_07_0_switches[0]),
    .rest_closed_switch_ids = venom_le_1_07_0_rest_closed_switch_ids,
    .drivers = venom_le_1_07_0_drivers,
    .driver_count = sizeof(venom_le_1_07_0_drivers) /
                    sizeof(venom_le_1_07_0_drivers[0]),
    .motor_position_feedback = venom_le_1_07_0_motor_positions,
    .motor_position_feedback_count = sizeof(venom_le_1_07_0_motor_positions) /
                                     sizeof(venom_le_1_07_0_motor_positions[0]),
    .lamps = venom_le_1_07_0_lamps,
    .lamp_count = sizeof(venom_le_1_07_0_lamps) /
                  sizeof(venom_le_1_07_0_lamps[0]),
    .switch_anchors = &venom_le_1_07_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &venom_le_1_07_0_frame_timer,
    .radium_text = &venom_le_1_07_0_radium_text,
    .nodebus = &venom_le_1_07_0_nodebus,
    .patches = &venom_le_1_07_0_patch_profile,
    .eeprom_marker_repairs = venom_le_1_07_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(venom_le_1_07_0_eeprom_marker_repairs) /
                                  sizeof(venom_le_1_07_0_eeprom_marker_repairs[0]),
    .secondary_display = &venom_le_1_07_0_secondary_display,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
