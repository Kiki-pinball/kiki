/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

/* JAMES_BOND_60TH_LE/1.11.0 — Spike-2 new-family bring-up.
 *
 * Every runtime VA here is an RVA (image base 0x0; runtime adds game_base).
 * Every derivation reproduced Godzilla LE 1.15.0's or Star Wars LE 1.31.0's
 * committed values as a positive control before it was trusted on this binary.
 *
 * DERIVED STATICALLY (this ELF + twincheck/anchscan against Star Wars LE
 *   1.31.0 and Godzilla LE 1.15.0, capstone decodes of this ELF): switch_anchors,
 *   factory-key BL sites, SD-validation word patches, local-IC notification
 *   patches, nodebus lpc_chip_vtable + node_status_ok_patch + node-record /
 *   firmware-list / send-counter anchors, radium_text, EEPROM guided-setup
 *   done-marker, the switch/driver/lamp inventory (master table 0x5d22a8, 577
 *   records, reconciled address-for-address against the service manual
 *   500-55S3-01), and the display topology (Binary Ninja decompile of the
 *   DisplayRenderer factory 0x351844 and thread 0x3a991c, see below).
 * CAPTURED LIVE: frame_timer (KIKI_ARM32_TIMER_TRACE ground truth), nodebus
 *   populated_slots (census + the manual), the identity code (the game's own
 *   machine_configuration_number broadcast, Gadget run 2026-09-04 17:35), the
 *   reel stepper channel map (node-6 frames, headless run 2026-09-04 18:34).
 * VERIFIED HEADLESS (playtest harness, 2026-09-04): nodes 6 and 7 commission
 *   with no absent-node replies, attract with semantic text, four Left Coin
 *   pulses buy a credit, Start fires the trough and reaches the sound-style
 *   selector; the lamp decoder resolves this title's 0x72 / 0x84-0x86 /
 *   0xa4-0xa6 LED frames to profiled rows (lamp levels flow through
 *   kiki_runtime_read_output_levels, not the event poll).
 * VERIFIED HEADLESS (2026-09-04, after the primary_display descriptor): display
 *   0 publishes 800x480 upright frames in which the title's own attract, the
 *   Insider Connected pages and the credits page all fill the panel.
 * STILL OPEN: start_diag (only if Start is ever blocked). This 2022 title
 *   ships no device-test image, so ui_profile_firmware.json is not
 *   generated.
 *
 * DISPLAY TOPOLOGY (no secondary_display on purpose): this machine has no
 *   backbox monitor. The backbox holds the Mirror Backglass 830-8426-S3 and
 *   the four mechanical score reels (manual 5.5, 5.26, 5.27; Stern's launch
 *   text: "classic-style mechanical score reels"), and its only screen is the
 *   7" 800x480 LCD in the playfield (manual 5.18 "7\" LCD & LVDS" 509-2012-00
 *   under the 5.19 window; "learn your assignments through a custom LCD
 *   screen located inside the playfield"). The SD image's U-Boot videoargs
 *   probe that panel (FWBADAPT-7WVGA-LCD-F07A-0102) and hand the kernel
 *   video=mxcfb0:dev=lcd,800x480@60, so it is framebuffer 0 = display index
 *   0. The game's DisplayRenderer factory (0x351844) constructs the renderer
 *   with a NULL secondary window, so the SDK's index-2 path in the renderer
 *   thread (0x3a991c) never runs: there is no second screen to declare. That
 *   thread also reads /games/data/boot_display_cmd and, on "-invert" (which
 *   this title ships), creates the primary window with a 180-degree
 *   rotation: the panel is mounted upside down under the playfield window,
 *   and every frame is drawn inverted by design. Under the generic shim
 *   panel (1360x768 reported, 1920x1080 presented) this showed as the SDK
 *   pages (Insider Connected, service menu) sitting in one corner while the
 *   title's own scenes stretched, all rotated 180 degrees; the
 *   primary_display descriptor below makes the runtime render the panel as
 *   the machine does. */
#include "games/spike2/JAMES_BOND_60TH_LE/1.11.0/machine_profile.h"

#include <stdint.h>

/* switch_anchors: read_switch_state/translate_switch are unique full-body twins
 * of Godzilla 0x432880/0x43341c; switch_array_ptr is the movw+movt address
 * formed in both, switch_count_ptr the one formed in read_switch_state only,
 * channel_idle_base = array + 0x24, stride 0xa0 / entry 0x20 / state +0x18. */
static const machine_switch_anchors_t james_bond_60th_le_1_11_0_switch_anchors = {
    .switch_array_ptr_va = 0x5f5ce8ULL,
    .switch_count_ptr_va = 0x629380ULL,
    .channel_idle_base_va = 0x5f5d0cULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0xe46a8ULL,
    .translate_switch_va = 0xe5244ULL,
    .switch_ok_gate_va = 0,
};

/* Inventory: build_inventory.py census of the master device table (0x5d22a8,
 * 577 records; stride 0x30) joined to the game's own Switch/Driver Test
 * callout arrays, with the manual's 3.2 Driver, 3.3 Switch, 3.4 Light and 3.5
 * Motor References settling the matrix-group -> node map statically: group 4
 * -> node 0, 5 -> 1, 6 -> 6, 7 -> 7, 8 -> 8, 9 -> 9 (the playfield groups
 * carry their own node number on this title; the tool's default map lands
 * two nodes too high). Manual join by wire address: 93/94 switches, 20/20
 * drivers, 122/123 Light Reference rows; the two manual rows this firmware has
 * no record for are the Tournament Start button (1-SW-12) and its lamp
 * (1-LP-3), so they get no row. Every switch and driver callout number agrees
 * with the manual. Lamp callouts come from the manual (the lamp object array
 * was not needed); the one lamp record the manual has no row for is the
 * firmware's BACKBOX GI (0-LP-0), so its callout stays empty. Names are the
 * manual's (the firmware says "Action Button" for the Lockdown button, "0_07"
 * for the top lanes, "100 Bonus" for "1 Bonus"), except the eight reel
 * "at Destination" / "Stopped" Virtual switches (6-SW-12..37), which the
 * manual does not list: they keep their firmware names and, like the other
 * Spike-2 virtual switches, an empty callout, because the firmware's own
 * callouts for them (100..110) collide with the cabinet numbers 101..109.
 * sw_id_runtime is the Spike-2 rule (1-based row among every class-1 master
 * record; the 16 QR records take 1..16).
 *
 * Node 6 is the Stepper Motor Node Board (520-5379-14) that drives the four
 * score reels: its records are the four reel optos (6-SW-0/2/4/6, manual
 * 85..88) and the virtual reel status switches; the reel steppers themselves
 * are the manual's 3.5 Motor Reference (M1..M4 = 6-MTR-A..D, one per reel)
 * and have no master record (the Godzilla building-stepper shape), so they
 * are the four MACHINE_DRIVER_SERVO rows at the end of the drivers array on
 * the channel bytes read from the game's own frames. Node 7 is the SPI Node
 * Board (520-6976-72) whose 24 lamps are the backbox reel LED boards
 * (7-LP-0..23).
 *
 * Held out (real firmware records the populated topology cannot reach):
 *   switches: group 2 = 16 QR-reader status bits (node-4 wire, not physical).
 *   lamps: group 2 = QR scanner backlight; group 10 = 315 "Topper 1..105-R/G/B"
 *     legs of the optional topper (manual 3.1: Node 12, 520-8087-72). */
static const machine_switch_t james_bond_60th_le_1_11_0_switches[] = {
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
    {"95", "1-SW-2", "Lockdown Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"108", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"98", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"106", "1-SW-14", "Tilt Pendulum", 1, 14, 37, MACHINE_SWITCH_ROLE_TILT},
    {"101", "1-SW-16", "Left Coin", 1, 16, 38, MACHINE_SWITCH_ROLE_COIN_1},
    {"103", "1-SW-17", "Center Coin", 1, 17, 39, MACHINE_SWITCH_ROLE_COIN_2},
    {"102", "1-SW-18", "Right Coin", 1, 18, 40, MACHINE_SWITCH_ROLE_COIN_3},
    {"104", "1-SW-19", "Fourth Coin", 1, 19, 41, MACHINE_SWITCH_ROLE_COIN_4},
    {"105", "1-SW-20", "Fifth Coin", 1, 20, 42, MACHINE_SWITCH_ROLE_COIN_5},
    {"107", "1-SW-21", "Sixth Coin", 1, 21, 43, MACHINE_SWITCH_ROLE_COIN_6},
    {"109", "1-SW-22", "Slam Tilt", 1, 22, 44, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"85", "6-SW-0", "Reel 1 Opto", 6, 0, 45},
    {"86", "6-SW-2", "Reel 10 Opto", 6, 2, 46},
    {"87", "6-SW-4", "Reel 100 Opto", 6, 4, 47},
    {"88", "6-SW-6", "Reel 1000 Opto", 6, 6, 48},
    {"", "6-SW-12", "Reel 1 at Destination Virtual", 6, 12, 110},
    {"", "6-SW-13", "Reel 1 Stopped Virtual", 6, 13, 111},
    {"", "6-SW-20", "Reel 10 at Destination Virtual", 6, 20, 112},
    {"", "6-SW-21", "Reel 10 Stopped Virtual", 6, 21, 113},
    {"", "6-SW-28", "Reel 100 at Destination Virtual", 6, 28, 114},
    {"", "6-SW-29", "Reel 100 Stopped Virtual", 6, 29, 115},
    {"", "6-SW-36", "Reel 1000 at Destination Virtual", 6, 36, 116},
    {"", "6-SW-37", "Reel 1000 Stopped Virtual", 6, 37, 117},
    {"30", "8-SW-8", "Target A", 8, 8, 49},
    {"31", "8-SW-9", "Left Lane Spinner", 8, 9, 50},
    {"32", "8-SW-10", "Target Q Branch", 8, 10, 51},
    {"33", "8-SW-11", "Left Lane", 8, 11, 52},
    {"34", "8-SW-12", "Left 4 Bank 'D'", 8, 12, 53},
    {"35", "8-SW-13", "Left 4 Bank 'N'", 8, 13, 54},
    {"36", "8-SW-14", "Left 4 Bank 'O'", 8, 14, 55},
    {"37", "8-SW-15", "Left 4 Bank 'B'", 8, 15, 56},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 57},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 58},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 59},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 60},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 61},
    {"25", "8-SW-21", "Collect Bonus", 8, 21, 62},
    {"26", "8-SW-22", "Target M", 8, 22, 63},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 64, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 65, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"28", "8-SW-26", "Right Spinner", 8, 26, 66},
    {"27", "8-SW-27", "Target C", 8, 27, 67},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 68},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 69},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 70},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 71},
    {"15", "8-SW-32", "Trough 6", 8, 32, 72},
    {"16", "8-SW-33", "Trough 5", 8, 33, 73},
    {"17", "8-SW-34", "Trough 4", 8, 34, 74},
    {"18", "8-SW-35", "Trough 3", 8, 35, 75},
    {"19", "8-SW-36", "Trough 2", 8, 36, 76},
    {"20", "8-SW-37", "Trough 1", 8, 37, 77},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 78},
    {"54", "9-SW-8", "Target B", 9, 8, 79},
    {"55", "9-SW-9", "Center Spinner", 9, 9, 80},
    {"58", "9-SW-10", "Top Lane Left", 9, 10, 81},
    {"59", "9-SW-11", "Top Lane Center", 9, 11, 82},
    {"60", "9-SW-12", "Top Lane Right", 9, 12, 83},
    {"61", "9-SW-13", "Captive Ball", 9, 13, 84},
    {"63", "9-SW-15", "Right Orbit", 9, 15, 85},
    {"42", "9-SW-16", "Center 3 Bank Right", 9, 16, 86},
    {"51", "9-SW-17", "Top Left Spinner", 9, 17, 87},
    {"52", "9-SW-18", "Top Left Scoop", 9, 18, 88},
    {"53", "9-SW-19", "Left Loop", 9, 19, 89},
    {"45", "9-SW-20", "Inline Drop 1", 9, 20, 90},
    {"46", "9-SW-21", "Inline Drop 2", 9, 21, 91},
    {"47", "9-SW-22", "Inline Drop 3", 9, 22, 92},
    {"48", "9-SW-23", "Top Right Scoop", 9, 23, 93},
    {"66", "9-SW-28", "Left Pop Bumper", 9, 28, 94},
    {"67", "9-SW-29", "Right Pop Bumper", 9, 29, 95},
    {"40", "9-SW-30", "Center 3 Bank Left", 9, 30, 96},
    {"41", "9-SW-31", "Center 3 Bank Center", 9, 31, 97},
    {"71", "9-SW-32", "ANGLE SENSOR 0", 9, 32, 98},
    {"72", "9-SW-33", "ANGLE SENSOR 1", 9, 33, 99},
    {"73", "9-SW-34", "ANGLE SENSOR 2", 9, 34, 100},
    {"74", "9-SW-35", "ANGLE SENSOR 3", 9, 35, 101},
    {"75", "9-SW-36", "ANGLE SENSOR 4", 9, 36, 102},
    {"76", "9-SW-37", "ANGLE SENSOR 5", 9, 37, 103},
    {"77", "9-SW-38", "ANGLE SENSOR 6", 9, 38, 104},
    {"78", "9-SW-39", "ANGLE SENSOR 7", 9, 39, 105},
    {"79", "9-SW-40", "ANGLE SENSOR 8", 9, 40, 106},
    {"80", "9-SW-41", "ANGLE SENSOR 9", 9, 41, 107},
    {"81", "9-SW-42", "ANGLE SENSOR WEAK", 9, 42, 108},
    {"82", "9-SW-43", "ANGLE SENSOR THRESHOLD", 9, 43, 109},
};

static const machine_driver_t james_bond_60th_le_1_11_0_drivers[] = {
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
    {"19", "8-DR-8", "Left 4 Bank Drop", 8, 8, MACHINE_DRIVER_COIL},
    {"22", "9-DR-0", "Left Control Gate", 9, 0, MACHINE_DRIVER_COIL},
    {"20", "9-DR-1", "Top Left Scoop", 9, 1, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2", "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3", "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-4", "Center 3 Bank Drop", 9, 4, MACHINE_DRIVER_COIL},
    {"23", "9-DR-5", "Right Control Gate", 9, 5, MACHINE_DRIVER_COIL},
    {"15", "9-DR-6", "3 Bank Inline Reset", 9, 6, MACHINE_DRIVER_COIL},
    {"16", "9-DR-7", "3 Bank Inline Trip", 9, 7, MACHINE_DRIVER_COIL},
    {"17", "9-DR-8", "Top Right Scoop", 9, 8, MACHINE_DRIVER_COIL},
    /* Node-6 TMC5041 reel steppers (stepper_reels.cpp). dr_idx == the wire
     * channel byte in the 0x31 move / 0x32 config / 0x34 home frames; the
     * game sends channel 3 - reel index with its reels most-significant
     * first (queue drain 0xc4904), so channel 0 is Reel 1 and channel 3 is
     * Reel 1000, matching the manual's 3.5 Motor Reference M1..M4 =
     * 6-MTR-A..D in CN1/CN3/CN15/CN16 order and the firmware's per-channel
     * status switches at 6-SW-(12 + 8k) / (13 + 8k) and optos at 6-SW-2k.
     * manual_id is the Motor Reference number (numeric so the VPX bridge can
     * deliver it via ChangedServos; it duplicates coil manuals 1..4, which
     * the kind map tolerates first-wins). kind=SERVO routes them to the
     * Servos tab (position-controlled mech); 20 steps make one digit. */
    {"1", "6-MTR-A", "Reel 1 Stepper", 6, 0, MACHINE_DRIVER_SERVO},
    {"2", "6-MTR-B", "Reel 10 Stepper", 6, 1, MACHINE_DRIVER_SERVO},
    {"3", "6-MTR-C", "Reel 100 Stepper", 6, 2, MACHINE_DRIVER_SERVO},
    {"4", "6-MTR-D", "Reel 1000 Stepper", 6, 3, MACHINE_DRIVER_SERVO},
};

static const machine_lamp_t james_bond_60th_le_1_11_0_lamps[] = {
    {"", "0-LP-0", "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"145", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"5", "1-LP-4", "Lockdown Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"4", "1-LP-5", "Lockdown Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"6", "1-LP-7", "Lockdown Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"130", "7-LP-0", "Player 1", 7, 0, MACHINE_LAMP_FEATURE},
    {"131", "7-LP-1", "Player 2", 7, 1, MACHINE_LAMP_FEATURE},
    {"132", "7-LP-2", "Player 3", 7, 2, MACHINE_LAMP_FEATURE},
    {"133", "7-LP-3", "Player 4", 7, 3, MACHINE_LAMP_FEATURE},
    {"153", "7-LP-4", "Reel 1 GI (x2)", 7, 4, MACHINE_LAMP_GI},
    {"154", "7-LP-5", "Reel 10 GI (x2)", 7, 5, MACHINE_LAMP_GI},
    {"155", "7-LP-6", "Reel 100 GI (x2)", 7, 6, MACHINE_LAMP_GI},
    {"156", "7-LP-7", "Reel 1000 GI (x2)", 7, 7, MACHINE_LAMP_GI},
    {"134", "7-LP-8", "Game Over (x2)", 7, 8, MACHINE_LAMP_FEATURE},
    {"139", "7-LP-9", "00(7) (x3)", 7, 9, MACHINE_LAMP_FEATURE},
    {"138", "7-LP-10", "0(0)7 (x2)", 7, 10, MACHINE_LAMP_FEATURE},
    {"137", "7-LP-11", "(0)07 (x2)", 7, 11, MACHINE_LAMP_FEATURE},
    {"136", "7-LP-12", "Shoot Again (x2)", 7, 12, MACHINE_LAMP_FEATURE},
    {"135", "7-LP-13", "TILT (x2)", 7, 13, MACHINE_LAMP_FEATURE},
    {"128", "7-LP-14", "Ball 3", 7, 14, MACHINE_LAMP_FEATURE},
    {"127", "7-LP-15", "Ball 2", 7, 15, MACHINE_LAMP_FEATURE},
    {"126", "7-LP-16", "Ball 1", 7, 16, MACHINE_LAMP_FEATURE},
    {"129", "7-LP-17", "Player Up", 7, 17, MACHINE_LAMP_FEATURE},
    {"125", "7-LP-18", "Ball In Play", 7, 18, MACHINE_LAMP_FEATURE},
    {"124", "7-LP-19", "Over The Top", 7, 19, MACHINE_LAMP_FEATURE},
    {"123", "7-LP-20", "40,000", 7, 20, MACHINE_LAMP_FEATURE},
    {"122", "7-LP-21", "30,000", 7, 21, MACHINE_LAMP_FEATURE},
    {"121", "7-LP-22", "20,000", 7, 22, MACHINE_LAMP_FEATURE},
    {"120", "7-LP-23", "10,000", 7, 23, MACHINE_LAMP_FEATURE},
    {"146", "8-LP-0", "Bottom Arch-Left", 8, 0, MACHINE_LAMP_FEATURE},
    {"147", "8-LP-1", "Bottom Arch-Right", 8, 1, MACHINE_LAMP_FEATURE},
    {"148", "8-LP-2", "Mid Playfield GI (x8)", 8, 2, MACHINE_LAMP_GI},
    {"160", "8-LP-3", "Spotlight Left", 8, 3, MACHINE_LAMP_FEATURE},
    {"161", "8-LP-4", "Spotlight Right", 8, 4, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-5", "Right Return 1", 8, 5, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-6", "Right Return 2", 8, 6, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-7", "Right Return 3", 8, 7, MACHINE_LAMP_FEATURE},
    {"42", "8-LP-8", "Gadget 3", 8, 8, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-9", "Shoot Again", 8, 9, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-10", "1 Bonus", 8, 10, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-11", "2 Bonus", 8, 11, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-12", "3 Bonus", 8, 12, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-13", "4 Bonus", 8, 13, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-14", "5 Bonus", 8, 14, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-15", "6 Bonus", 8, 15, MACHINE_LAMP_FEATURE},
    {"43", "8-LP-16", "Gadget 4", 8, 16, MACHINE_LAMP_FEATURE},
    {"72", "8-LP-17", "Target C", 8, 17, MACHINE_LAMP_FEATURE},
    {"73", "8-LP-18", "Target M", 8, 18, MACHINE_LAMP_FEATURE},
    {"74", "8-LP-19", "Collect Bonus", 8, 19, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-20", "Right Return Lane", 8, 20, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-21", "Right Outlane", 8, 21, MACHINE_LAMP_FEATURE},
    {"39", "8-LP-22", "Triple Bonus", 8, 22, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-23", "10 Bonus", 8, 23, MACHINE_LAMP_FEATURE},
    {"36", "8-LP-24", "9 Bonus", 8, 24, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-25", "8 Bonus", 8, 25, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-26", "7 Bonus", 8, 26, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-27", "Double Bonus", 8, 27, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-28", "Gadget 2", 8, 28, MACHINE_LAMP_FEATURE},
    {"49", "8-LP-29", "Left Lane-Lock", 8, 29, MACHINE_LAMP_FEATURE},
    {"51", "8-LP-30", "Target Q Branch", 8, 30, MACHINE_LAMP_FEATURE},
    {"163", "8-LP-31", "Lower Left Spinner Flash", 8, 31, MACHINE_LAMP_FLASHER},
    {"47", "8-LP-32", "Lower Left Spinner Bullseye", 8, 32, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-33", "Target A", 8, 33, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-34", "Left Return Lane", 8, 34, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-35", "Left Outlane", 8, 35, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-36", "Left Return 1", 8, 36, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-37", "Left Return 2", 8, 37, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-38", "Left Return 3", 8, 38, MACHINE_LAMP_FEATURE},
    {"40", "8-LP-39", "Gadget 1", 8, 39, MACHINE_LAMP_FEATURE},
    {"149", "9-LP-0", "Top Playfield GI-Left (x5)", 9, 0, MACHINE_LAMP_GI},
    {"150", "9-LP-1", "Top Playfield GI-Right (x8)", 9, 1, MACHINE_LAMP_GI},
    {"151", "9-LP-2", "Backpanel GI (x5)", 9, 2, MACHINE_LAMP_GI},
    {"86", "9-LP-3", "Center 3 Bank Left", 9, 3, MACHINE_LAMP_FEATURE},
    {"87", "9-LP-4", "Center 3 Bank Center", 9, 4, MACHINE_LAMP_FEATURE},
    {"88", "9-LP-5", "Center 3 Bank Right", 9, 5, MACHINE_LAMP_FEATURE},
    {"168", "9-LP-6", "Left Pop Flash", 9, 6, MACHINE_LAMP_FLASHER},
    {"169", "9-LP-7", "Right Pop Flash", 9, 7, MACHINE_LAMP_FLASHER},
    {"115", "9-LP-8", "ANGLE SENSOR XYZ0", 9, 8, MACHINE_LAMP_FEATURE},
    {"116", "9-LP-9", "ANGLE SENSOR XYZ1", 9, 9, MACHINE_LAMP_FEATURE},
    {"117", "9-LP-10", "ANGLE SENSOR FS", 9, 10, MACHINE_LAMP_FEATURE},
    {"118", "9-LP-11", "ANGLE SENSOR ENABLE", 9, 11, MACHINE_LAMP_FEATURE},
    {"68", "9-LP-12", "Inline Drop Lock", 9, 12, MACHINE_LAMP_FEATURE},
    {"77", "9-LP-13", "Upper Left Spinner Bullseye", 9, 13, MACHINE_LAMP_FEATURE},
    {"164", "9-LP-14", "Upper Left Spinner Flash", 9, 14, MACHINE_LAMP_FLASHER},
    {"79", "9-LP-15", "Top Left Scoop", 9, 15, MACHINE_LAMP_FEATURE},
    {"81", "9-LP-16", "Target B", 9, 16, MACHINE_LAMP_FEATURE},
    {"83", "9-LP-17", "Center Spinner Bullseye", 9, 17, MACHINE_LAMP_FEATURE},
    {"165", "9-LP-18", "Center Spinner Flash", 9, 18, MACHINE_LAMP_FLASHER},
    {"96", "9-LP-19", "Top Lane Left", 9, 19, MACHINE_LAMP_FEATURE},
    {"97", "9-LP-20", "Top Lane Center", 9, 20, MACHINE_LAMP_FEATURE},
    {"98", "9-LP-21", "Top Lane Right", 9, 21, MACHINE_LAMP_FEATURE},
    {"166", "9-LP-22", "Right Spinner Flash", 9, 22, MACHINE_LAMP_FLASHER},
    {"176", "9-LP-23", "Spotlight Spinner Flash", 9, 23, MACHINE_LAMP_FLASHER},
    {"177", "9-LP-24", "Parallax Flash", 9, 24, MACHINE_LAMP_FLASHER},
    {"91", "9-LP-25", "Captive Ball 1", 9, 25, MACHINE_LAMP_FEATURE},
    {"92", "9-LP-26", "Captive Ball 2", 9, 26, MACHINE_LAMP_FEATURE},
    {"93", "9-LP-27", "Captive Ball 3", 9, 27, MACHINE_LAMP_FEATURE},
    {"171", "9-LP-28", "Captive Ball Collect Flash", 9, 28, MACHINE_LAMP_FLASHER},
    {"173", "9-LP-29", "Top Left Eject Flash", 9, 29, MACHINE_LAMP_FLASHER},
    {"174", "9-LP-30", "Top Right Eject Flash", 9, 30, MACHINE_LAMP_FLASHER},
    {"66", "9-LP-31", "Hat Arrow", 9, 31, MACHINE_LAMP_FEATURE},
    {"70", "9-LP-32", "Right Spinner Bullseye", 9, 32, MACHINE_LAMP_FEATURE},
    {"101", "9-LP-33", "Bond 1", 9, 33, MACHINE_LAMP_FEATURE},
    {"102", "9-LP-34", "Bond 2", 9, 34, MACHINE_LAMP_FEATURE},
    {"103", "9-LP-35", "Bond 3", 9, 35, MACHINE_LAMP_FEATURE},
    {"104", "9-LP-36", "Bond 4", 9, 36, MACHINE_LAMP_FEATURE},
    {"105", "9-LP-37", "Bond 5", 9, 37, MACHINE_LAMP_FEATURE},
    {"106", "9-LP-38", "Bond 6", 9, 38, MACHINE_LAMP_FEATURE},
    {"108", "9-LP-39", "Award 1", 9, 39, MACHINE_LAMP_FEATURE},
    {"109", "9-LP-40", "Award 2", 9, 40, MACHINE_LAMP_FEATURE},
    {"110", "9-LP-41", "Award 3", 9, 41, MACHINE_LAMP_FEATURE},
    {"54", "9-LP-42", "Left 4 Bank Bottom", 9, 42, MACHINE_LAMP_FEATURE},
    {"55", "9-LP-43", "Left 4 Bank Bottom Center", 9, 43, MACHINE_LAMP_FEATURE},
    {"56", "9-LP-44", "Left 4 Bank Top Center", 9, 44, MACHINE_LAMP_FEATURE},
    {"57", "9-LP-45", "Left 4 Bank Top", 9, 45, MACHINE_LAMP_FEATURE},
    {"65", "9-LP-46", "Hat Bottom Right", 9, 46, MACHINE_LAMP_FEATURE},
    {"60", "9-LP-47", "Hat Bottom Left", 9, 47, MACHINE_LAMP_FEATURE},
    {"61", "9-LP-48", "Hat Left", 9, 48, MACHINE_LAMP_FEATURE},
    {"62", "9-LP-49", "Hat Top Left", 9, 49, MACHINE_LAMP_FEATURE},
    {"63", "9-LP-50", "Hat Top Right", 9, 50, MACHINE_LAMP_FEATURE},
    {"64", "9-LP-51", "Hat Right", 9, 51, MACHINE_LAMP_FEATURE},
};

/* Rest states beyond the generic name rule. The coin door interlock (C24) must
 * read closed or the game shows "* 48V DISABLED *"; the row carries the
 * manual's name "Coin Door Interlock", which the "Power Interlock" name rule
 * does not match (the firmware says COIN DOOR POWER INTERLOCK). Trough 1..4
 * and the captive ball rest closed by the name rule. */
static const char *const james_bond_60th_le_1_11_0_rest_closed_switch_ids[] = {"C24", NULL};

/* Force-open at rest, overriding the generic Trough<n> hold rule: the game
 * installs 4 balls in the 6-position trough (service-menu ball count,
 * owner-verified 2026-09-19), so positions 5 and 6 rest empty. Without this
 * the game counts two phantom balls, and a VPX table's 4 simulated balls
 * never open the two boot-closed positions (the D&D Trough 6 precedent). */
static const char *const james_bond_60th_le_1_11_0_rest_open_switch_ids[] = {
    "16",  /* Trough 5 (8-SW-33, sw_id 73) */
    "15",  /* Trough 6 (8-SW-32, sw_id 72) */
    NULL,
};

/* Reel stepper status (node 6, channels 0..3 = reels 1/10/100/1000). The
 * game keeps its reels most-significant first and sends channel 3 - index,
 * so channel 0 is Reel 1 (6-MTR-A) and channel 3 is Reel 1000 (6-MTR-D); the
 * firmware's status switches follow the channel: "Reel N at Destination
 * Virtual" is 6-SW-(12 + 8 * channel), "Reel N Stopped Virtual" 6-SW-(13 +
 * 8 * channel), the notch opto 6-SW-(2 * channel). Binary Ninja decompile of
 * this ELF: the game's switch object table wires each at-destination switch
 * to a handler (0xc73f0..0xc742c -> 0xc5ec8) that clears that reel's busy
 * flag, and each opto to a handler (0xc7320..0xc73bc -> 0xc5f4c) that records
 * the notch; its calibration (0xc650c) steps every reel 16, moves off a
 * closed opto by 25, waits for the busy flags (0xc477c, five-second timeout),
 * homes, waits, then steps by the REEL ALIGNMENT BIAS adjustment + 4, and a
 * digit is 20 of the 200 steps per revolution (0xc6304). 150 ms settle keeps
 * a completion well inside the 10 ms node-6 switch polls and the game's
 * timeouts. */
static const machine_stepper_status_t james_bond_60th_le_1_11_0_stepper_status[] = {
    {6, 0, 6, 12, 6, 13, 6, 0, 200, 150},
    {6, 1, 6, 20, 6, 21, 6, 2, 200, 150},
    {6, 2, 6, 28, 6, 29, 6, 4, 200, 150},
    {6, 3, 6, 36, 6, 37, 6, 6, 200, 150},
};

/* frame_timer: the guest's own timer_create request, captured live via
 * KIKI_ARM32_TIMER_TRACE (ground truth; not statically derivable). The ARM32
 * timer emulation refuses any SIGEV_THREAD whose callback/argument do not match. */
static const machine_frame_timer_profile_t james_bond_60th_le_1_11_0_frame_timer = {
    .callback_va = 0x34f370ULL,
    .callback_argument_va = 0x5febf8ULL,
    .verified = 1,
};

/* _ZTVN6Radium4TextE: this ELF keeps the vtable in .dynsym at 0x591470
 * (typeinfo 0x591460), address point 0x591470 + 8 = 0x591478, the render
 * entry at slot 39 -> 0x46aed8 (the same slot as Star Wars LE 1.31.0 and
 * Guardians LE 1.15.0; the 32-byte render prologue is byte-identical to
 * Godzilla's 0x563810 and the signature search finds 0x46aed8 uniquely in
 * this ELF, 0x4a29d8 uniquely in Star Wars'). The render entry tests the
 * enabled byte at +0xb2 (ldrb r3,[r0,#0xb2] is the signature's second word);
 * the Text constructor (0x46a6e4, twin of Star Wars 0x4a21e4) stores the
 * enabled byte at +0xb2 and seeds the std::string at +0xc0; the Character
 * base constructor (0x442c04, twin of Star Wars 0x47a70c) seeds the name
 * string at +0x10. */
static const machine_radium_text_profile_t james_bond_60th_le_1_11_0_radium_text = {
    .render_va = 0x46aed8ULL,
    .vtable_address_point_va = 0x591478ULL,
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
 * functions, read with anchscan at the same instruction offset): the
 * node-record lookup (0x1dcdf0, twin of Star Wars 0x361f50) indexes 0x5fff20
 * + slot * 0xe0 and skips records whose active word at +0xc is zero; the
 * loaded-firmware list head is 0x6072d4 (0x34ea30, twin of 0x459ca0, walks
 * key1/key2 at +0/+4, next at +0x3c); the per-node send counters are the
 * 0x80-byte array at 0x68eaec (the literal at +0x900 of 0x4adf58, twin of
 * Godzilla 0x5a6890 / Star Wars 0x4e5af8). */

/* populated_slots: probed node set (KIKI_LOG_NODEBUS census) intersected
 * with the Spike-2 baseline {0,1,4,8,9,10}, then verified by a re-run where
 * the nodes commission (no reflash/locating loop). Slots 6 and 7 come from
 * the service manual (500-55S3-01, section 3.1): node 6 is the backbox
 * "Stepper Motor Node Board" 520-5379-14 (DIP OFF-OFF-ON-ON) that drives the
 * four score-reel steppers (6-MTR-A..D) and reads the reel optos (6-SW-0..6);
 * node 7 is the backbox "SPI Node Board" 520-6976-72 (DIP OFF-OFF-OFF-ON) that
 * drives the reel LED boards (7-LP-0..23). Both are LPC1313 boards (the
 * tmc5041node / ws2812node firmware families; chip id 0x2C40102B is entry 13
 * of this game's lpc_chip_vtable). The Gadget run of 2026-09-04 17:35 shows the
 * game probing slots 6 and 7 twenty-five times each and being answered
 * absent_node, the Star Wars "NODE 11 NOT FOUND" shape. Node 6 carries the
 * SPI_SERVO role because the UART decodes stepper home/move frames only for
 * that role; node 7 follows the Star Wars / Guardians precedent for the same
 * 520-6976-72 board. Slots this game probes that the manual does not list
 * (topper 12, 14, pass-through 2) stay held out pending a manual entry or a
 * per-slot version record. */
static const machine_nodebus_slot_t james_bond_60th_le_1_11_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {6, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
    {7, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* factory_blocks intentionally absent: node 6 is a TMC5041 stepper node whose
 * reels home on their own optos and are aligned by the operator's REEL 1/10/
 * 100/1000 ALIGNMENT BIAS adjustments (the only "calibration" this binary
 * names), node 7 is the SPI LED node for the reel boards, and the manual
 * lists no servo and no 0xf2-calibrated board anywhere on this machine. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t james_bond_60th_le_1_11_0_nodebus = {
    .node_record_base_va = 0x5fff20ULL,
    .node_record_stride = 0xe0ULL,
    .node_record_active_off = 0x0cULL,
    .node_send_counter_va = 0x68eaecULL,
    .node_status_ok_patch_va = 0x144250ULL,
    .firmware_list_head_va = 0x6072d4ULL,
    .lpc_chip_vtable_va = 0x54f6b0ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = james_bond_60th_le_1_11_0_nodebus_slots,
    .populated_slot_count = sizeof(james_bond_60th_le_1_11_0_nodebus_slots) /
                            sizeof(james_bond_60th_le_1_11_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-key DRM bypass. query twin of Godzilla 0x2d7ab8 = 0x1e75e0;
 * these are its BL callers with the live instruction word (bl_expected makes the
 * applier fail closed on any mismatch). Each is patched -> mov r0,#1. */
static const machine_bl_patch_t james_bond_60th_le_1_11_0_factory_config_bl_sites[] = {
    {"factory_key_site_1", 0x148d34ULL, 0xeb027a29u},
    {"factory_key_site_2", 0x34ead0ULL, 0xebfa62c2u},
    {"factory_key_site_3", 0x365e0cULL, 0xebfa05f3u},
    {"factory_key_site_4", 0x40f60cULL, 0xebf75ff3u},
    {"factory_key_site_5", 0x412bd8ULL, 0xebf75280u},
};

/* SD game-validation bypass. The error-latch accessor was pinned by boot-gate
 * chunkfind + its `ldr r0,[r0,#imm]; bx lr` shape, with 2-3 independent callers
 * agreeing; repair-seq sits at latch+0x9f4 (a push entry) and the game-start
 * setter at latch+0x10c0 (a `mov r3,#1`), matching the Godzilla/Beatles offsets.
 * expected words are read live from this binary; the applier fail-closes. */
static const machine_word_patch_t james_bond_60th_le_1_11_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x3c67b0ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x3c71a4ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x3c71a8ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x3c7870ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Radium's shared NetInterlockSwitchOverlay can snapshot registration state
 * before conagent exists. Normal local-IC policy pins registration and
 * availability for the session, so suppress its arg-0 (not-registered) and
 * arg-1 (offline) notification arms; the explicit IC-offline runtime mode
 * skips these targeted patches. The overlay is the unique full-body twin of
 * Star Wars LE 1.31.0 game_base + 0x3901ec (twincheck -> 0x174bd4, 42 insns);
 * both words sit at func+0x60 / +0x6c and were read live from this ELF. */
static const machine_word_patch_t james_bond_60th_le_1_11_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x174c34ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x174c40ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t james_bond_60th_le_1_11_0_patch_profile = {
    .factory_config_bl_sites = james_bond_60th_le_1_11_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(james_bond_60th_le_1_11_0_factory_config_bl_sites) /
                                    sizeof(james_bond_60th_le_1_11_0_factory_config_bl_sites[0]),
    .runtime_word_patches = james_bond_60th_le_1_11_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(james_bond_60th_le_1_11_0_runtime_word_patches) /
                                sizeof(james_bond_60th_le_1_11_0_runtime_word_patches[0]),
    .local_ic_word_patches = james_bond_60th_le_1_11_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(james_bond_60th_le_1_11_0_local_ic_word_patches) /
                                 sizeof(james_bond_60th_le_1_11_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* The machine's only screen: the 7" 800x480 playfield LCD, framebuffer 0,
 * drawn rotated 180 degrees by the game (see DISPLAY TOPOLOGY above). The
 * size is the SD image's U-Boot panel argument (dev=lcd,800x480@60) and the
 * fourth entry of Radium's panel table; the rotation is the "-invert" the
 * title ships in /games/data/boot_display_cmd. */
static const machine_primary_display_t james_bond_60th_le_1_11_0_playfield_lcd = {
    .width = 800,
    .height = 480,
    .rotation_degrees = 180,
    .label = "Playfield LCD",
};

/* Guided-setup completion marker. The writer is a full-body twin of Godzilla's
 * (0x3ffcb4), so its slave 0x50 / offset 0x140 / {state,2,cksum16} shape carries
 * over verbatim. Repairs an existing incomplete marker only; a no-op on a virgin
 * 0xff EEPROM, so it never skips a genuinely-needed Guided Setup. */
static const machine_eeprom_marker_repair_t james_bond_60th_le_1_11_0_eeprom_marker_repairs[] = {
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
static const machine_startup_profile_t james_bond_60th_le_1_11_0_startup = {
    .game_sha256 = "d4c7a25783e411a5b71923bfb294eeffb1f174859a52b79bb9ec3c3967a82fe2",
    .initialization_entry_va = 0x34ee94ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x145de0ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x16a5e4ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x16a81cULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x2bd478ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .node_flags_va = 0x5fd518ULL,
    .node_state_va = 0x5fd5fcULL,
    .boot_complete_va = 0x6072f8ULL,
    .factory_bitmap_pointer_va = 0x626ce0ULL,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .bitmap_size = 6,
    .verified = 1,
};

static const machine_event_queue_profile_t james_bond_60th_le_1_11_0_event_queue = {
    .queue_state_va = 0x5f8708ULL,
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

const machine_profile_t james_bond_60th_le_1_11_0_profile = {
    .profile_id = "JAMES_BOND_60TH_LE/1.11.0",
    .startup = &james_bond_60th_le_1_11_0_startup,
    .event_queue = &james_bond_60th_le_1_11_0_event_queue,
    .game_id = "JAMES_BOND_60TH_LE",
    .game_version = "1.11.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "James Bond 60th LE",
    .game_dir_name = "james_bond_60th_le",
    /* "S3" is what this image broadcasts with a blank EEPROM
     * (machine_configuration_number=000000-S3-..., S3_manifest.json, Gadget
     * run 2026-09-04 17:35); the manual cover reads 500-55S3-01. */
    .stern_model_code = "S3",
    .stern_game_number = "500-55S3-01",
    .machine_configuration_code = "S3",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = james_bond_60th_le_1_11_0_switches,
    .switch_count = sizeof(james_bond_60th_le_1_11_0_switches) /
                    sizeof(james_bond_60th_le_1_11_0_switches[0]),
    .rest_closed_switch_ids = james_bond_60th_le_1_11_0_rest_closed_switch_ids,
    .rest_open_switch_ids = james_bond_60th_le_1_11_0_rest_open_switch_ids,
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = james_bond_60th_le_1_11_0_drivers,
    .driver_count = sizeof(james_bond_60th_le_1_11_0_drivers) /
                    sizeof(james_bond_60th_le_1_11_0_drivers[0]),
    .stepper_status = james_bond_60th_le_1_11_0_stepper_status,
    .stepper_status_count = sizeof(james_bond_60th_le_1_11_0_stepper_status) /
                            sizeof(james_bond_60th_le_1_11_0_stepper_status[0]),
    .lamps = james_bond_60th_le_1_11_0_lamps,
    .lamp_count = sizeof(james_bond_60th_le_1_11_0_lamps) /
                  sizeof(james_bond_60th_le_1_11_0_lamps[0]),
    .switch_anchors = &james_bond_60th_le_1_11_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &james_bond_60th_le_1_11_0_frame_timer,
    .radium_text = &james_bond_60th_le_1_11_0_radium_text,
    .nodebus = &james_bond_60th_le_1_11_0_nodebus,
    .patches = &james_bond_60th_le_1_11_0_patch_profile,
    .eeprom_marker_repairs = james_bond_60th_le_1_11_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(james_bond_60th_le_1_11_0_eeprom_marker_repairs) /
                                  sizeof(james_bond_60th_le_1_11_0_eeprom_marker_repairs[0]),
    .primary_display = &james_bond_60th_le_1_11_0_playfield_lcd,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
