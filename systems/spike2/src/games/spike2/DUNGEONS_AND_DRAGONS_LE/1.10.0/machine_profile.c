#include "games/spike2/DUNGEONS_AND_DRAGONS_LE/1.10.0/machine_profile.h"

/* Dungeons & Dragons LE 1.10.0 (SHA-256 1027ea20da4dec15c22e0898368f0818dda9536d5875c7e22b0b216972da174e).
 * Version port from the imported 1.1.0 binary matching the committed 1.01.0
 * profile. ARM32 non-PIE, Binary Ninja base 0x8000; all addresses below are
 * ELF virtual addresses (runtime image base zero), as emitted by tools/portgen. Core function
 * twins were checked by full masked body and data anchors read from matching
 * instructions in the target. The imported root carries node firmware 1.37.0.
 * Headless boots with the optional topper on and off have passed; physical
 * board identity and physical motion timing remain unverified. Dragon
 * position/status behavior is verified by the separate service audit. */

/* Switch inventory. Names + manual_ids from tools/profilegen/build_inventory.py
 * (armhf master/object tables). The inherited 1.01.0 channel/bit_idx and
 * sw_id_runtime mapping was first reconciled against a 1.01.0 live dump: all
 * 85 earlier rows joined 1:1. A 1.10.0 live switch-array read with the topper
 * enabled then joined all 88 profiled rows (0 mismatches), including three new
 * topper inputs. The tool
 * numbered playfield boards 9/10/11, but the runtime array indexes by NODE slot
 * 8/9/10 (matching the physical {0,1,4,7,8,9,10} topology) — corrected here (cabinet 0/1
 * unchanged). channel = node slot; sw_id_runtime = live array index. Of the
 * 104 switch master records, 88 are profiled; the 16 node-4 QR reader status
 * inputs are omitted. CPU DIP inputs C1..C8 are included on node 0. "Magnet
 * Virtual CB" manual_id blanked (tool emitted a spurious dup of Dragon LR Home). */
static const machine_switch_t dungeons_and_dragons_le_1_10_0_switches[] = {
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
    {"40", "8-SW-10", "Dragon Target Left", 8, 10, 46},
    {"41", "8-SW-11", "Dragon Target Center", 8, 11, 47},
    {"42", "8-SW-12", "Dragon Target Right", 8, 12, 48},
    {"37", "8-SW-13", "Left Eject", 8, 13, 49},
    {"24", "8-SW-15", "Up Right Flipper EOS", 8, 15, 50},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 51},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 52},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 53},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 54},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 55},
    {"30", "8-SW-21", "Hidden Passage", 8, 21, 56},
    {"31", "8-SW-22", "Secret Door Target", 8, 22, 57},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 58, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 59, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "Up Right Flipper Button", 8, 26, 60, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT},
    {"13", "8-SW-27", "Shooter Lane-Upper", 8, 27, 61},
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
    {"77", "9-SW-0", "Left Orbit", 9, 0, 73},
    {"78", "9-SW-1", "Left Loop", 9, 1, 74},
    {"79", "9-SW-2", "Right Loop", 9, 2, 75},
    {"80", "9-SW-3", "Top Right Orbit", 9, 3, 76},
    {"65", "9-SW-8", "Dungeon Left Target", 9, 8, 77},
    {"66", "9-SW-9", "Dungeon Right Target", 9, 9, 78},
    {"68", "9-SW-11", "Critical Hit Target", 9, 11, 79},
    {"70", "9-SW-13", "Spinner Opto", 9, 13, 80},
    {"71", "9-SW-14", "Top VUK", 9, 14, 81},
    {"72", "9-SW-15", "Dragon Jaw", 9, 15, 82},
    {"48", "9-SW-16", "Dragon Hold Stack", 9, 16, 83},
    {"56", "9-SW-17", "Dungeon Opto-Upper", 9, 17, 84},
    {"57", "9-SW-18", "Dungeon Opto-Lower", 9, 18, 85},
    {"58", "9-SW-19", "Cube Enter Opto", 9, 19, 86},
    {"59", "9-SW-20", "Bottom Right Orbit Opto", 9, 20, 87},
    {"60", "9-SW-21", "Center Ramp Opto", 9, 21, 88},
    {"61", "9-SW-22", "Right Ramp Opto", 9, 22, 89},
    {"62", "9-SW-23", "Left Ramp Opto", 9, 23, 90},
    {"44", "9-SW-28", "Dragon Hold 1", 9, 28, 91},
    {"45", "9-SW-29", "Dragon Hold 2", 9, 29, 92},
    {"46", "9-SW-30", "Dragon Hold 3", 9, 30, 93},
    {"47", "9-SW-31", "Dragon Hold 4", 9, 31, 94},
    {"50", "10-SW-0", "Dragon LR Away", 10, 0, 95},
    {"51", "10-SW-1", "Dragon LR Home", 10, 1, 96},
    {"52", "10-SW-2", "Dragon UD Home", 10, 2, 97},
    {"", "9-SW-32", "Magnet Virtual CB", 9, 32, 98},
    {"", "9-SW-63", "Virtual Up Post Reflex", 9, 63, 99},
    {"", "10-SW-11", "Dragon LR Reset Detected", 10, 11, 100},
    {"", "10-SW-15", "Dragon UD Reset Detected", 10, 15, 101},
    /* The 1.10.0 firmware table lists tool board 10 bits 4/5/6 after the
     * Dragon's tool board 9 bits. The manual identifies tool 10's optional
     * topper as physical node 12. Live array entries 102/103/104 confirm
     * channel 12 bits 4/5/6. */
    {"T1", "12-SW-4", "Topper Gold", 12, 4, 102},
    {"T2", "12-SW-5", "Topper Teeth", 12, 5, 103},
    {"T3", "12-SW-6", "Topper Closed", 12, 6, 104},
};

/* Switch functions are exact 1.01.0 twins (14/14 and 103/103 instructions).
 * The data cells are formed at the same offsets in both twins. Structural stride
 * and inventory carry from the live-reconciled earlier profile. All 88
 * profiled entries joined the target 1.10.0 array with zero mismatches. */
static const machine_switch_anchors_t dungeons_and_dragons_le_1_10_0_switch_anchors = {
    .switch_array_ptr_va = 0x80133cULL,
    .switch_count_ptr_va = 0x8464d4ULL,
    .channel_idle_base_va = 0x801360ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x41bd78ULL,
    .translate_switch_va = 0x41c914ULL,
    .switch_ok_gate_va = 0,
};

static const machine_frame_timer_profile_t
dungeons_and_dragons_le_1_10_0_frame_timer = {
    .callback_va = 0x49faa4ULL,
    .callback_argument_va = 0x802a38ULL,
    .verified = 1,
};

static const machine_radium_text_profile_t
dungeons_and_dragons_le_1_10_0_radium_text = {
    .render_va = 0x56d054ULL,
    .vtable_address_point_va = 0x70b688ULL,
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

/* Stern's LE/Premium manual lists node 7 as the LE backbox LED board and
 * optional topper node 12. The prior 1.01.0 profile omitted node 7; the
 * target probes it, and Deadpool/John Wick use the same LPC1313 WS2812 role
 * for their backbox LED node. Node 12 remains conditional pending its board
 * identity qualification; optional enumeration has passed in emulation. */
static const machine_nodebus_slot_t dungeons_and_dragons_le_1_10_0_nodebus_slots[] = {
    {0,  0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4,  0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {7,  0x2C40102Bu, NODEBUS_SLOT_ROLE_WS2812NODE},
    {8,  0x2C40102Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9,  0x2C40102Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
};

/* D&D LE 1.10.0 descriptor RVA 0x756eb0 selects type 14: registry RVA
 * 0x7570e0 names coil4node, part 520-5329-XX. The LPC1313 identity remains
 * unqualified; WS2812 below is a legacy compatibility placeholder, not the
 * verified family. Changing it also changes the missing-image-ID FE clock
 * fallback, so family/model qualification must replace that coupling. The
 * opt-in package adds 42 outputs and three position inputs. */
static const machine_nodebus_optional_slot_t
dungeons_and_dragons_le_1_10_0_optional_nodebus_slots[] = {
    {
        .slot = {12, 0x2C40102Bu, NODEBUS_SLOT_ROLE_WS2812NODE},
        .package_id = "dnd_mimic_topper",
        .label = "Mimic Chest Topper",
        .enable_config_key = "nodebus_dnd_topper",
        .enabled_by_default = 0,
        .feature = NODEBUS_OPTIONAL_FEATURE_TOPPER,
        .identity = NODEBUS_OPTIONAL_IDENTITY_NONE,
        .factory = NODEBUS_OPTIONAL_FACTORY_NONE,
        .signing = NODEBUS_OPTIONAL_SIGNING_ZERO,
        .output_index_mask = 0x00ffu,
    },
};

/* The 28 chip IDs match the earlier image exactly at the relocated table.
 * The status classifier changed one instruction outside its guarded patch site;
 * chunk voting found the owner (7/8 windows) and the site still reads mov r3,#7.
 * Runtime node records and slot-specific firmware echoes remain for live audit. */
/* TODO(PROPAGATE nodebus.factory_blocks): added 2026-09-01 (d3ed5606);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
/* Exact emulated lamp applications; original master lamp coordinates require
 * LPC1313 above channel 63. Low-channel slots retain the existing LPC1112/101
 * choice. This records compatibility, not fitted silicon; unlisted families
 * remain unqualified. See docs/platforms/spike/lighting-firmware.md. */
static const machine_nodebus_lighting_application_t dungeons_and_dragons_le_1_10_0_nodebus_lighting[] = {
    {1, "9e6d1e5c1d8abcf008a8301fdb80069f342025d5323dd7149ee1dd735e3791a5"},
    {8, "5d04f8a1cb23ce090267484d41ad5ba94ee617e8271387dc38a749da26d445ad"},
    {9, "5d04f8a1cb23ce090267484d41ad5ba94ee617e8271387dc38a749da26d445ad"},
    /* Supplied WS-only application; optional presence is unchanged. */
    {7, "e84321105388566b5d5b28555246d92d802e1c7ac3dcdb8368baf75e47c66eac"},
};

static const machine_nodebus_profile_t dungeons_and_dragons_le_1_10_0_nodebus = {
    .lighting_applications = dungeons_and_dragons_le_1_10_0_nodebus_lighting,
    .lighting_application_count = sizeof(dungeons_and_dragons_le_1_10_0_nodebus_lighting) / sizeof(dungeons_and_dragons_le_1_10_0_nodebus_lighting[0]),
    /* 0x5c4b00 clears 32 counters; 0x5c3f5c increments by node; the
     * 0xff reply validator at 0x5ca990 compares and resets each cell. */
    .node_send_counter_va       = 0x886e90ULL,
    .node_status_ok_patch_va     = 0x289900ULL,
    .lpc_chip_vtable_va          = 0x6b3a70ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x25, /* 37 -> 1.37.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = dungeons_and_dragons_le_1_10_0_nodebus_slots,
    .populated_slot_count = sizeof(dungeons_and_dragons_le_1_10_0_nodebus_slots) /
                            sizeof(dungeons_and_dragons_le_1_10_0_nodebus_slots[0]),
    .optional_slots = dungeons_and_dragons_le_1_10_0_optional_nodebus_slots,
    .optional_slot_count = sizeof(dungeons_and_dragons_le_1_10_0_optional_nodebus_slots) /
                           sizeof(dungeons_and_dragons_le_1_10_0_optional_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-key query 0x4c0634 is a 20/20 full-body twin of 1.01.0's query.
 * blscan reproduced all five earlier committed callsites and found these five
 * target sites; each expected word was read from the 1.10.0 ELF. */
static const machine_bl_patch_t dungeons_and_dragons_le_1_10_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x21cfb8ULL, 0xeb0a8d9du},
    {"factory_key_gate_2", 0x29032cULL, 0xeb08c0c0u},
    {"factory_key_gate_3", 0x442200ULL, 0xeb01f90bu},
    {"factory_key_gate_4", 0x49c384ULL, 0xeb0090aau},
    {"factory_key_gate_5", 0x528a8cULL, 0xebfe5ee8u},
};

/* The boot gate twins exactly (44/44). Its call at +0x18 selects the new
 * validation error latch; the repair-sequence candidate is the same +0x9f4
 * offset, and the setter owner won 9/10 interior windows. All four guarded
 * words below match the reference opcodes at their target RVAs. */
static const machine_word_patch_t dungeons_and_dragons_le_1_10_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",    0x5014a0ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1",  0x501e94ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x501e98ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter",   0x502560ULL, 0xe3a03001u, 0xe3a03000u},
};

/* Local-IC notification owner is a 42/42 full-body twin. Image-cache worker,
 * preload indexer, idle reclaim, and PNG inflater are exact twins of Deadpool
 * LE 1.16.0 (436/436, 293/293, 15/15, 72/72 respectively). Target patch
 * sites preserve their expected words. The prewarm path and PNG decoder
 * isolation need a retained 1.10.0 runtime capture before qualification. */
static const machine_word_patch_t dungeons_and_dragons_le_1_10_0_local_ic_word_patches[] = {
    {"image_cache_idle_retention", 0x29695cULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x29a40cULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error",     0x29a410ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker",  0x297650ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf",   0x5e0720ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf",  0x5e0758ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x4eaf4cULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x4eaf58ULL, 0x03a04080u, 0x03a04000u},
    /* A cold-boot data_retrieve completes after the first occupied-slot check.
     * The game's action-0x35 parser caches the payload but never revisits that
     * slot, so the selector shows a new character and can overwrite the save.
     * After the parser inserts a reply, refresh all four player slot sets.
     * 0x17714..0x17744 is verified zero padding in the executable PT_LOAD of
     * this exact LE 1.10.0 image; every word is guarded by the patch engine. */
    {"dnd_reload_2fc9a8", 0x2fc9a8ULL, 0xeaffffaau, 0xeaf46b59u},
    {"dnd_reload_17714", 0x17714ULL, 0x00000000u, 0xe92d407fu},
    {"dnd_reload_17718", 0x17718ULL, 0x00000000u, 0xe3a00007u},
    {"dnd_reload_1771c", 0x1771cULL, 0x00000000u, 0xeb016da6u},
    {"dnd_reload_17720", 0x17720ULL, 0x00000000u, 0xe1a04000u},
    {"dnd_reload_17724", 0x17724ULL, 0x00000000u, 0xe3a05001u},
    {"dnd_reload_17728", 0x17728ULL, 0x00000000u, 0xe1a00004u},
    {"dnd_reload_1772c", 0x1772cULL, 0x00000000u, 0xe1a01005u},
    {"dnd_reload_17730", 0x17730ULL, 0x00000000u, 0xeb02dfecu},
    {"dnd_reload_17734", 0x17734ULL, 0x00000000u, 0xe2855001u},
    {"dnd_reload_17738", 0x17738ULL, 0x00000000u, 0xe3550005u},
    {"dnd_reload_1773c", 0x1773cULL, 0x00000000u, 0xbafffff9u},
    {"dnd_reload_17740", 0x17740ULL, 0x00000000u, 0xe8bd407fu},
    {"dnd_reload_17744", 0x17744ULL, 0x00000000u, 0xea0b9443u},
};

static const machine_patch_profile_t dungeons_and_dragons_le_1_10_0_patch_profile = {
    .factory_config_bl_sites = dungeons_and_dragons_le_1_10_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(dungeons_and_dragons_le_1_10_0_factory_config_bl_sites) /
                                    sizeof(dungeons_and_dragons_le_1_10_0_factory_config_bl_sites[0]),
    .runtime_word_patches = dungeons_and_dragons_le_1_10_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(dungeons_and_dragons_le_1_10_0_runtime_word_patches) /
                                sizeof(dungeons_and_dragons_le_1_10_0_runtime_word_patches[0]),
    .local_ic_word_patches = dungeons_and_dragons_le_1_10_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(dungeons_and_dragons_le_1_10_0_local_ic_word_patches) /
                                 sizeof(dungeons_and_dragons_le_1_10_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided Setup writer is an exact 24/24 twin at 0x26b6a0; marker format carries. */
static const machine_eeprom_marker_repair_t dungeons_and_dragons_le_1_10_0_eeprom_marker_repairs[] = {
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

/* Device-table base is formed at the same offset in a 9/9 reference twin.
 * A live 1.10.0 read confirmed all eight rows, names, object pointers, and
 * count bytes: Trough=5 and Dragon Lock=3 at rest. The API supports a partial
 * device-only diagnostic; unverified phase, personality, and installed-ball
 * cells remain zero and therefore are not reported as valid fields. */
static const char *const dungeons_and_dragons_le_1_10_0_device_names[] = {
    "TROUGH", "AUTO PLUNGER", "TOP VUK", "LEFT EJECT",
    "DRAGON LOCK", "DRAGON JAM", "VAPOR BALLS REMOVED",
    "DRAGON LOCK LOADER",
};

static const machine_start_diag_profile_t dungeons_and_dragons_le_1_10_0_start_diag = {
    .phase_mask_va = 0,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0,
    .device_table_va = 0x7344dcULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 8,
    .device_names = dungeons_and_dragons_le_1_10_0_device_names,
    .device_name_count = sizeof(dungeons_and_dragons_le_1_10_0_device_names) /
                         sizeof(dungeons_and_dragons_le_1_10_0_device_names[0]),
    /* TODO(PROPAGATE start_diag.device_tick_va): added 2026-07-20;
     * derived for GODZILLA_LE/1.14.0; derive here when this binary is next open. */
    .device_tick_va = 0,
    .verified = 1,
};

/* Exact 1.10.0 scheduler: allocator 0x259070 clears 0x140-byte entries;
 * insertion 0x258d24 and membership 0x259790 establish head/current/tail/free
 * and the previous/next links. Yield 0x259290 stores signed ticks at +0x88.
 * Expose only the verified readable prefix through the free-list pointer. */
static const machine_event_queue_profile_t dungeons_and_dragons_le_1_10_0_event_queue = {
    .queue_state_va = 0x7f0448ULL,
    .queue_state_size = 0xd8,
    .head_ptr_off = 0x00,
    .current_ptr_off = 0x04,
    .tail_ptr_off = 0xd0,
    .free_ptr_off = 0xd4,
    .entry_size = 0x140,
    .entry_id_off = 0x00,
    .entry_flags_off = 0x02,
    .entry_previous_off = 0x80,
    .entry_next_off = 0x84,
    .entry_ticks_off = 0x88,
    .verified = 1,
};

/* 0x440104 reads this byte; the device-reconcile task 0x43c5f8 writes 1
 * after its device loop. It does not mean the scheduler is idle and remains
 * set across warm reinitialization. See the per-title audit for task gates. */
static const machine_profile_probe_t dungeons_and_dragons_le_1_10_0_probes[] = {
    {
        .tag = "ball_devices_ready",
        .root_va = 0x843832ULL,
        .width = 1,
    },
    /* Device 5 descriptor points to its persisted state. Reconciliation
     * 0x43c5f8 and switch handler 0x43f2bc update accounted balls at +0x1a. */
    {
        .tag = "dragon_lock_accounted",
        .root_va = 0x7345a4ULL,
        .offsets = {0, 0x1a},
        .dereference_count = 1,
        .width = 1,
    },
};

static const machine_profile_probe_profile_t dungeons_and_dragons_le_1_10_0_probe_profile = {
    .probes = dungeons_and_dragons_le_1_10_0_probes,
    .probe_count = sizeof(dungeons_and_dragons_le_1_10_0_probes) /
                   sizeof(dungeons_and_dragons_le_1_10_0_probes[0]),
    .verified = 1,
};

/* Power-on rest state (operator-confirmed ground truth). D&D is an 8-ball game
 * (installed=8) with a 6-position trough; at rest the 8 balls sit as 5 in the
 * trough (Trough 1-5; Trough 6 is force-OPEN, see rest_open below) + 3 in the
 * Dragon Hold lock (1/2/3). Also at rest: the Dragon is at LR Home (51), and the
 * DIP bank reads on. Summed ball devices = trough(5) + lock(3) = 8 -> the ball
 * manager reconciles + reaches STABLE. Keep Dragon Hold 4 ("47"), the Stack/jam
 * detector ("48"), and Trough Jam ("21") OPEN — holding a jam detector faults.
 * VPX table ownership overrides these when a table is connected.
 * Live 1.10.0 guest entries confirm raw-closed Dragon Hold 1-3 and Dragon LR
 * Home plus raw-open Trough 6 and Shooter Lane. The DIP bank is on node 0
 * (CPU-SPI) and still needs a corresponding live guest-state check. */
static const char *const dungeons_and_dragons_le_1_10_0_rest_closed_switch_ids[] = {
    "44",  /* Dragon Hold 1 (9-SW-28, sw_id 91) */
    "45",  /* Dragon Hold 2 (9-SW-29, sw_id 92) */
    "46",  /* Dragon Hold 3 (9-SW-30, sw_id 93) — 3rd resting lock ball */
    "51",  /* Dragon LR Home (10-SW-1, sw_id 96) */
    "C1", "C2", "C3", "C4", "C5", "C6", "C7", "C8",  /* DIP bank (0-SW-0..7) on at rest */
    NULL,
};

/* Force-open at rest, overriding the generic Trough<n> hold rule. */
static const char *const dungeons_and_dragons_le_1_10_0_rest_open_switch_ids[] = {
    "15",  /* Trough 6 (8-SW-32, sw_id 66) — empty; that ball rests in the Dragon Hold */
    NULL,
};

/* Driver/coil inventory. Names/manual_ids/dr_idx from build_inventory.py; the
 * playfield SLOT is corrected the same way as the switches — the tool numbered the
 * pinnode boards 9/10, but the runtime fires coils on node slots 8/9 (verified: the
 * nodebus 0x41 decode shows Left/Right Slingshot firing as 8-DR-3 / 8-DR-2, i.e.
 * tool slot 9 -> node 8; cabinet slot 1 unchanged). dr_idx is the on-node index
 * (unchanged). The node-10 Dragon stepper driver is not in the object array (like
 * Godzilla's building steppers) — a follow-up if the Dragon mech needs it. */
static const machine_driver_t dungeons_and_dragons_le_1_10_0_drivers[] = {
    {"1", "8-DR-1", "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6", "Shield", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7", "Up Right Flipper", 8, 7, MACHINE_DRIVER_COIL},
    {"10", "8-DR-8", "Left Eject", 8, 8, MACHINE_DRIVER_COIL},
    {"11", "9-DR-6", "Up Post", 9, 6, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3", "Dragon VUK", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-0", "Diverter", 9, 0, MACHINE_DRIVER_COIL},
    {"14", "9-DR-5", "Up/Down Ramp", 9, 5, MACHINE_DRIVER_COIL},
    {"15", "9-DR-2", "Magnet", 9, 2, MACHINE_DRIVER_MAGNET},
    {"16", "9-DR-7", "Dungeon", 9, 7, MACHINE_DRIVER_COIL},
    {"18", "9-DR-8", "Top VUK", 9, 8, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2", "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
    /* Node-10 SPI steppers (the Dragon mech), analogous to Godzilla's building
     * steppers: not in the object array, added from the service manual. dr_idx ==
     * the wire channel byte in the 0x31 move / 0x32 config / 0x34 home frames
     * (runtime decode confirms 10-DR-0 / 10-DR-1). kind=SERVO routes them to the
     * Servos tab. Part 520-5781-02; MTR-A=Lt/Rt (CN1, channel 0, reset sw "Dragon
     * LR Reset Detected"), MTR-B=Up/Dn (CN3, channel 1, "Dragon UD Reset Detected").
     * Numeric IDs 401/402 are host-side IDs for the motor output ABI; the
     * manual's A/B labels are retained in the addresses. */
    {"401", "10-MTR-A", "Dragon Lt/Rt Stepper", 10, 0, MACHINE_DRIVER_SERVO},
    {"402", "10-MTR-B", "Dragon Up/Dn Stepper", 10, 1, MACHINE_DRIVER_SERVO},
    /* The optional node-12 motor-block traffic configures motor selector 2
     * (0x51) and polls its position (0x52). This row makes subsequent motion
     * visible to the host; 403 is a synthetic output ID. Physical motor
     * calibration remains subject to a topper-equipped capture. */
    {"403", "12-MOTOR-2", "Mimic Chest Topper Motor", 12, 2, MACHINE_DRIVER_MOTOR},
};

/* Lamp inventory from build_inventory.py (firmware master/object tables),
 * corrected from tool groups 8/9/10 to physical nodes 7/8/9. The manual and
 * runtime census put the speaker strip on node 7, two core-driver boards on
 * 8/9, and the Dragon stepper on 10. The prior profile left the lamp mapping
 * unverified and would route playfield lamps to the stepper. Topper rows below
 * come from the separate firmware object table and map tool 10 to node 12. */
static const machine_lamp_t dungeons_and_dragons_le_1_10_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    /* Master records 39..41 select node 1 LP-9..11. The lamp object table
     * at ELF VA 0x757be8 gives all three the shared test-group number 1400.
     * Use distinct host IDs within KIKI_OUTPUT_LEVEL_LAMPS (1024); existing
     * IDs stay stable. These are output mappings, not a fitted-hardware claim. */
    {"350", "1-LP-9",  "Shooter Knob-R", 1, 9, MACHINE_LAMP_RGB_R},
    {"351", "1-LP-10", "Shooter Knob-G", 1, 10, MACHINE_LAMP_RGB_G},
    {"352", "1-LP-11", "Shooter Knob-B", 1, 11, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-47",  "Left Outlane", 8, 47, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-48",  "Left Return Lane", 8, 48, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-51",  "Right Return Lane", 8, 51, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-52",  "Right Outlane", 8, 52, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-49",  "Shield", 8, 49, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-50",  "Shoot Again", 8, 50, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-41",  "White 1-R", 8, 41, MACHINE_LAMP_RGB_R},
    {"23", "8-LP-42",  "White 1-G", 8, 42, MACHINE_LAMP_RGB_G},
    {"24", "8-LP-43",  "White 1-B", 8, 43, MACHINE_LAMP_RGB_B},
    {"25", "8-LP-8",  "Orange 2-R", 8, 8, MACHINE_LAMP_RGB_R},
    {"26", "8-LP-9",  "Orange 2-G", 8, 9, MACHINE_LAMP_RGB_G},
    {"27", "8-LP-10",  "Orange 2-B", 8, 10, MACHINE_LAMP_RGB_B},
    {"28", "8-LP-44",  "Greenest-R", 8, 44, MACHINE_LAMP_RGB_R},
    {"29", "8-LP-45",  "Greenest-G", 8, 45, MACHINE_LAMP_RGB_G},
    {"30", "8-LP-46",  "Greenest-B", 8, 46, MACHINE_LAMP_RGB_B},
    {"31", "8-LP-11",  "Blue 2-R", 8, 11, MACHINE_LAMP_RGB_R},
    {"32", "8-LP-12",  "Blue 2-G", 8, 12, MACHINE_LAMP_RGB_G},
    {"33", "8-LP-13",  "Blue 2-B", 8, 13, MACHINE_LAMP_RGB_B},
    {"34", "8-LP-38",  "Blue 1-R", 8, 38, MACHINE_LAMP_RGB_R},
    {"35", "8-LP-39",  "Blue 1-G", 8, 39, MACHINE_LAMP_RGB_G},
    {"36", "8-LP-40",  "Blue 1-B", 8, 40, MACHINE_LAMP_RGB_B},
    {"37", "8-LP-35",  "West Gate-R", 8, 35, MACHINE_LAMP_RGB_R},
    {"38", "8-LP-36",  "West Gate-G", 8, 36, MACHINE_LAMP_RGB_G},
    {"39", "8-LP-37",  "West Gate-B", 8, 37, MACHINE_LAMP_RGB_B},
    {"40", "8-LP-14",  "Dark Hold-R", 8, 14, MACHINE_LAMP_RGB_R},
    {"41", "8-LP-15",  "Dark Hold-G", 8, 15, MACHINE_LAMP_RGB_G},
    {"42", "8-LP-16",  "Dark Hold-B", 8, 16, MACHINE_LAMP_RGB_B},
    {"43", "8-LP-17",  "Orange 1-R", 8, 17, MACHINE_LAMP_RGB_R},
    {"44", "8-LP-18",  "Orange 1-G", 8, 18, MACHINE_LAMP_RGB_G},
    {"45", "8-LP-19",  "Orange 1-B", 8, 19, MACHINE_LAMP_RGB_B},
    {"46", "8-LP-20",  "White 2-R", 8, 20, MACHINE_LAMP_RGB_R},
    {"47", "8-LP-21",  "White 2-G", 8, 21, MACHINE_LAMP_RGB_G},
    {"48", "8-LP-22",  "White 2-B", 8, 22, MACHINE_LAMP_RGB_B},
    {"49", "8-LP-23",  "Kobold Mining Town-R", 8, 23, MACHINE_LAMP_RGB_R},
    {"50", "8-LP-24",  "Kobold Mining Town-G", 8, 24, MACHINE_LAMP_RGB_G},
    {"51", "8-LP-25",  "Kobold Mining Town-B", 8, 25, MACHINE_LAMP_RGB_B},
    {"52", "8-LP-26",  "Purple 2-R", 8, 26, MACHINE_LAMP_RGB_R},
    {"53", "8-LP-27",  "Purple 2-G", 8, 27, MACHINE_LAMP_RGB_G},
    {"54", "8-LP-28",  "Purple 2-B", 8, 28, MACHINE_LAMP_RGB_B},
    {"55", "8-LP-32",  "Arabel-R", 8, 32, MACHINE_LAMP_RGB_R},
    {"56", "8-LP-33",  "Arabel-G", 8, 33, MACHINE_LAMP_RGB_G},
    {"57", "8-LP-34",  "Arabel-B", 8, 34, MACHINE_LAMP_RGB_B},
    {"58", "8-LP-29",  "Purple 1-R", 8, 29, MACHINE_LAMP_RGB_R},
    {"59", "8-LP-30",  "Purple 1-G", 8, 30, MACHINE_LAMP_RGB_G},
    {"60", "8-LP-31",  "Purple 1-B", 8, 31, MACHINE_LAMP_RGB_B},
    {"62", "8-LP-56",  "New Character 1", 8, 56, MACHINE_LAMP_FEATURE},
    {"63", "8-LP-64",  "New Character 2", 8, 64, MACHINE_LAMP_FEATURE},
    {"64", "8-LP-91",  "New Character 3", 8, 91, MACHINE_LAMP_FEATURE},
    {"66", "8-LP-57",  "Ritual", 8, 57, MACHINE_LAMP_FEATURE},
    {"67", "8-LP-65",  "Undermountain", 8, 65, MACHINE_LAMP_FEATURE},
    {"68", "8-LP-95",  "Rescue King", 8, 95, MACHINE_LAMP_FEATURE},
    {"69", "8-LP-66",  "Blue 3-R", 8, 66, MACHINE_LAMP_RGB_R},
    {"70", "8-LP-67",  "Blue 3-G", 8, 67, MACHINE_LAMP_RGB_G},
    {"71", "8-LP-68",  "Blue 3-B", 8, 68, MACHINE_LAMP_RGB_B},
    {"72", "8-LP-61",  "Dragonspear Castle-R", 8, 61, MACHINE_LAMP_RGB_R},
    {"73", "8-LP-62",  "Dragonspear Castle-G", 8, 62, MACHINE_LAMP_RGB_G},
    {"74", "8-LP-63",  "Dragonspear Castle-B", 8, 63, MACHINE_LAMP_RGB_B},
    {"75", "8-LP-58",  "Orange 3-R", 8, 58, MACHINE_LAMP_RGB_R},
    {"76", "8-LP-59",  "Orange 3-G", 8, 59, MACHINE_LAMP_RGB_G},
    {"77", "8-LP-60",  "Orange 3-B", 8, 60, MACHINE_LAMP_RGB_B},
    {"78", "8-LP-88",  "White 3-R", 8, 88, MACHINE_LAMP_RGB_R},
    {"79", "8-LP-89",  "White 3-G", 8, 89, MACHINE_LAMP_RGB_G},
    {"80", "8-LP-90",  "White 3-B", 8, 90, MACHINE_LAMP_RGB_B},
    {"81", "8-LP-92",  "Gauntlgrym-R", 8, 92, MACHINE_LAMP_RGB_R},
    {"82", "8-LP-93",  "Gauntlgrym-G", 8, 93, MACHINE_LAMP_RGB_G},
    {"83", "8-LP-94",  "Gauntlgrym-B", 8, 94, MACHINE_LAMP_RGB_B},
    {"84", "8-LP-77",  "Purple 3-R", 8, 77, MACHINE_LAMP_RGB_R},
    {"85", "8-LP-78",  "Purple 3-G", 8, 78, MACHINE_LAMP_RGB_G},
    {"86", "8-LP-79",  "Purple 3-B", 8, 79, MACHINE_LAMP_RGB_B},
    {"88", "8-LP-80",  "Hidden TEMPLE", 8, 80, MACHINE_LAMP_FEATURE},
    {"89", "8-LP-53",  "Secret Door", 8, 53, MACHINE_LAMP_FEATURE},
    {"91", "8-LP-54",  "Double Scoring", 8, 54, MACHINE_LAMP_FEATURE},
    {"92", "8-LP-69",  "Chest 1-R", 8, 69, MACHINE_LAMP_RGB_R},
    {"93", "8-LP-70",  "Chest 1-G", 8, 70, MACHINE_LAMP_RGB_G},
    {"94", "8-LP-71",  "Chest 1-B", 8, 71, MACHINE_LAMP_RGB_B},
    {"95", "8-LP-72",  "Mimic 2-R", 8, 72, MACHINE_LAMP_RGB_R},
    {"96", "8-LP-73",  "Mimic 2-G", 8, 73, MACHINE_LAMP_RGB_G},
    {"97", "8-LP-74",  "Mimic 2-B", 8, 74, MACHINE_LAMP_RGB_B},
    {"98", "8-LP-75",  "Fizmo", 8, 75, MACHINE_LAMP_FEATURE},
    {"99", "8-LP-76",  "Treasure", 8, 76, MACHINE_LAMP_FEATURE},
    {"101", "9-LP-58",  "Left Orbit 1-R", 9, 58, MACHINE_LAMP_RGB_R},
    {"102", "9-LP-59",  "Left Orbit 1-G", 9, 59, MACHINE_LAMP_RGB_G},
    {"103", "9-LP-60",  "Left Orbit 1-B", 9, 60, MACHINE_LAMP_RGB_B},
    {"104", "9-LP-61",  "Left Orbit 2-R", 9, 61, MACHINE_LAMP_RGB_R},
    {"105", "9-LP-62",  "Left Orbit 2-G", 9, 62, MACHINE_LAMP_RGB_G},
    {"106", "9-LP-63",  "Left Orbit 2-B", 9, 63, MACHINE_LAMP_RGB_B},
    {"107", "9-LP-53",  "Cube", 9, 53, MACHINE_LAMP_FEATURE},
    {"111", "9-LP-66",  "Dragon Tgt Left", 9, 66, MACHINE_LAMP_FEATURE},
    {"112", "9-LP-65",  "Dragon Tgt Cent", 9, 65, MACHINE_LAMP_FEATURE},
    {"113", "9-LP-64",  "Dragon Tgt Right", 9, 64, MACHINE_LAMP_FEATURE},
    {"114", "9-LP-74",  "(D)RAGON", 9, 74, MACHINE_LAMP_FEATURE},
    {"115", "9-LP-73",  "D(R)AGON", 9, 73, MACHINE_LAMP_FEATURE},
    {"116", "9-LP-72",  "DR(A)GON", 9, 72, MACHINE_LAMP_FEATURE},
    {"117", "9-LP-57",  "DRA(G)ON", 9, 57, MACHINE_LAMP_FEATURE},
    {"118", "9-LP-56",  "DRAG(O)N", 9, 56, MACHINE_LAMP_FEATURE},
    {"119", "9-LP-48",  "DRAGO(N) ", 9, 48, MACHINE_LAMP_FEATURE},
    {"128", "9-LP-67",  "Dragon Eyes", 9, 67, MACHINE_LAMP_FEATURE},
    {"129", "9-LP-68",  "Dragon Head", 9, 68, MACHINE_LAMP_FEATURE},
    {"130", "8-LP-82",  "Dungeon Arrow R", 8, 82, MACHINE_LAMP_RGB_R},
    {"131", "8-LP-83",  "Dungeon Arrow G", 8, 83, MACHINE_LAMP_RGB_G},
    {"132", "8-LP-84",  "Dungeon Arrow B", 8, 84, MACHINE_LAMP_RGB_B},
    {"135", "9-LP-9",  "Left Loop 1-R", 9, 9, MACHINE_LAMP_RGB_R},
    {"136", "9-LP-10",  "Left Loop 1-G", 9, 10, MACHINE_LAMP_RGB_G},
    {"137", "9-LP-11",  "Left Loop 1-B", 9, 11, MACHINE_LAMP_RGB_B},
    {"138", "9-LP-12",  "Left Loop 2-R", 9, 12, MACHINE_LAMP_RGB_R},
    {"139", "9-LP-13",  "Left Loop 2-G", 9, 13, MACHINE_LAMP_RGB_G},
    {"140", "9-LP-14",  "Left Loop 2-B", 9, 14, MACHINE_LAMP_RGB_B},
    {"141", "9-LP-15",  "Super Jackpot", 9, 15, MACHINE_LAMP_FEATURE},
    {"142", "9-LP-16",  "Dungeon", 9, 16, MACHINE_LAMP_FEATURE},
    {"143", "9-LP-44",  "Dungeon Left Tgt", 9, 44, MACHINE_LAMP_FEATURE},
    {"144", "9-LP-41",  "Center Ramp 1-R", 9, 41, MACHINE_LAMP_RGB_R},
    {"145", "9-LP-42",  "Center Ramp 1-G", 9, 42, MACHINE_LAMP_RGB_G},
    {"146", "9-LP-43",  "Center Ramp 1-B", 9, 43, MACHINE_LAMP_RGB_B},
    {"147", "9-LP-45",  "Center Ramp 2-R", 9, 45, MACHINE_LAMP_RGB_R},
    {"148", "9-LP-46",  "Center Ramp 2-G", 9, 46, MACHINE_LAMP_RGB_G},
    {"149", "9-LP-47",  "Center Ramp 2-B", 9, 47, MACHINE_LAMP_RGB_B},
    {"150", "9-LP-40",  "Critical Hit", 9, 40, MACHINE_LAMP_FEATURE},
    {"152", "9-LP-37",  "Spinner 1-R", 9, 37, MACHINE_LAMP_RGB_R},
    {"153", "9-LP-38",  "Spinner 1-G", 9, 38, MACHINE_LAMP_RGB_G},
    {"154", "9-LP-39",  "Spinner 1-B", 9, 39, MACHINE_LAMP_RGB_B},
    {"155", "9-LP-18",  "Spinner 2-R", 9, 18, MACHINE_LAMP_RGB_R},
    {"156", "9-LP-19",  "Spinner 2-G", 9, 19, MACHINE_LAMP_RGB_G},
    {"157", "9-LP-20",  "Spinner 2-B", 9, 20, MACHINE_LAMP_RGB_B},
    {"158", "9-LP-8",  "Light Dungeon", 9, 8, MACHINE_LAMP_FEATURE},
    {"159", "9-LP-34",  "Right Loop 1-R", 9, 34, MACHINE_LAMP_RGB_R},
    {"160", "9-LP-35",  "Right Loop 1-G", 9, 35, MACHINE_LAMP_RGB_G},
    {"161", "9-LP-36",  "Right Loop 1-B", 9, 36, MACHINE_LAMP_RGB_B},
    {"162", "9-LP-31",  "Right Loop 2-R", 9, 31, MACHINE_LAMP_RGB_R},
    {"163", "9-LP-32",  "Right Loop 2-G", 9, 32, MACHINE_LAMP_RGB_G},
    {"164", "9-LP-33",  "Right Loop 2-B", 9, 33, MACHINE_LAMP_RGB_B},
    {"166", "9-LP-69",  "Right Ramp 1-R", 9, 69, MACHINE_LAMP_RGB_R},
    {"167", "9-LP-70",  "Right Ramp 1-G", 9, 70, MACHINE_LAMP_RGB_G},
    {"168", "9-LP-71",  "Right Ramp 1-B", 9, 71, MACHINE_LAMP_RGB_B},
    {"169", "9-LP-75",  "Right Ramp 2-R", 9, 75, MACHINE_LAMP_RGB_R},
    {"170", "9-LP-76",  "Right Ramp 2-G", 9, 76, MACHINE_LAMP_RGB_G},
    {"171", "9-LP-77",  "Right Ramp 2-B", 9, 77, MACHINE_LAMP_RGB_B},
    {"172", "9-LP-78",  "Extra Ball", 9, 78, MACHINE_LAMP_FEATURE},
    {"173", "9-LP-79",  "Action", 9, 79, MACHINE_LAMP_FEATURE},
    {"174", "9-LP-17",  "Dungeon Right Tgt", 9, 17, MACHINE_LAMP_FEATURE},
    {"175", "9-LP-21",  "Cube (X2)-R", 9, 21, MACHINE_LAMP_RGB_R},
    {"176", "9-LP-22",  "Cube (X2)-G", 9, 22, MACHINE_LAMP_RGB_G},
    {"177", "9-LP-23",  "Cube (X2)-B", 9, 23, MACHINE_LAMP_RGB_B},
    {"178", "9-LP-30",  "Magnet", 9, 30, MACHINE_LAMP_FEATURE},
    {"179", "9-LP-27",  "Right Orbit 1-R", 9, 27, MACHINE_LAMP_RGB_R},
    {"180", "9-LP-28",  "Right Orbit 1-G", 9, 28, MACHINE_LAMP_RGB_G},
    {"181", "9-LP-29",  "Right Orbit 1-B", 9, 29, MACHINE_LAMP_RGB_B},
    {"182", "9-LP-24",  "Right Orbit 2-R", 9, 24, MACHINE_LAMP_RGB_R},
    {"183", "9-LP-25",  "Right Orbit 2-G", 9, 25, MACHINE_LAMP_RGB_G},
    {"184", "9-LP-26",  "Right Orbit 2-B", 9, 26, MACHINE_LAMP_RGB_B},
    {"185", "8-LP-81",  "Dragon", 8, 81, MACHINE_LAMP_FEATURE},
    {"188", "9-LP-49",  "BB Dragon", 9, 49, MACHINE_LAMP_FEATURE},
    {"189", "9-LP-50",  "BB Dungeon", 9, 50, MACHINE_LAMP_FEATURE},
    {"190", "9-LP-51",  "BB Cube", 9, 51, MACHINE_LAMP_FEATURE},
    {"191", "9-LP-52",  "BB Dice Game", 9, 52, MACHINE_LAMP_FEATURE},
    {"200", "1-LP-1",  "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"201", "8-LP-0",  "Right GI-Wht", 8, 0, MACHINE_LAMP_GI},
    {"203", "8-LP-2",  "Right GI-Blu", 8, 2, MACHINE_LAMP_GI},
    {"205", "9-LP-0",  "Left GI-Wht", 9, 0, MACHINE_LAMP_GI},
    {"206", "9-LP-1",  "Back Panel GI", 9, 1, MACHINE_LAMP_GI},
    {"207", "9-LP-2",  "Left GI-Blu", 9, 2, MACHINE_LAMP_GI},
    {"210", "9-LP-3",  "Upper Left Flash", 9, 3, MACHINE_LAMP_FLASHER},
    {"211", "9-LP-4",  "Upper Right Flash", 9, 4, MACHINE_LAMP_FLASHER},
    {"212", "8-LP-86",  "Lower Left Flash", 8, 86, MACHINE_LAMP_FLASHER},
    {"213", "8-LP-87",  "Lower Right Flash", 8, 87, MACHINE_LAMP_FLASHER},
    {"214", "9-LP-5",  "Dungeon Flash", 9, 5, MACHINE_LAMP_FLASHER},
    {"215", "8-LP-55",  "Treasure Chest Flash", 8, 55, MACHINE_LAMP_FLASHER},
    {"216", "9-LP-54",  "Cave Flash", 9, 54, MACHINE_LAMP_FLASHER},
    {"220", "7-LP-1",  "Speaker 1-R", 7, 1, MACHINE_LAMP_RGB_R},
    {"221", "7-LP-0",  "Speaker 1-G", 7, 0, MACHINE_LAMP_RGB_G},
    {"222", "7-LP-2",  "Speaker 1-B", 7, 2, MACHINE_LAMP_RGB_B},
    {"223", "7-LP-4",  "Speaker 2-R", 7, 4, MACHINE_LAMP_RGB_R},
    {"224", "7-LP-3",  "Speaker 2-G", 7, 3, MACHINE_LAMP_RGB_G},
    {"225", "7-LP-5",  "Speaker 2-B", 7, 5, MACHINE_LAMP_RGB_B},
    {"226", "7-LP-7",  "Speaker 3-R", 7, 7, MACHINE_LAMP_RGB_R},
    {"227", "7-LP-6",  "Speaker 3-G", 7, 6, MACHINE_LAMP_RGB_G},
    {"228", "7-LP-8",  "Speaker 3-B", 7, 8, MACHINE_LAMP_RGB_B},
    {"229", "7-LP-10",  "Speaker 4-R", 7, 10, MACHINE_LAMP_RGB_R},
    {"230", "7-LP-9",  "Speaker 4-G", 7, 9, MACHINE_LAMP_RGB_G},
    {"231", "7-LP-11",  "Speaker 4-B", 7, 11, MACHINE_LAMP_RGB_B},
    {"232", "7-LP-13",  "Speaker 5-R", 7, 13, MACHINE_LAMP_RGB_R},
    {"233", "7-LP-12",  "Speaker 5-G", 7, 12, MACHINE_LAMP_RGB_G},
    {"234", "7-LP-14",  "Speaker 5-B", 7, 14, MACHINE_LAMP_RGB_B},
    {"235", "7-LP-16",  "Speaker 6-R", 7, 16, MACHINE_LAMP_RGB_R},
    {"236", "7-LP-15",  "Speaker 6-G", 7, 15, MACHINE_LAMP_RGB_G},
    {"237", "7-LP-17",  "Speaker 6-B", 7, 17, MACHINE_LAMP_RGB_B},
    {"238", "7-LP-19",  "Speaker 7-R", 7, 19, MACHINE_LAMP_RGB_R},
    {"239", "7-LP-18",  "Speaker 7-G", 7, 18, MACHINE_LAMP_RGB_G},
    {"240", "7-LP-20",  "Speaker 7-B", 7, 20, MACHINE_LAMP_RGB_B},
    {"241", "7-LP-22",  "Speaker 8-R", 7, 22, MACHINE_LAMP_RGB_R},
    {"242", "7-LP-21",  "Speaker 8-G", 7, 21, MACHINE_LAMP_RGB_G},
    {"243", "7-LP-23",  "Speaker 8-B", 7, 23, MACHINE_LAMP_RGB_B},
    {"244", "7-LP-25",  "Speaker 9-R", 7, 25, MACHINE_LAMP_RGB_R},
    {"245", "7-LP-24",  "Speaker 9-G", 7, 24, MACHINE_LAMP_RGB_G},
    {"246", "7-LP-26",  "Speaker 9-B", 7, 26, MACHINE_LAMP_RGB_B},
    {"247", "7-LP-28",  "Speaker 10-R", 7, 28, MACHINE_LAMP_RGB_R},
    {"248", "7-LP-27",  "Speaker 10-G", 7, 27, MACHINE_LAMP_RGB_G},
    {"249", "7-LP-29",  "Speaker 10-B", 7, 29, MACHINE_LAMP_RGB_B},
    {"250", "7-LP-31",  "Speaker 11-R", 7, 31, MACHINE_LAMP_RGB_R},
    {"251", "7-LP-30",  "Speaker 11-G", 7, 30, MACHINE_LAMP_RGB_G},
    {"252", "7-LP-32",  "Speaker 11-B", 7, 32, MACHINE_LAMP_RGB_B},
    {"253", "7-LP-34",  "Speaker 12-R", 7, 34, MACHINE_LAMP_RGB_R},
    {"254", "7-LP-33",  "Speaker 12-G", 7, 33, MACHINE_LAMP_RGB_G},
    {"255", "7-LP-35",  "Speaker 12-B", 7, 35, MACHINE_LAMP_RGB_B},
    {"256", "7-LP-37",  "Speaker 13-R", 7, 37, MACHINE_LAMP_RGB_R},
    {"257", "7-LP-36",  "Speaker 13-G", 7, 36, MACHINE_LAMP_RGB_G},
    {"258", "7-LP-38",  "Speaker 13-B", 7, 38, MACHINE_LAMP_RGB_B},
    {"259", "7-LP-40",  "Speaker 14-R", 7, 40, MACHINE_LAMP_RGB_R},
    {"260", "7-LP-39",  "Speaker 14-G", 7, 39, MACHINE_LAMP_RGB_G},
    {"261", "7-LP-41",  "Speaker 14-B", 7, 41, MACHINE_LAMP_RGB_B},
    {"262", "7-LP-43",  "Speaker 15-R", 7, 43, MACHINE_LAMP_RGB_R},
    {"263", "7-LP-42",  "Speaker 15-G", 7, 42, MACHINE_LAMP_RGB_G},
    {"264", "7-LP-44",  "Speaker 15-B", 7, 44, MACHINE_LAMP_RGB_B},
    {"265", "7-LP-46",  "Speaker 16-R", 7, 46, MACHINE_LAMP_RGB_R},
    {"266", "7-LP-45",  "Speaker 16-G", 7, 45, MACHINE_LAMP_RGB_G},
    {"267", "7-LP-47",  "Speaker 16-B", 7, 47, MACHINE_LAMP_RGB_B},
    {"268", "7-LP-49",  "Speaker 17-R", 7, 49, MACHINE_LAMP_RGB_R},
    {"269", "7-LP-48",  "Speaker 17-G", 7, 48, MACHINE_LAMP_RGB_G},
    {"270", "7-LP-50",  "Speaker 17-B", 7, 50, MACHINE_LAMP_RGB_B},
    {"271", "7-LP-52",  "Speaker 18-R", 7, 52, MACHINE_LAMP_RGB_R},
    {"272", "7-LP-51",  "Speaker 18-G", 7, 51, MACHINE_LAMP_RGB_G},
    {"273", "7-LP-53",  "Speaker 18-B", 7, 53, MACHINE_LAMP_RGB_B},
    {"274", "7-LP-55",  "Speaker 19-R", 7, 55, MACHINE_LAMP_RGB_R},
    {"275", "7-LP-54",  "Speaker 19-G", 7, 54, MACHINE_LAMP_RGB_G},
    {"276", "7-LP-56",  "Speaker 19-B", 7, 56, MACHINE_LAMP_RGB_B},
    {"277", "7-LP-58",  "Speaker 20-R", 7, 58, MACHINE_LAMP_RGB_R},
    {"278", "7-LP-57",  "Speaker 20-G", 7, 57, MACHINE_LAMP_RGB_G},
    {"279", "7-LP-59",  "Speaker 20-B", 7, 59, MACHINE_LAMP_RGB_B},
    {"280", "7-LP-61",  "Speaker 21-R", 7, 61, MACHINE_LAMP_RGB_R},
    {"281", "7-LP-60",  "Speaker 21-G", 7, 60, MACHINE_LAMP_RGB_G},
    {"282", "7-LP-62",  "Speaker 21-B", 7, 62, MACHINE_LAMP_RGB_B},
    {"283", "7-LP-64",  "Speaker 22-R", 7, 64, MACHINE_LAMP_RGB_R},
    {"284", "7-LP-63",  "Speaker 22-G", 7, 63, MACHINE_LAMP_RGB_G},
    {"285", "7-LP-65",  "Speaker 22-B", 7, 65, MACHINE_LAMP_RGB_B},
    {"286", "7-LP-67",  "Speaker 23-R", 7, 67, MACHINE_LAMP_RGB_R},
    {"287", "7-LP-66",  "Speaker 23-G", 7, 66, MACHINE_LAMP_RGB_G},
    {"288", "7-LP-68",  "Speaker 23-B", 7, 68, MACHINE_LAMP_RGB_B},
    {"217", "8-LP-85",  "Lower Left Spot Flash", 8, 85, MACHINE_LAMP_FLASHER},
    {"218", "9-LP-55",  "Lower Right Spot Flash", 9, 55, MACHINE_LAMP_FLASHER},
    /* Optional Mimic Chest topper: 42 tool-board-10 output records in the
     * 1.10.0 firmware table at 0x75ed38..0x75f4e8. Physical node 12 is the
     * manual's topper slot; indices are the table's on-board indices. The
     * three MOTOR A rows are raw control lines, not separate motors. The
     * manual does not assign these channels numbers. Kiki's numeric output
     * ABI retains synthetic IDs 300 + LP index (301..347), which differ from
     * the firmware lamp-test numbers. See the game README's translation table. */
    {"324", "12-LP-24", "(T)REASURE ", 12, 24, MACHINE_LAMP_FEATURE},
    {"325", "12-LP-25", "T(R)EASURE ", 12, 25, MACHINE_LAMP_FEATURE},
    {"326", "12-LP-26", "TR(E)ASURE ", 12, 26, MACHINE_LAMP_FEATURE},
    {"327", "12-LP-27", "TRE(A)SURE ", 12, 27, MACHINE_LAMP_FEATURE},
    {"328", "12-LP-28", "TREA(S)URE ", 12, 28, MACHINE_LAMP_FEATURE},
    {"329", "12-LP-29", "TREAS(U)RE ", 12, 29, MACHINE_LAMP_FEATURE},
    {"330", "12-LP-30", "TREASU(R)E ", 12, 30, MACHINE_LAMP_FEATURE},
    {"331", "12-LP-31", "TREASUR(E)", 12, 31, MACHINE_LAMP_FEATURE},
    {"332", "12-LP-32", "(C)HEST", 12, 32, MACHINE_LAMP_FEATURE},
    {"333", "12-LP-33", "C(H)EST", 12, 33, MACHINE_LAMP_FEATURE},
    {"334", "12-LP-34", "CH(E)ST", 12, 34, MACHINE_LAMP_FEATURE},
    {"335", "12-LP-35", "CHE(S)T", 12, 35, MACHINE_LAMP_FEATURE},
    {"336", "12-LP-36", "CHES(T)", 12, 36, MACHINE_LAMP_FEATURE},
    {"337", "12-LP-37", "GOLD-LEFT FRONT", 12, 37, MACHINE_LAMP_FEATURE},
    {"338", "12-LP-38", "GOLD-LEFT BACK (X2)", 12, 38, MACHINE_LAMP_FEATURE},
    {"339", "12-LP-39", "GOLD-RIGHT FRONT", 12, 39, MACHINE_LAMP_FEATURE},
    {"340", "12-LP-40", "GOLD-RIGHT BACK (X2)", 12, 40, MACHINE_LAMP_FEATURE},
    {"341", "12-LP-41", "WARRIOR (X2)", 12, 41, MACHINE_LAMP_FEATURE},
    {"342", "12-LP-42", "EYES-TOP", 12, 42, MACHINE_LAMP_FEATURE},
    {"343", "12-LP-43", "EYES-BOTTOM", 12, 43, MACHINE_LAMP_FEATURE},
    {"344", "12-LP-44", "TORCH-LEFT", 12, 44, MACHINE_LAMP_FEATURE},
    {"345", "12-LP-45", "TORCH-LEFT CENTER", 12, 45, MACHINE_LAMP_FEATURE},
    {"346", "12-LP-46", "TORCH-RIGHT CENTER", 12, 46, MACHINE_LAMP_FEATURE},
    {"347", "12-LP-47", "TORCH-RIGHT", 12, 47, MACHINE_LAMP_FEATURE},
    {"310", "12-LP-10", "CHEST LEFT-R", 12, 10, MACHINE_LAMP_RGB_R},
    {"311", "12-LP-11", "CHEST LEFT-G", 12, 11, MACHINE_LAMP_RGB_G},
    {"312", "12-LP-12", "CHEST LEFT-B", 12, 12, MACHINE_LAMP_RGB_B},
    {"313", "12-LP-13", "CHEST RIGHT-R", 12, 13, MACHINE_LAMP_RGB_R},
    {"314", "12-LP-14", "CHEST RIGHT-G", 12, 14, MACHINE_LAMP_RGB_G},
    {"315", "12-LP-15", "CHEST RIGHT-B", 12, 15, MACHINE_LAMP_RGB_B},
    {"307", "12-LP-7", "LID LEFT-R", 12, 7, MACHINE_LAMP_RGB_R},
    {"308", "12-LP-8", "LID LEFT-G", 12, 8, MACHINE_LAMP_RGB_G},
    {"309", "12-LP-9", "LID LEFT-B", 12, 9, MACHINE_LAMP_RGB_B},
    {"304", "12-LP-4", "LID CENTER-R", 12, 4, MACHINE_LAMP_RGB_R},
    {"305", "12-LP-5", "LID CENTER-G", 12, 5, MACHINE_LAMP_RGB_G},
    {"306", "12-LP-6", "LID CENTER-B", 12, 6, MACHINE_LAMP_RGB_B},
    {"301", "12-LP-1", "LID RIGHT-R", 12, 1, MACHINE_LAMP_RGB_R},
    {"302", "12-LP-2", "LID RIGHT-G", 12, 2, MACHINE_LAMP_RGB_G},
    {"303", "12-LP-3", "LID RIGHT-B", 12, 3, MACHINE_LAMP_RGB_B},
    {"316", "12-LP-16", "MOTOR A ENABLE", 12, 16, MACHINE_LAMP_DIGITAL},
    {"317", "12-LP-17", "MOTOR A CONTROL 1A", 12, 17, MACHINE_LAMP_DIGITAL},
    {"318", "12-LP-18", "MOTOR A CONTROL 2A", 12, 18, MACHINE_LAMP_DIGITAL},
};

/* D&D LE 1.10.0 DragonStepper constructors (ELF VAs 0x77604/0x77650)
 * select node 10 channels 1/0 and home switch runtime IDs 97/96; LR also
 * selects away ID 95. LR/UD target handlers (ELF VAs 0x77090/0x77214) subtract
 * the signed status position before queueing 0x31: the wire word is relative.
 * The LR aiming table is 0,15,30,50,75,100,120,160,190 plus adjustment;
 * service travel is 0..210. UD's factory calibration limit is 69 (ELF VA
 * 0x76618), also shown by the real game's service graph. These are nominal
 * physical limits; opto width and exact motor acceleration are unmeasured.
 * The service HOME indicators (ELF VAs 0x1d1434/0x1d1e1c) explicitly use
 * opposite raw switch polarity: UD open at home, LR closed at home.
 *
 * The supplied TMC5041 LPC1313 1.37.0 firmware (decoded SHA256
 * 1e823b0e63ba29b5616b2a53e75f2cf11e39ad6c8a40221ccfa7427ca54d974e)
 * sends signed position in status bytes 0..1 (0x1acc), sets busy bit 1
 * on move (0x3230), clears bit 7 on move (0x322e), and sets calibrated /
 * home-completed bits 2/7 on successful home (0x402c). Calibrated remains
 * set away from the home opto. Timing below is a functional approximation
 * using the constructor's 200-step/s default, not full TMC acceleration. */
static const machine_stepper_position_t dungeons_and_dragons_le_1_10_0_stepper_positions[] = {
    {10, 0, 10, 1, 1, 10, 0, 10, 11, 0, 210, 200, 250},
    {10, 1, 10, 2, 0, UINT8_MAX, UINT8_MAX, 10, 15, 0, 69, 200, 250},
};

const machine_profile_t dungeons_and_dragons_le_1_10_0_profile = {
    .profile_id = "DUNGEONS_AND_DRAGONS_LE/1.10.0",
    /* TODO(PROPAGATE startup): added 2026-12-08 (startup-readiness);
     * derived for GODZILLA_LE/1.16.0 and BATMAN_66/1.14.0; verify exact
     * lifecycle hooks and scalar/queue gates before enabling here. */
    .startup = NULL,
    .game_id = "DUNGEONS_AND_DRAGONS_LE",
    .game_version = "1.10.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "DUNGEONS_AND_DRAGONS_LE 1.10.0",
    .game_dir_name = "dungeons_and_dragons_le",
    .stern_model_code = "X9",        /* from boot broadcast; factory-serial caveat above */
    .stern_game_number = "500-55X9-01",
    .machine_configuration_code = "X9", /* 000000-X9-... boot broadcast */
    .netbridge_version = "0.5.0",     /* /usr/local/spike/netbridge-0_5_0.hex */
    .node_firmware_version = "1.37.0", /* node .hex suffix family (…-1_37_0.hex) */
    .switches = dungeons_and_dragons_le_1_10_0_switches,
    .switch_count = sizeof(dungeons_and_dragons_le_1_10_0_switches) /
                    sizeof(dungeons_and_dragons_le_1_10_0_switches[0]),
    .rest_closed_switch_ids = dungeons_and_dragons_le_1_10_0_rest_closed_switch_ids,
    .rest_open_switch_ids = dungeons_and_dragons_le_1_10_0_rest_open_switch_ids,
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    /* pinnode-LPC1313-1_37_0: measured kick/hold programs and the Magnet
     * Right Loop falling-edge rule on node 9. See COIL-PROGRAMS.md. */
    .coil_program_driver_masks = { [9] = 0x00e5 }, /* diverter, magnet, ramp, up post, dungeon */
    .motor_position_feedback_count = 0,
    .stepper_positions = dungeons_and_dragons_le_1_10_0_stepper_positions,
    .stepper_position_count = sizeof(dungeons_and_dragons_le_1_10_0_stepper_positions) /
                              sizeof(dungeons_and_dragons_le_1_10_0_stepper_positions[0]),
    .drivers = dungeons_and_dragons_le_1_10_0_drivers,
    .driver_count = sizeof(dungeons_and_dragons_le_1_10_0_drivers) /
                    sizeof(dungeons_and_dragons_le_1_10_0_drivers[0]),
    .lamps = dungeons_and_dragons_le_1_10_0_lamps,
    .lamp_count = sizeof(dungeons_and_dragons_le_1_10_0_lamps) /
                  sizeof(dungeons_and_dragons_le_1_10_0_lamps[0]),
    .topper_lamp_slot = 12,
    .switch_anchors = &dungeons_and_dragons_le_1_10_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &dungeons_and_dragons_le_1_10_0_frame_timer,
    .radium_text = &dungeons_and_dragons_le_1_10_0_radium_text,
    .nodebus = &dungeons_and_dragons_le_1_10_0_nodebus,
    .patches = &dungeons_and_dragons_le_1_10_0_patch_profile,
    .eeprom_marker_repairs = dungeons_and_dragons_le_1_10_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(dungeons_and_dragons_le_1_10_0_eeprom_marker_repairs) /
                                  sizeof(dungeons_and_dragons_le_1_10_0_eeprom_marker_repairs[0]),
    .start_diag = &dungeons_and_dragons_le_1_10_0_start_diag,
    .event_queue = &dungeons_and_dragons_le_1_10_0_event_queue,
    .profile_probes = &dungeons_and_dragons_le_1_10_0_probe_profile,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
