/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

#include "games/spike2/AVENGERS_INFINITY_LE/1.10.0/machine_profile.h"

/* Avengers Infinity Quest LE 1.10.0 — Spike-2 bring-up.
 *
 * Platform evidence (from the extracted root, not assumed): the game ELF is
 * ELF32 ARM EABI5 EXEC, dynamically linked against /lib/ld-linux.so.3, ARMv7-A
 * hard-float (flags 0x5000402, VFPv3/NEONv1), first LOAD at VA 0x8000; the root
 * carries /usr/local/spike/netbridge-0_5_0.hex and SPIKE v2.7.0, and the game
 * links libEGL/libGLESv2. That is the Spike-2 shape throughout — Spike 1 is a
 * static ARMv5TE soft-float EXEC.
 *
 * Derived so far: switch anchors and the switch-event observer, the SIGEV_THREAD
 * frame timer, the factory-key and Game-SD patch set, the node bus, Radium
 * semantic display text, and the full inventory including live-harvested runtime
 * switch ids. Still deliberately absent and fail-closed: the start/ball
 * diagnostics (a conditional the playbook says not to invest in until a Start
 * press actually fails).
 * Fail-closed is safe — a consumer zero-checks and skips an underived
 * anchor — while a VA carried over from another game would SIGSEGV or, worse,
 * land on a mapped function and silently run the wrong code. Registering this
 * profile binds the resolver to the correct ARMHF image.
 *
 * Identity provenance: netbridge 0.5.0 (/usr/local/spike/netbridge-0_5_0.hex),
 * node firmware 1.33.0 (every node .hex in the game dir is -1_33_0), and the
 * Stern codes from the factory manual's own number, 500-55R2-01, which fixes
 * the SKU and hence the model code R2. machine_configuration_code carries the
 * same value because on Stern Spike the registered config code IS the model
 * code.
 *
 * The playbook prefers the game's own machine_configuration_number broadcast
 * over any other source, but this title does not appear to produce one: no
 * --debug run here logged an Insider-Connected request, launched conagent, or
 * wrote anything to ic_server.log, and the manual lists no node-4 QR reader --
 * consistent with a 2020 title predating Insider Connected. Absence across a
 * handful of attract-only runs is not proof, so if a longer or in-game run ever
 * does emit one, that value wins over the manual. */

/* Inventory: switches / drivers / lamps.
 *
 * Machine-generated from this binary's own firmware master table (0x700de0,
 * 315 records) joined to the per-class test-menu object arrays (switch
 * 0x6ffcac stride 0x28, driver 0x6fe6d0 stride 0x38, lamp 0x6feb38 stride
 * 0x18) by tools/profilegen/build_inventory.py. The manual_id values are the
 * firmware's own stored operator callouts, not derived from row order.
 *
 * BOARD->NODE RECONCILED against the factory manual 500-55R2-01 sections 3.2
 * Driver / 3.3 Switch / 3.4 Light Reference, whose Address column is itself
 * node-qualified. Every id the two sources share agrees on both node and bit:
 * 20/20 drivers, 64 switches, 143 lamps, zero disagreements. This title needs
 * NO board->node shift, unlike D&D and King Kong. Calibration cross-check: the
 * same tool reproduces Godzilla LE 1.14.0's committed node distribution exactly
 * (17/23/93/103/4/103 across nodes 0/1/8/9/10/11).
 *
 * sw_id_runtime, the guest's own enumeration index, is the one inventory field
 * absent from the binary, and 91 of the 94 rows carry it:
 *  - The 29 CABINET rows (channels 0/1) take the Spike-2 platform constant --
 *    identical across all five committed Spike-2 titles (Godzilla, D&D,
 *    Deadpool, Jaws, King Kong) with zero disagreements on any of the 29
 *    addresses -- so it is carried rather than guessed.
 *  - The 62 PLAYFIELD rows were harvested live by src/tools/kiki_switch_ids
 *    over three agreeing passes: each switch is tapped by manual_id and the id
 *    is read from the runtime_switch_id the guest itself reports through the
 *    switch-event anchors below. Multiple passes are required because the guest
 *    is live while tapped -- ball searches fire coils that close real switches,
 *    and a single pass credited one such event to the wrong switch.
 *  - Three rows remain 0 and are expected to. 8-SW-50 "Angle Sensor Weak" and
 *    8-SW-51 "Angle Sensor Threshold" are the magnetic angle sensor's derived
 *    status bits: the guest enqueued no switch event for either across three
 *    passes, so it does not appear to route them through the switch pipeline at
 *    all. 9-SW-32 is the virtual switch below, which has no callout to tap by.
 *    A zero id keeps a row out of the control app but changes nothing else.
 *  - The 18 lamps the tool places on node 10 (ids 220/221/227-234/242-249: Dr
 *    Strange Hands, Back LED 1-8, GI strips, Infinity Stone 1-6) are the
 *    OPTIONAL TOPPER's, and their node is the one value here that two sources
 *    disagree about. The firmware's own device-test data settles what they are:
 *    extract_device_layout groups all 18 onto assets/nuk/images/Test/
 *    avengers_topper.png with real marker coordinates, so they are placed
 *    topper devices, not the unplaced RGB strip case that topper_lamp_slot
 *    exists for (which is why topper_lamp_slot stays 0). What it does not
 *    settle is the node: the manual mentions none of these lamps anywhere --
 *    its Light Reference stops at id 215 -- and section 3.1 lists the topper as
 *    node 12 (520-6976-72, DIP ON-OFF-OFF-OFF, optional), with no node 10 at
 *    all. The tool's board->node map is right for every other device in this
 *    game (it agreed with the manual on all 20 drivers, 93 switches and 164
 *    lamps), which argues for 10; the manual's own board table argues for 12.
 *    Left at the tool's 10 rather than guessed either way. machine_lamp_lookup
 *    matches slot == the node the firmware actually writes, so led_decode
 *    "parsed slot=" on a machine that HAS the topper fitted is what decides it;
 *    on a machine without one, neither value renders anything. */
static const machine_switch_t avengers_infinity_le_1_10_0_switches[] = {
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
    {"13", "8-SW-27", "Up L. Flipper Button", 8, 27, 61},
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
    {"98", "8-SW-50", "Angle Sensor Weak", 8, 50, 0},
    {"99", "8-SW-51", "Angle Sensor Threshold", 8, 51, 0},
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
    /* No operator callout: build_inventory gave this row the SAME manual_id 42
     * as the physical 9-SW-16 Back Ramp Exit Opto, which manual 500-55R2-01
     * section 3.3 assigns to that opto. A duplicate manual_id is not cosmetic --
     * lookup by manual id is first-wins, so the collision made set_switch_id
     * ("42") always reach 9-SW-16, hid this row from the Qt switch grid (which
     * keys cells by manual_id), and would have mis-resolved any rest-state or
     * `manual:` harness reference. It is a game-internal virtual switch the
     * manual does not list at all, so it correctly has no callout. */
    {"", "9-SW-32", "Tower Magnet Fired Virtual", 9, 32, 0},
};

static const machine_driver_t avengers_infinity_le_1_10_0_drivers[] = {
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

static const machine_lamp_t avengers_infinity_le_1_10_0_lamps[] = {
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
    {"220", "10-LP-0",  "Dr Strange Hands-Left", 10, 0, MACHINE_LAMP_FEATURE},
    {"221", "10-LP-1",  "Dr Strange Hands-Right", 10, 1, MACHINE_LAMP_FEATURE},
    {"227", "10-LP-7",  "Back LED 1", 10, 7, MACHINE_LAMP_FEATURE},
    {"228", "10-LP-8",  "Back LED 2", 10, 8, MACHINE_LAMP_FEATURE},
    {"229", "10-LP-9",  "Back LED 3", 10, 9, MACHINE_LAMP_FEATURE},
    {"230", "10-LP-10",  "Back LED 4", 10, 10, MACHINE_LAMP_FEATURE},
    {"231", "10-LP-11",  "Back LED 5", 10, 11, MACHINE_LAMP_FEATURE},
    {"232", "10-LP-12",  "Back LED 6", 10, 12, MACHINE_LAMP_FEATURE},
    {"233", "10-LP-13",  "Back LED 7", 10, 13, MACHINE_LAMP_FEATURE},
    {"234", "10-LP-14",  "Back LED 8", 10, 14, MACHINE_LAMP_FEATURE},
    {"242", "10-LP-23",  "Left GI Strip", 10, 23, MACHINE_LAMP_GI},
    {"243", "10-LP-24",  "Right GI Strip", 10, 24, MACHINE_LAMP_GI},
    {"244", "10-LP-25",  "Infinity Stone 1", 10, 25, MACHINE_LAMP_FEATURE},
    {"245", "10-LP-26",  "Infinity Stone 2", 10, 26, MACHINE_LAMP_FEATURE},
    {"246", "10-LP-27",  "Infinity Stone 3", 10, 27, MACHINE_LAMP_FEATURE},
    {"247", "10-LP-28",  "Infinity Stone 4", 10, 28, MACHINE_LAMP_FEATURE},
    {"248", "10-LP-29",  "Infinity Stone 5", 10, 29, MACHINE_LAMP_FEATURE},
    {"249", "10-LP-30",  "Infinity Stone 6", 10, 30, MACHINE_LAMP_FEATURE},
};

/* Switch-subsystem anchors, read from Avengers' own disassembly. The two SDK
 * functions were located as full-body twins of Godzilla LE 1.14.0 (the Spike-2
 * RE reference) with tools/portgen/twincheck.py: 14/14 insns for
 * read_switch_state (Godzilla 0x4a403c) and 103/103 for translate_switch
 * (Godzilla 0x4a4bd8), each the UNIQUE match in this binary. The
 * read->translate gap is 0xb9c here, the same constant Godzilla, D&D and
 * Deadpool hold. Sibling ordering read < translate is preserved.
 *
 * Data anchors from this binary's own instructions, not carried over:
 *   read_switch_state: `movw/movt r3,0x753e50; ldr r3,[r3]; cmp r0,r3`
 *                      -> DIRECT u32 count cell on Spike 2;
 *                      `movwcc/movtcc r3,0x756084; ldrcc r3,[r3];
 *                       addcc r0,r3,r0,lsl #5; ldrbcc r0,[r0,#24]`
 *                      -> array pointer cell, entry stride 0x20, state byte +0x18.
 *   translate_switch:  r8 = the same 0x756084 cell; r9 = r8 + 16;
 *                      r3 = (chan + chan<<2) << 5 (= chan * 0xa0);
 *                      r5 = r9 + r3 + 20 -> per-channel idle base = cell + 0x24
 *                      = 0x7560a8, channel stride 0xa0. The same computation in
 *                      Godzilla yields its committed 0x82cf44/0x82cf68 pair, and
 *                      D&D, Deadpool and King Kong all hold the same +0x24
 *                      relation.
 * All three data VAs fall inside this ELF's RW LOAD window (0x69d440-0x7bfe5c).
 *
 * switch_ok_gate_va stays 0: the Spike-2 ok-gate twin returns a fault code
 * rather than a boolean success value, so it stays off the diagnostic readback.
 *
 * PENDING RUNTIME PROOF: a --debug boot plus `dump_switches` must report
 * "enumerated N valid entries (0 logical/raw mismatches)" before these anchors
 * are considered confirmed. Entries will read id=? "(unknown)" until the
 * inventory increment lands; the array read is what is proven here. */
static const machine_switch_anchors_t avengers_infinity_le_1_10_0_switch_anchors = {
    .switch_array_ptr_va  = 0x756084ULL,
    .switch_count_ptr_va  = 0x753e50ULL,
    .channel_idle_base_va = 0x7560a8ULL,
    .channel_idle_stride  = 0xa0ULL,
    .read_switch_state_va = 0x39fa14ULL,
    .translate_switch_va  = 0x3a05b0ULL,
    .switch_ok_gate_va    = 0,
    /* Diagnostic-only switch pipeline anchors. These are what expose the guest's
     * own runtime_switch_id through kiki_runtime_get_switch_event_diagnostics,
     * which is the only way to harvest sw_id_runtime for the playfield switches
     * (the public switch diagnostics carry manual_id/channel/bit but no id).
     * Each is an in-function offset carried from Godzilla LE 1.14.0 through a
     * confirmed twin, then verified against the live word at the derived VA:
     *   enqueue  = translate_switch + 0x10c (103/103 twin); word e1c0c1b6 matches
     *   dispatch = 0x3a01fc + 0x11c, host function a unique 96/96 twin of
     *              Godzilla 0x4a4824; word e5c45018 matches
     *   schedule = 0x3a01fc + 0x88. Its word DIFFERS by design -- it is a BL,
     *              whose displacement must relocate -- so it is verified one level
     *              deeper instead: both games' BL resolve to functions that are
     *              a 49/49 full-body twin pair (Godzilla 0x205e5c / here
     *              0x3ae1a0). */
    .switch_event_enqueue_va  = 0x3a06bcULL,
    .switch_event_dispatch_va = 0x3a0318ULL,
    .switch_event_schedule_va = 0x3a0284ULL,
};

/* Radium semantic display text. This is what lets a host read rendered display
 * strings through kiki_runtime_read_display_text instead of OCRing frames; the
 * runtime observes Radium::Text::Render without touching guest state and fails
 * closed unless BOTH the function signature and the object's vtable match.
 *
 * render_va 0x508638 is the unique location in this binary carrying the 32-byte
 * render prologue below, and the same search reproduces Godzilla LE 1.14.0's
 * committed 0x563b80 exactly, which is what validates the method. The two
 * functions also disassemble alike (identical `[r0,#178]`, `[r0,#332]`,
 * `[r6,#276]` accesses).
 *
 * vtable_address_point_va 0x69e9f8: the runtime compares *object_address
 * against this, so it must be the class's vtable ADDRESS POINT, not the vtable
 * start. render_va is referenced exactly once from data in this binary, at
 * 0x69ea94, and in Godzilla the single equivalent reference sits at its
 * committed address point + 0x9c; applying the same relation here gives
 * 0x69e9f8, which checks out as a real address point -- offset-to-top 0 eight
 * bytes below, a typeinfo pointer four bytes below, code pointers above --
 * exactly matching Godzilla's vtable shape.
 *
 * The three object offsets are SDK constants, not per-game: all eight committed
 * Spike-2 titles carry 0x10/0xc0/0xb2. The enabled offset is independently
 * confirmed in THIS binary, since the matched signature includes
 * `ldrb r3,[r0,#178]` (0xb2) as its second instruction. */
static const machine_radium_text_profile_t avengers_infinity_le_1_10_0_radium_text = {
    .render_va = 0x508638ULL,
    .vtable_address_point_va = 0x69e9f8ULL,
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

/* Node bus.
 *
 * TOPOLOGY IS THIS MACHINE'S, NOT THE COPIED BASELINE. Every committed Spike-2
 * title so far ships the same {0,1,4,8,9,10} slot set, but the factory manual
 * 500-55R2-01 section 3.1 enumerates only four boards for this game: node 0
 * SPIKE CPU (509-1003-01), node 1 Cabinet (520-6967-72), and nodes 8 and 9
 * Playfield 48V Core-Driver (520-7017-72), plus an OPTIONAL topper on node 12
 * (520-6976-72). Everything the manual calls 8a..8d1 and 9a..9b1 is an LED-board
 * EXTENSION of node 8 or 9, not a bus node of its own. So there is no node 4 QR
 * reader (this 2020 title predates Insider Connected) and no node 10 SPI servo
 * here, and the playbook is explicit that a slot is not added without evidence.
 * The optional topper is omitted because the inventory contains no node-12 lamp.
 * A short topology costs at most a "Locating Node Boards" notice, never a crash;
 * a fabricated slot would be a claim about hardware this machine does not have.
 *
 * NOTE the open question this leaves: the inventory carries 18 lamps the
 * firmware addresses to node 10 (the LE's Infinity Stone / Back LED / GI
 * strips), and this game does ship ws2812node and hdmi_ws2812node firmware. The
 * manual documents no such node. Adding it needs led_decode "parsed slot=10"
 * from a live run -- lamp rendering keys on the profile slot matching the node
 * the firmware actually writes, and it does not depend on populated_slots, so
 * nothing here blocks that evidence being gathered.
 *
 * Anchors: lpc_chip_vtable at 0x649624 is the UNIQUE location in this binary
 * whose full 28-entry chip-id column and key2 column both reproduce Godzilla LE
 * 1.14.0's byte-for-byte at stride 0x1c -- the table is hardware-constant, so
 * content is the identification. node_status_ok_patch_va 0x3b16f8 is the
 * `mov r3,#7` at classifier-twin (0x3b1678, a unique 129/129 full-body twin of
 * Godzilla 0x3b65fc) + 0x80, and the live words there are `mov r3,#7` followed
 * by `str r3,[r6,#24]`, matching Godzilla instruction for instruction.
 * firmware_v is the 1.33.0 family every node .hex in the game dir carries.
 *
 * The version-walk anchors (node_record_base, firmware_list_head,
 * node_send_counter) and slot_serials stay 0: they are movw/movt xref-invisible,
 * they SIGSEGV if wrong, and the default-version echo classifies nodes Ok on its
 * own once firmware_v matches the loaded record. */
static const machine_nodebus_slot_t avengers_infinity_le_1_10_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* TODO(PROPAGATE nodebus.factory_blocks): added 2026-09-01 (d3ed5606);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t avengers_infinity_le_1_10_0_nodebus = {
    .node_status_ok_patch_va     = 0x3b16f8ULL,
    .lpc_chip_vtable_va          = 0x649624ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = avengers_infinity_le_1_10_0_nodebus_slots,
    .populated_slot_count = sizeof(avengers_infinity_le_1_10_0_nodebus_slots) /
                            sizeof(avengers_infinity_le_1_10_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Guided Setup completion marker. The writer at game_base + 0x3275e0 is a unique
 * 35/35 full-body twin of Godzilla LE 1.14.0's sub_491d50, and the slave and
 * offset below are read from THIS binary's own instructions rather than carried:
 * it builds `mov r0,#0x50` (slave) and `mov r1,#0x140` (offset) at the same
 * points Godzilla does, writes the state byte at +5 with `mov r5,#2` for
 * complete, and the incomplete state 1 at +9 -- the {language, state,
 * checksum16_le} shape, byte for byte. Only the movw/movt data addresses differ,
 * which is exactly what must relocate between titles.
 *
 * Like Godzilla's, this repairs only the "started but not committed" state: the
 * playbook's honest status is that the guided-setup marker path is bypassed
 * rather than proven-solved, so treat "saves guided setup" as worth testing. */
static const machine_eeprom_marker_repair_t
avengers_infinity_le_1_10_0_eeprom_marker_repairs[] = {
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

/* Frame timer. The in-process runtime implements the Jessie-librt SIGEV_THREAD
 * path as an exact profile-owned contract: sys_timer_create refuses any request
 * whose retained callback/argument pair does not match the profile, so without
 * this block timer_create returns -EINVAL and the guest's librt then dereferences
 * the failed result (observed as UC_ERR_READ_UNMAPPED at r0=0x7c, one instruction
 * pair after the timer_create at game_base + 0x2cf1c10).
 *
 * Both values are derived twice and agree. The callback is a unique 38/38
 * full-body twin of Godzilla LE 1.14.0's 0x3f5af8, AND it is the value this
 * binary's own sigevent setup stores into sigev_notify_function. That setup site
 * (game_base + 0x2cf1e8) is instruction-identical to Godzilla's 0x3f70fc down to
 * the stack offsets — `movw/movt ip` -> str [sp,#24] is the argument cell and
 * `movw/movt r3` -> str [sp,#36] is the callback — and reading Godzilla's same
 * two slots reproduces its committed 0x7c5300 / 0x3f5af8 pair exactly. The
 * setup site also sits in the function the fault's lr pointed into, which is how
 * it was located. proc_dispatch_va is diagnostic-only (thread naming): a unique
 * 68/68 twin of Godzilla's 0x205928. */
static const machine_frame_timer_profile_t avengers_infinity_le_1_10_0_frame_timer = {
    .callback_va = 0x2cdbe4ULL,
    .callback_argument_va = 0x72c260ULL,
    .proc_dispatch_va = 0x3adc6cULL,
    .verified = 1,
};

/* Factory-Key DRM bypass. Stern gates Start on a valid factory key (config-EEPROM
 * 0x50 @ 0x40); under emulation the key is unprovisioned so the check fails. The
 * public query is game_base + 0x49aeb0, a unique 20/20-insn full-body twin of
 * Godzilla LE 1.14.0's sub_3a6674; its verifier sibling at 0x49ad24 (19/19 vs
 * Godzilla 0x3a64e8) holds the same 0x18c gap and reaches the same documented
 * 0xf2dda920 comparison constant, which is the semantic confirmation that these
 * are the right functions.
 *
 * The five sites below are every unconditional BL to that query in this ELF's
 * .text, enumerated exhaustively by displacement scan; the same scanner
 * reproduces Godzilla's five committed sites and their exact guard words. Three
 * callers are confirmed full-body twins of Godzilla's (7/7, 80/80, 670/670) and
 * a fourth matches by chunkfind (6/7 windows, identical 173-insn length); the
 * fifth has no Godzilla counterpart, which is why the tags stay role-neutral —
 * exhaustive enumeration in THIS binary is the criterion, not a carried-over
 * role. Each BL becomes `mov r0,#1` so the query reports a valid key. */
static const machine_bl_patch_t avengers_infinity_le_1_10_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x2c0164ULL, 0xeb076b51u},
    {"factory_key_gate_2", 0x3c7674ULL, 0xeb034e0du},
    {"factory_key_gate_3", 0x3dec84ULL, 0xeb02f089u},
    {"factory_key_gate_4", 0x3e0434ULL, 0xeb02ea9du},
    {"factory_key_gate_5", 0x499424ULL, 0xeb0006a1u},
};

/* Game SD validation bypass — the "Game validation error / Update SD card" gate.
 *
 * READER half (clears the boot loop): the boot gate at game_base + 0x4bf03c is a
 * unique 44/44 twin of Godzilla's sub_22837c, and the two gates disassemble
 * instruction for instruction. Its third call is the error-latch accessor, so
 * the latch is pinned by CALL-GRAPH POSITION as the playbook requires — the
 * `ldrb r0,[r0,#5]; bx lr` body is far too generic to byte-twin. It lands on
 * 0x327870, which independently equals the module-relative offset the Godzilla
 * latch/sequence/setter trio holds. Force it to return 0.
 *
 * The repair/check sequence at 0x328264 is stubbed to return success: its own
 * callee (0x327ae8) shells out to "/bin/mount" and "/bin/umount /connectivity",
 * which is the documented mount/fdisk repair path. Its 7-insn wrapper body is a
 * common idiom with three matches in this binary, so it is identified by four
 * agreeing signals instead: that string evidence, the identical encoded inner-BL
 * displacement (0xebfffe1d in both games), the 0x644 delta to the setter that
 * Godzilla also holds, and its position inside the same confirmed module.
 *
 * SETTER half (clears GAME-START, proven separately on D&D): the reader patches
 * only clear boot. The setter function at 0x3288a8 is a unique 43/43 twin of
 * Godzilla's sub_384498, and its `mov r3,#1` at +0x88 feeds `strb r3,[r4,#5]` at
 * +0x90 — the same two instructions in the same order as Godzilla 0x384520 /
 * 0x384528. Ship both halves. */
static const machine_word_patch_t avengers_infinity_le_1_10_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x327870ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x328264ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x328268ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x328930ULL, 0xe3a03001u, 0xe3a03000u},
};

/* TODO(PROPAGATE patches.local_ic_word_patches): added 2026-08-31 (spike2-insider-connected);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
static const machine_patch_profile_t avengers_infinity_le_1_10_0_patch_profile = {
    .factory_config_bl_sites = avengers_infinity_le_1_10_0_factory_config_bl_sites,
    .factory_config_bl_site_count =
        sizeof(avengers_infinity_le_1_10_0_factory_config_bl_sites) /
        sizeof(avengers_infinity_le_1_10_0_factory_config_bl_sites[0]),
    .runtime_word_patches = avengers_infinity_le_1_10_0_runtime_word_patches,
    .runtime_word_patch_count =
        sizeof(avengers_infinity_le_1_10_0_runtime_word_patches) /
        sizeof(avengers_infinity_le_1_10_0_runtime_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Exact-image startup witnesses; static proof in STARTUP_READINESS.md.
 * Native qualification remains pending. */
static const machine_startup_profile_t avengers_infinity_le_1_10_0_startup = {
    .game_sha256 = "4ba45219d0598976ec06919144d022e2a8c9aa11ceefe8b2692a6262b0747d7c",
    .initialization_entry_va = 0x3c7a38ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x3b3288ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x2c8430ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x2c8668ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x4a1bf0ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x757ad0ULL,
    .node_state_va = 0x757bb4ULL,
    .boot_complete_va = 0x7585ccULL,
    .factory_bitmap_pointer_va = 0x753f70ULL,
    .bitmap_size = 6,
    .verified = 1,
};

static const machine_event_queue_profile_t avengers_infinity_le_1_10_0_event_queue = {
    .queue_state_va = 0x7578c0ULL,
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

const machine_profile_t avengers_infinity_le_1_10_0_profile = {
    .profile_id = "AVENGERS_INFINITY_LE/1.10.0",
    .startup = &avengers_infinity_le_1_10_0_startup,
    .event_queue = &avengers_infinity_le_1_10_0_event_queue,
    .game_id = "AVENGERS_INFINITY_LE",
    .game_version = "1.10.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "AVENGERS_INFINITY_LE 1.10.0",
    .game_dir_name = "avengers_infinity_le",
    .stern_model_code = "R2",        /* manual 500-55R2-01 */
    .stern_game_number = "500-55R2-01",
    .machine_configuration_code = "R2",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = avengers_infinity_le_1_10_0_switches,
    .switch_count = sizeof(avengers_infinity_le_1_10_0_switches) /
                    sizeof(avengers_infinity_le_1_10_0_switches[0]),
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = avengers_infinity_le_1_10_0_drivers,
    .driver_count = sizeof(avengers_infinity_le_1_10_0_drivers) /
                    sizeof(avengers_infinity_le_1_10_0_drivers[0]),
    .lamps = avengers_infinity_le_1_10_0_lamps,
    .lamp_count = sizeof(avengers_infinity_le_1_10_0_lamps) /
                  sizeof(avengers_infinity_le_1_10_0_lamps[0]),
    .switch_anchors = &avengers_infinity_le_1_10_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &avengers_infinity_le_1_10_0_frame_timer,
    .radium_text = &avengers_infinity_le_1_10_0_radium_text,
    .nodebus = &avengers_infinity_le_1_10_0_nodebus,
    .patches = &avengers_infinity_le_1_10_0_patch_profile,
    .eeprom_marker_repairs = avengers_infinity_le_1_10_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count =
        sizeof(avengers_infinity_le_1_10_0_eeprom_marker_repairs) /
        sizeof(avengers_infinity_le_1_10_0_eeprom_marker_repairs[0]),
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
