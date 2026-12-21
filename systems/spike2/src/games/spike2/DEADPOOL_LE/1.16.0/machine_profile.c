#include "games/spike2/DEADPOOL_LE/1.16.0/machine_profile.h"

/* Rule-structure research ledger -- Deadpool LE 1.16.0, 2026-10-15.
 * SHA256: 3266c93ddac2f8dc699c1bd7e1429a797ecbc1c511c820727cab62506562fd2a
 * Read-only ELF32 ARM / Capstone analysis; no executable rule bindings.
 * All addresses below are native ELF RVAs: runtime address = game_base + RVA.
 * Labels are research names, not recovered symbols or runtime profile fields.
 * Semantics, limitations and repeatable process: DEADPOOL_RULE_STRUCTURE.md
 * in docs/platforms/spike2/games/deadpool/.
 *
 * manager_constructor 0x0fe034; registry_get 0x0fd264; registry 0x6b3e18
 * all_completed 0x0ff2d8; any_blocking 0x0fdab8
 * mode_eligible 0x0e0518; mode_eligible_fast 0x0e6098
 * completion_current_player 0x06d0d0; completion_player 0x06d0b4
 * current_player_get 0x2202e8; player_validate 0x2201d8; player_byte 0x641bd4
 * mark_complete 0x0e4db0; direct_complete 0x0e5fc8; completion_reset 0x0e484c
 * battle_credit 0x0eb868; manager_complete_notify 0x0fd3a4
 * base_mode_constructor 0x0e4e9c; blocking_state_or 0x0e4b44
 * battle_timer_state_a 0x1110f8; battle_timer_state_b 0x111118
 * battle_timer_get 0x1112a4; process_exists 0x2f69f4
 * juggernaut_exit 0x0ee5fc; mystique_exit 0x0f0d84; sabretooth_exit 0x0f3784
 * juggernaut_event 0x0edf30; juggernaut_collect 0x0ed274
 * juggernaut_timer_end 0x0ebeac; juggernaut_depletion_check 0x0ec868
 * battle_damage 0x0eaa88; battle_health_initialize 0x0eb0bc
 * game_timer_vtable 0x596b58; timer_loop 0x0b93bc; timer_set_end 0x0b9660
 * timer_process_a 0x0b9678; timer_process_b 0x0b9680
 * juggernaut_timer_start 0x0ebdec; timer_reset 0x0b9590
 * center_eject_rule_callback 0x0e3dfc; center_eject_callback_field 0x6628a8
 * center_eject_name_field 0x6628b8; logical_event_broadcast 0x12e438
 * device_event_2_sites 0x2a560c,0x2a5c30,0x2a60a4,0x2a6494
 *
 * Center Eject -> ordered start (static; event precedes count commitment):
 * physical_records_ptr 0x6436f0 -> 0x67ce20, stride 0x28
 * master_records_ptr 0x647db8 -> 0x67de60, stride 0x30
 * master_get 0x324384; device_switch_diagnostic 0x2a0834
 * hellhouse_physical 0x67d618 (runtime51, manual44, master534)
 * hellhouse_master 0x684280 (logical2); hellhouse_logical 0x69aa50
 * center_eject_switch_handler 0x0e3fd0; device_switch_handler 0x2a2ad0
 * device_type_dispatch 0x2a2a3c; device_type_table 0x5b84e4
 * center_eject_record 0x66289c; switch_list 0x66296c; state 0x6a0118
 * center_eject_type_handler 0x2a5e84; center_eject_arrival_site 0x2a60a4
 * device_observed_count 0x2a1e80; device_count_change 0x2a3a58
 * global_flags 0x73a6fe; manager_event 0x100094
 * manager_sauron_candidate 0x1001c4; manager_start_call 0x100374
 * manager_selected_start 0x100e18 (Sauron selection reachability unknown)
 * Ordered event 0x100 candidates: [9,10,8,18,11], first eligible slot+0x34.
 * sauron_start 0x1105a8; multiball_start 0x101b68; shared_mode_start 0x0e5114
 * mode_presentation_start 0x0e502c; manager_start_notify 0x0fd4ec
 * multiball_request 0x101974; multiball_request_args 0x1019e4
 * multiball_default_target 0x10190c; effective_ball_count 0x2a4930
 * ball_request 0x2a4aac; ball_target_clamp 0x2a3164; ball_launch_process 0x2a6e0c
 * setting_get 0x3ba724; setting_default 0x3ba684; setting_table 0x64a150
 * sauron_difficulty_row 0x64c3b0 (ID200, name 0x555020, default1)
 * sauron_save_row 0x64c3dc (ID201, name 0x555038, default15)
 * sauron_save_id 0x10f1a4; caller scales retrieved save value by 62; units open.
 *
 * Sauron shot cycle; masks/layout offsets are not executable bindings:
 * sauron_thresholds 0x59f00c [1,2,3]; sauron_reset_shots 0x10faa0
 * sauron_event 0x10ff08; sauron_light_super 0x10fcc0
 * sauron_normal_award 0x10fb24; sauron_super_award 0x10fd34
 * sauron_award_initialize 0x1104b0; sauron_award_query 0x10f220
 * sauron_side_event 0x10f88c; award_increment 0x027ad8; score_credit 0x027c00
 * left_ramp_callback 0x13571c; physical 0x67d6b8; master 0x684340
 * katana_lane_callback 0x135768; physical 0x67d6e0; master 0x684370
 * colossal_target_callback 0x135574; physical 0x67d9d8; master 0x684700
 * inner_loop_callback 0x135614; master 0x684310
 * top_left_ramp_callback 0x1357bc; physical 0x67da00
 * Normal mask0x18000, super mask0xc0, side mask0x40032; see owning doc.
 *
 * Bounded completion route (physical count/event semantics remain open):
 * trough_record 0x66284c; trough_callback 0x0e3900
 * trough_event22_entry 0x0e3950 -> 0x0e3988 (jump-table data)
 * total_count_helper 0x2a3230; device_count_helper 0x2a2bb4
 * manager_end_ready 0x0fdcec; lil_end_guard 0x0e7e70
 * lil_end_extra_guard 0x029508; manager_multiball_end 0x0fde1c
 * sauron_multiball_end 0x101bb8; sauron_complete_forward 0x101bb4
 * Sauron slots+0x124/+0x48 -> above; active && supplied count<=1 -> mark_complete.
 *
 * Delivery/accounting continuation (static, not physical-output qualification):
 * ball_device_initialize 0x2a3294; ball_request_state 0x72fe04
 * installed_ball_capacity 0x63c484; release_lists 0x66280c; release_list_count 0x567638
 * launch_trough_event17 0x2a7244; trough_serve_callback 0x0e3954
 * driver_request_wait 0x2cbe24; driver_records_ptr 0x643b24 -> 0x679c38
 * trough_driver_record 0x679c70; trough_driver_master 0x6816a0
 * plunger_driver_record 0x679ca8; plunger_driver_master 0x681730
 * shooter_master 0x6844f0; shooter_logical 0x69acf0; shooter_switch_handler 0x13624c
 * auto_plunger_type_handler 0x2a62a4; auto_plunger_switch_list 0x662988
 * auto_plunger_eject_zero 0x2a6cfc; device_eject_schedule 0x2a274c
 * device_service_process 0x2a6500; device_service 0x2a23c0; plunger_event17 0x2a2574
 * auto_plunger_callback 0x0e3c98; auto_plunger_fire 0x0e3d14
 * device_housekeeping 0x2a4dc0; housekeeping_event22 0x2a4e54
 * process_range_query 0x2f6a3c; replace_process 0x2f66d4
 * Power settings161/162 use existing setting_table, defaults225/200.
 *
 * Score callback / factor continuation (static direct-registration scope):
 * event_register 0x1500d4; event_dispatch 0x150180; event_lists 0x6be5d0
 * score_post_register 0x322280..0x322294; score_observer_fanout 0x321af8
 * observer_register 0x32210c; control_coil_constructor 0x134718
 * control_coil_score_register 0x1347b8; control_coil_score_activity 0x133f90
 * orbit_control_construct 0x117f80; object 0x6b5b48; vtable 0x5a03b0
 * up_down_ramp_construct 0x1472d4; object 0x6be3c0; vtable 0x5a3648
 * Both derived slot+0x48 methods only set own byte+0x22; no amount mutation.
 * multiplier_typeinfo 0x5a15d0; name 0x5a15b4; vtable 0x5a1430
 * multiplier_constructor 0x1260fc; singleton_get 0x1261fc; object 0x6b5d70
 * multiplier_table 0x5a1588 [1,2,3,4,5]; multiplier_stage_step 0x12632c
 * multiplier_baseline_increment 0x126020 (selector0 shared, selector1 player)
 * multiplier_base_query 0x125ec0; playfield_multiplier_recompute 0x126510
 * multiplier_clear_component 0x1265a0; multiplier_timer_end 0x1265b0
 * multiplier_initialize 0x1265c0; timer_end_register 0x12660c
 * multiplier_publish 0x12668c; setter_calls 0x126394,0x126578,0x1266b4
 * ball_start_factor_resets 0x26e698,0x26e734; other_factor_one 0x26edbc
 * ball_end_dispatch 0x26ebfc (factor-one write conditional on event0x35)
 * player_ball_advance 0x220448; extra_ball_consume 0x25fc70
 * extra_ball_pending_byte 0x72cee4; extra_ball_award 0x25ffa4; add_site 0x260000
 * manager_event34_cleanup 0x0fee68 -> slot+0x40; sauron_noop40 0x0e47cc
 * manager_eventc6_cleanup 0x0ff00c -> slot+0x44; sauron_noop44 0x0e47d0
 * mode_completion_cleanup 0x0e4f1c; sauron_end_presentation 0x10f2f8
 *
 * Score/reset continuation; offsets and events have exact-version semantics:
 * award_constructor 0x0277b4; award_add_value 0x027a04; award_value_query 0x027684
 * award_credit_current 0x027c4c; award_high_water 0x027bb4
 * score_current_player 0x21dd28; score_player 0x21dbc0
 * score_multiplier_byte 0x641bc4; score_multiplier_set 0x21dd48; reset 0x21de94
 * direct_event_callers 0x12e474,0x135db8 (each supplies multiplier1)
 * first_ball_dispatch 0x26e624; first_ball_event3e 0x26e784
 * initialize_event_register 0x101824; initialize_callback 0x0ffe44
 * manager_initialize_all 0x0ffc90; sauron_initialize 0x110450
 * multiball_initialize 0x101b64; full_mode_initialize 0x0e4814
 * final_start_prepare 0x105818; manager_reset_all 0x0ff1a4
 * ball_number_get 0x22037c; ball_number_set 0x22038c; ball_number_byte 0x641bd5
 * player_ball_initialize 0x220424; game_start_initialize 0x26e798
 * shoot_again_name 0x566790 (flag9); flag_name_get 0x324300
 * error_name_table 0x656d7c; ball_number_error_name 0x563844 (error0x15)
 * shot_gate_read 0x2a1b30; shot_gate_table 0x65848c
 * left_orbit_callback 0x1363d8; physical 0x67dca8; master 0x684a60
 * right_orbit_callback 0x1365a0; physical 0x67dcd0; master 0x684a90
 *
 * Eligibility-atlas anchors (semantics in DEADPOOL_RULE_STRUCTURE.md):
 * pending_mode 0x0ff46c; pending_wizard 0x0ff52c; wizard_list 0x59db0c
 * quest_ready 0x0ff614; ready_byte 0x0e5ffc; ready_true 0x0e5ebc
 * inhibit_false 0x0e5ec4; battle_ready_base 0x0eaad4
 * battle_ready: Juggernaut 0x0edb20, Mystique 0x0f09b8, Sabretooth 0x0f3420
 * battle_phase: IDs0..5 0x0ec15c,0x0ef100,0x0f17e4,0x0ec080,0x0ef024,0x0f1708
 * flag_get 0x324070; flag_names 0x639dec; flag_count 0x566678; flag_bits_ptr 0x733f68
 * start_battle_flag_name 0x566be8 (index40); mechsuit_new_flag_name 0x566da0 (index54)
 * quest_ready_method 0x109f78; ninja_ready 0x107998; ninja_counter_get 0x0df974
 * ninja_counters 0x6b16d0; mechsuit_ready 0x0f9ab8; chimichanga_ready 0x0f567c
 * katanarama_ready 0x0f8a7c
 * Exclusion callback -> activity list (lists documented in eligibility atlas):
 * battle 0x0eabac -> 0x59c398; quests 0x10a000 -> 0x59e970
 * lil_mball 0x0e7c50 -> 0x59bf28; frenzy 0x0e6700 -> 0x59bb48
 * trampoline 0x0e9a1c -> 0x59c1e8; ninja 0x107aa8 -> 0x59e618
 * disco_mball 0x11214c -> 0x59fa48; mechsuit 0x0f9b10 -> 0x59d974
 * disco_loops 0x0f6fdc -> 0x59d478; chimichanga 0x0f586c -> 0x59d008
 * ninja_pops 0x108cc8 -> 0x59e7ac; katanarama 0x0f8e1c -> 0x59d7d4
 * berserker 0x0f3db0 -> 0x59ce90
 * Activity: default_forward 0x0e5ecc; lil_mball_override 0x0e7ba8
 * activity_byte 0x0e47fc; activity_false 0x0e47d4
 * multiball_process 0x0e95c4; disco_process 0x1141c8
 * timer_registry_get 0x13eef8; timer_registry 0x6bcf10; timer_constructor 0x0b91a4
 * process_list_head 0x731480; current_process 0x731484
 * Process-ID accessors: sauron 0x110684, clones 0x1024b0, final 0x1075b0,
 * lil_mball 0x0e9588, ninja 0x108b00, disco 0x1141bc, mechsuit 0x0fb700
 *
 * Positive prerequisite / exclusion callback and list RVAs:
 * sauron_prerequisites 0x10f434 -> 0x59efac [0,1,2,26]
 * sauron_inhibited    0x10f560 -> 0x59efbc
 * clones_prerequisites 0x101dd4 -> 0x59df74 [8,3,4,5,26]
 * clones_inhibited    0x101e78 -> 0x59df88
 * rex_prerequisites   0x102a00 -> 0x59e204 [8,6,7,26]
 * rex_inhibited       0x102e6c -> 0x59e214
 * final_prerequisites 0x1058a0 -> 0x59e41c [9,10,18,26]
 * final_inhibited     0x105a84 -> 0x59e42c
 * All four exclusion lists: [0,1,2,3,4,5,6,7,8,9,10,11,16,18,17,12,13,14,15,26].
 * 26 is the list sentinel, not a registered mode. Exclusion also tests own
 * completion. Effective slot overrides must be followed for each listed class.
 *
 * Registry ID / RTTI class / object RVA / constructor RVA / vtable address point:
 *  0 cbattle_juggernaut        0x6b4008 0x0ec620 0x59c400
 *  1 cbattle_mystique          0x6b4188 0x0ef384 0x59c750
 *  2 cbattle_sabretooth        0x6b4310 0x0f1b34 0x59ca48
 *  3 cbattle_juggernaut_sauron 0x6b4470 0x0edae8 0x59c5b0
 *  4 cbattle_mystique_sauron   0x6b45f0 0x0f0980 0x59c8a8
 *  5 cbattle_sabretooth_sauron 0x6b4778 0x0f33e8 0x59cba0
 *  6 cquest_megalodon         0x6b48d8 0x10a9d0 0x59e9e8
 *  7 cquest_trex              0x6b4988 0x10cecc 0x59ed00
 *  8 csauron_mball            0x6b52d8 0x10f7ec 0x59ee60
 *  9 cmrsinister_clones       0x6b5658 0x101f80 0x59de28
 * 10 cmrsinister_rex          0x6b54c8 0x102f74 0x59e0b0
 * 11 cmrsinister_mechsuit     0x6b56d0 0x105cc0 0x59e2d0
 * 12 cbashpool_mball          0x6b5008 0x0e7df4 0x59bd30
 * 13 cbashpool_hurry_up       0x6b4be0 0x0e707c 0x59bba8
 * 14 cbashpool_frenzy         0x6b4c58 0x0e68a4 0x59ba00
 * 15 cbashpool_trampoline     0x6b4cc8 0x0e9bc0 0x59bff0
 * 16 cninja_mball             0x6b4f88 0x107ccc 0x59e4c8
 * 17 cdisco_multiball         0x6b50c8 0x112450 0x59f888
 * 18 cmechsuit_mball          0x6b5390 0x0f9cb4 0x59d828
 * 19 cdisco_loops             0x6b4ab8 0x0f7378 0x59d1d0
 * 20 cdisco_loops_hurry_up    0x6b4b60 0x0f7aac 0x59d320
 * 21 cchimichanga             0x6b4e38 0x0f5980 0x59cee8
 * 22 cninja_pops              0x6b4d50 0x108f68 0x59e668
 * 23 ckatanarama_time         0x6b4f08 0x0f8f54 0x59d690
 * 24 cberserker_rage          0x6b5790 0x0f3fe0 0x59cd40
 * 25 ctrex_hurryup            0x6b4a38 0x10d628 0x59eba0
 */

/* Switch-subsystem anchors, read directly from Deadpool's own disassembly (not
 * carried from a prior game). Twins of Godzilla's switch trio, located by
 * tools/portgen/twincheck.py (full-body, arch-detected armhf) and confirmed
 * 14/14 + 103/103 insns:
 *   read_switch_state  sub_27ef60  (Godzilla sub_4a403c, D&D sub_4605e4)
 *   translate_switch   sub_27fafc  (Godzilla sub_4a4bd8, D&D sub_461180)
 * The read->translate gap is 0xb9c in all three binaries. Data anchors read from
 * the pseudo-C of THIS binary:
 *   read_switch_state: `if (arg1 u< data_6bec2c)` -> DIRECT u32 count cell;
 *                      `*(data_72da18 + (arg1<<5) + 0x18)` -> array ptr, stride
 *                      0x20 (armhf packs guest pointers to 4B), state byte +0x18.
 *   translate_switch:  `r5_1 = ((chan*5)<<5) + 0x72da3c` -> per-channel idle base,
 *                      channel stride 0xa0; idle_base = array_ptr + 0x24 (the same
 *                      relation Godzilla 0x82cf44/0x82cf68 and D&D hold).
 * switch_ok_gate left 0: the twin returns a broken/stuck fault code, not
 * a boolean success value, so it stays off the diagnostic-only ok readback. */
static const machine_switch_anchors_t deadpool_le_1_16_0_switch_anchors = {
    .switch_array_ptr_va  = 0x72da18ULL,
    .switch_count_ptr_va  = 0x6bec2cULL,
    .channel_idle_base_va = 0x72da3cULL,
    .channel_idle_stride  = 0xa0ULL,
    .read_switch_state_va = 0x27ef60ULL,
    .translate_switch_va  = 0x27fafcULL,
    .switch_ok_gate_va    = 0,
};

static const machine_frame_timer_profile_t deadpool_le_1_16_0_frame_timer = {
    .callback_va = 0x15dbc0ULL,
    .callback_argument_va = 0x731280ULL,
    .verified = 1,
};

static const machine_radium_text_profile_t deadpool_le_1_16_0_radium_text = {
    .render_va = 0x4d74c0ULL,
    .vtable_address_point_va = 0x636560ULL,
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

/* Profile-driven ball accounting for the exact 1.16.0 ELF. The five-row
 * ball-device table is the Deadpool multiball-device table at 0x662824; its
 * row-1 Trough through row-5 Lil Deadpool Lockup names use the shared Spike-2
 * 0x28-byte layout. The installed-ball byte at 0x63c484 is independently pinned
 * by full-body twins of Godzilla's verified balls-in-game accessor at Deadpool
 * 0x2a3080 and 0x2a3164. The u16 phase word is independently read/written by
 * boot (0x1c704), gameplay entry (0x26e7c4), attract return (0x26f054), and
 * service entry/exit (0x33f778/0x33f814). Personality and device event commit
 * addresses remain unset; they are not verified for this diagnostic contract. */
static const machine_start_diag_profile_t deadpool_le_1_16_0_start_diag = {
    .phase_mask_va = 0x73a6feULL,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x63c484ULL,
    .device_table_va = 0x662824ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 5,
    .device_update_va = 0,
    .device_increment_va = 0,
    .device_decrement_va = 0,
    .device_tick_va = 0,
    .verified = 1,
};

/* Exact-ELF cooperative queue: initializer 0x2f61b8 allocates 96 entries
 * of 0xf0 bytes plus their stacks. Lookup 0x2f69f4 traverses the active list
 * at 0x731480. The public diagnostic walk remains bounded independently
 * of this pool size; a truncated walk cannot establish event absence. */
static const machine_event_queue_profile_t deadpool_le_1_16_0_event_queue = {
    .queue_state_va = 0x731480ULL,
    .queue_state_size = 0xd8, /* Readable span through free pointer, not sizeof. */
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

/* Spike 2 node topology: {slot, chip_id, role}. Capped at {0,1,4,7,8,9,10} — the
 * game takes the subset it uses; the firmware polls a wider set but polling a slot
 * is not supporting it (see NEW_GAME_PLAYBOOK "Topology cap"). Roles/chip_ids
 * originated from Godzilla/D&D profiles; every chip_id here is
 * present in Deadpool's own lpc_chip_vtable (0x5e3810, content-identical to
 * Godzilla's — same 28 records, same key2 sequence). Provisional until a --debug
 * enumeration confirms the used subset.
 *
 * Node 7 is the LE backbox speaker light board (ws2812node, LPC1313 chip id
 * 0x2C40102B, the same family John Wick and X-Men declare on slot 7). Evidence
 * from run 20260910-214405: the firmware polled slot 7 with 0xfe/0xfa/0xff at
 * boot and this profile answered absent_node, so no LED frame ever reached it.
 * The image ships ws2812node-LPC1313-1_33_0.hex, so the shared 1.33.0 version
 * echo applies. Its 69 lamp channels are the node-7 rows below. Confirmed on a
 * 2026-09-21 headless run with the slot declared: the firmware walked node 7
 * through 0xfe/0xf9/0xfc/0xf2/0xff, then drove it with 0x72 masks and the
 * 0x84-0xa6 SetLEDMultiple family; the decoder published all 23 R and G
 * channels with attract fade levels (B stayed 0 in that attract window). */
static const machine_nodebus_slot_t deadpool_le_1_16_0_nodebus_slots[] = {
    {0,  0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4,  0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {7,  0x2C40102Bu, NODEBUS_SLOT_ROLE_WS2812NODE},
    {8,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    /* Node 10 (SPI servo) disabled pending manual confirmation: absent from the
     * DEADPOOL_LE service manual, enumerates as "Unknown Node 10" in the Node Board
     * Test, and every servo-driven device test on it (Katana Lock / Disco Ball /
     * Up-Down Ramp / Topper Motor) renders a black screen. The real topper is node 12
     * (Motor Up/Mid/Down = 12-SW-4/5/6); see the topper-node cap in build_inventory.py. */
    /* {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO}, */
};

/* Nodebus. lpc_chip_vtable 0x5e3810 (content-identical to Godzilla's — found by
 * its 28x0x1c chip-id sequence, unique in the binary; key2 sequence also matches).
 * node_status_ok_patch_va 0x256620 is the `mov r3,#7` (word 0xe3a03007) at
 * classifier-twin start +0x80: twin sub_2565a0 (Godzilla sub_3b65fc @ +0x80 -> patch
 * 0x3b667c; D&D sub_39f8e8 -> 0x39f968), full-body 129/129 insns; the shim rewrites
 * the low byte 0x07->0x02 so present nodes classify Ok instead of version-mismatch
 * looping. firmware_v matches the loaded node firmware 1.33.0 -> the default-version
 * echo classifies nodes Ok on its own. The version-walk anchors
 * node_record_base_va is the table returned by sub_30b538 (base 0x731770,
 * stride 0xe0). node_send_counter_va is the 32-entry table cleared by
 * sub_51afd0 (the structural twin of Godzilla LE 1.15.0 sub_5a7180), and its
 * exact per-slot echo is required by the 0xff status validator before flag bit
 * 1 remains set. firmware_list_head_va and slot_serials remain movw/movt
 * xref-invisible and SIGSEGV if wrong -> left 0 / fail-closed.
 * runtime_offsets_verified = 0 (only wakes the tech-alert reader, which needs
 * more anchors). */
/* factory_blocks intentionally absent: the service manual and Node Board Test
 * show no node-10 servo board, and the profile keeps that unverified slot
 * disabled above. There is no declared node to receive this payload. */
/* Exact emulated lamp applications; original master lamp coordinates require
 * LPC1313 above channel 63. Low-channel slots retain the existing LPC1112/101
 * choice. This records compatibility, not fitted silicon; unlisted families
 * remain unqualified. See docs/platforms/spike/lighting-firmware.md. */
static const machine_nodebus_lighting_application_t deadpool_le_1_16_0_nodebus_lighting[] = {
    {1, "afe8f4e3be8e1d9f2afc90d450850b29d9a4280ac1eea7caa81dc619bdbea29a"},
    {8, "afe8f4e3be8e1d9f2afc90d450850b29d9a4280ac1eea7caa81dc619bdbea29a"},
    {9, "afe8f4e3be8e1d9f2afc90d450850b29d9a4280ac1eea7caa81dc619bdbea29a"},
    /* Supplied WS-only application; optional presence is unchanged. */
    {7, "d13bee9b2dfdadfad5b97f270152aad0a0df2893ed68eac2183d98ba016aed74"},
};

static const machine_nodebus_profile_t deadpool_le_1_16_0_nodebus = {
    .lighting_applications = deadpool_le_1_16_0_nodebus_lighting,
    .lighting_application_count = sizeof(deadpool_le_1_16_0_nodebus_lighting) / sizeof(deadpool_le_1_16_0_nodebus_lighting[0]),
    .node_record_base_va         = 0x731770ULL,
    .node_record_stride          = 0xe0ULL,
    .node_send_counter_va        = 0x7571b4ULL,
    .node_status_ok_patch_va     = 0x256620ULL,
    .lpc_chip_vtable_va          = 0x5e3810ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = deadpool_le_1_16_0_nodebus_slots,
    .populated_slot_count = sizeof(deadpool_le_1_16_0_nodebus_slots) /
                            sizeof(deadpool_le_1_16_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-Key DRM bypass — 5 BL callsites to Deadpool's public factory-key query
 * twin sub_2b1aa8 (D&D sub_2aa484, Godzilla sub_3a6674), each patched ->
 * mov r0,#1. bl_expected is the exact live BL word at each site. */
static const machine_bl_patch_t deadpool_le_1_16_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x1513b4ULL, 0xeb0581bbu},
    {"factory_key_gate_2", 0x3227c8ULL, 0xebfe3cb6u},
    {"factory_key_gate_3", 0x34ff68ULL, 0xebfd86ceu},
    {"factory_key_gate_4", 0x3b7fd8ULL, 0xebfbe6b2u},
    {"factory_key_gate_5", 0x48a1e8ULL, 0xebf89e2eu},
};

/* SD-validation bypass, Deadpool LE 1.16.0 RVAs. These are the lower-level
 * GameSD patches that match the proven D&D/Godzilla shape: readers clear the
 * boot gate, and the setter keeps the validator object's error byte clean for
 * game start. They are separate from the shared Action Button/NetLoginOverlay
 * transient, which is not a startup gate. */
/* Insider Connected "Game validation error, Update SD card" attract banner.
 * The banner belongs to NetInterlockSwitchOverlay (RTTI: name string
 * "25NetInterlockSwitchOverlay" @ 0x5c02ac), part of Stern's Insider Connected
 * network overlays. This patch predates Kiki's guest-only synthetic eth0,
 * in-process conagent, and controlled loopback HTTP service. Current Deadpool
 * live runs reach GAME_AUTH through that path, so the old no-network diagnosis
 * is not an account of the current runtime and suppressing this banner is not
 * evidence that machine registration completed. The overlay's "validated"
 * flag is halfword 0x73a6fe bit 0x100. The display-update state machine
 * fcn.002c2060 checks that flag
 * at 0x2c20c8 (`ldrh; tst r3,0x100; bne 0x2c20fc`) and, finding it clear, falls
 * through to `mov r0,4; bl fcn.0039b68c` @ 0x2c20f0 which sets overlay flag bit
 * 0x200 @ 0x739f38, causing NetInterlockSwitchOverlay to render the red banner
 * every frame. Root cause verified by differential RAM snapshots + a write-watch
 * on 0x739f38 (see the deadpool-game-validation-banner memory note).
 *
 * Fix: NOP the raise call itself. The raise `bl fcn.0039b68c` at 0x2c20f0
 * (0xeb036565) is reached both by fall-through from the flag check AND by the
 * state-machine loop (`bls 0x2c20dc` at 0x2c2108), so redirecting the flag-check
 * branch is NOT enough — the loop still falls into the raise. Rewriting 0x2c20f0
 * to `mov r0,r0` (0xe1a00000) kills the arg=4 call on every path, so overlay bit
 * 0x200 is never set and the banner never appears. Safe: the next insn
 * (`ldr r4,[r5]` @ 0x2c20f4) does not use the call's result, and the state
 * machine's own progression never reads bit 0x200 (only the render does). The
 * separate arg=3 raise at 0x2c20b0 is a DIFFERENT overlay message and is left
 * intact. Purely cosmetic for our banner; guided-setup gate and gameplay
 * unaffected.
 *
 * That call-site NOP is NOT sufficient on its own: 0x2c20f0 is only one of six
 * `mov r0,#4; bl 0x39b68c` raise sites in this binary. The others are 0x26e790,
 * 0x26f2c0, 0x26f8d4, 0x28ee28 and 0x31d154; 0x26f2c0/0x26f8d4 sit behind a live
 * `bl 0x39fd00` ("validated?") predicate, so they re-raise the banner during a
 * game, not just in attract. Rather than NOP five more call sites, gate the one
 * arm of the raiser that produces this message: fcn.0039b68c maps its argument
 * to an overlay flag bit (0 -> 0x40, 1 -> 0x80, 2 -> 0x100, 3 -> 0x400,
 * 4 -> 0x200 via `mov r4,#0x200` @ 0x39b734) and ORs it into overlay_flags
 * [singleton_0x39994c + 0x10]. Rewriting 0x39b734 to `mov r4,#0` (0xe3a04000)
 * makes the arg=4 arm OR in zero, so bit 0x200 can never be set by any caller
 * while every other overlay message keeps its own bit. Safe: bit 0x200 has
 * exactly two readers, both presentational — the overlay render dispatch
 * (`tst r3,#0x200` @ 0x39a9c4) and the message-id select (`ands r3,r3,#0x200;
 * movwne r5,#2006` @ 0x39b1f4) — and the flag word is re-stored unchanged. */
static const machine_word_patch_t deadpool_le_1_16_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",    0x259ce0ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1",  0x25a6d4ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x25a6d8ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter",   0x25ada0ULL, 0xe3a03001u, 0xe3a03000u},
    {"insider_connected_validation_banner_gate", 0x2c20f0ULL, 0xeb036565u, 0xe1a00000u},
    {"insider_connected_validation_banner_bit",  0x39b734ULL, 0xe3a04c02u, 0xe3a04000u},
};

/* Local-IC-only Radium notification arms. The shared raiser at game_base +
 * 0x39b68c maps arg 0 to the not-registered bit and arg 1 to the offline bit.
 * Normal local-IC policy pins registration and availability for the session;
 * forced-offline mode skips all local-IC patches below.
 *
 * Image-cache prewarm, independently derived from this exact ELF (SHA-256
 * 3266c93ddac2f8dc699c1bd7e1429a797ecbc1c511c820727cab62506562fd2a):
 * PreLoadSceneCache (0x2b6190) indexes nuk images before launching the native
 * LoadSceneCache worker (0x2b41bc -> 0x2b3ae8). At 0x2b68f0/0x2b68f4,
 * initialize entry+0x10 pending=1 and entry+0x11 error=0 as one halfword;
 * entry pointer/refcount fields stay zero. The worker creates missing image
 * objects itself at 0x2b4024 and queues their normal renderer upload.
 * At 0x2b3b34, publish manager+0xe8 pending=1 using the existing r3=1,
 * then fall through the normal shutdown check. No synchronization is removed.
 *
 * Idle-image reclamation (0x2b2d68) checks use_count <= 1, then the unsigned
 * display-frame age at 0x2b2e40. Retain unused decoded images for 8960 frame
 * ticks instead of 60 so the first IC screen can reuse the startup work. The
 * normal reference-count check, reclamation and renderer cleanup remain
 * intact. 8960 (CMP imm8 0x23 ror 24) replaces the original 3600 pick:
 * measured runs on 2026-09-21/22 put the first NetLoginOverlay init anywhere
 * from ~26 s to ~49 s of uptime depending on live IC traffic, and with 3600
 * ticks (~36 s at the observed reclaim cadence) a late first IC screen
 * reloaded 33-42 images synchronously because the prewarmed entries had just
 * expired. 8960 ticks (~90 s) covers the observed spread with margin; the
 * memory cost is the same 146-image peak held for a longer idle window.
 * This build indexes 146 PNGs (~63.2 MiB RGBA payload); this moves work into
 * startup and uses more temporary memory. See the Spike 2 README for scope.
 *
 * PNG decoder thread-safety companion (same ELF, derived 2026-09-22): the
 * prewarm makes the LoadSceneCache worker decode PNGs while other game
 * threads also decode synchronously, and the game's vendored stb_image_aug
 * zlib inflater keeps ONE code-length huffman table in BSS: compute_huffman_
 * codes (0x536aa4) loads &z_codelength (0x7575ec, sole reference: literal
 * word 0x536cb8) for zbuild_huffman (0x536b38 -> bl 0x536b44) and for the
 * code-length zhuffman_decode loop (0x536b70 -> bl 0x536b74). Two threads
 * inflating dynamic-huffman DEFLATE blocks concurrently rebuild and read
 * that shared table and intermittently trip `assert(z->size[b] == s)` at
 * stb_image_aug.c:1743 (zhuffman_decode 0x536748, guest SIGABRT; observed
 * installed-smoke-1 2026-09-21). Fix as upstream stb_image later did: make
 * the table per-decoder. r5 holds the zbuf `a` for the whole function
 * (`mov r5, r0` at 0x536ab0; callee-saved across zreceive), and a->z_length
 * (a+0x20, sizeof(zhuffman)=0x7e4, z_distance at a+0x804 per the builds at
 * 0x536c50/0x536c78) is dead storage during the code-length phase: compute_
 * huffman_codes itself rebuilds z_length then z_distance from the decoded
 * lencodes before any consumer runs. Rewrite both literal loads to
 * `add rX, r5, #0x20` so each decode uses its own zbuf. Single-thread
 * semantics are unchanged. These sit in the local-IC list because the
 * prewarm above creates the sustained decode concurrency; forced-offline
 * mode keeps the original instructions with the rest of this list.
 * Residual (documented, not patched): init_defaults' one-shot lazy fill of
 * default_length/default_distance (0x757df0/0x757dd0, guard byte 0x757def
 * checked at 0x536d38) is unsynchronized, but its stores stay ordered on a
 * TSO host and the window exists only before the first fixed-huffman block
 * ever decoded. */
static const machine_word_patch_t deadpool_le_1_16_0_local_ic_word_patches[] = {
    {"image_cache_idle_retention", 0x2b2e40ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x2b68f0ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error",     0x2b68f4ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker",  0x2b3b34ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf",   0x536b38ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf",  0x536b70ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x39b6ecULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x39b6f8ULL, 0x03a04080u, 0x03a04000u},
};

static const machine_patch_profile_t deadpool_le_1_16_0_patch_profile = {
    .factory_config_bl_sites = deadpool_le_1_16_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(deadpool_le_1_16_0_factory_config_bl_sites) /
                                    sizeof(deadpool_le_1_16_0_factory_config_bl_sites[0]),
    .runtime_word_patches = deadpool_le_1_16_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(deadpool_le_1_16_0_runtime_word_patches) /
                                sizeof(deadpool_le_1_16_0_runtime_word_patches[0]),
    .local_ic_word_patches = deadpool_le_1_16_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(deadpool_le_1_16_0_local_ic_word_patches) /
                                 sizeof(deadpool_le_1_16_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided Setup completion marker — writer twin sub_38c9a4 writes {language, 2,
 * checksum16_le} to EEPROM slave 0x50 offset 0x140, same shape as D&D/Godzilla. */
static const machine_eeprom_marker_repair_t deadpool_le_1_16_0_eeprom_marker_repairs[] = {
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

/* Deadpool LE 1.16.0 — Spike 2 (armhf ELF32 EXEC, image base 0x8000; code VA =
 * file offset + 0x8000, RW VA = file offset + 0x10000; game_base resolves to 0).
 * Third Spike-2 bring-up, after Godzilla LE 1.14.0 (the RE reference twin) and
 * Dungeons & Dragons LE 1.01.0.
 *
 * Provisional profile: identity, switch anchors, nodebus commissioning, lower-level
 * factory/SD validation patches, and the guided-setup EEPROM marker are derived
 * from THIS binary and Spike-2 twins. Inventory, steppers/layout, nodebus
 * version-walk anchors, and slot serials remain fail-closed until derived or
 * proven at runtime. An un-derived VA is skipped by the shim; a wrong one
 * SIGSEGVs or, worse, lands on a mapped function and silently runs the
 * wrong code.
 *
 * Identity provenance: netbridge 0.5.0 (usr/local/spike/netbridge-0_5_0.hex,
 * byte-identical to Godzilla's); node firmware 1.33.0 (the *-1_33_0.hex family in
 * the game dir — note the CONTENT differs from Godzilla's under the same version
 * string, so the version echo must come from the game's own records).
 *
 * stern_model_code / machine_configuration_code "K3" — read from the game's own
 * boot broadcast machine_configuration_number=000000-K3-FFFFFFFFFFFF on the first
 * successful --debug boot (run 2026-07-13T01.42.41). This is the FACTORY 000000
 * serial (no network); the playbook warns a factory code can differ from the
 * registered model code, so reconfirm against a registered-serial run if one
 * appears. SKU 500-55K3-01. */
/* Switch inventory. Names/manual_ids from build_inventory.py; channel/sw_id_runtime
 * RECONCILED against a live dump_switches (87/87 joined, 0 logical/raw mismatches).
 * Board->node is NON-uniform: cabinet 0/1 unchanged, playfield tool 9/10 -> node 8/9
 * (-1), and the TOPPER tool 11 -> node 12 (+1) — Deadpool's topper (its Motor Up/Mid/
 * Down position sensors). channel = node slot; sw_id_runtime = live array index. The
 * 16 ch4 DIP/aux entries carry no test-menu name and are omitted (as with King Kong). */
static const machine_switch_t deadpool_le_1_16_0_switches[] = {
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
    {"80", "1-SW-2", "Action Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"93", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"83", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"84", "1-SW-12", "Tournament Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"91", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"86", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"88", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"87", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"89", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"90", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"92", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"94", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"48", "8-SW-0", "Left Lil Deadpool Drop", 8, 0, 46},
    {"49", "8-SW-1", "Middle Lil Deadpool Drop", 8, 1, 47},
    {"50", "8-SW-2", "Right Lil Deadpool Drop", 8, 2, 48},
    /* 51 is NOT in the LE/Premium manual's 3.3 Switch Reference -- its row 51 is
       blank, and the manual's only Lil' Deadpool 3-bank switches are the three
       target optos at 8-SW-0/1/2. Name and manual_id come from the game's own
       inventory, and the row joined cleanly in the live dump_switches
       reconciliation noted above (87/87, 0 mismatches), so the input is real
       and the manual is simply incomplete. Its ROLE is inferred, not verified:
       a bank home/position switch is the natural reading of the name, and the
       DEAD/POOL 4-banks -- which the game only ever raises, and which have no
       trip coil -- carry no equivalent row (manual row 38 is blank too, and
       9-SW-15 runs straight into 9-SW-16). */
    {"51", "8-SW-3", "Lil Deadpool Drop Reset", 8, 3, 49},
    {"53", "8-SW-8", "Lil Deadpool Target", 8, 8, 50},
    {"44", "8-SW-9", "Hellhouse Eject", 8, 9, 51},
    {"54", "8-SW-10", "Lil Deadpool Lock Opto", 8, 10, 52},
    {"39", "8-SW-11", "Dazzler Spinner", 8, 11, 53},
    {"43", "8-SW-12", "Inner Loop", 8, 12, 54},
    {"42", "8-SW-13", "Left Ramp Opto", 8, 13, 55},
    {"55", "8-SW-15", "R. Katana Lane Opto", 8, 15, 56},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 57},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 58},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 59},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 60},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 61},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 62, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 63, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"27", "8-SW-28", "Shooter Lane", 8, 28, 64},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 65},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 66},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 67},
    {"20", "8-SW-32", "Trough 6", 8, 32, 68},
    {"21", "8-SW-33", "Trough 5", 8, 33, 69},
    {"22", "8-SW-34", "Trough 4", 8, 34, 70},
    {"23", "8-SW-35", "Trough 3", 8, 35, 71},
    {"24", "8-SW-36", "Trough 2", 8, 36, 72},
    {"25", "8-SW-37", "Trough 1", 8, 37, 73},
    {"26", "8-SW-38", "Trough Jam", 8, 38, 74},
    {"52", "9-SW-0", "Colossal JP Target", 9, 0, 75},
    {"45", "9-SW-1", "Top L. Ramp Opto", 9, 1, 76},
    {"33", "9-SW-8", "DEA(D) Drop Target", 9, 8, 77},
    {"32", "9-SW-9", "DE(A)D Drop Target", 9, 9, 78},
    {"31", "9-SW-10", "D(E)AD Drop Target", 9, 10, 79},
    {"30", "9-SW-11", "(D)EAD Drop Target", 9, 11, 80},
    {"34", "9-SW-12", "(P)OOL Drop Target", 9, 12, 81},
    {"35", "9-SW-13", "P(O)OL Drop Target", 9, 13, 82},
    {"36", "9-SW-14", "PO(O)L Drop Target", 9, 14, 83},
    {"37", "9-SW-15", "POO(L) Drop Target", 9, 15, 84},
    {"46", "9-SW-16", "Wolverine Spinner", 9, 16, 85},
    {"69", "9-SW-17", "BA(M)!", 9, 17, 86},
    {"70", "9-SW-18", "BAM(!)", 9, 18, 87},
    {"61", "9-SW-19", "Lock 1", 9, 19, 88},
    {"62", "9-SW-20", "Lock 2", 9, 20, 89},
    {"63", "9-SW-21", "Lock 3", 9, 21, 90},
    {"64", "9-SW-22", "Lock 4", 9, 22, 91},
    {"28", "9-SW-23", "Up/Down Ramp", 9, 23, 92},
    {"40", "9-SW-24", "Left Orbit", 9, 24, 93},
    {"71", "9-SW-25", "Right Orbit", 9, 25, 94},
    {"67", "9-SW-26", "(B)AM!", 9, 26, 95},
    {"68", "9-SW-27", "B(A)M!", 9, 27, 96},
    {"57", "9-SW-28", "Left Pop Bumper", 9, 28, 97},
    {"58", "9-SW-29", "Right Pop Bumper", 9, 29, 98},
    {"59", "9-SW-30", "Bottom Pop Bumper", 9, 30, 99},
    {"66", "9-SW-31", "Top Target", 9, 31, 100},
    {"100", "12-SW-4", "Motor Up", 12, 4, 101},
    {"101", "12-SW-5", "Motor Mid", 12, 5, 102},
    {"102", "12-SW-6", "Motor Down", 12, 6, 103},
};

/* Driver/coil inventory. Playfield tool 9/10 -> node 8/9 (-1, same as switches);
 * the runtime driver_change fire distribution corroborates (nodes 8/9 busiest);
 * cabinet 1 unchanged. Includes the Shaker Motor (MOTOR) and coin/ticket meters
 * (DIGITAL). The topper MOTOR (node 12, per the Motor Up/Mid/Down sensors) is not in
 * the object array and does not fire at attract — a follow-up once a run exercises
 * the topper or the service manual gives its channel. */
static const machine_driver_t deadpool_le_1_16_0_drivers[] = {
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
    {"18", "8-DR-6", "Hellhouse Eject", 8, 6, MACHINE_DRIVER_COIL},
    {"15", "8-DR-7", "Lil Deadpool 3 Bank Drop Trip", 8, 7, MACHINE_DRIVER_COIL},
    {"16", "8-DR-8", "Lil Deadpool 3 Bank Drop Reset", 8, 8, MACHINE_DRIVER_COIL},
    {"23", "9-DR-0", "Lock Post", 9, 0, MACHINE_DRIVER_COIL},
    {"14", "9-DR-1", "Right 4 Bank Drop Reset", 9, 1, MACHINE_DRIVER_COIL},
    {"19", "9-DR-2", "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"20", "9-DR-3", "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"21", "9-DR-4", "Bottom Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"13", "9-DR-5", "Up/Down Ramp-Hold", 9, 5, MACHINE_DRIVER_COIL},
    {"24", "9-DR-6", "Left/Right Control Gates", 9, 6, MACHINE_DRIVER_COIL},
    {"25", "9-DR-7", "Up/Down Ramp", 9, 7, MACHINE_DRIVER_COIL},
    {"12", "9-DR-8", "Left 4 Bank Drop Reset", 9, 8, MACHINE_DRIVER_COIL},
};

/* Drivers the game energizes and leaves energized until an explicit 0x4D
 * CoilStop -- true holds, not pulses, so nodebus_driver_fire_duration_ms gives
 * them duration 0 (no auto-expiry) instead of the default pulse.
 *
 * 9-DR-5 Up/Down Ramp-Hold is the 31-4000 hold winding of the Katana up/down
 * ramp (manual 500-55K2-01 s3.2; it shares assembly part 090-5083-00-ND with
 * the 26-1200 power winding on 9-DR-7). Measured 2026-08-18 in this build's
 * Device Tests -> Up Down Ramp Test: "RAMP IS UP" is the de-energized rest
 * state with both drivers at 0 and no traffic at all; selecting "lower" fires
 * 9-DR-7 at level 200 and 9-DR-5 at level 255 in the same millisecond, then
 * re-asserts 9-DR-5 at 255 about every 1.07 s for as long as the ramp stays
 * down, with no level-0 event in between, and ends the whole span with one
 * nodebus_4d release on both. Reported as a 120 ms pulse the level decays
 * between refreshes and a host that honours the duration drops the ramp.
 *
 * 9-DR-7 Up/Down Ramp stays out: the CPU does leave it commanded on for the
 * whole span, but it is the kick winding, and its own 0x40 frame carries the
 * kick/hold split the node's local reflex model applies (level 200 came from
 * the kick field, 9-DR-5's 255 from hold). A 26-1200 coil cannot physically
 * sit at kick level for the six seconds observed, so a duration-0 hold would
 * be the wrong model for it.
 *
 * 9-DR-6 Left/Right Control Gates is the skill-shot gate selector and is held
 * the same way. Measured 2026-08-19 over two ball launches with the left
 * flipper button held: fire at level 64, then a single nodebus_4d release
 * 2085 ms and 2083 ms later -- the skill-shot window, an order of magnitude
 * past the default pulse. Launching WITHOUT the flipper held drives the coil
 * not at all, so energised is the gate open and de-energised is its rest
 * position. */
static const char *const deadpool_le_1_16_0_game_held_driver_addresses[] = {
    "9-DR-5", "9-DR-6", NULL};

/* Lamp inventory (build_inventory detects cleanly, 199 records — no King-Kong-style
 * decoy). Node map per the render-lookup semantics (machine_lamp_lookup matches
 * slot == physical led node; led_decode writes only nodes 1/8/9): playfield/backbox
 * tool 9/10/11 -> node 8/9/10 (-1), cabinet tool 1 -> node 1. The Speaker RGB block
 * (master group 6, tool board 8, 69 channels = 23 RGB pixels) is the backbox speaker
 * light board on node 7, the same -1 image, emitted below as the 7-LP rows with the
 * John Wick / X-Men layout (channel 3n = G, 3n+1 = R, 3n+2 = B; manual callouts
 * 220-288 from the lamp object array). The tool-11/node-10 block (15 rows) is
 * disabled below (#if 0) pending manual confirmation — node 10 is absent from the
 * service manual — leaving 184 live rows. 0 (slot,lp_idx) collisions.
 *
 * manual_id is NOT unique across this array: the extraction merged the manual's
 * 3.4 Light Reference and 3.5 Motor Reference tables, and each numbers from 1.
 * Only 9-LP-27 collides here (Motor Reference 1 vs Light Reference 1, Coin
 * Enable), and MACHINE_LAMP_MOTOR resolves it — the emit path gives motor rows
 * their own host ID space. Any future row taken from the Motor Reference must be
 * classified MOTOR for the same reason. */
static const machine_lamp_t deadpool_le_1_16_0_lamps[] = {
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"150", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"5", "1-LP-4", "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"4", "1-LP-5", "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"6", "1-LP-7", "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"220", "7-LP-1", "Speaker 1-R", 7, 1, MACHINE_LAMP_RGB_R},
    {"221", "7-LP-0", "Speaker 1-G", 7, 0, MACHINE_LAMP_RGB_G},
    {"222", "7-LP-2", "Speaker 1-B", 7, 2, MACHINE_LAMP_RGB_B},
    {"223", "7-LP-4", "Speaker 2-R", 7, 4, MACHINE_LAMP_RGB_R},
    {"224", "7-LP-3", "Speaker 2-G", 7, 3, MACHINE_LAMP_RGB_G},
    {"225", "7-LP-5", "Speaker 2-B", 7, 5, MACHINE_LAMP_RGB_B},
    {"226", "7-LP-7", "Speaker 3-R", 7, 7, MACHINE_LAMP_RGB_R},
    {"227", "7-LP-6", "Speaker 3-G", 7, 6, MACHINE_LAMP_RGB_G},
    {"228", "7-LP-8", "Speaker 3-B", 7, 8, MACHINE_LAMP_RGB_B},
    {"229", "7-LP-10", "Speaker 4-R", 7, 10, MACHINE_LAMP_RGB_R},
    {"230", "7-LP-9", "Speaker 4-G", 7, 9, MACHINE_LAMP_RGB_G},
    {"231", "7-LP-11", "Speaker 4-B", 7, 11, MACHINE_LAMP_RGB_B},
    {"232", "7-LP-13", "Speaker 5-R", 7, 13, MACHINE_LAMP_RGB_R},
    {"233", "7-LP-12", "Speaker 5-G", 7, 12, MACHINE_LAMP_RGB_G},
    {"234", "7-LP-14", "Speaker 5-B", 7, 14, MACHINE_LAMP_RGB_B},
    {"235", "7-LP-16", "Speaker 6-R", 7, 16, MACHINE_LAMP_RGB_R},
    {"236", "7-LP-15", "Speaker 6-G", 7, 15, MACHINE_LAMP_RGB_G},
    {"237", "7-LP-17", "Speaker 6-B", 7, 17, MACHINE_LAMP_RGB_B},
    {"238", "7-LP-19", "Speaker 7-R", 7, 19, MACHINE_LAMP_RGB_R},
    {"239", "7-LP-18", "Speaker 7-G", 7, 18, MACHINE_LAMP_RGB_G},
    {"240", "7-LP-20", "Speaker 7-B", 7, 20, MACHINE_LAMP_RGB_B},
    {"241", "7-LP-22", "Speaker 8-R", 7, 22, MACHINE_LAMP_RGB_R},
    {"242", "7-LP-21", "Speaker 8-G", 7, 21, MACHINE_LAMP_RGB_G},
    {"243", "7-LP-23", "Speaker 8-B", 7, 23, MACHINE_LAMP_RGB_B},
    {"244", "7-LP-25", "Speaker 9-R", 7, 25, MACHINE_LAMP_RGB_R},
    {"245", "7-LP-24", "Speaker 9-G", 7, 24, MACHINE_LAMP_RGB_G},
    {"246", "7-LP-26", "Speaker 9-B", 7, 26, MACHINE_LAMP_RGB_B},
    {"247", "7-LP-28", "Speaker 10-R", 7, 28, MACHINE_LAMP_RGB_R},
    {"248", "7-LP-27", "Speaker 10-G", 7, 27, MACHINE_LAMP_RGB_G},
    {"249", "7-LP-29", "Speaker 10-B", 7, 29, MACHINE_LAMP_RGB_B},
    {"250", "7-LP-31", "Speaker 11-R", 7, 31, MACHINE_LAMP_RGB_R},
    {"251", "7-LP-30", "Speaker 11-G", 7, 30, MACHINE_LAMP_RGB_G},
    {"252", "7-LP-32", "Speaker 11-B", 7, 32, MACHINE_LAMP_RGB_B},
    {"253", "7-LP-34", "Speaker 12-R", 7, 34, MACHINE_LAMP_RGB_R},
    {"254", "7-LP-33", "Speaker 12-G", 7, 33, MACHINE_LAMP_RGB_G},
    {"255", "7-LP-35", "Speaker 12-B", 7, 35, MACHINE_LAMP_RGB_B},
    {"256", "7-LP-37", "Speaker 13-R", 7, 37, MACHINE_LAMP_RGB_R},
    {"257", "7-LP-36", "Speaker 13-G", 7, 36, MACHINE_LAMP_RGB_G},
    {"258", "7-LP-38", "Speaker 13-B", 7, 38, MACHINE_LAMP_RGB_B},
    {"259", "7-LP-40", "Speaker 14-R", 7, 40, MACHINE_LAMP_RGB_R},
    {"260", "7-LP-39", "Speaker 14-G", 7, 39, MACHINE_LAMP_RGB_G},
    {"261", "7-LP-41", "Speaker 14-B", 7, 41, MACHINE_LAMP_RGB_B},
    {"262", "7-LP-43", "Speaker 15-R", 7, 43, MACHINE_LAMP_RGB_R},
    {"263", "7-LP-42", "Speaker 15-G", 7, 42, MACHINE_LAMP_RGB_G},
    {"264", "7-LP-44", "Speaker 15-B", 7, 44, MACHINE_LAMP_RGB_B},
    {"265", "7-LP-46", "Speaker 16-R", 7, 46, MACHINE_LAMP_RGB_R},
    {"266", "7-LP-45", "Speaker 16-G", 7, 45, MACHINE_LAMP_RGB_G},
    {"267", "7-LP-47", "Speaker 16-B", 7, 47, MACHINE_LAMP_RGB_B},
    {"268", "7-LP-49", "Speaker 17-R", 7, 49, MACHINE_LAMP_RGB_R},
    {"269", "7-LP-48", "Speaker 17-G", 7, 48, MACHINE_LAMP_RGB_G},
    {"270", "7-LP-50", "Speaker 17-B", 7, 50, MACHINE_LAMP_RGB_B},
    {"271", "7-LP-52", "Speaker 18-R", 7, 52, MACHINE_LAMP_RGB_R},
    {"272", "7-LP-51", "Speaker 18-G", 7, 51, MACHINE_LAMP_RGB_G},
    {"273", "7-LP-53", "Speaker 18-B", 7, 53, MACHINE_LAMP_RGB_B},
    {"274", "7-LP-55", "Speaker 19-R", 7, 55, MACHINE_LAMP_RGB_R},
    {"275", "7-LP-54", "Speaker 19-G", 7, 54, MACHINE_LAMP_RGB_G},
    {"276", "7-LP-56", "Speaker 19-B", 7, 56, MACHINE_LAMP_RGB_B},
    {"277", "7-LP-58", "Speaker 20-R", 7, 58, MACHINE_LAMP_RGB_R},
    {"278", "7-LP-57", "Speaker 20-G", 7, 57, MACHINE_LAMP_RGB_G},
    {"279", "7-LP-59", "Speaker 20-B", 7, 59, MACHINE_LAMP_RGB_B},
    {"280", "7-LP-61", "Speaker 21-R", 7, 61, MACHINE_LAMP_RGB_R},
    {"281", "7-LP-60", "Speaker 21-G", 7, 60, MACHINE_LAMP_RGB_G},
    {"282", "7-LP-62", "Speaker 21-B", 7, 62, MACHINE_LAMP_RGB_B},
    {"283", "7-LP-64", "Speaker 22-R", 7, 64, MACHINE_LAMP_RGB_R},
    {"284", "7-LP-63", "Speaker 22-G", 7, 63, MACHINE_LAMP_RGB_G},
    {"285", "7-LP-65", "Speaker 22-B", 7, 65, MACHINE_LAMP_RGB_B},
    {"286", "7-LP-67", "Speaker 23-R", 7, 67, MACHINE_LAMP_RGB_R},
    {"287", "7-LP-66", "Speaker 23-G", 7, 66, MACHINE_LAMP_RGB_G},
    {"288", "7-LP-68", "Speaker 23-B", 7, 68, MACHINE_LAMP_RGB_B},
    {"151", "8-LP-0", "Bottom GI", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1", "Mid Left GI", 8, 1, MACHINE_LAMP_GI},
    {"153", "8-LP-2", "Mid Right GI", 8, 2, MACHINE_LAMP_GI},
    {"81", "8-LP-3", "Lil Deadpool Flood-R", 8, 3, MACHINE_LAMP_RGB_R},
    {"82", "8-LP-4", "Lil Deadpool Flood-G", 8, 4, MACHINE_LAMP_RGB_G},
    {"83", "8-LP-5", "Lil Deadpool Flood-B", 8, 5, MACHINE_LAMP_RGB_B},
    {"22", "8-LP-8", "Megalodon", 8, 8, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-9", "T-Rex", 8, 9, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-10", "3X", 8, 10, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-11", "Shoot Again", 8, 11, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-12", "5X", 8, 12, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-13", "2X", 8, 13, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-14", "4X", 8, 14, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-15", "Regenerate", 8, 15, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-16", "Left Outlane", 8, 16, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-17", "Left Inlane", 8, 17, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-18", "Juggernaut", 8, 18, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-19", "Mystique", 8, 19, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-20", "Sabretooth", 8, 20, MACHINE_LAMP_FEATURE},
    {"40", "8-LP-21", "Sauron", 8, 21, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-22", "Right Inlane", 8, 22, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-23", "Right Outlane", 8, 23, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-24", "POO(L)", 8, 24, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-25", "PO(O)L", 8, 25, MACHINE_LAMP_FEATURE},
    {"115", "8-LP-26", "BAM(!)", 8, 26, MACHINE_LAMP_FEATURE},
    {"116", "8-LP-27", "BA(M)!", 8, 27, MACHINE_LAMP_FEATURE},
    {"117", "8-LP-28", "Top Lane Right Center", 8, 28, MACHINE_LAMP_FEATURE},
    {"118", "8-LP-29", "Top Lane Right", 8, 29, MACHINE_LAMP_FEATURE},
    {"162", "8-LP-30", "Truck Flash", 8, 30, MACHINE_LAMP_FLASHER},
    {"41", "8-LP-32", "Mr Sinister", 8, 32, MACHINE_LAMP_FEATURE},
    {"86", "8-LP-33", "Right Katana 1", 8, 33, MACHINE_LAMP_FEATURE},
    {"87", "8-LP-34", "Right Katana 2", 8, 34, MACHINE_LAMP_FEATURE},
    {"73", "8-LP-35", "Left Eye", 8, 35, MACHINE_LAMP_FEATURE},
    {"74", "8-LP-36", "Right Eye", 8, 36, MACHINE_LAMP_FEATURE},
    {"77", "8-LP-37", "3-Bank Drop Target Left", 8, 37, MACHINE_LAMP_FEATURE},
    {"78", "8-LP-38", "3-Bank Drop Target Center", 8, 38, MACHINE_LAMP_FEATURE},
    {"79", "8-LP-39", "3-Bank Drop Target Right", 8, 39, MACHINE_LAMP_FEATURE},
    {"36", "8-LP-40", "P(O)OL", 8, 40, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-41", "(P)OOL", 8, 41, MACHINE_LAMP_FEATURE},
    {"96", "8-LP-42", "Domino Team Up", 8, 42, MACHINE_LAMP_FEATURE},
    {"97", "8-LP-43", "Right Orbit Weapon", 8, 43, MACHINE_LAMP_FEATURE},
    {"98", "8-LP-44", "Right Orbit Arrow-R", 8, 44, MACHINE_LAMP_RGB_R},
    {"99", "8-LP-45", "Right Orbit Arrow-G", 8, 45, MACHINE_LAMP_RGB_G},
    {"100", "8-LP-46", "Right Orbit Arrow-B", 8, 46, MACHINE_LAMP_RGB_B},
    {"88", "8-LP-47", "Right Katana 3", 8, 47, MACHINE_LAMP_FEATURE},
    {"89", "8-LP-48", "Right Ramp Weapon", 8, 48, MACHINE_LAMP_FEATURE},
    {"92", "8-LP-49", "Right Ramp Arrow-B", 8, 49, MACHINE_LAMP_RGB_B},
    {"91", "8-LP-50", "Right Ramp Arrow-G", 8, 50, MACHINE_LAMP_RGB_G},
    {"90", "8-LP-51", "Right Ramp Arrow-R", 8, 51, MACHINE_LAMP_RGB_R},
    {"121", "8-LP-52", "Katana Handle 1", 8, 52, MACHINE_LAMP_FEATURE},
    {"122", "8-LP-53", "Katana Handle 2", 8, 53, MACHINE_LAMP_FEATURE},
    {"123", "8-LP-54", "Katana Handle 3", 8, 54, MACHINE_LAMP_FEATURE},
    {"124", "8-LP-55", "Katana Handle 4", 8, 55, MACHINE_LAMP_FEATURE},
    {"125", "8-LP-56", "Katana Handle 5", 8, 56, MACHINE_LAMP_FEATURE},
    {"126", "8-LP-57", "Katana Handle 6", 8, 57, MACHINE_LAMP_FEATURE},
    {"127", "8-LP-58", "Katana Handle 7", 8, 58, MACHINE_LAMP_FEATURE},
    {"93", "8-LP-63", "Lock", 8, 63, MACHINE_LAMP_FEATURE},
    {"154", "9-LP-0", "Upper Left GI", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1", "Upper Right GI", 9, 1, MACHINE_LAMP_GI},
    {"156", "9-LP-2", "Backpanel GI", 9, 2, MACHINE_LAMP_GI},
    {"165", "9-LP-3", "T-Rex Backpanel Flash", 9, 3, MACHINE_LAMP_FLASHER},
    {"166", "9-LP-4", "Juggernaut Backpanel Flash", 9, 4, MACHINE_LAMP_FLASHER},
    {"167", "9-LP-5", "Mystique Backpanel Flash", 9, 5, MACHINE_LAMP_FLASHER},
    {"168", "9-LP-6", "Sabretooth Backpanel Flash", 9, 6, MACHINE_LAMP_FLASHER},
    {"169", "9-LP-7", "Megalodon Backpanel Flash", 9, 7, MACHINE_LAMP_FLASHER},
    {"33", "9-LP-8", "DEA(D)", 9, 8, MACHINE_LAMP_FEATURE},
    {"51", "9-LP-9", "Left Katana 1", 9, 9, MACHINE_LAMP_FEATURE},
    {"52", "9-LP-10", "Left Katana 2", 9, 10, MACHINE_LAMP_FEATURE},
    {"53", "9-LP-11", "Left Katana 3", 9, 11, MACHINE_LAMP_FEATURE},
    {"54", "9-LP-12", "Left Ramp Weapon", 9, 12, MACHINE_LAMP_FEATURE},
    {"30", "9-LP-13", "(D)EAD", 9, 13, MACHINE_LAMP_FEATURE},
    {"31", "9-LP-14", "D(E)AD", 9, 14, MACHINE_LAMP_FEATURE},
    {"32", "9-LP-15", "DE(A)D", 9, 15, MACHINE_LAMP_FEATURE},
    {"57", "9-LP-16", "Left Ramp Arrow-B", 9, 16, MACHINE_LAMP_RGB_B},
    {"56", "9-LP-17", "Left Ramp Arrow-G", 9, 17, MACHINE_LAMP_RGB_G},
    {"55", "9-LP-18", "Left Ramp Arrow-R", 9, 18, MACHINE_LAMP_RGB_R},
    {"160", "9-LP-19", "Dazzler Spinner Flash", 9, 19, MACHINE_LAMP_FLASHER},
    {"43", "9-LP-20", "Dazzler Team Up", 9, 20, MACHINE_LAMP_FEATURE},
    {"44", "9-LP-21", "Disco", 9, 21, MACHINE_LAMP_FEATURE},
    {"45", "9-LP-22", "Left Orbit Weapon", 9, 22, MACHINE_LAMP_FEATURE},
    {"46", "9-LP-23", "Left Orbit Arrow-R", 9, 23, MACHINE_LAMP_RGB_R},
    {"47", "9-LP-24", "Left Orbit Arrow-G", 9, 24, MACHINE_LAMP_RGB_G},
    {"48", "9-LP-25", "Left Orbit Arrow-B", 9, 25, MACHINE_LAMP_RGB_B},
    {"164", "9-LP-26", "Disco Ball Flash (X2)", 9, 26, MACHINE_LAMP_FLASHER},
    /* Manual 3.5 Motor Reference, the table's only row: ID 1, address 9-LP-27,
     * type Motor, part 520-8055-00. It is a single LP drive line, not one of
     * the three-line H-bridge groups on the same page. The manual's 5.24 parts
     * listing identifies the attached mechanism as Stern 041-5111-00: a 24 VDC,
     * 12-RPM clutched motor. It has no position or feedback path.
     *
     * The Deadpool LPC1313 uses normal LED opcodes to set this line's target,
     * and 0x72 only gates the controller's 1280-Hz PWM output. KIKI_OUTPUT_MOTOR
     * therefore exposes the target writes (0 = off, 40 = the observed drive),
     * never PWM mask edges. In a deterministic physical Disco Multiball chain,
     * the output is 0 at "Disco MB / Ready", 40 after Left Orbit -> Dazzler
     * Spinner starts the mode, then 0 after the two additional balls are served.
     * Do not infer an angular position or consume per-mask PWM activity from
     * this one-wire motor output. */
    {"1", "9-LP-27", "Disco Ball Motor", 9, 27, MACHINE_LAMP_MOTOR},
    {"60", "9-LP-32", "Colossus Team Up", 9, 32, MACHINE_LAMP_FEATURE},
    {"59", "9-LP-33", "Special", 9, 33, MACHINE_LAMP_FEATURE},
    {"66", "9-LP-34", "Quest", 9, 34, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-35", "Mystery", 9, 35, MACHINE_LAMP_FEATURE},
    {"68", "9-LP-36", "Extra Ball", 9, 36, MACHINE_LAMP_FEATURE},
    {"171", "9-LP-37", "Bottom Pop Bumper", 9, 37, MACHINE_LAMP_FEATURE},
    {"172", "9-LP-38", "Left Pop Bumper", 9, 38, MACHINE_LAMP_FEATURE},
    {"173", "9-LP-39", "Right Pop Bumper", 9, 39, MACHINE_LAMP_FEATURE},
    {"163", "9-LP-40", "Pop Bumper Flash", 9, 40, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-41", "Eject Flash", 9, 41, MACHINE_LAMP_FLASHER},
    {"69", "9-LP-43", "Weapon Jackpot", 9, 43, MACHINE_LAMP_FEATURE},
    {"80", "9-LP-44", "Colossal Jackpot", 9, 44, MACHINE_LAMP_FEATURE},
    {"103", "9-LP-45", "Wolverine Team Up", 9, 45, MACHINE_LAMP_FEATURE},
    {"104", "9-LP-46", "Center Loop Weapon", 9, 46, MACHINE_LAMP_FEATURE},
    {"105", "9-LP-47", "Center Loop Arrow-R", 9, 47, MACHINE_LAMP_RGB_R},
    {"106", "9-LP-48", "Center Loop Arrow-G", 9, 48, MACHINE_LAMP_RGB_G},
    {"107", "9-LP-49", "Center Loop Arrow-B", 9, 49, MACHINE_LAMP_RGB_B},
    {"161", "9-LP-50", "Wolverine Spinner Flash", 9, 50, MACHINE_LAMP_FLASHER},
    {"70", "9-LP-51", "Battle", 9, 51, MACHINE_LAMP_FEATURE},
    {"62", "9-LP-52", "Inner Loop Arrow-R", 9, 52, MACHINE_LAMP_RGB_R},
    {"63", "9-LP-53", "Inner Loop Arrow-G", 9, 53, MACHINE_LAMP_RGB_G},
    {"64", "9-LP-54", "Inner Loop Arrow-B", 9, 54, MACHINE_LAMP_RGB_B},
    {"61", "9-LP-55", "Inner Loop Weapon", 9, 55, MACHINE_LAMP_FEATURE},
    /* Node 10 lamps disabled pending manual confirmation (see nodebus slot-10 note).
     * These 15 rows map to node 10, which is absent from the DEADPOOL_LE service
     * manual. The topper's real LEDs are the binary's "Topper Center LED" group and
     * its motor is node 12 (Motor Up/Mid/Down = 12-SW-4/5/6). Re-enable or renumber
     * once the manual settles the correct node. #if 0 rather than a block
     * comment so the TODO(PROPAGATE) marker below stays intact. */
#if 0
    {"194", "10-LP-0", "Main LED Strip", 10, 0, MACHINE_LAMP_FEATURE},
    {"180", "10-LP-1", "Back Left 1", 10, 1, MACHINE_LAMP_FEATURE},
    {"181", "10-LP-2", "Back Left 2", 10, 2, MACHINE_LAMP_FEATURE},
    {"182", "10-LP-3", "Back Left 3", 10, 3, MACHINE_LAMP_FEATURE},
    {"183", "10-LP-4", "Back Left 4", 10, 4, MACHINE_LAMP_FEATURE},
    {"184", "10-LP-5", "Back Left 5", 10, 5, MACHINE_LAMP_FEATURE},
    {"185", "10-LP-6", "Back Left 6", 10, 6, MACHINE_LAMP_FEATURE},
    {"186", "10-LP-7", "Back Right 1", 10, 7, MACHINE_LAMP_FEATURE},
    {"187", "10-LP-8", "Back Right 2", 10, 8, MACHINE_LAMP_FEATURE},
    {"188", "10-LP-9", "Back Right 3", 10, 9, MACHINE_LAMP_FEATURE},
    {"189", "10-LP-10", "Back Right 4", 10, 10, MACHINE_LAMP_FEATURE},
    {"190", "10-LP-11", "Back Right 5", 10, 11, MACHINE_LAMP_FEATURE},
    {"191", "10-LP-12", "Back Right 6", 10, 12, MACHINE_LAMP_FEATURE},
    {"192", "10-LP-13", "Hand Spotlight", 10, 13, MACHINE_LAMP_FEATURE},
    /* TODO(PROPAGATE lamps.kind:MACHINE_LAMP_MOTOR): added 2026-08-14 (motor ID
       space); derived for 9-LP-27 above. This row is NOT from the LE service
       manual (500-55K2-01): its 3.5 Motor Reference has one entry, the disco
       ball at 9-LP-27, and
       neither ID 289 nor address 10-LP-15 appears anywhere in that document. Nor
       does any other row of this node-10 block: none of "Main LED Strip", "Hand
       Spotlight" or the Back Left/Right names is in the manual either, so the
       whole block came from the binary inventory rather than an operator table,
       and ID 289 sits well outside the block's own 180-194 run. Left FEATURE
       until a source that documents this board says what drives it. */
    {"289", "10-LP-15", "Motor", 10, 15, MACHINE_LAMP_FEATURE},
#endif
};

/* Diagnostic instruction trace over the legacy 128x32 service-page pipeline, the
 * path the self-drawing operator test screens use instead of a Radium menu-page
 * object. Recovered by static analysis of this ELF; each point is an ENTRY
 * address, so the captured r0/r1 are that function's first two arguments.
 *
 *   disco_page  0x145c48  Disco Ball Test's own modal page loop (reached through
 *               the game-specific test table's thunk at 0x146054). Katana Lock
 *               (0xdffc8), Topper Motor (0x142b64) and Up Down Ramp (0x146e44)
 *               are the same shape; Left/Right Drop Bank instead construct a
 *               MenuPage object and never enter this pipeline.
 *   page_clear  0x15e680  memset of one 4096-byte page in the 30-page pool at
 *               0x6bec3c, selected by the back-page index at 0x6dccd8.
 *   page_text   0x14f0d8  draw one text id into that page.
 *   page_publish 0x15db5c publish the front/back pair.
 *   page_blit   0x34cac0  copy the pair into the image object at *(0x6bec38),
 *               128 columns x 32 rows, one pixel per call to 0x34ca50.
 *   img_attach  0x278c18  attach that image to the display node at *(0x6dcc3c).
 *   sprite_draw 0x52a19c  Radium's sprite draw. Its second argument is a params
 *               struct: +0x04/+0x08 position x/y, +0x0c/+0x10 size x/y,
 *               +0x24 rotation. Size feeds the model matrix's x/y scale.
 *   set_matrix4 0x52d85c  Shader::SetMatrix4(shader, name, mat4, use). Reached
 *               from sprite_draw at 0x52a338 to upload "model".
 *
 * Measured 2026-08-16 on a live run of the Disco Ball Test: every point up to
 * page_blit fires (90 frames, 5 text ids each) and the 1024x256 RGBA texture
 * reaches GL with the correct page content, but the quad was drawn with a model
 * matrix whose x/y scale and translate were all zero, because the sprite was
 * sized from a display surface the fbdev shim reported as 0x0. Fixed in
 * platforms/spike2/guest/headless/spike2_headless.c; these points stay as the
 * way to re-localise the pipeline if it blanks again: whichever point stops
 * behaving names the broken link. */
static const machine_guest_trace_point_t deadpool_le_1_16_0_trace_points[] = {
    {"disco_page",   0x145c48ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_clear",   0x15e680ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_text",    0x14f0d8ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_publish", 0x15db5cULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"page_blit",    0x34cac0ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"img_attach",   0x278c18ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"sprite_draw",  0x52a19cULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"set_matrix4",  0x52d85cULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

/* Radium display-manager globals at 0x6dcbc0, read-only. The legacy
 * operator-page Sprite is sized once at construction from the display surface's
 * dimensions at +0x98/+0x9c, which the guest fills from the fbdev helper's
 * reported panel geometry. Both read 0 while spike2_headless.c's
 * fbGetDisplayGeometry stubbed 0x0, which is what blanked the self-drawing
 * device-test pages; they read 1360x768 once it reports the real panel. Kept as
 * the tripwire for that regression. */
static const machine_profile_probe_t deadpool_le_1_16_0_probes[] = {
    {"dmd_surface_w", 0x6dcc58ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"dmd_surface_h", 0x6dcc5cULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    /* The sprite the operator-page draw actually uses: *(0x6bec38) is the page
     * image object, its +0x30 is that sprite, and the sprite carries its size
     * at +0x0c/+0x10 as floats (read as raw u32 here). Zero means blank. */
    {"dmd_sprite_w",  0x6bec38ULL, {0, 0x30, 0x0c}, 2, 4, 0, 0, 0, NULL, 0},
    {"dmd_sprite_h",  0x6bec38ULL, {0, 0x30, 0x10}, 2, 4, 0, 0, 0, NULL, 0},
};

static const machine_profile_probe_profile_t deadpool_le_1_16_0_probe_profile = {
    .probes = deadpool_le_1_16_0_probes,
    .probe_count = sizeof(deadpool_le_1_16_0_probes) /
                   sizeof(deadpool_le_1_16_0_probes[0]),
    .verified = 1,
};

static const machine_guest_trace_profile_t deadpool_le_1_16_0_trace_profile = {
    .points = deadpool_le_1_16_0_trace_points,
    .point_count = sizeof(deadpool_le_1_16_0_trace_points) /
                   sizeof(deadpool_le_1_16_0_trace_points[0]),
    .verified = 1,
};

/* Exact-image read-only startup witnesses; qualification is recorded in STARTUP_READINESS.md.
 * See STARTUP_READINESS.md for producer/frame/queue evidence. */
static const machine_startup_profile_t deadpool_le_1_16_0_startup = {
    .game_sha256 = "3266c93ddac2f8dc699c1bd7e1429a797ecbc1c511c820727cab62506562fd2a",
    .initialization_entry_va = 0x3b839cULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x2581b0ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x2a34a8ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x2a36e0ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x2f7860ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x72cbe4ULL,
    .node_state_va = 0x72ccc8ULL,
    .boot_complete_va = 0x73b0d0ULL,
    .factory_bitmap_pointer_va = 0x733f68ULL,
    .bitmap_size = 8,
    .verified = 1,
};

const machine_profile_t deadpool_le_1_16_0_profile = {
    .profile_id = "DEADPOOL_LE/1.16.0",
    .startup = &deadpool_le_1_16_0_startup,
    .game_id = "DEADPOOL_LE",
    .game_version = "1.16.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "DEADPOOL_LE 1.16.0",
    .game_dir_name = "deadpool_le",
    .stern_model_code = "K3",        /* 000000-K3-… boot broadcast; factory-serial caveat above */
    .stern_game_number = "500-55K3-01",
    .machine_configuration_code = "K3",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    .switches = deadpool_le_1_16_0_switches,
    .switch_count = sizeof(deadpool_le_1_16_0_switches) / sizeof(deadpool_le_1_16_0_switches[0]),
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = deadpool_le_1_16_0_drivers,
    .driver_count = sizeof(deadpool_le_1_16_0_drivers) / sizeof(deadpool_le_1_16_0_drivers[0]),
    .game_held_driver_addresses = deadpool_le_1_16_0_game_held_driver_addresses,
    .lamps = deadpool_le_1_16_0_lamps,
    .lamp_count = sizeof(deadpool_le_1_16_0_lamps) / sizeof(deadpool_le_1_16_0_lamps[0]),

    /* Switch anchors are derived from this ELF, full-body twinchecked, and
     * covered by the profile tests. Live profile-verified runs have exercised
     * the mapped inputs without logical/raw mismatches or dropped events. */
    .switch_anchors = &deadpool_le_1_16_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &deadpool_le_1_16_0_frame_timer,
    .radium_text = &deadpool_le_1_16_0_radium_text,

    /* Increment 3 — nodebus commissioning. node_status_ok_patch_va is byte-guarded
     * in the shim (writes 0x07->0x02 only if the live byte is 0x07 — verified), and
     * firmware_v matches the loaded 1.33.0 records, so the default-version echo
     * classifies nodes Ok. Confirmation: --debug run shows "node-status writer
     * patched (status 7->2) @ 0x256620" and the game renders past node-board search
     * with no reset loop. */
    .nodebus = &deadpool_le_1_16_0_nodebus,
    .patches = &deadpool_le_1_16_0_patch_profile,
    .eeprom_marker_repairs = deadpool_le_1_16_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(deadpool_le_1_16_0_eeprom_marker_repairs) /
                                  sizeof(deadpool_le_1_16_0_eeprom_marker_repairs[0]),
    .start_diag = &deadpool_le_1_16_0_start_diag,
    .event_queue = &deadpool_le_1_16_0_event_queue,
    .profile_probes = &deadpool_le_1_16_0_probe_profile,
    .guest_trace = &deadpool_le_1_16_0_trace_profile,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
