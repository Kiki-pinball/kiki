#ifndef KIKI_GAMES_GAME_PROFILE_H
#define KIKI_GAMES_GAME_PROFILE_H

/* Hosts include <kiki/kiki_machine_profiles.h>; this games/ path is
 * runtime-internal. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MACHINE_DRIVER_COIL    = 0,
    MACHINE_DRIVER_MOTOR   = 1,
    MACHINE_DRIVER_SERVO   = 2,
    MACHINE_DRIVER_MAGNET  = 3,
    MACHINE_DRIVER_DIGITAL = 4
} machine_driver_kind_t;

/* A machine_lamp_t row is one node-bus LP line. Every kind but MACHINE_LAMP_MOTOR
 * numbers its manual_id in the service manual's Light Reference space; MOTOR rows
 * carry an ID from the manual's separate Motor Reference table, which restarts at
 * 1. The two spaces therefore collide by design (Deadpool LE: Light Reference 1 is
 * Coin Enable, Motor Reference 1 is the Disco Ball Motor), and the kind is what
 * keeps them apart — the lamp emit path publishes MOTOR rows as KIKI_OUTPUT_MOTOR
 * rather than KIKI_OUTPUT_LAMP, into their own host-side ID space.
 *
 * A Motor Reference row is NOT automatically a MACHINE_LAMP_MOTOR row. Which one
 * a mech gets depends on how the CPU actually drives it:
 *   - commanded through a node board's motor block, the board running the
 *     H-bridge and any encoder loop locally: the profile carries one
 *     MACHINE_DRIVER_MOTOR row at the MTR wire the game addresses, and the LP
 *     drive halves stay id-less so they never publish (Ghostbusters LE's Slimer
 *     boom, Godzilla LE's 10-MTR-A building stepper);
 *   - driven straight off LP lines, which is what the Motor Reference names as
 *     the address: MACHINE_LAMP_MOTOR, one row per line (Deadpool LE's Disco
 *     Ball Motor at 9-LP-27).
 * Classify a row MOTOR only with the game's Motor Reference in hand and its drive
 * arrangement established; see the TODO(PROPAGATE lamps.kind:MACHINE_LAMP_MOTOR)
 * markers for the games still awaiting that. */
typedef enum {
    MACHINE_LAMP_GI       = 0,
    MACHINE_LAMP_FEATURE  = 1,
    MACHINE_LAMP_RGB_R    = 2,
    MACHINE_LAMP_RGB_G    = 3,
    MACHINE_LAMP_RGB_B    = 4,
    MACHINE_LAMP_FLASHER  = 5,
    MACHINE_LAMP_DIGITAL  = 6,
    MACHINE_LAMP_MOTOR    = 7
} machine_lamp_kind_t;

typedef enum {
    NODEBUS_SLOT_ROLE_UNKNOWN      = 0,
    NODEBUS_SLOT_ROLE_CPU_BRIDGE   = 1,
    NODEBUS_SLOT_ROLE_PINNODE      = 2,
    NODEBUS_SLOT_ROLE_WS2812NODE   = 3,
    NODEBUS_SLOT_ROLE_QR_READER    = 4,
    NODEBUS_SLOT_ROLE_SPI_SERVO    = 5,
    NODEBUS_SLOT_ROLE_TOPPER_SERVO = 6,
    NODEBUS_SLOT_ROLE_LCD_INSERT   = 7
} machine_nodebus_slot_role_t;

#define MACHINE_NODEBUS_TOPPER_LED_SLOT      12
#define MACHINE_NODEBUS_TOPPER_MECH_SLOT     13
#define MACHINE_SPIKE2_FEEDBACK_CHANNEL_COUNT 16u
#define MACHINE_SPIKE2_FEEDBACK_BITS_PER_CHANNEL 64u

/* Cabinet role of a switch. Values match kiki_switch_role_t in the public
 * runtime header, which is what a host reads; a row that names no role is
 * MACHINE_SWITCH_ROLE_NONE. */
typedef enum {
    MACHINE_SWITCH_ROLE_NONE = 0,
    MACHINE_SWITCH_ROLE_START = 1,
    MACHINE_SWITCH_ROLE_TOURNAMENT = 2,
    MACHINE_SWITCH_ROLE_TILT = 3,
    MACHINE_SWITCH_ROLE_SLAM_TILT = 4,
    MACHINE_SWITCH_ROLE_COIN_1 = 5,
    MACHINE_SWITCH_ROLE_COIN_2 = 6,
    MACHINE_SWITCH_ROLE_COIN_3 = 7,
    MACHINE_SWITCH_ROLE_COIN_4 = 8,
    MACHINE_SWITCH_ROLE_COIN_5 = 9,
    MACHINE_SWITCH_ROLE_COIN_6 = 10,
    MACHINE_SWITCH_ROLE_SERVICE_SELECT = 11,
    MACHINE_SWITCH_ROLE_SERVICE_PLUS = 12,
    MACHINE_SWITCH_ROLE_SERVICE_MINUS = 13,
    MACHINE_SWITCH_ROLE_SERVICE_BACK = 14,
    MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT = 15,
    MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT = 16,
    MACHINE_SWITCH_ROLE_FLIPPER_UPPER_LEFT = 17,
    MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT = 18,
    MACHINE_SWITCH_ROLE_LOCKBAR = 19,
} machine_switch_role_t;

typedef struct {
    const char *manual_id;
    const char *address;
    const char *name;
    /* Physical guest input selector and bit. This is intentionally independent
     * of a switch's logical inventory group and of NodeBus transport aliases. */
    uint8_t  channel;
    uint8_t  bit_idx;
    uint16_t sw_id_runtime;
    uint8_t  role;
} machine_switch_t;

typedef struct {
    const char *manual_id;
    const char *address;
    const char *name;
    /* Logical NodeBus slot; transport aliases may select a different wire. */
    uint8_t slot;
    uint8_t dr_idx;
    machine_driver_kind_t kind;
} machine_driver_t;

/* A Spike-2 physical node board can report a short virtual switch edge after
 * accepting a driver fire. This contract is shared by the Spike-2 preload shim
 * and portable runtime. The edge
 * acknowledges the command to the rules and is not a playfield switch a host
 * table owns, so the target switch must have a blank manual_id and a firmware
 * name containing "Virtual"; exactly one profile switch row may claim its wire.
 * driver_slot is the logical NodeBus slot after transport de-aliasing;
 * switch_channel is the independent physical guest input selector. The driver
 * need not also appear in the friendly inventory. pulse_ms must be in the
 * bounded 20..5000 ms range. */
typedef struct {
    uint8_t driver_slot;
    uint8_t driver_index;
    uint8_t switch_channel;
    uint8_t switch_bit;
    uint16_t pulse_ms;
} machine_driver_switch_feedback_t;

/* Switch feedback synthesized when a Spike-2 SPI-servo node receives stepper
 * commands. The transport decoder is shared; profiles describe the physical
 * wiring so the runtime never needs game- or mechanism-specific names.
 *
 * A home command asserts home_switch. The first non-zero move after home learns
 * its sign as the first-limit direction; subsequent moves select first_limit or
 * opposite_limit from that sign. Set both channel and bit to UINT8_MAX when a
 * mechanism does not expose that switch. */
typedef struct {
    uint8_t slot;
    uint8_t stepper_index;
    uint8_t home_switch_channel;
    uint8_t home_switch_bit;
    uint8_t first_limit_channel;
    uint8_t first_limit_bit;
    uint8_t opposite_limit_channel;
    uint8_t opposite_limit_bit;
} machine_stepper_feedback_t;

/* A driver-line DC motor whose cam or position switches the runtime turns as
 * the motor runs (Venom LE's 180-degree scoop: Scoop Motor 1..3 on one node
 * driver). The game issues a timed drive and reads the position switches;
 * missing feedback can fault the mechanism and trigger ball search. This
 * descriptor defines geometry. The separate verified Spike 2 node command
 * model supplies the drive duration and switch-conditioned stop rule.
 *
 * While the driver is energized the runtime opens the current position
 * switch after leave_ms and closes the next one travel_ms later, in
 * position_bits order; a wrapping ring continues from the last position to
 * the first, a non-wrapping one reverses at the ends. rest_position is the
 * index closed at power-on. Every switch here is mechanism-owned: a host
 * table must not drive them. All switches share switch_channel. */
#define MACHINE_MOTOR_POSITION_MAX 4u
typedef struct {
    uint8_t driver_slot;
    uint8_t driver_index;
    uint8_t switch_channel;
    uint8_t position_count;   /* 2..MACHINE_MOTOR_POSITION_MAX */
    uint8_t position_bits[MACHINE_MOTOR_POSITION_MAX];
    uint8_t rest_position;
    uint8_t wraps;
    uint16_t leave_ms;        /* 0..5000 */
    uint16_t travel_ms;       /* 20..5000 */
} machine_motor_position_feedback_t;

/* The position switches of one switch-targeted motor-block motor
 * (motor_block_switch_targets), for a mech whose contacts are not the
 * contiguous node-local run from its home switch to its away switch. Without
 * a row the runtime keeps that run (Batman 66 1.14.0: crane 9-SW-13..9-SW-8,
 * turntable 9-SW-2..9-SW-4). Elvira's House of Horrors LE 1.13.0's crypt
 * Configures home 9-SW-9 and away 9-SW-3 and then sends Go to 9-SW-10, so its
 * run would both reject that target and read unrelated switches 9-SW-4..8 as
 * positions. position_bits are node-local switch bits in travel order, home
 * first; a Go target outside them is ignored as before. */
typedef struct {
    uint8_t slot;
    uint8_t motor;            /* motor-block selector (frame byte 3) */
    uint8_t position_count;   /* 2..MACHINE_MOTOR_POSITION_MAX */
    uint8_t position_bits[MACHINE_MOTOR_POSITION_MAX];
    /* Configure may omit both end references. Go still names a switch from
     * this row. Other selectors keep the timed model when no ends are set. */
    uint8_t go_without_ends;
} machine_motor_block_positions_t;

/* Measured-speed pacing for one timed (not switch-targeted) motor-block motor.
 * Without a row, a motor crosses its 100-unit position range in
 * 64 * 50 ms * 90 / speed (spike2_motor_schedule() in spike2_uart.c): a
 * synthetic rate with no physical calibration that turns a DC gear motor many
 * times too slowly. With a row, the range takes
 * full_power_range_ms * 255 / power, the motor's rated speed scaled by the
 * frame's power byte (Home/Away byte 4, Go byte 6; 0 = full power), and Go is
 * paced by its own power byte. */
/* A row with opto_count > 0 also declares a free-spinning motor whose
 * position optos the runtime owns (spike2_uart.c's spinner model, from the
 * pinnode 1.33.0 motor handlers): a flag with flag_tabs evenly spaced tabs
 * turns with the motor, and each opto reads closed within flag_half_width
 * units of a tab centre. Home and Away spin until Stop, Configure or the next
 * command; Go to 0x40 | an opto's switch bit spins in opt byte 9's direction
 * (bit 2 = home side) until that opto closes. Positions are 100 units per
 * turn; Away counts up, Home counts down. */
#define MACHINE_MOTOR_PACED_OPTO_MAX 2u
typedef struct {
    uint8_t slot;
    uint8_t motor;                 /* motor-block selector (frame byte 3) */
    uint16_t full_power_range_ms;  /* 100 position units at power 255; 1..60000 */
    uint8_t opto_count;            /* 0..MACHINE_MOTOR_PACED_OPTO_MAX; 0 = timed model */
    uint8_t opto_bits[MACHINE_MOTOR_PACED_OPTO_MAX];    /* node-local switch bits */
    uint8_t opto_centres[MACHINE_MOTOR_PACED_OPTO_MAX]; /* a tab centre at each, 0..99 */
    uint8_t flag_tabs;             /* 1..4 */
    uint8_t flag_half_width;       /* 1..10 units */
} machine_motor_block_pacing_t;

/* A stepper channel whose node board reports motion status back to the game
 * as switches, the TMC5041 board behind James Bond 007 60th Anniversary LE's
 * score reels: for every reel the firmware exposes an "at Destination Virtual"
 * and a "Stopped Virtual" switch plus the physical notch opto. The game sets a
 * per-reel busy flag before it queues a home (0x34) or a move (0x31) and clears
 * it only from the at-destination switch's closing edge, so a channel that
 * never reports completion leaves the game re-homing every reel forever.
 *
 * The runtime models each command as: open at_destination and stopped when
 * the command arrives, then settle_ms later close both, and place the notch
 * opto by position -- a home ends at step 0 (opto closed), a move adds its
 * signed delta modulo steps_per_revolution (opto closed only at step 0).
 * Time advances with the guest's own node polls, so a host that never polls
 * still completes commands. Set a wire's channel and bit to UINT8_MAX when
 * the mechanism does not expose it. This is the reel shape; a stepper that
 * carries only a reset opto keeps using machine_stepper_feedback_t. */
typedef struct {
    uint8_t slot;
    uint8_t stepper_index;
    uint8_t at_destination_channel;
    uint8_t at_destination_bit;
    uint8_t stopped_channel;
    uint8_t stopped_bit;
    uint8_t notch_channel;
    uint8_t notch_bit;
    uint16_t steps_per_revolution; /* 0 leaves the position unbounded. */
    uint16_t settle_ms;            /* command-to-completion time the guest sees. */
} machine_stepper_status_t;

/* A bounded SPI stepper with measured-position status (0x38..0x3d).
 * Unlike direction-only feedback, optos follow position and reset_detected is
 * a calibration latch, not the home opto. Both endpoints are inclusive; an
 * absent away/reset wire uses UINT8_MAX for its channel and bit. Coordinates
 * use the board's signed whole-step units, with home at zero. Timing is a
 * profile approximation until acceleration/velocity command fields are
 * modelled. NULL in a profile preserves its existing stepper implementation. */
typedef struct {
    uint8_t slot, stepper_index;
    uint8_t home_channel, home_bit, home_closed; /* raw switch level at home */
    uint8_t away_channel, away_bit;
    uint8_t reset_channel, reset_bit;
    int16_t minimum_steps, maximum_steps;
    uint16_t steps_per_second, home_ms;
    /* 0 = bounded axis (D&D). Non-zero = a free-turning motor whose node
     * reports the position modulo one revolution (Jurassic Park LE's T-Rex
     * stepper, 200): moves are not clamped, the 0x38 status carries the
     * wrapped position, home seeks the nearest whole revolution, and the host
     * still receives the unwrapped running position. */
    uint16_t steps_per_revolution;
    /* 0 = every move runs at steps_per_second. Non-zero = the node runs the
     * speed/accel/decel trapezoid the 0x31 move carries, in its fixed-point
     * units with this clock k (Jurassic Park LE's node 9: 1000; Jurassic
     * Park LE 1.16.0 0x59b680): speed = steps/s * 65536 / k, accel and
     * decel = steps/s^2 * 2^24 / k^2. Busy (0x02) then lasts as long as the
     * real move, and the host receives the running position while the axis
     * travels. */
    uint16_t ramp_units_per_second;
} machine_stepper_position_t;

typedef struct {
    const char *manual_id;
    const char *address;
    const char *name;
    uint8_t slot;
    uint16_t lp_idx;
    machine_lamp_kind_t kind;
} machine_lamp_t;

typedef struct {
    uintptr_t switch_array_ptr_va;
    uintptr_t switch_count_ptr_va;
    uintptr_t channel_idle_base_va;
    uintptr_t channel_idle_stride;
    uintptr_t read_switch_state_va;
    uintptr_t translate_switch_va;
    uintptr_t switch_ok_gate_va;
    uintptr_t switch_event_enqueue_va;
    uintptr_t switch_event_dispatch_va;
    uintptr_t switch_event_schedule_va;
} machine_switch_anchors_t;

/* Jessie librt transforms a SIGEV_THREAD frame timer into one kernel-facing
 * SIGEV_THREAD_ID timer. These addresses belong to the game executable and
 * therefore vary by title/version even though the timer contract is shared. */
typedef struct {
    uintptr_t callback_va;
    uintptr_t callback_argument_va;
    /* Optional diagnostic-only hook used to name the dispatch thread. */
    uintptr_t proc_dispatch_va;
    int verified;
} machine_frame_timer_profile_t;

#define MACHINE_RADIUM_TEXT_RENDER_SIGNATURE_SIZE 32u
#define MACHINE_RADIUM_TEXT_LAYOUT_RADIUM_OBJECT 0u

/* Exact-profile Radium::Text render interception. These values are derived from
 * the game ELF and are observational only: the runtime verifies the render
 * prologue before installing a hook, then reads the live Text object without
 * changing guest registers or memory. */
typedef struct {
    uintptr_t render_va;
    uintptr_t vtable_address_point_va;
    /* Exact entry used to publish a semantic frame and clear its staging data.
     * Zero selects this profile's frame_timer.callback_va on Spike 2. */
    uintptr_t frame_boundary_va;
    uint32_t name_string_offset;
    uint32_t text_string_offset;
    uint32_t render_enabled_offset;
    uint8_t render_signature[MACHINE_RADIUM_TEXT_RENDER_SIGNATURE_SIZE];
    int verified;
    uint32_t layout;
} machine_radium_text_profile_t;

typedef struct {
    uint8_t  slot;
    uint32_t chip_id;
    machine_nodebus_slot_role_t role;
} machine_nodebus_slot_t;

/* Sparse exception for games whose logical machine slot is addressed through
 * a different selector on the Spike-2 UART wire. Machine inventories, runtime
 * records, and callbacks continue to use logical_slot. */
typedef struct {
    uint8_t logical_slot;
    uint8_t wire_slot;
} machine_nodebus_slot_alias_t;

/* Sparse exception for games whose switch-translation function indexes a
 * different channel than the physical selector carried by the Spike-2 UART.
 * This is deliberately separate from machine_nodebus_slot_alias_t: logical
 * inventory slots, wire selectors, and guest switch-map channels are distinct
 * namespaces in some ARM32 titles. */
typedef struct {
    uint8_t wire_slot;
    uint8_t switch_channel;
} machine_nodebus_switch_channel_alias_t;

typedef struct {
    uint8_t  slot;
    uint32_t synthetic_serial;
} machine_nodebus_slot_serial_t;

/* Spike-2 synthetic node factory/calibration block, delivered on the node's
 * F2 (0xf2) read. A Radium mech board (e.g. King Kong's node-10 Multi-Servo
 * SPI board) gates its "calibrated" state on a factory block it reads from the
 * node: byte[0] a board-type id, bytes[1..3] a three-character game key, a
 * u16 checksum (sum of bytes[4..9]) ^ 0x93d3 at `checksum_offset`, and the
 * shared magic 9a 78 54 32 at byte 0x3c. Without a valid block the mech reports
 * "needs calibration" every boot even though the operator's limit adjustments
 * persist. NULL on games with no such mech. */
typedef struct {
    uint8_t node;             /* logical node the block answers for */
    uint8_t type_byte;        /* factory block[0] (board-type id; King Kong = 1) */
    uint8_t checksum_offset;  /* u16 checksum offset in the block (King Kong = 0x0a) */
    char key[4];              /* three-char game key + NUL (King Kong = "SKK") */
    uint8_t calibration[6];   /* factory block[4..9], in the game's device order */
} machine_nodebus_factory_block_t;

/* Exact FE/GetNodeVersion bytes loaded for one physical node. Node firmware
 * content can change without changing the filename's V1.V2.V3 family, and V0
 * is board-specific, so profiles may override the global fallback per slot. */
typedef struct {
    uint8_t slot;
    uint8_t firmware_v1;
    uint8_t firmware_v2;
    uint8_t firmware_v3;
    uint8_t firmware_v0;
} machine_nodebus_slot_version_t;

/* Explicit emulated application choice, qualified by decoded image SHA-256.
 * This does not establish fitted silicon or enable an optional board. NULL
 * selection retains visibly unqualified compatibility behavior. */
typedef struct {
    uint8_t slot;
    const char *application_sha256;
} machine_nodebus_lighting_application_t;

typedef enum {
    NODEBUS_OPTIONAL_FEATURE_NONE = 0,
    NODEBUS_OPTIONAL_FEATURE_TOPPER = 1
} machine_nodebus_optional_feature_t;

typedef enum {
    NODEBUS_OPTIONAL_IDENTITY_NONE = 0,
    NODEBUS_OPTIONAL_IDENTITY_PROVIDER = 1
} machine_nodebus_optional_identity_t;

typedef enum {
    NODEBUS_OPTIONAL_FACTORY_NONE = 0,
    NODEBUS_OPTIONAL_FACTORY_PROVIDER = 1
} machine_nodebus_optional_factory_t;

typedef enum {
    NODEBUS_OPTIONAL_SIGNING_ZERO          = 0,
    NODEBUS_OPTIONAL_SIGNING_SYNTHETIC_KEY = 1
} machine_nodebus_optional_signing_t;

typedef struct {
    machine_nodebus_slot_t slot;
    const char *package_id;
    const char *label;
    const char *enable_config_key;
    int enabled_by_default;
    machine_nodebus_optional_feature_t feature;
    machine_nodebus_optional_identity_t identity;
    machine_nodebus_optional_factory_t factory;
    machine_nodebus_optional_signing_t signing;
    uint32_t synthetic_serial;
    uint16_t output_index_mask;
} machine_nodebus_optional_slot_t;

typedef struct {
    uintptr_t node_record_base_va;
    uintptr_t node_record_stride;
    /* Some Spike-2 guests obtain a node's record by scanning forward from its
     * slot until this nonzero record field is found. Zero retains the direct
     * base + slot * stride lookup. */
    uintptr_t node_record_active_off;
    uintptr_t node_send_counter_va;
    /* Spike-2 node-status classify force-patch (per game). VA of the "mov r3,#7"
     * status-7 immediate in the version-mismatch branch of the node classifier;
     * the shim rewrites the imm byte 0x07 -> 0x02 so present nodes classify Ok.
     * Godzilla 0x3b667c, D&D 0x39f968. 0 = skip. */
    uintptr_t node_status_ok_patch_va;
    uintptr_t firmware_list_head_va;
    uintptr_t lpc_chip_vtable_va;
    size_t lpc_chip_vtable_count;
    uintptr_t lpc_chip_vtable_stride;
    uintptr_t lpc_chip_vtable_chip_id_off;
    uintptr_t lpc_chip_vtable_key2_off;
    uint8_t firmware_v1;
    uint8_t firmware_v2;
    uint8_t firmware_v3;
    uint8_t firmware_v0;
    const machine_nodebus_slot_version_t *slot_versions;
    size_t slot_version_count;
    const machine_nodebus_lighting_application_t *lighting_applications;
    size_t lighting_application_count;
    const machine_nodebus_slot_t *populated_slots;
    size_t populated_slot_count;
    const machine_nodebus_slot_alias_t *slot_aliases;
    size_t slot_alias_count;
    const machine_nodebus_switch_channel_alias_t *switch_channel_aliases;
    size_t switch_channel_alias_count;
    const machine_nodebus_optional_slot_t *optional_slots;
    size_t optional_slot_count;
    /* Spike-2 cmd-0xf9 serials keyed by slot. */
    const machine_nodebus_slot_serial_t *slot_serials;
    size_t slot_serial_count;
    /* Spike-2 synthetic node factory/calibration blocks (F2/0xf2 read), keyed
     * by node. NULL fails closed. An unresolved Spike-2 profile carries a
     * TODO(PROPAGATE nodebus.factory_blocks) marker at its nodebus definition;
     * a profile without that marker records why the feature does not apply. */
    const machine_nodebus_factory_block_t *factory_blocks;
    size_t factory_block_count;
    int runtime_offsets_verified;
    const struct machine_nodebus_platform *platform_nodes;
} machine_nodebus_profile_t;

typedef struct {
    const char *tag;
    uintptr_t bl_va;
    uint32_t bl_expected;
} machine_bl_patch_t;

typedef struct {
    const char *tag;
    uintptr_t va;
    uint32_t expected;
    uint32_t replacement;
} machine_word_patch_t;

typedef enum {
    MACHINE_EEPROM_MARKER_CHECKSUM_NONE = 0,
    MACHINE_EEPROM_MARKER_CHECKSUM16_LE_ONES_COMPLEMENT_BYTES = 1,
} machine_eeprom_marker_checksum_t;

typedef struct {
    const char *tag;
    uint8_t slave;
    uint16_t offset;
    uint8_t payload_len;
    uint8_t state_index;
    uint8_t checksum_index;
    uint8_t incomplete_state;
    uint8_t complete_state;
    machine_eeprom_marker_checksum_t checksum_kind;
} machine_eeprom_marker_repair_t;

typedef struct {
    const machine_bl_patch_t *factory_config_bl_sites;
    size_t factory_config_bl_site_count;
    const machine_word_patch_t *runtime_word_patches;
    size_t runtime_word_patch_count;
    /* Radium presentation and asset-cache patches used while Kiki's local IC
     * service is enabled. These are deliberately skipped by the explicit
     * IC-offline runtime mode so connectivity-failure testing retains these
     * targeted notification arms and original cache behavior. Other runtime word
     * patches are independent. */
    const machine_word_patch_t *local_ic_word_patches;
    size_t local_ic_word_patch_count;
    int runtime_patches_verified;
    const struct machine_patch_platform *platform_patches;
} machine_patch_profile_t;

/* Start-blocked diagnostic (profile-driven), logged on the dump_switches request.
 * The single tool that pins WHY a Start press in attract does nothing. It reads,
 * live, the three things that gate a game start on Stern Spike:
 *   1. the game-state/phase mask (data_863cea) — its value tells which phase the
 *      game is actually in;
 *   2. the personality/feature capability bitmap — empty means the guided-setup
 *      GAME-VALIDATION never applied game modes;
 *   3. ball accounting — the Stern ball manager holds the game in a "not stable"
 *      phase until every ball device reconciles to the installed-ball count; a
 *      device short a ball (optos we don't emulate) or holding a phantom keeps it
 *      in perpetual ball search, which suppresses Start. The walk logs installed
 *      vs summed per-device counts + names, so the offending device is obvious in
 *      one run — exactly how the D&D start blocker (installed=8, only TROUGH=6)
 *      was found.
 * LEGACY_DIRECT32 describes the shared non-PIE Spike-2 SDK layout.
 * Derive these fields for the exact executable. An unverified profile
 * disables the walk and a zero VA skips only the corresponding read. */
#define MACHINE_START_DIAG_LAYOUT_LEGACY_DIRECT32 0u

typedef struct {
    uintptr_t phase_mask_va;         /* game-state/phase mask, logged raw (D&D 0x863cea); 0 to skip. */
    uintptr_t personality_bitmap_va; /* feature/capability bitmap (D&D 0x7f30e4); non-zero => validation applied. 0 to skip. */
    uintptr_t installed_balls_va;    /* byte: NUMBER OF BALLS INSTALLED (D&D 0x7e6f4c); 0 to skip ball accounting. */
    uintptr_t device_table_va;       /* ball-device struct array base (D&D 0x731240). */
    uint32_t  device_stride;         /* per-device struct stride (0x28). */
    uint32_t  device_obj_off;        /* offset of the device object pointer in the struct (0x00). */
    uint32_t  device_count_off;      /* offset of the live ball-count byte within the object (0x17). */
    uint32_t  device_name_off;       /* offset of the name string pointer in the struct (0x1c). */
    uint8_t   device_first;          /* first device index to walk (1). */
    uint8_t   device_last;           /* last device index to walk (8). */
    const uint8_t *device_count_offsets; /* optional per-device count offsets, indexed from device_first. */
    size_t    device_count_offset_count;
    const char *const *device_names; /* optional exact row names, indexed from device_first. */
    size_t    device_name_count;
    uintptr_t device_update_va;      /* diagnostic entry: device index/state/switch in r0/r1/r2. */
    uintptr_t device_increment_va;   /* instruction that commits count+1; 0 to skip tracing. */
    uintptr_t device_decrement_va;   /* instruction that commits count-1; 0 to skip tracing. */
    uintptr_t device_tick_va;        /* diagnostic entry: rescan one device by index in r0; 0 when unproved. */
    uintptr_t device_count_va;       /* Relocatable device count, unused for direct rows. */
    uint8_t   layout;                /* MACHINE_START_DIAG_LAYOUT_*; zero preserves the Spike-2 ABI. */
    const struct machine_start_platform *platform_start;
    int       verified;              /* 1 when populated for this game; fail-closed 0. */
} machine_start_diag_profile_t;

/* Read-only description of a guest cooperative event queue. This is kept
 * separate from the host scheduler diagnostics: it describes a title's own
 * linked-list scheduler and is consumed only through a bounded semantic
 * snapshot. All offsets and sizes must be proven for the exact executable;
 * verified=0 makes the public diagnostic fail closed without reading memory.
 * ARM32 queue diagnostics read 32-bit guest pointers. */
typedef struct {
    uintptr_t queue_state_va;       /* scheduler state object containing the queue pointers. */
    uint32_t  queue_state_size;     /* verified readable state span. */
    uint32_t  head_ptr_off;         /* active-list head pointer. */
    uint32_t  current_ptr_off;      /* currently executing entry pointer. */
    uint32_t  tail_ptr_off;         /* active-list tail pointer. */
    uint32_t  free_ptr_off;         /* free-list head pointer. */
    uint32_t  entry_size;           /* allocated entry size. */
    uint32_t  entry_id_off;         /* u16 semantic event id. */
    uint32_t  entry_flags_off;      /* u16 scheduler flags. */
    uint32_t  entry_previous_off;   /* previous active-entry pointer. */
    uint32_t  entry_next_off;       /* next active-entry pointer. */
    uint32_t  entry_ticks_off;      /* signed remaining-tick counter. */
    int       verified;
} machine_event_queue_profile_t;

/* Exact Spike startup observation points. These are read-only witnesses,
 * not patches or a promise that credits/hardware permit a game to start.
 * Each instruction word is checked before installing the observer. Frame
 * adjustment and saved-LR offset must match -36/+32 on ARM32. */
typedef struct {
    const char *game_sha256;        /* Used only for startup observation. */
    uintptr_t initialization_entry_va;
    uint32_t initialization_entry_instruction;
    uintptr_t node_initialization_entry_va;
    uint32_t node_initialization_entry_instruction;
    uintptr_t root_entry_va;
    uint32_t root_entry_instruction;
    uintptr_t root_return_va;
    uint32_t root_return_instruction;
    uintptr_t root_continuation_va;
    uint32_t root_continuation_instruction;
    int32_t root_return_sp_adjust;
    uint32_t root_return_saved_lr_off;
    uintptr_t node_flags_va;
    uintptr_t node_state_va;
    uintptr_t boot_complete_va;
    uintptr_t factory_bitmap_pointer_va;
    uint32_t bitmap_size;
    uint8_t verified;
} machine_startup_profile_t;

/* Bounded profile-owned scalar probes for exact game-rule state. These expose
 * named semantic values without turning the public runtime into an arbitrary
 * guest-memory reader. Starting at root_va, the reader applies offsets[hop],
 * reads one little-endian u32 pointer for each configured hop, then applies
 * offsets[dereference_count] and reads the final 1/2/4-byte scalar. */
#define MACHINE_PROFILE_PROBE_MAX_DEREFERENCES 2u

typedef struct {
    uint32_t value;
    const char *label;
} machine_profile_probe_value_label_t;

typedef struct {
    const char *tag;
    uintptr_t root_va;
    int32_t offsets[MACHINE_PROFILE_PROBE_MAX_DEREFERENCES + 1u];
    uint8_t dereference_count;
    uint8_t width;
    uint8_t shift;
    uint8_t reserved;
    uint32_t mask;                  /* 0 keeps every bit supported by width. */
    const machine_profile_probe_value_label_t *value_labels;
    size_t value_label_count;
} machine_profile_probe_t;

typedef struct {
    const machine_profile_probe_t *probes;
    size_t probe_count;
    int verified;
} machine_profile_probe_profile_t;

/* Bounded read-only instruction trace points. The runtime accepts addresses
 * only from an exact verified machine profile; callers can filter by the
 * stable semantic tag but cannot provide guest addresses. */
typedef struct {
    const char *tag;
    uintptr_t address;
    /* An optional predicate over the instruction's captured R0-R5 values.
     * A zero mask retains every hit. Otherwise the selected register must
     * satisfy (register & mask) == value before the bounded event ring is
     * updated. The runtime validates the register index and value/mask pair
     * before it permits the verified profile to start. */
    uint32_t register_filter_index;
    uint32_t register_filter_mask;
    uint32_t register_filter_value;
    /* Optional read-only little-endian predicate over guest memory. A zero
     * width disables it. For widths one or four, `indirect_filter_base` is
     * R0-R5 (0-5) or SP (6); the signed offset is applied without wrapping.
     * An optional single pointer hop reads a little-endian u32 at that address
     * before applying `indirect_filter_pointee_offset`. The selected value must
     * satisfy (value & mask) == expected. Unreadable addresses simply do not
     * retain the hit. */
    uint32_t indirect_filter_base;
    int32_t indirect_filter_offset;
    uint32_t indirect_filter_dereference_count;
    int32_t indirect_filter_pointee_offset;
    uint32_t indirect_filter_width;
    uint32_t indirect_filter_mask;
    uint32_t indirect_filter_value;
} machine_guest_trace_point_t;

typedef struct {
    const machine_guest_trace_point_t *points;
    size_t point_count;
    int verified;
} machine_guest_trace_profile_t;

/* A second physical display driven off its own framebuffer. This descriptor is
 * deliberately distinct from a Spike-1 node-insert LCD: framebuffer displays
 * expose guest pixels and geometry, while a node insert receives content IDs
 * over the bus and is composited from lcdinsert.bin by the host runtime.
 * Spike-2 (i.MX6) games reach
 * these through the Vivante fbdev EGL platform: the game calls fbGetDisplayByIndex(N) and
 * takes the surface size from fbGetDisplayGeometry, then builds one EGL display / surface /
 * context per framebuffer and swaps every one of them each frame.
 *
 * Under emulation there is no /dev/fbN, so the portable runtime hands this descriptor to
 * the guest shim (KIKI_SPIKE2_SECONDARY_DISPLAY=<fb_index>x<width>x<height>): the shim
 * answers fbGetDisplayGeometry for that fbdev index with these dimensions, and its swaps
 * present GL_PRESENT_FLAG_PROJECTOR | GL_PRESENT_FLAG_LATEST_SCENE so the host captures
 * the last scene render-to-texture -- the game draws the second display's decoded video
 * into an offscreen FBO whose id changes every frame, not into the window's default
 * framebuffer -- as logical display 1 (kiki_runtime_get_display_count() reports 2). A
 * window no profile declares is dropped. Bringing up the next such game is a data change.
 *
 * Take width/height from the GAME's own framebuffer mode table, not from a video asset's
 * resolution -- a texture can be scaled onto any surface, so asset size proves nothing
 * about which display it lands on. */
typedef struct {
    uint8_t fb_index;      /* Guest display index, e.g. /dev/fb2 on Stranger Things. */
    uint16_t width;        /* Native mode from the guest display table. */
    uint16_t height;
    const char *label;     /* window title, e.g. "Projector". */
} machine_secondary_display_t;

/* Stored-frame LCD on a node board, separate from guest framebuffer displays.
 * Node and panel identify the F2 controller; geometry describes upright output. */
typedef struct {
    uint8_t node;
    uint8_t panel;
    uint16_t width;
    uint16_t height;
    const char *label;
} machine_node_lcd_display_t;

/* A Spike 2 title whose only screen is NOT the standard backbox LCD. The guest
 * shim reports every primary panel as 1360x768 and the runtime presents it at
 * 1920x1080, which is right for the backbox LCD every other registered Spike 2
 * title drives; leave this NULL for them. James Bond 007 60th Anniversary LE
 * has no backbox monitor (mirror backglass and mechanical score reels): its
 * screen is the 7" 800x480 LCD in the playfield, mounted upside down, so the
 * game draws every frame rotated 180 degrees (its DisplayRenderer thread reads
 * "-invert" from /games/data/boot_display_cmd). With this descriptor the
 * runtime sizes its render target and display 0 to the panel, the shim answers
 * fbGetDisplayGeometry for display index 0 with it
 * (KIKI_SPIKE2_PRIMARY_DISPLAY=<width>x<height>) so Radium lays out and draws
 * 1:1, and the runtime turns each published frame back upright by
 * rotation_degrees before a host sees it. Take the size from the machine's
 * own boot configuration or framebuffer mode, never from an asset. */
typedef struct {
    uint16_t width;
    uint16_t height;
    uint16_t rotation_degrees; /* 0 or 180: how the game rotates its frame for the panel mount. */
    const char *label;         /* window title, e.g. "Playfield LCD". */
} machine_primary_display_t;

typedef struct {
    const char *profile_id;              /* e.g. GODZILLA_LE/1.14.0 */
    const char *game_id;
    const char *game_version;
    const char *platform;
    const char *guest_abi;
    const char *display_title;           /* UI title */
    const char *game_dir_name;           /* cabinet /games/<dir> */
    const char *stern_model_code;        /* Stern model/config code, e.g. AJ */
    const char *stern_game_number;       /* Stern game/manual number, e.g. 500-55AJ-01 */
    const char *machine_configuration_code; /* middle code in 000150-AJ-... */
    const char *netbridge_version;
    const char *node_firmware_version;   /* node .hex suffix family, if known */
    const machine_switch_t *switches;
    size_t switch_count;
    /* Game-specific switches that read CLOSED at rest beyond the generic name
     * rule (EOS/trough/captive). A NULL-terminated list of manual IDs or NULL. */
    const char *const *rest_closed_switch_ids;
    /* Switches that read OPEN at rest even though the generic name rule would hold
     * them — a NULL-terminated list of manual_ids that OVERRIDES both the name rule
     * and rest_closed. E.g. D&D rests 8 balls as 5 trough + 3 Dragon Hold, so
     * "Trough 6" is empty despite matching the Trough<n> hold rule. NULL = none. */
    const char *const *rest_open_switch_ids;
    /* Drivers the game holds energized from a coildef fire until an explicit
     * wire release (0x4D CoilStop / mask-clear / zero-PWM rewrite) — a
     * NULL-terminated list of wire addresses ("8-DR-6"). Their fires must not
     * be auto-expired as pulses. NULL = none. */
    const char *const *game_held_driver_addresses;
    const machine_driver_t *drivers;
    size_t driver_count;
    const machine_driver_switch_feedback_t *driver_switch_feedback;
    size_t driver_switch_feedback_count;
    const machine_stepper_feedback_t *stepper_feedback;
    size_t stepper_feedback_count;
    const machine_stepper_status_t *stepper_status;      /* node-reported stepper motion switches; NULL elsewhere. */
    size_t stepper_status_count;
    const machine_stepper_position_t *stepper_positions;
    size_t stepper_position_count;
    /* Experimental qualification: packed (slot << 8) | driver indices whose
     * kick/hold reflex is released by software, not the trigger opening.
     * NULL preserves existing switch-controlled behavior. Internal profile
     * policy, not a claim about an as-yet unverified firmware flag. */
    const uint16_t *software_released_reflex_drivers;
    size_t software_released_reflex_driver_count;
    /* Qualified edge-triggered kick/hold rules with node-generated switch
     * notification. Packed (slot << 8) | driver; timing comes from CoilConfig. */
    const uint16_t *timed_reflex_drivers;
    size_t timed_reflex_driver_count;
    /* Qualified LPC1313 two-phase programs and coil4 1.33 motor stops.
     * Entry N selects driver bits on physical node N. Zero retains the existing model;
     * enable only with exact supplied firmware and command-shape evidence.
     * Explicit FE type 4 / version 1.33.0 selects the coil4 dialect. */
    uint16_t coil_program_driver_masks[32];
    const machine_motor_position_feedback_t *motor_position_feedback; /* cam-switch motors the runtime turns; NULL elsewhere. */
    size_t motor_position_feedback_count;
    const machine_lamp_t *lamps;
    size_t lamp_count;
    /* Lamp slot carrying the topper's addressable RGB strip, or 0 for none. These
     * lamps are the only ones the firmware ships with NO device-test image label and
     * (0,0) coords -- they are a strip, not placed devices -- so PlayfieldView must
     * NOT lay them out. Render them on the topper window. Stranger Things
     * uses MACHINE_NODEBUS_TOPPER_LED_SLOT (12) for 72 RGB groups. */
    uint8_t topper_lamp_slot;
    /* Valid only when switch_anchors_verified is nonzero. An unverified
     * profile may still carry unverified reverse-engineering values here;
     * never walk them without checking the flag. */
    const machine_switch_anchors_t *switch_anchors;
    int switch_anchors_verified;
    const machine_frame_timer_profile_t *frame_timer;
    const machine_radium_text_profile_t *radium_text;
    const machine_nodebus_profile_t *nodebus;
    const machine_patch_profile_t *patches;
    const machine_eeprom_marker_repair_t *eeprom_marker_repairs;
    size_t eeprom_marker_repair_count;
    const machine_start_diag_profile_t *start_diag;       /* "why is Start blocked" diagnostic (dump_switches); NULL to skip. */
    const machine_event_queue_profile_t *event_queue;     /* read-only guest cooperative-event queue; NULL to skip. */
    const machine_startup_profile_t *startup;             /* verified startup lifecycle and gates; NULL means unavailable. */
    const machine_profile_probe_profile_t *profile_probes; /* bounded exact-profile scalar rules state; NULL to skip. */
    const machine_guest_trace_profile_t *guest_trace;     /* bounded profile-owned instruction trace; NULL to skip. */
    const machine_secondary_display_t *secondary_display; /* second physical display; NULL when the game has one screen. */
    const machine_primary_display_t *primary_display;     /* the primary panel when it is not the standard backbox LCD; NULL elsewhere. */
    /* Spike-2 node-bus motor block whose Configure names a home and an away
     * switch and whose Go target is a switch (0x40 | node-local switch bit),
     * not a position: the node board runs the motor until that switch closes
     * and reports a latched result, not READY. Verified on the wire and in the
     * game's Status parser for Batman 66 1.14.0 (turntable and crane,
     * 2026-09-28). The host owns the position switches; the runtime publishes
     * the drive direction (+1 away, -1 home, 0 stopped) and completes a move
     * only when the host closes the target. Configure names at least one
     * switch unless a position row opts in to Go without end references.
     * 0 keeps the timed position model.
     * The Spike-2 UART consumes this setting. */
    uint8_t motor_block_switch_targets;
    const machine_node_lcd_display_t *node_lcd_display;
    /* Non-contiguous position switches of switch-targeted motor-block motors;
     * NULL keeps every motor's home..away run. Only the Spike-2 UART reads it. */
    const machine_motor_block_positions_t *motor_block_positions;
    size_t motor_block_position_count;
    /* Measured pacing of timed motor-block motors; NULL keeps the synthetic
     * pacing for every motor. Only the Spike-2 UART reads it. */
    const machine_motor_block_pacing_t *motor_block_pacing;
    size_t motor_block_pacing_count;
    /* Immutable, version-specific provider data. Loose images have none. */
    const struct machine_platform_profile *platform_data;
} machine_profile_t;

size_t shim_machine_profile_count(void);
const machine_profile_t *shim_machine_profile_at(size_t index);
/* Compatibility lookup: formatting is canonicalized. Public runtime selection
 * additionally requires literal equality with the returned profile_id. */
const machine_profile_t *shim_machine_profile_by_id(const char *profile_id);
const machine_profile_t *shim_machine_profile_by_key(const char *key);
const machine_profile_t *shim_machine_profile_by_game_dir(const char *game_dir);
int shim_machine_profile_has_nodebus_runtime(const machine_profile_t *profile);
int shim_machine_profile_has_verified_patches(const machine_profile_t *profile);
int shim_machine_profile_has_event_queue(const machine_profile_t *profile);
int shim_machine_profile_has_profile_probes(const machine_profile_t *profile);

machine_nodebus_slot_role_t machine_nodebus_slot_role(const machine_profile_t *profile,
                                                     uint8_t slot);

const machine_switch_t *machine_switch_lookup_by_channel_bit(const machine_profile_t *profile,
                                                            uint8_t channel, uint8_t bit_idx);

const machine_switch_t *machine_switch_lookup_by_runtime_id(const machine_profile_t *profile,
                                                           uint16_t sw_id);

/* Accepts either the raw firmware switch-test ID or the explicit manual:<id> token used by play scenarios. */
const machine_switch_t *machine_switch_lookup_by_manual_id(const machine_profile_t *profile,
                                                          const char *manual_id);

const machine_driver_t *machine_driver_lookup(const machine_profile_t *profile,
                                              uint8_t slot, uint8_t dr_idx);

const machine_lamp_t *machine_lamp_lookup(const machine_profile_t *profile,
                                          uint8_t slot, uint16_t lp_idx);

const char *machine_driver_kind_name(machine_driver_kind_t kind);

machine_lamp_kind_t machine_lamp_kind(const machine_profile_t *profile,
                                       uint8_t slot, uint16_t lp_idx);

#ifdef __cplusplus
}
#endif

#endif
