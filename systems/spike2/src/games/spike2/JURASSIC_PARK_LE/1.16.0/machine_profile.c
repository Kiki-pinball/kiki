/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

#include "games/spike2/JURASSIC_PARK_LE/1.16.0/machine_profile.h"

/* Initial Jurassic Park LE 1.16.0 profile. Inventory rows are emitted by
 * tools/profilegen/build_inventory.py from this title's own ELF. Runtime
 * anchors below are independently derived from the exact binary; unproven
 * mechanisms remain fail-closed until their causal paths are validated. */
static const machine_switch_anchors_t jurassic_park_le_1_16_0_switch_anchors = {
    .switch_array_ptr_va = 0x76d9a4ULL,
    .switch_count_ptr_va = 0x7bb918ULL,
    .channel_idle_base_va = 0x76d9c8ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x39c524ULL,
    .translate_switch_va = 0x39d0c0ULL,
    .switch_ok_gate_va = 0,
    /* Diagnostic-only switch pipeline anchors. The enqueue instruction stores
     * the new edge count; the dispatch instruction stores the reconstructed
     * state immediately before handler-specific processing. The schedule call
     * receives the event id, handler address, and handler flags in r0-r2. */
    .switch_event_enqueue_va = 0x39d1ccULL,
    .switch_event_dispatch_va = 0x39ce28ULL,
    .switch_event_schedule_va = 0x39cd94ULL,
};

static const machine_frame_timer_profile_t jurassic_park_le_1_16_0_frame_timer = {
    .callback_va = 0x301a20ULL,
    .callback_argument_va = 0x73fdd0ULL,
    /* `create_dispatch_thread` passes this exact entry alongside the literal
     * `procDispatch`; the runtime hook only names the guest thread for
     * diagnostics and never changes its scheduling or execution. */
    .proc_dispatch_va = 0x29876cULL,
    .verified = 1,
};

static const machine_radium_text_profile_t jurassic_park_le_1_16_0_radium_text = {
    .render_va = 0x5532d8ULL,
    .vtable_address_point_va = 0x6c6b88ULL,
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

static const machine_nodebus_slot_t jurassic_park_le_1_16_0_nodebus_slots[] = {
    {0,  0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4,  0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {8,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {7,  0x2C40102Bu, NODEBUS_SLOT_ROLE_WS2812NODE},
};

/* Exact JP 1.16.0 descriptors at RVA 0x712704 use slots 7/8/9 for
 * speaker/lower/upper boards. The accessor at 0x3a4e14 scans forward to the
 * next active record; it does not establish a logical-10/wire-12 alias.
 * Slot 12 is the optional pinnode topper, not a TMC5041 servo. Leave it absent
 * until its package is qualified; the lamp inventory still records its wires.
 * FE execution of the supplied pin/WS applications establishes family 1/5.
 * Compatible emulated chip selections are not claims about fitted silicon. */
static const machine_nodebus_slot_version_t
jurassic_park_le_1_16_0_slot_versions[] = {
    {1,  0x01, 0x21, 0x00, 0x01},
    {4,  0x01, 0x21, 0x00, 0x03},
    {8,  0x01, 0x21, 0x00, 0x01},
    {9,  0x01, 0x21, 0x00, 0x01},
    {7,  0x01, 0x21, 0x00, 0x05},
};

/* No factory-block owner: the previously declared servo was the optional
 * pinnode topper misidentified through the next-active-record accessor. */
/* Original JP 1.33 applications, qualified by full body comparison and
 * original-instruction arithmetic/lifecycle/parser probes. Low-channel pin
 * slots retain compatible LPC1112/101 identities; WS owns the 69 speaker LEDs. */
static const machine_nodebus_lighting_application_t jurassic_park_le_1_16_0_lighting[] = {
    {1, "b6f61a8b76a94d64f20ce727fc1d4a765ec7771b9552a5a33e302b0301f1f409"},
    {8, "b6f61a8b76a94d64f20ce727fc1d4a765ec7771b9552a5a33e302b0301f1f409"},
    {9, "b6f61a8b76a94d64f20ce727fc1d4a765ec7771b9552a5a33e302b0301f1f409"},
    {7, "b757f22aef66f6409b2c2c30e67a66b7a46a51b4af4e31681ab8d0a84183c70d"},
};
static const machine_nodebus_profile_t jurassic_park_le_1_16_0_nodebus = {
	/* Exact JP ELF: node-record accessor sub_3a4e14 forms
	 * 0x76f3e0 + slot * 0xe0; firmware lookup sub_3a62b4 walks the head at
	 * 0x771168. The 28-row LPC table starts at 0x669970; 0x661ae8 is a
	 * regex string region and is deliberately not used. */
	.node_record_base_va = 0x76f3e0ULL,
	.node_record_stride = 0xe0ULL,
	/* sub_3a4e14 scans forward while this field is zero before returning the
	 * firmware-classifier record for the requested node slot. */
	.node_record_active_off = 0x0cULL,
	.node_status_ok_patch_va = 0x2f186cULL,
	/* Node-sender state 0x7d4dc0 (+0x384 = 32 x uint32 per-node send
	 * counters), the Batman 66 1.14.0 layout: the 0xff status validator at
	 * 0x59c9d4 forms 0x7d4dc0, compares [state+0x384+node*4] with the reply,
	 * flags a mismatch and zeroes the cell; 0x59b568 zeroes the same cell on
	 * node reset. Left 0, every poll mismatched and the ROM re-sent node 8/9
	 * setup every 0.71 s (sling/pop CoilConfigs, the T-Rex vertical motor
	 * 0x51 and stepper 0x32 + 0x34 home, which cut stepper moves short). */
	.node_send_counter_va = 0x7d5144ULL,
	.firmware_list_head_va = 0x771168ULL,
	.lpc_chip_vtable_va = 0x669970ULL,
    .lpc_chip_vtable_count = 28,
    .lpc_chip_vtable_stride = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21,
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .slot_versions = jurassic_park_le_1_16_0_slot_versions,
    .slot_version_count = sizeof(jurassic_park_le_1_16_0_slot_versions) /
                          sizeof(jurassic_park_le_1_16_0_slot_versions[0]),
    .populated_slots = jurassic_park_le_1_16_0_nodebus_slots,
    .populated_slot_count = sizeof(jurassic_park_le_1_16_0_nodebus_slots) /
                            sizeof(jurassic_park_le_1_16_0_nodebus_slots[0]),
    .lighting_applications = jurassic_park_le_1_16_0_lighting,
    .lighting_application_count = sizeof(jurassic_park_le_1_16_0_lighting) /
                                  sizeof(jurassic_park_le_1_16_0_lighting[0]),
};

/* TODO(PROPAGATE patches.local_ic_word_patches): added 2026-08-31 (spike2-insider-connected);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
static const machine_patch_profile_t jurassic_park_le_1_16_0_patches = {
    .runtime_patches_verified = 1,
};

/* Read-only RuleMap state from the exact 1.16.0 ELF. Ghidra identifies the
 * singleton object at 0x734064 (constructor sub_18766c, vtable 0x621208).
 * sub_18766c fixes the node vector at thirteen 0x10-byte records and each of
 * the active, cleared, and mask route vectors at two records with 0x04, 0x04,
 * and 0x10-byte strides. The constructor's fixed sizes make every indirect
 * row below an initialized in-range element; a pre-constructor null begin
 * pointer still fails closed in the generic probe reader.
 *
 * sub_18bc50 and the call sites of current-player accessor sub_3b656c
 * establish four 32-bit player slots per node record and a one-based player
 * selector. The same accessor selects the player byte/word in sub_1834a4
 * (active route masks), sub_1843d0 (cleared routes), sub_185588 (route clear),
 * and sub_1858b0 (route construction). Direct fields use the first player
 * slot: sub_1851e4 writes the current node at 0x6c + player*4, MAP phase
 * accesses use 0x5c + player*4, rescue/capture readers use 0xc0 + player*4
 * and 0x110 + player*4, and sub_185994 advances the path value through
 * 0x1ac + player*4.
 *
 * These probes let playtests choose the current MAP and paddock shots without
 * guessing from asynchronously animated RGB channels. They do not write
 * guest state or expose caller-selected addresses. */
#define JP_RULEMAP_PROBE_CAPACITY 32u /* KIKI_PROFILE_PROBE_CAPACITY ABI bound. */
#define JP_RULEMAP_DIRECT(tag_, offset_) \
    { .tag = tag_, .root_va = 0x734064ULL, .offsets = {offset_}, .width = 4u }
#define JP_RULEMAP_POINTER(tag_, pointer_offset_, value_offset_, width_) \
    { \
        .tag = tag_, \
        .root_va = 0x734064ULL, \
        .offsets = {pointer_offset_, value_offset_}, \
        .dereference_count = 1u, \
        .width = width_, \
    }

static const machine_profile_probe_value_label_t
jurassic_park_le_1_16_0_rulemap_vtable_label[] = {
    { .value = 0x00621208u, .label = "RuleMap vtable" },
};

static const machine_profile_probe_t jurassic_park_le_1_16_0_profile_probe_values[] = {
    {
        .tag = "rulemap-vtable",
        .root_va = 0x734064ULL,
        .offsets = {0},
        .width = 4u,
        .value_labels = jurassic_park_le_1_16_0_rulemap_vtable_label,
        .value_label_count =
            sizeof(jurassic_park_le_1_16_0_rulemap_vtable_label) /
            sizeof(jurassic_park_le_1_16_0_rulemap_vtable_label[0]),
    },
    JP_RULEMAP_DIRECT("rulemap-p1-phase", 0x60),
    JP_RULEMAP_DIRECT("rulemap-p1-node", 0x70),
    JP_RULEMAP_DIRECT("rulemap-p1-o0a4", 0xa4),
    JP_RULEMAP_DIRECT("rulemap-p1-o0b4", 0xb4),
    JP_RULEMAP_DIRECT("rulemap-p1-rescue-mask", 0xc4),
    JP_RULEMAP_DIRECT("rulemap-p1-mode-flags", 0x114),
    JP_RULEMAP_DIRECT("rulemap-p1-o138", 0x138),
    JP_RULEMAP_DIRECT("rulemap-p1-o150", 0x150),
    JP_RULEMAP_DIRECT("rulemap-p1-o160", 0x160),
    JP_RULEMAP_DIRECT("rulemap-p1-o180", 0x180),
    JP_RULEMAP_DIRECT("rulemap-p1-o1a0", 0x1a0),
    JP_RULEMAP_DIRECT("rulemap-p1-path-index", 0x1b0),
    JP_RULEMAP_POINTER("rulemap-node-00-state", 0x80, 0x00, 4u),
    JP_RULEMAP_POINTER("rulemap-node-01-state", 0x80, 0x10, 4u),
    JP_RULEMAP_POINTER("rulemap-node-02-state", 0x80, 0x20, 4u),
    JP_RULEMAP_POINTER("rulemap-node-03-state", 0x80, 0x30, 4u),
    JP_RULEMAP_POINTER("rulemap-node-04-state", 0x80, 0x40, 4u),
    JP_RULEMAP_POINTER("rulemap-node-05-state", 0x80, 0x50, 4u),
    JP_RULEMAP_POINTER("rulemap-node-06-state", 0x80, 0x60, 4u),
    JP_RULEMAP_POINTER("rulemap-node-07-state", 0x80, 0x70, 4u),
    JP_RULEMAP_POINTER("rulemap-node-08-state", 0x80, 0x80, 4u),
    JP_RULEMAP_POINTER("rulemap-node-09-state", 0x80, 0x90, 4u),
    JP_RULEMAP_POINTER("rulemap-node-10-state", 0x80, 0xa0, 4u),
    JP_RULEMAP_POINTER("rulemap-node-11-state", 0x80, 0xb0, 4u),
    JP_RULEMAP_POINTER("rulemap-node-12-state", 0x80, 0xc0, 4u),
    JP_RULEMAP_POINTER("rulemap-route-0-active", 0xd8, 0x00, 1u),
    JP_RULEMAP_POINTER("rulemap-route-1-active", 0xd8, 0x04, 1u),
    JP_RULEMAP_POINTER("rulemap-route-0-cleared", 0xe4, 0x00, 1u),
    JP_RULEMAP_POINTER("rulemap-route-1-cleared", 0xe4, 0x04, 1u),
    JP_RULEMAP_POINTER("rulemap-route-0-mask", 0xf0, 0x00, 4u),
    JP_RULEMAP_POINTER("rulemap-route-1-mask", 0xf0, 0x10, 4u),
};

enum {
    JP_RULEMAP_PROBE_COUNT =
        sizeof(jurassic_park_le_1_16_0_profile_probe_values) /
        sizeof(jurassic_park_le_1_16_0_profile_probe_values[0]),
};

typedef char jurassic_park_le_1_16_0_rulemap_probe_capacity_guard[
    JP_RULEMAP_PROBE_COUNT <= JP_RULEMAP_PROBE_CAPACITY ? 1 : -1];

static const machine_profile_probe_profile_t
jurassic_park_le_1_16_0_profile_probes = {
    .probes = jurassic_park_le_1_16_0_profile_probe_values,
    .probe_count = JP_RULEMAP_PROBE_COUNT,
    .verified = 1,
};

#undef JP_RULEMAP_POINTER
#undef JP_RULEMAP_DIRECT
#undef JP_RULEMAP_PROBE_CAPACITY

/* Stern's LE/Premium operation and parts manual (500-55M2-01, Figure 5.3.1)
 * specifies six pinballs. The initially assumed all-six-in-trough topology is
 * deliberately provisional: this ELF also has a Raptor Cage ball device, so
 * the live read-only device snapshot below must distinguish six trough balls
 * from a four-trough/two-cage distribution before physical rest switches are
 * declared proven. */

/* Static, read-only ball-device evidence for this exact ELF. The .flash table
 * at 0x6f881c has the usual INVALID row 0 followed by three 0x28-byte rows:
 * TROUGH, AUTO PLUNGER, and RAPTOR CAGE. The shared SDK offsets are directly
 * verified by the records. The installed-ball accessor has not yet been
 * proved, so it remains zero: the generic diagnostic reports named device
 * counts without claiming reconciliation. This is intentionally not writable
 * ball accounting. */
static const machine_start_diag_profile_t jurassic_park_le_1_16_0_start_diag = {
    .phase_mask_va = 0,
    .personality_bitmap_va = 0,
    .installed_balls_va = 0,
    .device_table_va = 0x6f881cULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 3,
    .device_update_va = 0,
    .device_increment_va = 0,
    .device_decrement_va = 0,
    /* sub_47f2e4 is the generic indexed device-state refresh: its table-vtable
     * pointer is at 0x65c464 and it recomputes the device switch bitmask and
     * count through sub_47f1f4. It is exposed only to the explicit diagnostic
     * rescan API; normal-play evidence must never depend on calling it. */
    .device_tick_va = 0x47f2e4ULL,
    .verified = 1,
};

/* The shared ball-device scanner can read each runtime switch ID through the
 * logical helper at sub_39c55c. Its two observation-only points share the
 * bounded catalogue with node-commissioning probes, allowing normal play and
 * startup diagnostics without changing either guest path. */
static const machine_guest_trace_point_t jurassic_park_le_1_16_0_guest_trace_points[] = {
    /* First classifier helper result: r0 is the transport/validation return
     * and r4 is the node slot before either retry branch executes. */
    /* The classifier receives sub_59b4d0's exact success/failure result
     * here. r4 retains its node-record selector, separating a transport
     * rejection from the later firmware-comparison branches. */
    {"node_classifier_first_result", 0x2f15f8ULL, 0u, 0u, 0u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
    /* These distinguish real normal node validation from the compatibility
     * patch that maps the original status-seven mismatch exit to status two.
     * r4 retains the node identity at both stores. */
    {"node_classifier_normal_status_ok", 0x2f18bcULL, 0u, 0u, 0u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
    {"node_classifier_patched_mismatch", 0x2f186cULL, 0u, 0u, 0u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
    /* High-bit selector-12 requests take this status/checksum branch after a
     * full payload read. It shares the preserved encoded-request predicate
     * with the preceding payload-read result. */
    {"node_uart_selector12_terminal_status", 0x5961ecULL, 0u, 0u, 0u,
     6u, 0xc4, 1u, 0, 4u, UINT32_C(0x00ff00ff), UINT32_C(0x00fe008c)},
    {"logical_switch_read_result", 0x39c59cULL, 0u, 0u, 0u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
    /* The inner reader's request-write helper result. Its saved R4 at
     * SP+0xc4 points to the original four-byte request, which remains intact
     * after the stack copy becomes the UART-read destination. Selector 12 is
     * encoded as request bytes 8c 01 fe 0b, not as a literal 0c. */
    {"node_uart_selector12_payload_read_result", 0x595e8cULL, 0u, 0u, 0u,
     6u, 0xc4, 1u, 0, 4u, UINT32_C(0x00ff00ff), UINT32_C(0x00fe008c)},
    /* sub_2f15bc reaches this call after resolving the active node record:
     * r0 is its key1 and r1 is the live second firmware-list lookup key. */
    {"node_classifier_firmware_lookup", 0x2f1780ULL, 0u, 0u, 0u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
    /* The classifier's first UART request helper is very hot for every board.
     * R4 is still the shifted node selector at this point. Retaining only
     * Node 10 (selector 12) preserves its first-attempt provenance without
     * evicting the bounded ring with unrelated board traffic. */
    {"node_uart_node10_first_request", 0x59b358ULL, 4u, UINT32_MAX, 12u,
     0u, 0, 0u, 0, 0u, 0u, 0u},
};

static const machine_guest_trace_profile_t jurassic_park_le_1_16_0_guest_trace = {
    .points = jurassic_park_le_1_16_0_guest_trace_points,
    .point_count = sizeof(jurassic_park_le_1_16_0_guest_trace_points) /
                   sizeof(jurassic_park_le_1_16_0_guest_trace_points[0]),
    .verified = 1,
};

static const machine_switch_t jurassic_park_le_1_16_0_switches[] = {
    {"C1", "0-SW-0", "DIP 1", 0, 0, 0},
    {"C2", "0-SW-1", "DIP 2", 0, 1, 0},
    {"C3", "0-SW-2", "DIP 3", 0, 2, 0},
    {"C4", "0-SW-3", "DIP 4", 0, 3, 0},
    {"C5", "0-SW-4", "DIP 5", 0, 4, 0},
    {"C6", "0-SW-5", "DIP 6", 0, 5, 0},
    {"C7", "0-SW-6", "DIP 7", 0, 6, 0},
    {"C8", "0-SW-7", "DIP 8", 0, 7, 0},
    {"C9", "0-SW-8", "Service Select", 0, 8, 0, MACHINE_SWITCH_ROLE_SERVICE_SELECT},
    {"C10", "0-SW-9", "Service Plus", 0, 9, 0, MACHINE_SWITCH_ROLE_SERVICE_PLUS},
    {"C11", "0-SW-10", "Service Minus", 0, 10, 0, MACHINE_SWITCH_ROLE_SERVICE_MINUS},
    {"C12", "0-SW-11", "Service Back", 0, 11, 0, MACHINE_SWITCH_ROLE_SERVICE_BACK},
    {"C17", "0-SW-16", "Headphone Detect", 0, 16, 0},
    {"C18", "0-SW-17", "Headphone Kit Cable Detect", 0, 17, 0},
    {"C19", "0-SW-18", "Volume Encoder 1", 0, 18, 0},
    {"C20", "0-SW-19", "Volume Encoder 2", 0, 19, 0},
    {"C25", "0-SW-23", "Coin Door Power Interlock", 0, 23, 0},
    {"70", "1-SW-2", "Action Button", 1, 2, 0, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"83", "1-SW-8", "Ticket Notch", 1, 8, 0},
    {"73", "1-SW-11", "Start Button", 1, 11, 0, MACHINE_SWITCH_ROLE_START},
    {"74", "1-SW-12", "Tournament Start Button", 1, 12, 0, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"81", "1-SW-14", "Tilt Pendulum", 1, 14, 0, MACHINE_SWITCH_ROLE_TILT},
    {"76", "1-SW-16", "Left Coin", 1, 16, 0, MACHINE_SWITCH_ROLE_COIN_1},
    {"78", "1-SW-17", "Center Coin", 1, 17, 0, MACHINE_SWITCH_ROLE_COIN_2},
    {"77", "1-SW-18", "Right Coin", 1, 18, 0, MACHINE_SWITCH_ROLE_COIN_3},
    {"79", "1-SW-19", "Fourth Coin", 1, 19, 0, MACHINE_SWITCH_ROLE_COIN_4},
    {"80", "1-SW-20", "Fifth Coin", 1, 20, 0, MACHINE_SWITCH_ROLE_COIN_5},
    {"82", "1-SW-21", "Sixth Coin", 1, 21, 0, MACHINE_SWITCH_ROLE_COIN_6},
    {"84", "1-SW-22", "Slam Tilt", 1, 22, 0, MACHINE_SWITCH_ROLE_SLAM_TILT},
    /* The ELF's logical switch groups 9 and 10 are read from physical input
     * selectors 8 and 9 respectively. Store the physical selector used by
     * spike2_input and retain that identity in the address label. */
    {"52", "8-SW-8", "Right Orbit Enter Opto", 8, 8, 0},
    {"53", "8-SW-9", "Right Orbit Exit", 8, 9, 0},
    {"54", "8-SW-10", "Right Ramp Exit", 8, 10, 0},
    {"30", "8-SW-11", "Helicoptor Opto", 8, 11, 0},
    {"24", "8-SW-15", "Up Right Flipper EOS", 8, 15, 0},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 0},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 0},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 0},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 0},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 0},
    {"29", "8-SW-21", "Right Half Pipe", 8, 21, 0},
    {"28", "8-SW-22", "Target-Bottom Right", 8, 22, 0},
    {"27", "8-SW-23", "Target-Lite Escape", 8, 23, 0},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 0, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 0, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "Up Right Flipper Button", 8, 26, 0, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 0},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 0},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 0},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 0},
    {"15", "8-SW-32", "Trough 6", 8, 32, 0},
    {"16", "8-SW-33", "Trough 5", 8, 33, 0},
    {"17", "8-SW-34", "Trough 4", 8, 34, 0},
    {"18", "8-SW-35", "Trough 3", 8, 35, 0},
    {"19", "8-SW-36", "Trough 2", 8, 36, 0},
    {"20", "8-SW-37", "Trough 1", 8, 37, 0},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 0},
    {"60", "9-SW-0", "Left Halfpipe Opto", 9, 0, 0},
    {"61", "9-SW-1", "Target Top Left", 9, 1, 0},
    {"62", "9-SW-2", "Left Orbit Enter", 9, 2, 0},
    {"63", "9-SW-3", "Left Orbit Exit Opto", 9, 3, 0},
    {"64", "9-SW-4", "T-Rex Up", 9, 4, 0},
    {"65", "9-SW-5", "T-Rex Mid", 9, 5, 0},
    {"66", "9-SW-6", "T-Rex Down", 9, 6, 0},
    {"68", "9-SW-7", "Stepper Home", 9, 7, 0},
    {"46", "9-SW-9", "Raptor Lock Opto", 9, 9, 0},
    {"67", "9-SW-10", "T-Rex Mouth", 9, 10, 0},
    {"55", "9-SW-11", "4x4 Target Right", 9, 11, 0},
    {"56", "9-SW-12", "4x4 Target Left", 9, 12, 0},
    {"57", "9-SW-13", "Spinner", 9, 13, 0},
    {"58", "9-SW-14", "Left Ramp Enter Opto", 9, 14, 0},
    {"59", "9-SW-15", "Left Ramp Exit Opto", 9, 15, 0},
    {"35", "9-SW-16", "Pops Enter", 9, 16, 0},
    {"39", "9-SW-17", "Target Raptor Pit-Up L", 9, 17, 0},
    {"40", "9-SW-18", "Target Raptor Pit-Low L", 9, 18, 0},
    {"41", "9-SW-19", "Target Raptor Pit-Right", 9, 19, 0},
    {"42", "9-SW-20", "Target Bottom Left", 9, 20, 0},
    {"43", "9-SW-21", "Target Motor Bank", 9, 21, 0},
    {"44", "9-SW-22", "Motor 1", 9, 22, 0},
    {"45", "9-SW-23", "Motor 2", 9, 23, 0},
    {"31", "9-SW-24", "Newton Ball-Left Opto", 9, 24, 0},
    {"32", "9-SW-25", "Newton Ball-Right Opto", 9, 25, 0},
    {"37", "9-SW-26", "Target Control Room", 9, 26, 0},
    {"38", "9-SW-27", "Target Raptor Pit-Top", 9, 27, 0},
    {"48", "9-SW-28", "Left Pop Bumper", 9, 28, 0},
    {"49", "9-SW-29", "Right Pop Bumper", 9, 29, 0},
    {"50", "9-SW-30", "Top Pop Bumper", 9, 30, 0},
    {"34", "9-SW-31", "Target-Pops", 9, 31, 0},
    /* These firmware completion switches are synthesized by the mechanism
     * shim, not host inputs. Every feedback target must have a blank manual ID
     * so spike2_input cannot expose it in the host-controlled namespace. */
    {"", "9-SW-8", "Raptor Up Post Fired Virtual", 9, 8, 0},
    {"", "9-SW-32", "Control Room Up Post Fired Virtual", 9, 32, 0},
    {"", "9-SW-33", "Trex Mouth Magnet Fired Virtual", 9, 33, 0},
    {"", "8-SW-39", "Left Return Lane Fired Virtual", 8, 39, 0},
};
/* JP manual 500-55M6-01, driver reference p.12: node 8 is the lower
 * playfield, node 9 the upper playfield. 9-DR-1 is the Raptor motor, not
 * the trough; misclassifying its startup motion produces a false ball serve. */
static const machine_driver_t jurassic_park_le_1_16_0_drivers[] = {
{"1", "8-DR-1",  "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4",  "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
{"3", "8-DR-5",  "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0",  "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3",  "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2",  "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0",  "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6",  "Up Post-L Return Lane", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7",  "Up Right Flipper", 8, 7, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2",  "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3",  "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-4",  "Top Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"14", "9-DR-8",  "Up Post-Top", 9, 8, MACHINE_DRIVER_COIL},
    {"15", "9-DR-6",  "Up Post-Control Room", 9, 6, MACHINE_DRIVER_COIL},
    {"16", "9-DR-5",  "Lock-Raptor Pit", 9, 5, MACHINE_DRIVER_COIL},
    {"17", "9-DR-1",  "Motor-Raptor Pit", 9, 1, MACHINE_DRIVER_MOTOR},
    {"19", "9-DR-7",  "T-Rex Magnet-Mouth", 9, 7, MACHINE_DRIVER_MAGNET},
    {"20", "9-DR-0",  "T-Rex Jaw", 9, 0, MACHINE_DRIVER_COIL},
    /* T-Rex mechs on pin node 9, after the jaw so coil lookups at 9-DR-0
     * still resolve to the jaw (same convention as Batman 66's 9-MTR-A and
     * Sword of Rage's flail). manual_ids are the LE manual's Motor Reference
     * IDs: 4 = Motor A (vertical, motor block motor 0), 1 = Stepper
     * (horizontal, stepper channel 0).
     *  - Vertical: Configure 89 15 51 00 44 46 .. b8 39 3a .. = home 0x40|4
     *    (T-Rex Up, 64), away 0x40|6 (T-Rex Down, 66); boot Go
     *    89 09 55 00 45 00 80 20 4e 02 .. = target T-Rex Mid (65), budget
     *    20000 ms, toward away. Switch-targeted (motor_block_switch_targets):
     *    the host gets the drive direction (+1 toward Down, -1 toward Up, 0)
     *    as motor 4 and closes 64/65/66.
     *  - Horizontal: stepper block on node 9 (stepper_positions below); the
     *    host gets the running signed step position as motor 1, 0 = home.
     */
    {"4", "9-MTR-A", "T-Rex Vertical Motor", 9, 0, MACHINE_DRIVER_MOTOR},
    {"1", "9-STP-0", "T-Rex Horizontal Stepper", 9, 0, MACHINE_DRIVER_SERVO},
    {"33", "1-DR-2",  "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3",  "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4",  "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
};
/* The four firmware "Fired Virtual" inputs are acknowledgements generated by
 * the physical node board after it accepts the corresponding mechanism fire.
 * They are not playfield positions and must not be driven by the host table.
 * Return Lane and Control Room pair directly by name. The remaining third
 * Up-Post driver, Up Post-Top, pairs by elimination with the remaining
 * Up-Post acknowledgement, Raptor; live Raptor commissioning is still
 * required before treating the mechanism transaction as playthrough proof. */
static const machine_driver_switch_feedback_t
jurassic_park_le_1_16_0_driver_switch_feedback[] = {
    {8, 6, 8, 39, 120},  /* Up Post-L Return Lane -> Left Return Lane Fired */
    {9, 8, 9, 8, 120},  /* Up Post-Top -> Raptor Up Post Fired */
    {9, 6, 9, 32, 120}, /* Up Post-Control Room -> Control Room Up Post Fired */
    {9, 7, 9, 33, 120}, /* T-Rex Magnet-Mouth -> Trex Mouth Magnet Fired */
};
static const machine_lamp_t jurassic_park_le_1_16_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-7",  "Left Outlane", 8, 7, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-6",  "Left Return Lane", 8, 6, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-5",  "Shoot Again", 8, 5, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-4",  "Right Return Lane", 8, 4, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-3",  "Right Outlane", 8, 3, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-14",  "Main Gate", 8, 14, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-15",  "Brachiosaurus", 8, 15, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-13",  "Gallimimus", 8, 13, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-17",  "Ankylosaurus", 8, 17, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-16",  "Spitter", 8, 16, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-12",  "Triceritops", 8, 12, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-21",  "T-Rex Paddock", 8, 21, MACHINE_LAMP_FEATURE},
    {"25", "8-LP-18",  "Compsognathus", 8, 18, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-11",  "Stegosaurus", 8, 11, MACHINE_LAMP_FEATURE},
    {"27", "8-LP-22",  "Spinosaurus", 8, 22, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-19",  "Raptor", 8, 19, MACHINE_LAMP_FEATURE},
    {"29", "8-LP-23",  "Pteranodon", 8, 23, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-20",  "Visitor Center", 8, 20, MACHINE_LAMP_FEATURE},
    {"31", "8-LP-24",  "Museum Mayhem", 8, 24, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-9",  "Secure Control Room", 8, 9, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-8",  "Escape Nublar", 8, 8, MACHINE_LAMP_FEATURE},
    {"36", "9-LP-50",  "Control Room", 9, 50, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-34",  "(C)HAOS", 8, 34, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-31",  "Control Room Arrow-R", 8, 31, MACHINE_LAMP_RGB_R},
    {"39", "8-LP-32",  "Control Room Arrow-G", 8, 32, MACHINE_LAMP_RGB_G},
    {"40", "8-LP-33",  "Control Room Arrow-B", 8, 33, MACHINE_LAMP_RGB_B},
    {"41", "8-LP-29",  "Control Room Rescue", 8, 29, MACHINE_LAMP_FEATURE},
    {"43", "8-LP-35",  "Lite Escape", 8, 35, MACHINE_LAMP_FEATURE},
    {"44", "8-LP-10",  "2x Playfield", 8, 10, MACHINE_LAMP_FEATURE},
    {"47", "9-LP-44",  "Raptor Pit Arrow-R", 9, 44, MACHINE_LAMP_RGB_R},
    {"48", "9-LP-45",  "Raptor Pit Arrow-G", 9, 45, MACHINE_LAMP_RGB_G},
    {"49", "9-LP-46",  "Raptor Pit Arrow-B", 9, 46, MACHINE_LAMP_RGB_B},
    {"50", "9-LP-47",  "Raptor Pit Upper Left Target", 9, 47, MACHINE_LAMP_FEATURE},
    {"51", "9-LP-48",  "Raptor Pit Lower Left Target", 9, 48, MACHINE_LAMP_FEATURE},
    {"52", "9-LP-49",  "Raptor Pit Right Target", 9, 49, MACHINE_LAMP_FEATURE},
    {"53", "8-LP-28",  "Raptor Pit Electric Fence", 8, 28, MACHINE_LAMP_FEATURE},
    {"54", "8-LP-27",  "Raptor Pit Capture", 8, 27, MACHINE_LAMP_FEATURE},
    {"55", "8-LP-26",  "Raptor Pit Gate", 8, 26, MACHINE_LAMP_FEATURE},
    {"58", "9-LP-53",  "Supply Drop", 9, 53, MACHINE_LAMP_FEATURE},
    {"61", "9-LP-37",  "Left Halfpipe Arrow-R", 9, 37, MACHINE_LAMP_RGB_R},
    {"62", "9-LP-38",  "Left Halfpipe Arrow-G", 9, 38, MACHINE_LAMP_RGB_G},
    {"63", "9-LP-39",  "Left Halfpipe Arrow-B", 9, 39, MACHINE_LAMP_RGB_B},
    {"64", "9-LP-43",  "Left Halfpipe Rescue", 9, 43, MACHINE_LAMP_FEATURE},
    {"66", "9-LP-32",  "Left Halfpipe Target", 9, 32, MACHINE_LAMP_FEATURE},
    {"68", "9-LP-20",  "Left Loop Arrow-R", 9, 20, MACHINE_LAMP_RGB_R},
    {"69", "9-LP-21",  "Left Loop Arrow-G", 9, 21, MACHINE_LAMP_RGB_G},
    {"70", "9-LP-22",  "Left Loop Arrow-B", 9, 22, MACHINE_LAMP_RGB_B},
    {"73", "9-LP-17",  "Left Ramp Arrow-R", 9, 17, MACHINE_LAMP_RGB_R},
    {"74", "9-LP-18",  "Left Ramp Arrow-G", 9, 18, MACHINE_LAMP_RGB_G},
    {"75", "9-LP-19",  "Left Ramp Arrow-B", 9, 19, MACHINE_LAMP_RGB_B},
    {"76", "9-LP-23",  "C(H)AOS", 9, 23, MACHINE_LAMP_FEATURE},
    {"77", "9-LP-16",  "Left Ramp Rescue", 9, 16, MACHINE_LAMP_FEATURE},
    {"80", "9-LP-31",  "Spinner 100K", 9, 31, MACHINE_LAMP_FEATURE},
    {"81", "9-LP-10",  "Spinner 50K", 9, 10, MACHINE_LAMP_FEATURE},
    {"82", "9-LP-11",  "Spinner 30K", 9, 11, MACHINE_LAMP_FEATURE},
    {"83", "9-LP-12",  "Spinner 15K", 9, 12, MACHINE_LAMP_FEATURE},
    {"84", "9-LP-13",  "Spinner Rescue", 9, 13, MACHINE_LAMP_FEATURE},
    {"85", "9-LP-40",  "Spinner Arrow-R", 9, 40, MACHINE_LAMP_RGB_R},
    {"86", "9-LP-41",  "Spinner Arrow-G", 9, 41, MACHINE_LAMP_RGB_G},
    {"87", "9-LP-42",  "Spinner Arrow-B", 9, 42, MACHINE_LAMP_RGB_B},
    {"90", "9-LP-8",  "4x4 Left Target", 9, 8, MACHINE_LAMP_FEATURE},
    {"91", "9-LP-9",  "4x4 Left Target Arrow", 9, 9, MACHINE_LAMP_FEATURE},
    {"93", "9-LP-15",  "4x4 Left Direction", 9, 15, MACHINE_LAMP_FEATURE},
    {"94", "9-LP-14",  "4x4 Turn", 9, 14, MACHINE_LAMP_FEATURE},
    {"96", "8-LP-41",  "4x4 Right Direction", 8, 41, MACHINE_LAMP_FEATURE},
    {"97", "8-LP-42",  "Advance T-Rex", 8, 42, MACHINE_LAMP_FEATURE},
    {"98", "8-LP-39",  "4x4 Right Target", 8, 39, MACHINE_LAMP_FEATURE},
    {"99", "8-LP-40",  "4x4 Right Target Arrow", 8, 40, MACHINE_LAMP_FEATURE},
    {"102", "8-LP-36",  "Amber Bonus", 8, 36, MACHINE_LAMP_FEATURE},
    {"103", "8-LP-37",  "Smart Missile", 8, 37, MACHINE_LAMP_FEATURE},
    {"104", "8-LP-38",  "CHAOS", 8, 38, MACHINE_LAMP_FEATURE},
    {"107", "8-LP-45",  "Right Ramp Arrow-R", 8, 45, MACHINE_LAMP_RGB_R},
    {"108", "8-LP-46",  "Right Ramp Arrow-G", 8, 46, MACHINE_LAMP_RGB_G},
    {"109", "8-LP-47",  "Right Ramp Arrow-B", 8, 47, MACHINE_LAMP_RGB_B},
    {"110", "8-LP-44",  "CH(A)OS", 8, 44, MACHINE_LAMP_FEATURE},
    {"111", "8-LP-43",  "Right Ramp Rescue", 8, 43, MACHINE_LAMP_FEATURE},
    {"114", "8-LP-52",  "Right Loop Arrow-R", 8, 52, MACHINE_LAMP_RGB_R},
    {"115", "8-LP-53",  "Right Loop Arrow-G", 8, 53, MACHINE_LAMP_RGB_G},
    {"116", "8-LP-54",  "Right Loop Arrow-B", 8, 54, MACHINE_LAMP_RGB_B},
    {"117", "8-LP-50",  "CHA(O)S", 8, 50, MACHINE_LAMP_FEATURE},
    {"118", "8-LP-48",  "Right Orbit Rescue", 8, 48, MACHINE_LAMP_FEATURE},
    {"120", "8-LP-57",  "Right Halfpipe Arrow-R", 8, 57, MACHINE_LAMP_RGB_R},
    {"121", "8-LP-58",  "Right Halfpipe Arrow-G", 8, 58, MACHINE_LAMP_RGB_G},
    {"122", "8-LP-59",  "Right Halfpipe Arrow-B", 8, 59, MACHINE_LAMP_RGB_B},
    {"123", "8-LP-60",  "CHAO(S)", 8, 60, MACHINE_LAMP_FEATURE},
    {"124", "8-LP-61",  "Right Halfpipe Rescue", 8, 61, MACHINE_LAMP_FEATURE},
    {"127", "8-LP-62",  "Lite 2x", 8, 62, MACHINE_LAMP_FEATURE},
    {"130", "9-LP-4",  "Left Ramp Sign 1", 9, 4, MACHINE_LAMP_FEATURE},
    {"131", "9-LP-3",  "Left Ramp Sign 2", 9, 3, MACHINE_LAMP_FEATURE},
    {"133", "8-LP-55",  "Right Ramp Sign 1", 8, 55, MACHINE_LAMP_FEATURE},
    {"134", "8-LP-56",  "Right Ramp Sign 2", 8, 56, MACHINE_LAMP_FEATURE},
    {"136", "8-LP-51",  "Right Halfpipe Sign", 8, 51, MACHINE_LAMP_FEATURE},
    {"139", "9-LP-54",  "(M)AP", 9, 54, MACHINE_LAMP_FEATURE},
    {"140", "9-LP-55",  "M(A)P", 9, 55, MACHINE_LAMP_FEATURE},
    {"141", "9-LP-28",  "MA(P)", 9, 28, MACHINE_LAMP_FEATURE},
    {"150", "1-LP-1",  "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"151", "8-LP-0",  "Bottom GI-Right (X6)", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1",  "Bottom GI-Left (X7)", 8, 1, MACHINE_LAMP_GI},
    {"153", "9-LP-0",  "Top GI-Right (X7)", 9, 0, MACHINE_LAMP_GI},
    {"154", "9-LP-1",  "Top GI-Left (X9)", 9, 1, MACHINE_LAMP_GI},
    {"160", "8-LP-30",  "Escape Flash", 8, 30, MACHINE_LAMP_FLASHER},
    {"161", "8-LP-25",  "Raptor Pit Enter Flash x2", 8, 25, MACHINE_LAMP_FLASHER},
    {"162", "8-LP-63",  "Lite 2x Target Flash", 8, 63, MACHINE_LAMP_FLASHER},
    {"163", "9-LP-51",  "Raptor Pit Flash", 9, 51, MACHINE_LAMP_FLASHER},
    {"164", "9-LP-52",  "Left Halfpipe Spotlight", 9, 52, MACHINE_LAMP_FEATURE},
    {"166", "8-LP-49",  "Right Halfpipe Spotlight", 8, 49, MACHINE_LAMP_FEATURE},
    {"171", "9-LP-30",  "Spinner Jackpot Flash", 9, 30, MACHINE_LAMP_FLASHER},
    {"172", "9-LP-29",  "Left Ramp Flash", 9, 29, MACHINE_LAMP_FLASHER},
    {"174", "9-LP-26",  "Top Pop Bumper", 9, 26, MACHINE_LAMP_FEATURE},
    {"175", "9-LP-24",  "Left Pop Bumper", 9, 24, MACHINE_LAMP_FEATURE},
    {"176", "9-LP-25",  "Right Pop Bumper", 9, 25, MACHINE_LAMP_FEATURE},
    {"178", "9-LP-33",  "Backpanel Flash 1 (L)", 9, 33, MACHINE_LAMP_FLASHER},
    {"179", "9-LP-34",  "Backpanel Flash 2", 9, 34, MACHINE_LAMP_FLASHER},
    {"180", "9-LP-35",  "Backpanel Flash 3", 9, 35, MACHINE_LAMP_FLASHER},
    {"181", "9-LP-36",  "Backpanel Flash 4 (R)", 9, 36, MACHINE_LAMP_FLASHER},
    {"190", "1-LP-9",  "Shooter Illum. 1 (Optional)", 1, 9, MACHINE_LAMP_FEATURE},
    {"191", "1-LP-10",  "Shooter Illum. 2 (Optional)", 1, 10, MACHINE_LAMP_FEATURE},
    {"200", "12-LP-0",  "Left Strip", 12, 0, MACHINE_LAMP_FEATURE},
    {"201", "12-LP-1",  "Cent Strip", 12, 1, MACHINE_LAMP_FEATURE},
    {"202", "12-LP-2",  "Right Strip", 12, 2, MACHINE_LAMP_FEATURE},
    {"203", "12-LP-3",  "Torch 1", 12, 3, MACHINE_LAMP_FEATURE},
    {"204", "12-LP-4",  "Torch 2", 12, 4, MACHINE_LAMP_FEATURE},
    {"205", "12-LP-5",  "Torch 3", 12, 5, MACHINE_LAMP_FEATURE},
    {"206", "12-LP-6",  "Torch 4", 12, 6, MACHINE_LAMP_FEATURE},
    {"207", "12-LP-7",  "Back LED 1", 12, 7, MACHINE_LAMP_FEATURE},
    {"208", "12-LP-8",  "Back LED 2", 12, 8, MACHINE_LAMP_FEATURE},
    {"209", "12-LP-9",  "Back LED 3", 12, 9, MACHINE_LAMP_FEATURE},
    {"210", "12-LP-10",  "Back LED 4", 12, 10, MACHINE_LAMP_FEATURE},
    {"211", "12-LP-11",  "Back LED 5", 12, 11, MACHINE_LAMP_FEATURE},
    {"212", "12-LP-12",  "Back LED 6", 12, 12, MACHINE_LAMP_FEATURE},
    {"213", "12-LP-13",  "Back LED 7", 12, 13, MACHINE_LAMP_FEATURE},
    {"214", "12-LP-14",  "Back LED 8", 12, 14, MACHINE_LAMP_FEATURE},
    {"215", "12-LP-16",  "(J)URASSIC PARK", 12, 16, MACHINE_LAMP_FEATURE},
    {"216", "12-LP-17",  "J(U)RASSIC PARK", 12, 17, MACHINE_LAMP_FEATURE},
    {"217", "12-LP-18",  "JU(R)ASSIC PARK", 12, 18, MACHINE_LAMP_FEATURE},
    {"218", "12-LP-19",  "JUR(A)SSIC PARK", 12, 19, MACHINE_LAMP_FEATURE},
    {"219", "12-LP-20",  "JURA(S)SIC PARK", 12, 20, MACHINE_LAMP_FEATURE},
    {"220", "12-LP-21",  "JURAS(S)IC PARK", 12, 21, MACHINE_LAMP_FEATURE},
    {"221", "12-LP-22",  "JURASS(I)C PARK", 12, 22, MACHINE_LAMP_FEATURE},
    {"222", "12-LP-23",  "JURASSI(C) PARK", 12, 23, MACHINE_LAMP_FEATURE},
    {"223", "12-LP-24",  "JURASSIC (P)ARK", 12, 24, MACHINE_LAMP_FEATURE},
    {"224", "12-LP-25",  "JURASSIC P(A)RK", 12, 25, MACHINE_LAMP_FEATURE},
    {"225", "12-LP-26",  "JURASSIC PA(R)K", 12, 26, MACHINE_LAMP_FEATURE},
    {"226", "12-LP-27",  "JURASSIC PAR(K)", 12, 27, MACHINE_LAMP_FEATURE},
    {"227", "7-LP-1",  "Speaker 1-R", 7, 1, MACHINE_LAMP_RGB_R},
    {"228", "7-LP-0",  "Speaker 1-G", 7, 0, MACHINE_LAMP_RGB_G},
    {"229", "7-LP-2",  "Speaker 1-B", 7, 2, MACHINE_LAMP_RGB_B},
    {"230", "7-LP-4",  "Speaker 2-R", 7, 4, MACHINE_LAMP_RGB_R},
    {"231", "7-LP-3",  "Speaker 2-G", 7, 3, MACHINE_LAMP_RGB_G},
    {"232", "7-LP-5",  "Speaker 2-B", 7, 5, MACHINE_LAMP_RGB_B},
    {"233", "7-LP-7",  "Speaker 3-R", 7, 7, MACHINE_LAMP_RGB_R},
    {"234", "7-LP-6",  "Speaker 3-G", 7, 6, MACHINE_LAMP_RGB_G},
    {"235", "7-LP-8",  "Speaker 3-B", 7, 8, MACHINE_LAMP_RGB_B},
    {"236", "7-LP-10",  "Speaker 4-R", 7, 10, MACHINE_LAMP_RGB_R},
    {"237", "7-LP-9",  "Speaker 4-G", 7, 9, MACHINE_LAMP_RGB_G},
    {"238", "7-LP-11",  "Speaker 4-B", 7, 11, MACHINE_LAMP_RGB_B},
    {"239", "7-LP-13",  "Speaker 5-R", 7, 13, MACHINE_LAMP_RGB_R},
    {"240", "7-LP-12",  "Speaker 5-G", 7, 12, MACHINE_LAMP_RGB_G},
    {"241", "7-LP-14",  "Speaker 5-B", 7, 14, MACHINE_LAMP_RGB_B},
    {"242", "7-LP-16",  "Speaker 6-R", 7, 16, MACHINE_LAMP_RGB_R},
    {"243", "7-LP-15",  "Speaker 6-G", 7, 15, MACHINE_LAMP_RGB_G},
    {"244", "7-LP-17",  "Speaker 6-B", 7, 17, MACHINE_LAMP_RGB_B},
    {"245", "7-LP-19",  "Speaker 7-R", 7, 19, MACHINE_LAMP_RGB_R},
    {"246", "7-LP-18",  "Speaker 7-G", 7, 18, MACHINE_LAMP_RGB_G},
    {"247", "7-LP-20",  "Speaker 7-B", 7, 20, MACHINE_LAMP_RGB_B},
    {"248", "7-LP-22",  "Speaker 8-R", 7, 22, MACHINE_LAMP_RGB_R},
    {"249", "7-LP-21",  "Speaker 8-G", 7, 21, MACHINE_LAMP_RGB_G},
    {"250", "7-LP-23",  "Speaker 8-B", 7, 23, MACHINE_LAMP_RGB_B},
    {"251", "7-LP-25",  "Speaker 9-R", 7, 25, MACHINE_LAMP_RGB_R},
    {"252", "7-LP-24",  "Speaker 9-G", 7, 24, MACHINE_LAMP_RGB_G},
    {"253", "7-LP-26",  "Speaker 9-B", 7, 26, MACHINE_LAMP_RGB_B},
    {"254", "7-LP-28",  "Speaker 10-R", 7, 28, MACHINE_LAMP_RGB_R},
    {"255", "7-LP-27",  "Speaker 10-G", 7, 27, MACHINE_LAMP_RGB_G},
    {"256", "7-LP-29",  "Speaker 10-B", 7, 29, MACHINE_LAMP_RGB_B},
    {"257", "7-LP-31",  "Speaker 11-R", 7, 31, MACHINE_LAMP_RGB_R},
    {"258", "7-LP-30",  "Speaker 11-G", 7, 30, MACHINE_LAMP_RGB_G},
    {"259", "7-LP-32",  "Speaker 11-B", 7, 32, MACHINE_LAMP_RGB_B},
    {"260", "7-LP-34",  "Speaker 12-R", 7, 34, MACHINE_LAMP_RGB_R},
    {"261", "7-LP-33",  "Speaker 12-G", 7, 33, MACHINE_LAMP_RGB_G},
    {"262", "7-LP-35",  "Speaker 12-B", 7, 35, MACHINE_LAMP_RGB_B},
    {"263", "7-LP-37",  "Speaker 13-R", 7, 37, MACHINE_LAMP_RGB_R},
    {"264", "7-LP-36",  "Speaker 13-G", 7, 36, MACHINE_LAMP_RGB_G},
    {"265", "7-LP-38",  "Speaker 13-B", 7, 38, MACHINE_LAMP_RGB_B},
    {"266", "7-LP-40",  "Speaker 14-R", 7, 40, MACHINE_LAMP_RGB_R},
    {"267", "7-LP-39",  "Speaker 14-G", 7, 39, MACHINE_LAMP_RGB_G},
    {"268", "7-LP-41",  "Speaker 14-B", 7, 41, MACHINE_LAMP_RGB_B},
    {"269", "7-LP-43",  "Speaker 15-R", 7, 43, MACHINE_LAMP_RGB_R},
    {"270", "7-LP-42",  "Speaker 15-G", 7, 42, MACHINE_LAMP_RGB_G},
    {"271", "7-LP-44",  "Speaker 15-B", 7, 44, MACHINE_LAMP_RGB_B},
    {"272", "7-LP-46",  "Speaker 16-R", 7, 46, MACHINE_LAMP_RGB_R},
    {"273", "7-LP-45",  "Speaker 16-G", 7, 45, MACHINE_LAMP_RGB_G},
    {"274", "7-LP-47",  "Speaker 16-B", 7, 47, MACHINE_LAMP_RGB_B},
    {"275", "7-LP-49",  "Speaker 17-R", 7, 49, MACHINE_LAMP_RGB_R},
    {"276", "7-LP-48",  "Speaker 17-G", 7, 48, MACHINE_LAMP_RGB_G},
    {"277", "7-LP-50",  "Speaker 17-B", 7, 50, MACHINE_LAMP_RGB_B},
    {"278", "7-LP-52",  "Speaker 18-R", 7, 52, MACHINE_LAMP_RGB_R},
    {"279", "7-LP-51",  "Speaker 18-G", 7, 51, MACHINE_LAMP_RGB_G},
    {"280", "7-LP-53",  "Speaker 18-B", 7, 53, MACHINE_LAMP_RGB_B},
    {"281", "7-LP-55",  "Speaker 19-R", 7, 55, MACHINE_LAMP_RGB_R},
    {"282", "7-LP-54",  "Speaker 19-G", 7, 54, MACHINE_LAMP_RGB_G},
    {"283", "7-LP-56",  "Speaker 19-B", 7, 56, MACHINE_LAMP_RGB_B},
    {"284", "7-LP-58",  "Speaker 20-R", 7, 58, MACHINE_LAMP_RGB_R},
    {"285", "7-LP-57",  "Speaker 20-G", 7, 57, MACHINE_LAMP_RGB_G},
    {"286", "7-LP-59",  "Speaker 20-B", 7, 59, MACHINE_LAMP_RGB_B},
    {"287", "7-LP-61",  "Speaker 21-R", 7, 61, MACHINE_LAMP_RGB_R},
    {"288", "7-LP-60",  "Speaker 21-G", 7, 60, MACHINE_LAMP_RGB_G},
    {"289", "7-LP-62",  "Speaker 21-B", 7, 62, MACHINE_LAMP_RGB_B},
    {"290", "7-LP-64",  "Speaker 22-R", 7, 64, MACHINE_LAMP_RGB_R},
    {"291", "7-LP-63",  "Speaker 22-G", 7, 63, MACHINE_LAMP_RGB_G},
    {"292", "7-LP-65",  "Speaker 22-B", 7, 65, MACHINE_LAMP_RGB_B},
    {"293", "7-LP-67",  "Speaker 23-R", 7, 67, MACHINE_LAMP_RGB_R},
    {"294", "7-LP-66",  "Speaker 23-G", 7, 66, MACHINE_LAMP_RGB_G},
    {"295", "7-LP-68",  "Speaker 23-B", 7, 68, MACHINE_LAMP_RGB_B},
    /* No MACHINE_LAMP_MOTOR rows. The LE manual's 3.5 Motor Reference rows 1-6
       (Stepper PH0/PH1/Enable 9-LP-5/6/7, Motor A Enable/1A/2A 9-LP-56/57/58)
       are node 9's own output pins, which node 9's firmware drives itself from
       the stepper block (0x32/0x34/0x31, stepper channel 0) and the motor block
       (0x51 Configure names LP 0x38|0x80, 0x39, 0x3a = 56/57/58); the CPU never
       sends LED frames for them. These rows used to sit at 10-LP-5/6/7 and
       10-LP-56/57/58; logical node 10 is wire selector 12, whose LP 5/6/7 carry
       light-show levels (a 2026-10-04 attract capture published 0-255 noise
       every ~65 ms as motors 1-3; 56/57/58 were never driven). Both mechs are
       now the driver rows 9-MTR-A and 9-STP-0 below. */
};

/* T-Rex horizontal stepper: pin node 9, stepper channel 0 (game ELF class
 * StepperMotor / TRexHorizontalStepper, object 0x73c10c; protocol.md "Spike 2
 * stepper on a pin node"). The game polls 0x38 and reads body[0..1] as the position,
 * flags 0x02 as busy (clear = move done, target := position) and 0x80 as
 * homed (the game latches it itself); 0x04 clears its error count. It sends
 * 0x34 while position is 0 and it has never seen 0x80. 0x31 is a relative
 * delta with shortest-path wrap at 200 steps/rev (Thrash: whole revolutions),
 * so the node reports the position modulo 200: home = middle = 0, right 35,
 * left 165. The host gets the unwrapped running position (angle = value mod
 * 200). Stepper Home
 * 9-SW-7 (manual 68) is handed to the node in 0x32 and closes at the home
 * mark. Speed 200 steps/s is the Default Max Speed adjustment (used only
 * when a move carries no ramp). ramp_units_per_second 1000 = node 9's clock k
 * in the 0x31 words (game 0x59b680; captured 0x3333 = 200 steps/s, 0x13a9 =
 * 300 steps/s^2), so a move runs the ROM's trapezoid: 35 steps 683 ms, Diag
 * Thrash -600 3667 ms, the thrash moves at 150/250/250. */
static const machine_stepper_position_t
jurassic_park_le_1_16_0_stepper_positions[] = {
    {9, 0, 9, 7, 1, UINT8_MAX, UINT8_MAX, UINT8_MAX, UINT8_MAX,
     INT16_MIN, INT16_MAX, 200, 500, 200, 1000},
};

/* T-Rex mouth magnet 9-DR-7 (manual 19). While the head waits for a catch the
 * game arms a node-9 CoilConfig rule on Left Ramp Enter 9-SW-14 (#58):
 * 0x41 [07 ff 2c 01 80 40 1f ..] trigger 0x4e = kick 0xff for 300, then hold
 * 0x80 for 8000 1280-Hz ticks (6250 ms; game ELF magnet ctor 0x1d0a28). The
 * hold is time-bounded, not held by the switch: the ball crosses the opto in
 * ~25 ms; the #58 handler (0x1cf1d0) fires the magnet (0x40, 18 ms after #58,
 * with a 312-tick = 5.2 s game timer at 60 Hz as its backstop) and the catch
 * effect stops it with 0x4d after its sleep(31) (517 ms at 60 Hz), once the
 * jaw has shut on the ball: 740-804 ms after #58 in 22 table runs
 * (2026-10-08/09). Without that 0x4d the rule's 6250 ms hold ends it.
 * Released with the switch, Kiki dropped the magnet as soon as the ball left
 * the beam (2026-10-08 trace: C,19 off 23 ms after #58). */
static const uint16_t jurassic_park_le_1_16_0_software_released_reflex[] = {
    0x0907,
};

/* RaptorMotor (JP LE 1.16.0 object 0x73bf5c) uses driver 9-DR-1,
 * logical positions 94/95 = manual 44/45 = node 9 bits 22/23. Captured
 * 0x41 programs a 12800-tick kick and stop reference 0x56/0x57, followed
 * by short 0x40. Rest UP; each powered half-turn reaches the other cam.
 * Two-second simulated travel stays within the ROM's ten-second budget.
 * These endpoints belong to the mechanism, independent of host polling. */
static const machine_motor_position_feedback_t
jurassic_park_le_1_16_0_motor_positions[] = {
    {9, 1, 9, 2, {23, 22, 0, 0}, 0, 1, 20, 1980},
};

/* Exact queue allocation/insert/remove/worker proof: STARTUP_READINESS.md. */
static const machine_event_queue_profile_t jurassic_park_le_1_16_0_event_queue = {
    .queue_state_va = 0x73ea58ULL,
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
static const machine_startup_profile_t jurassic_park_le_1_16_0_startup = {
    .game_sha256 = "44a30be1ead0b0c0e84593491a0416bd1595fabed5f4f6fd262503fc0addd8dd",
    .initialization_entry_va = 0x2d3d20ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x2f33fcULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x48081cULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x480a54ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x49ddb4ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x745c00ULL,
    .node_state_va = 0x745ce4ULL,
    .boot_complete_va = 0x73f4c0ULL,
    .factory_bitmap_pointer_va = 0x7b24b0ULL,
    .bitmap_size = 5,
    .verified = 1,
};

const machine_profile_t jurassic_park_le_1_16_0_profile = {
    .profile_id = "JURASSIC_PARK_LE/1.16.0",
    .startup = &jurassic_park_le_1_16_0_startup,
    .event_queue = &jurassic_park_le_1_16_0_event_queue,
    .game_id = "JURASSIC_PARK_LE",
    .game_version = "1.16.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "JURASSIC_PARK_LE 1.16.0",
    .game_dir_name = "jurassic_park_le",
    .stern_model_code = "JP",
    .stern_game_number = "500-55JP-01",
    .machine_configuration_code = "JP",
    .node_firmware_version = "1.33.0",
    .switches = jurassic_park_le_1_16_0_switches,
    .switch_count = sizeof(jurassic_park_le_1_16_0_switches) /
                    sizeof(jurassic_park_le_1_16_0_switches[0]),
    .rest_open_switch_ids = NULL,
    .motor_position_feedback = jurassic_park_le_1_16_0_motor_positions,
    .motor_position_feedback_count = 1,
    .drivers = jurassic_park_le_1_16_0_drivers,
    .driver_count = sizeof(jurassic_park_le_1_16_0_drivers) /
                    sizeof(jurassic_park_le_1_16_0_drivers[0]),
    .driver_switch_feedback =
        jurassic_park_le_1_16_0_driver_switch_feedback,
    .driver_switch_feedback_count =
        sizeof(jurassic_park_le_1_16_0_driver_switch_feedback) /
        sizeof(jurassic_park_le_1_16_0_driver_switch_feedback[0]),
    .software_released_reflex_drivers =
        jurassic_park_le_1_16_0_software_released_reflex,
    .software_released_reflex_driver_count =
        sizeof(jurassic_park_le_1_16_0_software_released_reflex) /
        sizeof(jurassic_park_le_1_16_0_software_released_reflex[0]),
    .stepper_positions = jurassic_park_le_1_16_0_stepper_positions,
    .stepper_position_count =
        sizeof(jurassic_park_le_1_16_0_stepper_positions) /
        sizeof(jurassic_park_le_1_16_0_stepper_positions[0]),
    .topper_lamp_slot = 12,
    .lamps = jurassic_park_le_1_16_0_lamps,
    .lamp_count = sizeof(jurassic_park_le_1_16_0_lamps) /
                  sizeof(jurassic_park_le_1_16_0_lamps[0]),
    .switch_anchors = &jurassic_park_le_1_16_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &jurassic_park_le_1_16_0_frame_timer,
    .radium_text = &jurassic_park_le_1_16_0_radium_text,
    .nodebus = &jurassic_park_le_1_16_0_nodebus,
    .patches = &jurassic_park_le_1_16_0_patches,
    .start_diag = &jurassic_park_le_1_16_0_start_diag,
    .profile_probes = &jurassic_park_le_1_16_0_profile_probes,
    .guest_trace = &jurassic_park_le_1_16_0_guest_trace,
    /* The T-Rex vertical motor's Configure names home/away switch bytes
     * (0x44/0x46) and its Go a target switch (0x45), seen with
     * KIKI_TRACE_MOTOR=1 on 2026-10-04; under the timed model the game
     * raised "T-REX VERTICAL MOTOR - CHECK SW. 65" and re-configured forever. */
    .motor_block_switch_targets = 1,
};
