/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

#include "games/spike2/KING_KONG_LE/0.97.0/machine_profile.h"

/* King Kong LE 0.97.0 — fourth Spike-2 game bring-up (after Godzilla, D&D,
 * Deadpool). The profile is runtime-verified through Guided Setup and standalone
 * game start with configuration code Z7. Its switch inventory reconciles all 88
 * rows against live state with no mismatches; the committed lamp and driver
 * inventories contain 139 and 25 rows. Guided-setup, SD-validation, and EEPROM
 * repair patches are enabled only through the verified profile below. start_diag
 * remains NULL intentionally because Start succeeds without the conditional
 * ball-accounting diagnostic path. See the new-game guide Appendix C for the
 * retained derivation and runtime evidence.
 *
 * Binary: armhf ELF32 EABI5 EXEC (non-PIE), image base 0x8000; code VA = file
 * offset + 0x8000, RW-data VA = file offset + 0x10000 (readelf: R-E LOAD vaddr
 * 0x8000 file 0x0; RW LOAD vaddr 0x80a000 file 0x7fa000, i.e. +0x10000). Entry
 * 0x1b4f0. game_base bias resolves to 0. Reference/twin = GODZILLA_LE/1.14.0 and
 * DUNGEONS_AND_DRAGONS_LE/1.01.0 (the other Spike-2 profiles). All VAs, inventory,
 * node topology, and the factory-key / SD-validation / EEPROM patch RVAs are
 * game-specific and must be derived fresh from THIS binary before any *_verified
 * flag is set — see docs/platforms/spike/guides/new-game.md (Spike-2 increments).
 *
 * Identity: netbridge 0.5.0 (hex byte-identical to Godzilla/D&D), node firmware
 * 1.33.0 (all node .hex are …-1_33_0 → firmware_v 01/21/00/00), SPIKE v2.7.0.
 * Playfield codename "Rodeo" (assets/nuk/images/TestMode/Rodeo_LE_Service_
 * Playfield_Wireframe_300dpi_cropped.png). The live
 * machine_configuration_number broadcast established configuration code Z7 and
 * SKU 500-55Z7-01. */

/* Switch inventory. Names + manual_ids from tools/profilegen/build_inventory.py
 * (armhf master/object tables), then channel/sw_id_runtime RECONCILED against a live
 * dump_switches (the runtime g_switch_state_array is ground truth): all 88 rows join
 * 1:1 (0 unmatched / 0 ambiguous, 0 logical/raw mismatches). The tool numbered the
 * playfield boards 9/10, but the runtime indexes them by NODE slot 8/9 (matching the
 * {0,1,4,8,9,10} topology) — remapped here (−1 on playfield; cabinet 0/1 unchanged),
 * the same board→node offset seen on D&D. channel = node slot; sw_id_runtime = live
 * array index. The 16 runtime ch4 entries carry no test-menu name (the DIP/virtual
 * bank) and are intentionally omitted, as with D&D's unmapped entries. */
static const machine_switch_t king_kong_le_0_97_0_switches[] = {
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
    {"90", "1-SW-2", "Action Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"103", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"93", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"94", "1-SW-12", "Tournament Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"101", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"96", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"98", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"97", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"99", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"100", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"102", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"104", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"49", "8-SW-8", "X1", 8, 8, 46},
    {"50", "8-SW-9", "X2", 8, 9, 47},
    {"51", "8-SW-10", "X3", 8, 10, 48},
    {"38", "8-SW-11", "Kong Cave VUK", 8, 11, 49},
    {"52", "8-SW-12", "X4", 8, 12, 50},
    {"25", "8-SW-13", "Shooter Exit", 8, 13, 51},
    {"23", "8-SW-14", "Up Left Flipper EOS", 8, 14, 52},
    {"24", "8-SW-15", "Up Right Flipper EOS", 8, 15, 53},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 54},
    {"1", "8-SW-17", "Left Outlane-Lower", 8, 17, 55},
    {"2", "8-SW-18", "Left Inlane-Inner", 8, 18, 56},
    {"5", "8-SW-19", "Right Inlane", 8, 19, 57},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 58},
    {"3", "8-SW-21", "Left Outlane-Upper", 8, 21, 59},
    {"4", "8-SW-22", "Left Inlane-Outer", 8, 22, 60},
    {"30", "8-SW-23", "River Exit", 8, 23, 61},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 62, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 63, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "Up Right Flipper Button", 8, 26, 64, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT},
    {"13", "8-SW-27", "Up Left Flipper Button", 8, 27, 65, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_LEFT},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 66},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 67},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 68},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 69},
    {"15", "8-SW-32", "Trough 6", 8, 32, 70},
    {"16", "8-SW-33", "Trough 5", 8, 33, 71},
    {"17", "8-SW-34", "Trough 4", 8, 34, 72},
    {"18", "8-SW-35", "Trough 3", 8, 35, 73},
    {"19", "8-SW-36", "Trough 2", 8, 36, 74},
    {"20", "8-SW-37", "Trough 1", 8, 37, 75},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 76},
    {"41", "9-SW-0", "River Enter", 9, 0, 77},
    {"46", "9-SW-1", "Island Treasure", 9, 1, 78},
    {"62", "9-SW-2", "U-Turn Rollover", 9, 2, 79},
    {"63", "9-SW-3", "Left Orbit Spinner Opto", 9, 3, 80},
    {"64", "9-SW-4", "Powerup Target", 9, 4, 81},
    {"73", "9-SW-5", "Kick Target", 9, 5, 82},
    {"59", "9-SW-6", "Train Enter Opto", 9, 6, 83},
    {"60", "9-SW-7", "Train Lock Opto", 9, 7, 84},
    {"37", "9-SW-8", "Kong Cave Made", 9, 8, 85},
    {"67", "9-SW-9", "Gong Hit Opto", 9, 9, 86},
    {"70", "9-SW-12", "Kong Gong VUK Opto", 9, 12, 87},
    {"71", "9-SW-13", "Right Spinner Opto", 9, 13, 88},
    {"72", "9-SW-14", "Right Orbit", 9, 14, 89},
    {"54", "9-SW-17", "Center Ramp Made Opto", 9, 17, 90},
    {"55", "9-SW-18", "Left Orbit Entrance Opto", 9, 18, 91},
    {"56", "9-SW-19", "Left Ramp Made Opto", 9, 19, 92},
    {"57", "9-SW-20", "Biplane Ramp Made Opto", 9, 20, 93},
    {"58", "9-SW-21", "Center Shot Enter Opto", 9, 21, 94},
    {"74", "9-SW-23", "2.42 Million Bananas", 9, 23, 95},
    {"42", "9-SW-24", "4 Bank Drop 1-Top", 9, 24, 96},
    {"43", "9-SW-25", "4 Bank Drop 2", 9, 25, 97},
    {"44", "9-SW-26", "4 Bank Drop 3", 9, 26, 98},
    {"45", "9-SW-27", "4 Bank Drop 4-Bot", 9, 27, 99},
    {"31", "9-SW-28", "Pit Target-Top", 9, 28, 100},
    {"32", "9-SW-29", "Pit Target-Mid", 9, 29, 101},
    {"33", "9-SW-30", "Pit Target-Bot", 9, 30, 102},
    {"78", "9-SW-38", "Punchback Fired Virtual", 9, 38, 104},
    {"77", "9-SW-39", "Spider Magnet Fired Virtual", 9, 39, 103},
};

/* Lamp inventory. build_inventory.py's lamp object-array auto-detect latched a
 * 19-entry decoy (an "Expression Lighting" decorative chain) and emitted only 13
 * rows; the REAL callout object array is at 0x872b20 (207 entries, stride 0x18),
 * which joins 207/207 uniquely to class-3 master records. NODE MAPPING (differs
 * from the naive tool boards, and is REQUIRED — not just preferred — by the render
 * path): machine_lamp_lookup() matches by slot == physical led node, and the
 * runtime led_decode only ever writes physical nodes {1,8,9}. So playfield lamps
 * take the SAME −1 board→node offset proven for switches/drivers (tool board 9/10
 * → node 8/9); cabinet/backbox boards are unshifted (→ node 0/1). Under a no-shift
 * map the tool's board-10 lamps would target slot 10 (never written) and never
 * render. RESIDUALS: (1) the Speaker RGB block (69 lamps) is HELD OUT — its −1
 * image is the absent node 7 and its no-shift home (node 8) collides with the
 * proven playfield group; it is likely on the backbox HDMI-WS2812 path (off the
 * playfield nodebus) and needs a gameplay-mode led_decode to place. (2) node-9
 * led_decode carries some high indices (72-87) beyond these rows — most likely
 * grouped-LED selector artifacts (led item index ≠ lamp lp_idx for grouped
 * control), cosmetic. (3) "Kong Cave- R/G/B" read as FEATURE not RGB — the tool's
 * kind heuristic misses the space before the leg letter; left as the tool emits.
 * Final visual confirmation (playfield lamps light in the right spots) pending. */
static const machine_lamp_t king_kong_le_0_97_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"150", "1-LP-1",  "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"2", "1-LP-2",  "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"5", "1-LP-4",  "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"4", "1-LP-5",  "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"6", "1-LP-7",  "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"151", "8-LP-0",  "Bottom GI-WHT", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1",  "Arch GI-WHT", 8, 1, MACHINE_LAMP_GI},
    {"12", "8-LP-8",  "Left Return 2", 8, 8, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-9",  "Left Return 2X", 8, 9, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-10",  "Left Return 1", 8, 10, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-11",  "Right Return 1", 8, 11, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-12",  "Right Return 2X", 8, 12, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-13",  "Right Return 2", 8, 13, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-14",  "Eighth Wonder", 8, 14, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-15",  "Shoot Again", 8, 15, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-16",  "Kong Multiball", 8, 16, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-17",  "T Rex Defeated", 8, 17, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-18",  "Biplanes Destroyed", 8, 18, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-19",  "Climb Complete", 8, 19, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-20",  "Island Scenes", 8, 20, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-21",  "Spider Pit Cleared", 8, 21, MACHINE_LAMP_FEATURE},
    {"164", "8-LP-22",  "Lower Left Spot", 8, 22, MACHINE_LAMP_FEATURE},
    {"165", "8-LP-23",  "Lower Right Spot", 8, 23, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-24",  "Cliffhanger", 8, 24, MACHINE_LAMP_FEATURE},
    {"45", "8-LP-25",  "Kong Cave- R", 8, 25, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-26",  "Kong Cave- G", 8, 26, MACHINE_LAMP_FEATURE},
    {"47", "8-LP-27",  "Kong Cave- B", 8, 27, MACHINE_LAMP_FEATURE},
    {"48", "8-LP-28",  "Kong Cave Mystery", 8, 28, MACHINE_LAMP_FEATURE},
    {"49", "8-LP-30",  "Extra Ball", 8, 30, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-31",  "King Kon(g)", 8, 31, MACHINE_LAMP_FEATURE},
    {"36", "8-LP-32",  "King Ko(n)g", 8, 32, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-33",  "King K(o)ng", 8, 33, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-34",  "King (K)ong", 8, 34, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-35",  "Bash Gong W/Lit", 8, 35, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-36",  "Kin(g) Kong", 8, 36, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-37",  "Ki(n)g Kong", 8, 37, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-38",  "K(i)ng Kong", 8, 38, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-39",  "(K)ing Kong", 8, 39, MACHINE_LAMP_FEATURE},
    {"74", "8-LP-40",  "Powerup", 8, 40, MACHINE_LAMP_FEATURE},
    {"71", "8-LP-41",  "Attack", 8, 41, MACHINE_LAMP_FEATURE},
    {"65", "8-LP-42",  "Building Roof", 8, 42, MACHINE_LAMP_FEATURE},
    {"73", "8-LP-43",  "Sweep Bonus", 8, 43, MACHINE_LAMP_FEATURE},
    {"70", "8-LP-44",  "Biplane 4", 8, 44, MACHINE_LAMP_FEATURE},
    {"64", "8-LP-45",  "1200Ft", 8, 45, MACHINE_LAMP_FEATURE},
    {"63", "8-LP-46",  "1100Ft", 8, 46, MACHINE_LAMP_FEATURE},
    {"76", "8-LP-47",  "Light Lock", 8, 47, MACHINE_LAMP_FEATURE},
    {"77", "8-LP-48",  "Light King Kombos", 8, 48, MACHINE_LAMP_FEATURE},
    {"78", "8-LP-49",  "Light Jackpot", 8, 49, MACHINE_LAMP_FEATURE},
    {"82", "8-LP-50",  "4 Bank Drop 4 - Bot", 8, 50, MACHINE_LAMP_FEATURE},
    {"81", "8-LP-51",  "4 Bank Drop 3", 8, 51, MACHINE_LAMP_FEATURE},
    {"80", "8-LP-52",  "4 Bank Drop 2", 8, 52, MACHINE_LAMP_FEATURE},
    {"79", "8-LP-53",  "4 Bank Drop 1- Top", 8, 53, MACHINE_LAMP_FEATURE},
    {"69", "8-LP-55",  "Biplane 3", 8, 55, MACHINE_LAMP_FEATURE},
    {"62", "8-LP-56",  "1000Ft", 8, 56, MACHINE_LAMP_FEATURE},
    {"61", "8-LP-57",  "900Ft", 8, 57, MACHINE_LAMP_FEATURE},
    {"68", "8-LP-58",  "Biplane 2", 8, 58, MACHINE_LAMP_FEATURE},
    {"60", "8-LP-59",  "800Ft", 8, 59, MACHINE_LAMP_FEATURE},
    {"59", "8-LP-60",  "700Ft", 8, 60, MACHINE_LAMP_FEATURE},
    {"43", "8-LP-61",  "The Pit!", 8, 61, MACHINE_LAMP_FEATURE},
    {"67", "8-LP-62",  "Biplane 1", 8, 62, MACHINE_LAMP_FEATURE},
    {"58", "8-LP-63",  "600Ft", 8, 63, MACHINE_LAMP_FEATURE},
    {"57", "8-LP-64",  "500Ft", 8, 64, MACHINE_LAMP_FEATURE},
    {"56", "8-LP-65",  "400Ft", 8, 65, MACHINE_LAMP_FEATURE},
    {"42", "8-LP-66",  "2 Legged Lizard", 8, 66, MACHINE_LAMP_FEATURE},
    {"55", "8-LP-67",  "300Ft", 8, 67, MACHINE_LAMP_FEATURE},
    {"54", "8-LP-68",  "200Ft", 8, 68, MACHINE_LAMP_FEATURE},
    {"53", "8-LP-69",  "100Ft", 8, 69, MACHINE_LAMP_FEATURE},
    {"41", "8-LP-70",  "Octopus Insect", 8, 70, MACHINE_LAMP_FEATURE},
    {"40", "8-LP-71",  "Giant Spider", 8, 71, MACHINE_LAMP_FEATURE},
    {"155", "9-LP-0",  "Top GI-WHT", 9, 0, MACHINE_LAMP_GI},
    {"156", "9-LP-1",  "Backpanel GI-WHT", 9, 1, MACHINE_LAMP_GI},
    {"144", "9-LP-3",  "Gong Left", 9, 3, MACHINE_LAMP_FEATURE},
    {"145", "9-LP-4",  "Gong Right", 9, 4, MACHINE_LAMP_FEATURE},
    {"178", "9-LP-5",  "River Flash Top", 9, 5, MACHINE_LAMP_FLASHER},
    {"179", "9-LP-6",  "River Flash Mid", 9, 6, MACHINE_LAMP_FLASHER},
    {"180", "9-LP-7",  "River Flash Bot", 9, 7, MACHINE_LAMP_FLASHER},
    {"88", "9-LP-8",  "Left Orbit-R", 9, 8, MACHINE_LAMP_RGB_R},
    {"89", "9-LP-9",  "Left Orbit-G", 9, 9, MACHINE_LAMP_RGB_G},
    {"90", "9-LP-10",  "Left Orbit-B", 9, 10, MACHINE_LAMP_RGB_B},
    {"91", "9-LP-11",  "Left Orbit Climb", 9, 11, MACHINE_LAMP_FEATURE},
    {"84", "9-LP-12",  "Log Bridge", 9, 12, MACHINE_LAMP_FEATURE},
    {"85", "9-LP-13",  "Island Treasure", 9, 13, MACHINE_LAMP_FEATURE},
    {"96", "9-LP-14",  "Left Ramp Climb", 9, 14, MACHINE_LAMP_FEATURE},
    {"93", "9-LP-15",  "Left Ramp-R", 9, 15, MACHINE_LAMP_RGB_R},
    {"94", "9-LP-16",  "Left Ramp-G", 9, 16, MACHINE_LAMP_RGB_G},
    {"95", "9-LP-17",  "Left Ramp-B", 9, 17, MACHINE_LAMP_RGB_B},
    {"92", "9-LP-18",  "X1", 9, 18, MACHINE_LAMP_FEATURE},
    {"139", "9-LP-19",  "Biplane BB Advance Biplane", 9, 19, MACHINE_LAMP_FEATURE},
    {"138", "9-LP-20",  "Biplane BB Super Jackpot", 9, 20, MACHINE_LAMP_FEATURE},
    {"136", "9-LP-21",  "Left Ramp BB", 9, 21, MACHINE_LAMP_FEATURE},
    {"169", "9-LP-22",  "Left Spinner Flash", 9, 22, MACHINE_LAMP_FLASHER},
    {"66", "9-LP-24",  "1250Ft", 9, 24, MACHINE_LAMP_FEATURE},
    {"141", "9-LP-25",  "Train Lock 3", 9, 25, MACHINE_LAMP_FEATURE},
    {"142", "9-LP-26",  "Train Lock 2", 9, 26, MACHINE_LAMP_FEATURE},
    {"143", "9-LP-27",  "Train Lock 1", 9, 27, MACHINE_LAMP_FEATURE},
    {"174", "9-LP-29",  "Kong Accent Spot-Top", 9, 29, MACHINE_LAMP_FEATURE},
    {"175", "9-LP-30",  "Kong Accent Spot-Bot", 9, 30, MACHINE_LAMP_FEATURE},
    {"102", "9-LP-31",  "Biplane Climb", 9, 31, MACHINE_LAMP_FEATURE},
    {"99", "9-LP-32",  "Biplane-R", 9, 32, MACHINE_LAMP_RGB_R},
    {"100", "9-LP-33",  "Biplane-G", 9, 33, MACHINE_LAMP_RGB_G},
    {"101", "9-LP-34",  "Biplane-B", 9, 34, MACHINE_LAMP_RGB_B},
    {"106", "9-LP-35",  "U-Turn Climb", 9, 35, MACHINE_LAMP_FEATURE},
    {"103", "9-LP-36",  "U-Turn-R", 9, 36, MACHINE_LAMP_RGB_R},
    {"104", "9-LP-37",  "U-Turn-G", 9, 37, MACHINE_LAMP_RGB_G},
    {"105", "9-LP-38",  "U-Turn-B", 9, 38, MACHINE_LAMP_RGB_B},
    {"172", "9-LP-39",  "Kong Cave Flasher", 9, 39, MACHINE_LAMP_FLASHER},
    {"166", "9-LP-40",  "Temple Flash", 9, 40, MACHINE_LAMP_FLASHER},
    {"167", "9-LP-41",  "Pit Flash", 9, 41, MACHINE_LAMP_FLASHER},
    {"98", "9-LP-42",  "2.42 Million Bananas", 9, 42, MACHINE_LAMP_FEATURE},
    {"119", "9-LP-44",  "Lost Temple", 9, 44, MACHINE_LAMP_FEATURE},
    {"118", "9-LP-45",  "Center Lane Climb", 9, 45, MACHINE_LAMP_FEATURE},
    {"115", "9-LP-46",  "Center Lane-R", 9, 46, MACHINE_LAMP_RGB_R},
    {"116", "9-LP-47",  "Center Lane-G", 9, 47, MACHINE_LAMP_RGB_G},
    {"117", "9-LP-48",  "Center Lane-B", 9, 48, MACHINE_LAMP_RGB_B},
    {"170", "9-LP-49",  "Right Spinner Flash", 9, 49, MACHINE_LAMP_FLASHER},
    {"114", "9-LP-50",  "X2", 9, 50, MACHINE_LAMP_FEATURE},
    {"109", "9-LP-52",  "Center Ramp-R", 9, 52, MACHINE_LAMP_RGB_R},
    {"110", "9-LP-53",  "Center Ramp-G", 9, 53, MACHINE_LAMP_RGB_G},
    {"111", "9-LP-54",  "Center Ramp-B", 9, 54, MACHINE_LAMP_RGB_B},
    {"112", "9-LP-55",  "Center Ramp Climb", 9, 55, MACHINE_LAMP_FEATURE},
    {"171", "9-LP-56",  "Gong Flash", 9, 56, MACHINE_LAMP_FLASHER},
    {"122", "9-LP-57",  "Island Scene", 9, 57, MACHINE_LAMP_FEATURE},
    {"123", "9-LP-58",  "Bang Gong", 9, 58, MACHINE_LAMP_FEATURE},
    {"121", "9-LP-59",  "X3", 9, 59, MACHINE_LAMP_FEATURE},
    {"124", "9-LP-60",  "Kong Gong-R", 9, 60, MACHINE_LAMP_RGB_R},
    {"125", "9-LP-61",  "Kong Gong-G", 9, 61, MACHINE_LAMP_RGB_G},
    {"126", "9-LP-62",  "Kong Gong-B", 9, 62, MACHINE_LAMP_RGB_B},
    {"127", "9-LP-63",  "X4", 9, 63, MACHINE_LAMP_FEATURE},
    {"134", "9-LP-64",  "Right Orbit Climb", 9, 64, MACHINE_LAMP_FEATURE},
    {"176", "9-LP-65",  "Train Flash", 9, 65, MACHINE_LAMP_FLASHER},
    {"177", "9-LP-66",  "Waterfall Flash", 9, 66, MACHINE_LAMP_FLASHER},
    {"131", "9-LP-67",  "Right Orbit-R", 9, 67, MACHINE_LAMP_RGB_R},
    {"132", "9-LP-68",  "Right Orbit-G", 9, 68, MACHINE_LAMP_RGB_G},
    {"133", "9-LP-69",  "Right Orbit-B", 9, 69, MACHINE_LAMP_RGB_B},
    {"130", "9-LP-70",  "Island Lock", 9, 70, MACHINE_LAMP_FEATURE},
    {"129", "9-LP-71",  "NYC Event", 9, 71, MACHINE_LAMP_FEATURE},
};

/* Driver/coil inventory. Names/manual_ids/dr_idx from build_inventory.py; the
 * playfield SLOT is corrected with the same −1 board→node offset proven for the
 * switches (tool 9/10/11 → node 8/9/10; cabinet 1 unchanged). The runtime
 * driver-fire distribution corroborates it: node 8 is by far the most active
 * (flippers/slingshots = tool board 9), node 9 next (tool board 10 coils), node 10
 * least (the 3 King Kong servos = tool board 11). dr_idx is the on-node index
 * (unchanged). The King Kong mech servos ARE in the object array here (unlike D&D's
 * Dragon stepper) and carry SERVO kind → Servos tab. RUNTIME PROOF PENDING: devbus
 * driver_change name=… profiled=1 on the next --debug run. */
static const machine_driver_t king_kong_le_0_97_0_drivers[] = {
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
    {"8", "8-DR-6", "Up L Flip", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7", "Up R Flip", 8, 7, MACHINE_DRIVER_COIL},
    {"12", "8-DR-8", "Kong Cave VUK", 8, 8, MACHINE_DRIVER_COIL},
    {"11", "9-DR-0", "Spider Pit Magnet", 9, 0, MACHINE_DRIVER_MAGNET},
    {"14", "9-DR-1", "River Diverter", 9, 1, MACHINE_DRIVER_COIL},
    {"13", "9-DR-2", "Kong Gong Latch", 9, 2, MACHINE_DRIVER_COIL},
    {"18", "9-DR-3", "Kong Gong VUK", 9, 3, MACHINE_DRIVER_COIL},
    {"15", "9-DR-4", "4 Bank Drop Target", 9, 4, MACHINE_DRIVER_COIL},
    {"17", "9-DR-5", "Kong Gong", 9, 5, MACHINE_DRIVER_COIL},
    {"20", "9-DR-6", "Train Lock", 9, 6, MACHINE_DRIVER_COIL},
    {"16", "9-DR-7", "Center Ramp Diverter", 9, 7, MACHINE_DRIVER_COIL},
    {"19", "9-DR-8", "Kick Target", 9, 8, MACHINE_DRIVER_COIL},
    /* Node-10 SPI mech (the King Kong figure). These 3 SERVO rows come from the
     * object array (tool board 11 → node 10, ch 5/6/7) and route to the Servos tab.
     * CAVEAT — channels UNCONFIRMED: the runtime homes a stepper on 10-DR-0
     * (`servo_change 10-DR-0 source=nodebus_stepper_home_34`; the shim auto-asserts
     * its reset-detected, so mech commissioning is non-blocking and Guided Setup is
     * reached), and only 10-DR-0/1 show node-10 traffic at attract — neither matches
     * the tool's 5/6/7. The precise figure-mech channel→function map (Body / L Arm /
     * R Arm vs the ch0 stepper) needs the service manual + a run that exercises the
     * figure; left as-is pending that specific-issue reconciliation. */
    {"24", "10-DR-5", "King Kong Servo-Body", 10, 5, MACHINE_DRIVER_SERVO},
    {"25", "10-DR-6", "King Kong Servo-L Arm", 10, 6, MACHINE_DRIVER_SERVO},
    {"26", "10-DR-7", "King Kong Servo-R Arm", 10, 7, MACHINE_DRIVER_SERVO},
};

/* Switch anchors — derived from the King Kong 0.97.0 binary by full-body twin
 * match against Godzilla LE 1.14.0 (both Spike-2, same Stern SDK compiled for
 * armhf), then cross-validated by reproducing the KNOWN D&D twins first.
 * translate_switch (0x560a98) and read_switch_state (0x55fefc) are UNIQUE
 * full-body twins of Godzilla's 0x4a4bd8 / 0x4a403c (103/103 and 14/14 masked
 * instructions match; tools/portgen/twincheck.py). The data anchors decode
 * identically to Godzilla and D&D:
 *   - switch_array_ptr 0x8ecc78 — translate_switch's `movw/movt r8` base
 *     (tools/portgen/resolve.py-confirmed).
 *   - switch_count_ptr 0x93437c — the DIRECT u32 count cell (Spike-2 form), read
 *     by read_switch_state's bounds check `ldr r3,[0x93437c]; cmp r0,r3`.
 *   - channel_idle_base 0x8ecc9c = switch_array_ptr + 0x24 (the same
 *     `r9=base+0x10; r5=(chan*0xa0)+0x14; r5=r9+r5` fold as Godzilla
 *     0x82cf44→0x82cf68 and D&D 0x7fcd90→0x7fcdb4).
 *   - channel_idle_stride 0xa0 = (chan*5)<<5; per-switch entry stride 0x20
 *     (lsl #5); state byte at +0x18 (read_switch_state `ldrb r0,[r0,#0x18]`).
 * switch_ok_gate is left 0 (same as Godzilla/D&D: the ok-gate twin returns a
 * fault code, not a boolean success value). Live dump_switches reported all 104
 * runtime entries with zero logical/raw mismatches. */
static const machine_switch_anchors_t king_kong_le_0_97_0_switch_anchors = {
    .switch_array_ptr_va = 0x8ecc78ULL,
    .switch_count_ptr_va = 0x93437cULL,
    .channel_idle_base_va = 0x8ecc9cULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x55fefcULL,
    .translate_switch_va = 0x560a98ULL,
    .switch_ok_gate_va = 0,
};

static const machine_frame_timer_profile_t king_kong_le_0_97_0_frame_timer = {
    .callback_va = 0x515f88ULL,
    .callback_argument_va = 0x8bd0e8ULL,
    .verified = 1,
};

/* Node topology — capped at {0,1,4,8,9,10} (spike-node-topology-cap: the firmware
 * polls a wider set but polling != support; extras are un-RE'd). chip_ids are all
 * present in King Kong's lpc_chip_vtable (0x7a3aa0, content-identical to Godzilla),
 * and per-slot role/chip mirror Godzilla/D&D (same node hardware / 1.33.0 .hex
 * families). Provisional until a live --debug enumeration confirms the set. */
static const machine_nodebus_slot_t king_kong_le_0_97_0_nodebus_slots[] = {
    {0,  0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4,  0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
};

/* Kong Mech calibration gate. The node-10 Multi-Servo Interface SPI board (the
 * King Kong figure: Body / L Arm / R Arm servos) reports "Calibrated" only when
 * its factory block reads back valid. KongPlayfieldNodeBoardSettings' predicate
 * (0.97.0 sub_a41b0) requires block[0]==1, block[1..3]=="SKK" (the game code,
 * from the SKU/IC title), and a u16 at block[0x0a] == (sum of block[4..9]) ^
 * 0x93d3; sub_4fc218 additionally requires the shared factory magic 9a 78 54 32
 * at block[0x3c]. ReadCalibrationValuesAndSetAdjustments copies block[4..9]
 * back to the six limit adjustments in wire order 0x19c, 0x19d, 0x198, 0x199,
 * 0x19a, 0x19b. The profile therefore carries the retained pre-regression values
 * (120,220,150,180,175,110) instead of erasing them with a zero placeholder.
 * The Topper Kong mech (a second board) is not yet delivered here — see TODO
 * below. */
static const machine_nodebus_factory_block_t king_kong_le_0_97_0_factory_blocks[] = {
    {
        .node = 10,
        .type_byte = 1,
        .checksum_offset = 0x0a,
        .key = "SKK",
        .calibration = {120, 220, 150, 180, 175, 110},
    },
};

/* Nodebus profile. lpc_chip_vtable (0x7a3aa0) is content-identical to Godzilla's
 * — the full 28-entry chip-id column reproduces byte-for-byte at stride 0x1c
 * (matched on the chip-id column because the +0x04 field is a per-game pointer).
 * King Kong shares Godzilla/D&D node firmware 1.33.0, so the profile-default
 * version (01/21/00/00) matches the loaded record and nodes classify Ok;
 * node_status_ok_patch_va (0x4fa054) is the force-patch backstop — the classifier
 * twin's `mov r3,#7` at func_start+0x80 (twin of Godzilla 0x3b667c / D&D 0x39f968).
 * The version-walk data anchors (node_record_base_va, firmware_list_head_va,
 * node_send_counter_va) and slot_serials are left 0 / fail-closed (movw/movt
 * xref-invisible; a wrong data VA SIGSEGVs). The default-version path plus
 * game_base + node_status_ok_patch_va commissioned successfully through Guided
 * Setup and game start. runtime_offsets_verified stays 0 because the version-walk
 * and serial anchors remain absent. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t king_kong_le_0_97_0_nodebus = {
    .node_status_ok_patch_va     = 0x4fa054ULL,
    .lpc_chip_vtable_va          = 0x7a3aa0ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = king_kong_le_0_97_0_nodebus_slots,
    .populated_slot_count = sizeof(king_kong_le_0_97_0_nodebus_slots) /
                            sizeof(king_kong_le_0_97_0_nodebus_slots[0]),
    .factory_blocks = king_kong_le_0_97_0_factory_blocks,
    .factory_block_count = sizeof(king_kong_le_0_97_0_factory_blocks) /
                           sizeof(king_kong_le_0_97_0_factory_blocks[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-Key DRM bypass — the 5 BL callsites to the public factory-key query
 * twin sub_574f28 (BN-confirmed: reads config-EEPROM 0x50:0x40, 0xc0 bytes, then
 * verifier sub_574d9c), each patched -> mov r0,#1. armhf twin of Godzilla's /
 * D&D's factory_config bypass. The 5 callers were enumerated by objdump (bl ->
 * 0x574f28) and match D&D's 5-site count; bl_expected is the exact live BL word at
 * each site (the applier refuses on mismatch, so a clean apply of all 5 IS the
 * derivation proof). RUNTIME PROOF: "factory-key BL sites apply clean" on boot. */
static const machine_bl_patch_t king_kong_le_0_97_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x36fdd0ULL, 0xeb081454u},
    {"factory_key_gate_2", 0x483920ULL, 0xeb03c580u},
    {"factory_key_gate_3", 0x4b2ca0ULL, 0xeb0308a0u},
    {"factory_key_gate_4", 0x4da920ULL, 0xeb026980u},
    {"factory_key_gate_5", 0x5d3450ULL, 0xebfe86b4u},
};

/* SD-validation bypass — clears the "Game validation error / Update SD card" fault.
 * READER (clears the boot loop): the boot gate sub_5f2e58 (twin of D&D sub_40e790)
 * spins `while (sub_47b288(0x8bd940) != 0)` on the error-latch accessor; sub_47b288
 * (`ldrb r0,[r0,#5]`) was pinned by CALL-GRAPH position (the accessor its while-loop
 * calls — the 2-insn body is too generic to byte-twin; it was 1 of 4 candidates) and
 * forced to return 0. SETTER (clears the game-start lower validator byte, as
 * independently proven in D&D's standalone-start path):
 * 0x47c348 `mov r3,#1; strb r3,[r4,#5]`
 * -> `mov r3,#0`, inside the setter function twin (chunkfind 0x47c0b4 of D&D
 * sub_4d08cc); the `strb r3,[r4,#5]` signature matches D&D's 0x4d0b60 exactly.
 * The D&D repair-sequence stub is held out until a boot shows the latch patch alone
 * is insufficient (forcing the latch to 0 already exits the boot while-loop).
 *
 * Kong ServoMotor registry race — a valid node-10 factory block enables the three
 * playfield ServoMotors. Their constructor sub_7a9ec grows the global pointer
 * vector at 0x8a0a0c through sub_7aba8 while five registered callbacks may iterate
 * it concurrently. The stock reallocation path frees the old pointer buffer before
 * publishing the replacement, leaving a callback to load from freed storage
 * (observed as r0=0 and `ldrb r3,[r0,#0x3c]` at 0x7a6bc).
 *
 * Static initializer sub_7ac94 runs before it registers any of those callbacks at
 * 0x7acc8 and later. Replace its empty-vector setup with one 24-byte allocation,
 * enough for all six verified ServoMotor constructor callsites (three playfield,
 * three topper). Every later insertion therefore takes the no-reallocation path,
 * preserving construction, calibration, dirty flags and servo updates without a
 * concurrent publication window. The replaced __cxa_atexit registration would
 * only free this pointer array, so the 24-byte allocation intentionally lives for
 * the guest process lifetime. Each word below is from KING_KONG_LE/0.97.0 and
 * remains fail-closed on an exact-byte mismatch. */
static const machine_word_patch_t king_kong_le_0_97_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",  0x47b288ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_error_setter", 0x47c348ULL, 0xe3a03001u, 0xe3a03000u},
    {"kong_servo_registry_reserve_1", 0x7aca0ULL, 0xe30a1b10u, 0xe3a00018u},
    {"kong_servo_registry_reserve_2", 0x7aca4ULL, 0xe30c2e14u, 0xebfe6b42u},
    {"kong_servo_registry_reserve_3", 0x7aca8ULL, 0xe1a00004u, 0xe5840000u},
    {"kong_servo_registry_reserve_4", 0x7acacULL, 0xe3401007u, 0xe5840004u},
    {"kong_servo_registry_reserve_5", 0x7acb0ULL, 0xe3402080u, 0xe2800018u},
    {"kong_servo_registry_reserve_6", 0x7acb4ULL, 0xe3a05000u, 0xe5840008u},
    {"kong_servo_registry_reserve_7", 0x7acb8ULL, 0xe5845000u, 0xe3a05000u},
    {"kong_servo_registry_reserve_8", 0x7acbcULL, 0xe5845004u, 0xe320f000u},
    {"kong_servo_registry_reserve_9", 0x7acc0ULL, 0xe5845008u, 0xe320f000u},
    {"kong_servo_registry_reserve_10", 0x7acc4ULL, 0xebfe6c87u, 0xe320f000u},
};

/* Radium's shared NetInterlockSwitchOverlay can snapshot registration state
 * before conagent exists. Normal local-IC policy pins registration and
 * availability for the session, so suppress its arg-0 (not-registered) and
 * arg-1 (offline) notification arms. The explicit IC-offline runtime mode
 * skips these targeted patches. Full-body twin of Deadpool LE
 * 1.16.0 game_base + 0x39b68c; both words were verified in this ELF. */
static const machine_word_patch_t king_kong_le_0_97_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x5ec6fcULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x5ec708ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t king_kong_le_0_97_0_patch_profile = {
    .factory_config_bl_sites = king_kong_le_0_97_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(king_kong_le_0_97_0_factory_config_bl_sites) /
                                    sizeof(king_kong_le_0_97_0_factory_config_bl_sites[0]),
    .runtime_word_patches = king_kong_le_0_97_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(king_kong_le_0_97_0_runtime_word_patches) /
                                sizeof(king_kong_le_0_97_0_runtime_word_patches[0]),
    .local_ic_word_patches = king_kong_le_0_97_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(king_kong_le_0_97_0_local_ic_word_patches) /
                                 sizeof(king_kong_le_0_97_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided Setup completion marker — writer twin sub_436fa0 (BN-confirmed: writes
 * {state, complete=2, ~cksum16_le} to EEPROM slave 0x50 offset 0x140, 4 bytes via
 * sub_685640) — same slave/offset/shape as Godzilla/D&D, so the field layout is
 * reused as-is. Repairs a stuck {state, 1, cksum} -> {state, 2, cksum}. */
static const machine_eeprom_marker_repair_t king_kong_le_0_97_0_eeprom_marker_repairs[] = {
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

/* Radium::Text vtable slot 41 and Render prologue, verified against the
 * KING_KONG_LE/0.97.0 game ELF. */
static const machine_radium_text_profile_t king_kong_le_0_97_0_radium_text = {
    .render_va = 0x639800ULL,
    .vtable_address_point_va = 0x80b5e0ULL,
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

/* Exact queue allocation/insert/remove/worker proof: STARTUP_READINESS.md. */
static const machine_event_queue_profile_t king_kong_le_0_97_0_event_queue = {
    .queue_state_va = 0x8ebc88ULL,
    .queue_state_size = 0xd8, /* Minimum span through the free pointer. */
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
    .verified = 0x1,
};

/* Exact-image static startup witnesses; qualification is recorded in STARTUP_READINESS.md.
 * See STARTUP_READINESS.md. Completion requires witnessed normal return. */
static const machine_startup_profile_t king_kong_le_0_97_0_startup = {
    .game_sha256 = "61c9a8162f4ab4c2f407a8e8106abda50e8da41f38d146208ae8bba491727b34",
    .initialization_entry_va = 0x4dace4ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x4fbbe4ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x598b18ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x598d50ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x605cc4ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x8cb93cULL,
    .node_state_va = 0x8cba20ULL,
    .boot_complete_va = 0x8cac14ULL,
    .factory_bitmap_pointer_va = 0x8c24c8ULL,
    .bitmap_size = 5,
    .verified = 1,
};

const machine_profile_t king_kong_le_0_97_0_profile = {
    .profile_id = "KING_KONG_LE/0.97.0",
    .startup = &king_kong_le_0_97_0_startup,
    .event_queue = &king_kong_le_0_97_0_event_queue,
    .game_id = "KING_KONG_LE",
    .game_version = "0.97.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "KING_KONG_LE 0.97.0",
    .game_dir_name = "king_kong_le",
    .stern_model_code = "Z7",            /* from boot broadcast 000000-Z7-… (factory serial; reconfirm if a registered run appears) */
    .stern_game_number = "500-55Z7-01",
    .machine_configuration_code = "Z7",  /* machine_configuration_number=000000-Z7-FFFFFFFFFFFF */
    .netbridge_version = "0.5.0",        /* /usr/local/spike/netbridge-0_5_0.hex (identical to GZ/D&D) */
    .node_firmware_version = "1.33.0",   /* node .hex suffix family (…-1_33_0.hex) */
    .switches = king_kong_le_0_97_0_switches,
    .switch_count = sizeof(king_kong_le_0_97_0_switches) /
                    sizeof(king_kong_le_0_97_0_switches[0]),
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = king_kong_le_0_97_0_drivers,
    .driver_count = sizeof(king_kong_le_0_97_0_drivers) /
                    sizeof(king_kong_le_0_97_0_drivers[0]),
    .lamps = king_kong_le_0_97_0_lamps,
    .lamp_count = sizeof(king_kong_le_0_97_0_lamps) /
                  sizeof(king_kong_le_0_97_0_lamps[0]),
    .switch_anchors = &king_kong_le_0_97_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &king_kong_le_0_97_0_frame_timer,
    .radium_text = &king_kong_le_0_97_0_radium_text,
    .nodebus = &king_kong_le_0_97_0_nodebus,
    .patches = &king_kong_le_0_97_0_patch_profile,
    .eeprom_marker_repairs = king_kong_le_0_97_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(king_kong_le_0_97_0_eeprom_marker_repairs) /
                                  sizeof(king_kong_le_0_97_0_eeprom_marker_repairs[0]),
    .start_diag = NULL,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
