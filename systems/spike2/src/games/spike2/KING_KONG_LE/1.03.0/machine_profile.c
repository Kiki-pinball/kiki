#include "games/spike2/KING_KONG_LE/1.03.0/machine_profile.h"
#include "games/spike2/KING_KONG_LE/1.01.0/machine_profile.h"

/* KING_KONG_LE 1.03.0, ARM32 ET_EXEC. Game SHA-256 8182d0f1ca976bbcd76c192cdd8eceb18ff2cb9f59fc68f20a8e7059a1576590.
 * Cabinet inventory and switch runtime order match 1.01.0 and remain shared.
 * Every executable binding below was re-derived from this exact ELF with masked
 * function twins, mapped movw/movt references and independent content checks.
 * Node applications are 1.44.0; netbridge is 0.5.0. */

static const machine_switch_anchors_t king_kong_le_1_03_0_switch_anchors = {
    .switch_array_ptr_va = 0x92bb1cULL,
    .switch_count_ptr_va = 0x8e9708ULL,
    .channel_idle_base_va = 0x92bb40ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x4e720cULL,
    .translate_switch_va = 0x4e7da8ULL,
    .switch_ok_gate_va = 0, /* The ARM32 fault code is not a boolean gate. */
    .switch_event_enqueue_va = 0x4e7eb4ULL,
    .switch_event_dispatch_va = 0x4e7b10ULL,
    .switch_event_schedule_va = 0x4e7a7cULL,
};

static const machine_frame_timer_profile_t king_kong_le_1_03_0_frame_timer = {
    .callback_va = 0x32f14cULL,
    .callback_argument_va = 0x8c0b60ULL,
    .proc_dispatch_va = 0x32b868ULL,
    .verified = 1,
};

static const machine_radium_text_profile_t king_kong_le_1_03_0_radium_text = {
    .render_va = 0x655258ULL,
    .vtable_address_point_va = 0x814fa0ULL,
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

static const machine_nodebus_slot_version_t king_kong_le_1_03_0_node_versions[] = {
    {1, 1, 44, 0, 1},
    {2, 1, 44, 0, 5},
    {4, 1, 44, 0, 3},
    {7, 1, 44, 0, 5},
    {8, 1, 44, 0, 1},
    {9, 1, 44, 0, 1},
    {10, 1, 44, 0, 1},
};

/* Exact decrypted application identities. The 1.43-layout instruction probes pass; receiver capacities increased by one byte. */
static const machine_nodebus_lighting_application_t king_kong_le_1_03_0_nodebus_lighting[] = {
    {1, "641788ae90e363a5f39c816b5fc6b188af9f0d139a2a9aefe4f28f3dd608493a"},
    {2, "db29042f36d35632e1ff3196834755ea10161e3b3816b72f53fec948fd0f0f4d"},
    {7, "db29042f36d35632e1ff3196834755ea10161e3b3816b72f53fec948fd0f0f4d"},
    {8, "2325798345a08795f6da87b1f14df0b21e516f4bb3f154c9d05785a076ff4422"},
    {9, "2325798345a08795f6da87b1f14df0b21e516f4bb3f154c9d05785a076ff4422"},
};

/* Retain the six LE playfield servo limits and their SKK factory checksum. */
static const machine_nodebus_factory_block_t king_kong_le_1_03_0_factory_blocks[] = {
    {
        .node = 10,
        .type_byte = 1,
        .checksum_offset = 0x0a,
        .key = "SKK",
        .calibration = {120, 220, 150, 180, 175, 110},
    },
};

static const machine_nodebus_profile_t king_kong_le_1_03_0_nodebus = {
    .node_record_base_va = 0x934d28ULL,
    .node_record_stride = 0xe0,
    .node_record_active_off = 0x0c,
    .node_send_counter_va = 0x95bc00ULL,
    .node_status_ok_patch_va = 0x38df38ULL,
    .firmware_list_head_va = 0x8e48f0ULL,
    .lpc_chip_vtable_va = 0x7aae08ULL,
    .lpc_chip_vtable_count = 27,
    .lpc_chip_vtable_stride = 0x20,
    .lpc_chip_vtable_chip_id_off = 0,
    .lpc_chip_vtable_key2_off = 8,
    .firmware_v1 = 1,
    .firmware_v2 = 44,
    .firmware_v3 = 0,
    .firmware_v0 = 0,
    .slot_versions = king_kong_le_1_03_0_node_versions,
    .slot_version_count = sizeof(king_kong_le_1_03_0_node_versions) /
                          sizeof(king_kong_le_1_03_0_node_versions[0]),
    .lighting_applications = king_kong_le_1_03_0_nodebus_lighting,
    .lighting_application_count = sizeof(king_kong_le_1_03_0_nodebus_lighting) /
                                  sizeof(king_kong_le_1_03_0_nodebus_lighting[0]),
    .populated_slots = king_kong_le_1_01_0_nodebus_slots,
    .populated_slot_count = sizeof(king_kong_le_1_01_0_nodebus_slots) /
                            sizeof(king_kong_le_1_01_0_nodebus_slots[0]),
    .factory_blocks = king_kong_le_1_03_0_factory_blocks,
    .factory_block_count = sizeof(king_kong_le_1_03_0_factory_blocks) /
                           sizeof(king_kong_le_1_03_0_factory_blocks[0]),
    .runtime_offsets_verified = 0,
};

static const machine_bl_patch_t king_kong_le_1_03_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x5a72ecULL, 0xebfe5213u},
    {"factory_key_gate_2", 0x49e4dcULL, 0xeb027597u},
    {"factory_key_gate_3", 0x5c6ab4ULL, 0xebfdd421u},
    {"factory_key_gate_4", 0x60d764ULL, 0xebfcb8f5u},
    {"factory_key_gate_5", 0x57f6d8ULL, 0xebfef118u},
};

static const machine_word_patch_t king_kong_le_1_03_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x5e3908ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x5e42fcULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x5e4300ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x5e49c8ULL, 0xe3a03001u, 0xe3a03000u},
    {"kong_servo_registry_reserve_1", 0x7ba64ULL, 0xe30b18d4u, 0xe3a00018u},
    {"kong_servo_registry_reserve_2", 0x7ba68ULL, 0xe30627d4u, 0xebfe67ceu},
    {"kong_servo_registry_reserve_3", 0x7ba6cULL, 0xe1a00004u, 0xe5840000u},
    {"kong_servo_registry_reserve_4", 0x7ba70ULL, 0xe3401007u, 0xe5840004u},
    {"kong_servo_registry_reserve_5", 0x7ba74ULL, 0xe3402081u, 0xe2800018u},
    {"kong_servo_registry_reserve_6", 0x7ba78ULL, 0xe3a05000u, 0xe5840008u},
    {"kong_servo_registry_reserve_7", 0x7ba7cULL, 0xe5845000u, 0xe3a05000u},
    {"kong_servo_registry_reserve_8", 0x7ba80ULL, 0xe5845004u, 0xe320f000u},
    {"kong_servo_registry_reserve_9", 0x7ba84ULL, 0xe5845008u, 0xe320f000u},
    {"kong_servo_registry_reserve_10", 0x7ba88ULL, 0xebfe6916u, 0xe320f000u},
};

static const machine_word_patch_t king_kong_le_1_03_0_local_ic_word_patches[] = {
    {"image_cache_idle_retention", 0x5822b8ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x585d20ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error", 0x585d24ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker", 0x582facULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf", 0x6b5388ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf", 0x6b53c0ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x482e9cULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x482ea8ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t king_kong_le_1_03_0_patch_profile = {
    .factory_config_bl_sites = king_kong_le_1_03_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(king_kong_le_1_03_0_factory_config_bl_sites) /
                                    sizeof(king_kong_le_1_03_0_factory_config_bl_sites[0]),
    .runtime_word_patches = king_kong_le_1_03_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(king_kong_le_1_03_0_runtime_word_patches) /
                                sizeof(king_kong_le_1_03_0_runtime_word_patches[0]),
    .local_ic_word_patches = king_kong_le_1_03_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(king_kong_le_1_03_0_local_ic_word_patches) /
                                 sizeof(king_kong_le_1_03_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

static const machine_eeprom_marker_repair_t king_kong_le_1_03_0_eeprom_marker_repairs[] = {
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

static const char *const king_kong_le_1_03_0_device_names[] = {
    "TROUGH", "AUTO PLUNGER", "GONG VUK", "CAVE VUK", "TRAIN VAPOR",
};

static const machine_start_diag_profile_t king_kong_le_1_03_0_start_diag = {
    .phase_mask_va = 0x92aa1eULL,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x81ae2cULL,
    .device_table_va = 0x861cb4ULL,
    .device_stride = 0x28,
    .device_obj_off = 0,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 5,
    .device_names = king_kong_le_1_03_0_device_names,
    .device_name_count = sizeof(king_kong_le_1_03_0_device_names) /
                         sizeof(king_kong_le_1_03_0_device_names[0]),
    .device_update_va = 0x4ae14cULL,
    .device_increment_va = 0x4ae564ULL,
    .device_decrement_va = 0x4ae5d0ULL,
    .device_tick_va = 0x4aabacULL,
    .verified = 1,
};

static const machine_event_queue_profile_t king_kong_le_1_03_0_event_queue = {
    .queue_state_va = 0x8c2c60ULL,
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

static const machine_startup_profile_t king_kong_le_1_03_0_startup = {
    .game_sha256 = "8182d0f1ca976bbcd76c192cdd8eceb18ff2cb9f59fc68f20a8e7059a1576590",
    .initialization_entry_va = 0x57fa9cULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x38f6b8ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x4abc94ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x4abeccULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x48e8a0ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x8e3ab4ULL,
    .node_state_va = 0x8e3b94ULL,
    .boot_complete_va = 0x936be0ULL,
    .factory_bitmap_pointer_va = 0x8e48b8ULL,
    .bitmap_size = 5,
    .verified = 1,
};

const machine_profile_t king_kong_le_1_03_0_profile = {
    .profile_id = "KING_KONG_LE/1.03.0",
    .game_id = "KING_KONG_LE",
    .game_version = "1.03.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "KING_KONG_LE 1.03.0",
    .game_dir_name = "king_kong_le",
    .stern_model_code = "Z7",
    .stern_game_number = "500-55Z7-01",
    .machine_configuration_code = "Z7",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.44.0",
    .switches = king_kong_le_1_01_0_switches,
    .switch_count = sizeof(king_kong_le_1_01_0_switches) /
                    sizeof(king_kong_le_1_01_0_switches[0]),
    .drivers = king_kong_le_1_01_0_drivers,
    .driver_count = sizeof(king_kong_le_1_01_0_drivers) /
                    sizeof(king_kong_le_1_01_0_drivers[0]),
    .lamps = king_kong_le_1_01_0_lamps,
    .lamp_count = sizeof(king_kong_le_1_01_0_lamps) /
                  sizeof(king_kong_le_1_01_0_lamps[0]),
    .switch_anchors = &king_kong_le_1_03_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &king_kong_le_1_03_0_frame_timer,
    .radium_text = &king_kong_le_1_03_0_radium_text,
    .nodebus = &king_kong_le_1_03_0_nodebus,
    .patches = &king_kong_le_1_03_0_patch_profile,
    .eeprom_marker_repairs = king_kong_le_1_03_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(king_kong_le_1_03_0_eeprom_marker_repairs) /
                                  sizeof(king_kong_le_1_03_0_eeprom_marker_repairs[0]),
    .start_diag = &king_kong_le_1_03_0_start_diag,
    .event_queue = &king_kong_le_1_03_0_event_queue,
    .startup = &king_kong_le_1_03_0_startup,
};
