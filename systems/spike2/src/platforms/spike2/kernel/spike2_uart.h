#ifndef KIKI_EMU_SPIKE2_UART_H
#define KIKI_EMU_SPIKE2_UART_H

#include <stddef.h>
#include <stdint.h>

#include "games/game_profile.h"
#include "platforms/spike2/kernel/spike2_lcd.h"
#include "platforms/spike/kernel/nodebus_output.h"
#include "platforms/spike/kernel/nodebus_lighting.h"
#include "platforms/spike/kernel/nodebus_pin_input.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SPIKE2_UART_RESPONSE_CAPACITY 8192u
#define SPIKE2_UART_BLOCKED_SLOT_COUNT 32u
#define SPIKE2_UART_REQUEST_CAPACITY 258u
#define SPIKE2_UART_DRIVER_COMMAND_CAPACITY 64u
#define SPIKE2_UART_DRIVER_REQUEST_CAPTURE 32u
#define SPIKE2_UART_INPUT_RESPONSE_CAPACITY 512u
#define SPIKE2_UART_INPUT_RESPONSE_CAPTURE 66u
#define SPIKE2_UART_READ_PROVENANCE_CAPACITY 128u
#define SPIKE2_UART_READ_PROVENANCE_CAPTURE 64u
#define SPIKE2_UART_READ_TAG_RUN_CAPACITY 16u
/* Legacy built-in/custom body formatting is bounded independently of the
 * byte-sized bridge hint, which includes one final bridge status byte. */
#define SPIKE2_UART_NODE_LOGICAL_RESPONSE_CAPACITY 64u
#define SPIKE2_UART_NODE_WIRE_RESPONSE_CAPACITY 255u
#define SPIKE2_UART_NODE_RESPONSE_BODY_CAPACITY 62u
/* FIFO tag reserved for deliberately unobserved traffic while a one-reply
 * diagnostic filter is active. It must never enter provenance accounting. */
#define SPIKE2_UART_RESPONSE_SEQUENCE_IGNORED UINT64_MAX

/* Node-bus motor block, historically based on the retired Spike 1 decoder.
 * The retained implementation is qualified by the Spike 2 wire evidence below.
 * Decoded and actuated for Spike 2 as of Black Knight: Sword of Rage LE's twin
 * flail (spike2_uart.c spike2_decode_motor_command()): Configure allocates a
 * slot, Status replies with a modelled position/status interpolated from real
 * elapsed time (spike2_uart_t.now_ms, advanced by spike2_uart_motor_tick())
 * and fires spike2_uart_motor_event_fn, Go/Home schedule bounded motion to an
 * absolute target (Home always to 0), Away schedules unbounded continuous
 * motion that wraps into [0, 100) forever (spike2_uart_motor_slot_t.continuous),
 * and Stop holds the current position. Position is NOT tied to how many times
 * the game polls Status: a live capture (2026-09-04) showed some titles poll
 * Status exactly once per Home/Away, so
 * spike2_uart_motor_tick() must be called from a host-driven tick (once per
 * kiki_runtime_poll_outputs()) for the mech to keep visibly moving between
 * polls, the way a real DC motor keeps running once commanded.
 * Configure/Status/Go/Stop/Home/Away are verified on Spike 2 wire evidence
 * (below); Update (0x57) remains observe-only and fails closed — no capture
 * has shown a Spike 2 title send it. That is the timed position model; under
 * machine_profile_t.motor_block_switch_targets a Configure naming home/away
 * switches puts its motor in switch-targeted mode instead, where Go names a
 * target switch (spike2_uart_motor_slot_t.switch_targeted; protocol.md).
 *
 * ANSWERED, by this block's own wire evidence: a Spike 2 game DOES send these.
 * Black Knight: Sword of Rage LE 1.19.0 emits 0x51 configure, 0x55 go (with a
 * target), 0x56 stop and 0x52 status to node 9 within the first seconds of a
 * boot, driving the twin flail. That contradicts MPF's spike_defines.py, which
 * annotates only 0x56/0x57 "Spike 2" and marks 0x51-0x55 unused; MPF never
 * sends them, which is why the question stood open until a real title was run.
 * It does NOT generalise to every mech: Kiki's other Spike 2 LP-driven mechs
 * (MACHINE_LAMP_MOTOR, e.g. Deadpool LE's Disco Ball Motor at 9-LP-27) are
 * still driven over the LED opcodes. Both paths exist on this platform.
 *
 * The captured frames also matched the historical Spike 1 GB 1.17.0 layouts,
 * and every one of them checksums correctly under the Spike-2 rule
 * (256 - sum) & 0xff, which is what makes this a decode rather than a guess:
 *
 *   0x52 Status  89 03 52 00 22 06    [addr][0x03][0x52][motor][cks][0x06]
 *   0x56 Stop    89 03 56 00 1e 00    [addr][0x03][0x56][motor][cks][0]
 *   0x55 Go      89 09 55 00 4b 00 28 0d 03 00 96 00
 *                [addr][0x09][0x55][motor][target s16][power][ticks u16][opt][cks][0]
 *                -> motor 0, target 75, power 0x28, ticks 781
 *   0x51 Config  89 15 51 00 ... cb 00
 *                Spike 1 carries 16 config bytes (len 0x13); Spike 2 carries
 *                EIGHTEEN (len 0x15). Configure has no reply, so the two extra
 *                bytes are unread either way.
 *   0x53 Home    89 07 53 00 5a 00 5b 01 67 00
 *                [addr][0x07][0x53][motor][speed][arg][ticks u16][cks][0]
 *                -> motor 0, speed 0x5a, ticks 347. Captured from Black
 *                Knight: Sword of Rage LE 1.19.0 gameplay (PR #139 review,
 *                2026-09-03): the Flail Hurry-up opens with Home before Stop
 *                and Go, twice in one session (+00:10:08 speed 0x5a ticks
 *                347; +00:15:19 speed 0x3f ticks 496), and a slow variant 89
 *                07 53 00 12 00 00 00 0b 00 carries speed 0x12 ticks 0.
 *                Reproduced byte for byte in Kiki run 20260903-123131
 *                (+00:02:40): the service menu's "Spinning Towards" test
 *                sends the same frame.
 *   0x54 Away    89 07 54 00 20 00 d0 03 29 00
 *                same shape as Home -> motor 0, speed 0x20, ticks 976.
 *                Captured in that Kiki run (+00:14:33) from the service
 *                menu's "Spinning Away" test, which repeats it while the test
 *                runs; a later run carried speed 0x1f, confirming it varies
 *                rather than a constant.
 *
 * The first payload byte's "speed" name is not a guess from wire variation
 * alone: the decrypted pinnode node-firmware (docs/platforms/spike2/hardware/
 * custom-node-boards.md's firmware-decode note; ~/light_plan/
 * stern-node-firmware-encryption.md for the decrypt method) stores this exact
 * byte verbatim into its own per-motor state record's "speed" field.
 * spike2_motor_schedule() in spike2_uart.c uses it to pace Home's synthetic
 * travel. The second [ticks u16] field is the move countdown in node-clock
 * ticks: the pinnode 1.33.0 firmware stops the motor with status 0x0040 when
 * it runs out (Black Knight: Sword of Rage Pro 1.19.0 image, Home 0x5238, Go
 * 0x5578, service 0x57ac; custom-node-boards.md's spinner section). The timed
 * model leaves it unread; the spinner model applies it.
 *
 * So Status/Go/Stop/Home/Away are byte-identical to a contract already
 * verified on another platform, and only Configure's payload length differs.
 *
 * handle_motor_command()'s count/first-exemplar diagnostics above remain
 * exactly as they were: an independent, always-on observation point ahead of
 * dispatch. spike2_decode_motor_command() is the separate, stricter decoder
 * that actually replies to Status and actuates position — see its own comment
 * in spike2_uart.c. */
#define SPIKE2_OP_MOTOR_CONFIGURE 0x51u
#define SPIKE2_OP_MOTOR_STATUS 0x52u
#define SPIKE2_OP_MOTOR_HOME 0x53u
#define SPIKE2_OP_MOTOR_AWAY 0x54u
#define SPIKE2_OP_MOTOR_GO 0x55u
#define SPIKE2_OP_MOTOR_STOP 0x56u
#define SPIKE2_OP_MOTOR_UPDATE 0x57u
#define SPIKE2_OP_MOTOR_TIMED 0x58u
#define SPIKE2_UART_MOTOR_COMMAND_COUNT \
	(SPIKE2_OP_MOTOR_TIMED - SPIKE2_OP_MOTOR_CONFIGURE + 1u)

typedef enum {
	SPIKE2_UART_NODE_REQUEST_READY = 0,
	SPIKE2_UART_NODE_REQUEST_WOULD_BLOCK = 1,
} spike2_uart_node_request_preflight_t;

typedef struct {
	uint8_t suppress;
	uint8_t has_response;
	uint8_t response_body_length;
	uint8_t reserved;
	uint32_t response_rule_id;
	uint64_t response_generation;
	uint8_t response_body[SPIKE2_UART_NODE_RESPONSE_BODY_CAPACITY];
} spike2_uart_node_route_t;

typedef struct {
	uint64_t syscall_sequence;
	uint32_t tid;
	uint32_t syscall_number;
	uint32_t pc;
	uint32_t link_register;
} spike2_uart_write_context_t;

typedef struct {
	uint64_t syscall_sequence;
	uint32_t tid;
	uint32_t syscall_number;
	uint32_t pc;
	uint32_t requested_length;
	uint32_t link_register;
	uint32_t destination_address;
} spike2_uart_read_context_t;

typedef struct {
	uint64_t sequence;
	uint64_t write_sequence;
	uint64_t syscall_sequence;
	uint64_t request_hash;
	uint32_t tid;
	uint32_t syscall_number;
	uint32_t pc;
	uint32_t request_length;
	uint32_t captured_length;
	int32_t decode_result;
	uint8_t node;
	uint8_t command;
	uint8_t reserved[2];
	uint8_t request[SPIKE2_UART_DRIVER_REQUEST_CAPTURE];
} spike2_uart_driver_command_entry_t;

typedef struct spike2_uart_driver_command_diagnostics {
	uint32_t entry_count;
	uint64_t total_commands;
	uint64_t overwritten_commands;
	uint64_t total_uart_writes;
	spike2_uart_driver_command_entry_t
		entries[SPIKE2_UART_DRIVER_COMMAND_CAPACITY];
} spike2_uart_driver_command_diagnostics_t;

/* One slot per motor opcode, indexed by command - SPIKE2_OP_MOTOR_CONFIGURE.
 * Only the first frame of each opcode is captured: the question this answers is
 * "does this platform ever send one, and what did it look like", so a count
 * plus one exemplar is the whole requirement and a ring would be waste.
 *
 * `motor_index` and `target` are recorded UNVERIFIED. Spike 2's node-bus frame
 * is [0x80|node][len][cmd][payload...][checksum] with len counting
 * cmd+payload+checksum, and its stepper block puts the channel in payload[0]
 * (spike2_uart.c handle_stepper_command). Spike 1's motor block likewise puts
 * the motor in frame[3] and MOTOR_GO's 16-bit LE target in frame[4..5]. Reading
 * a Spike 2 motor frame the same way is an inference from those two, not an
 * observation; `raw` is the byte record that settles it. */
typedef struct {
	uint64_t count;
	uint64_t first_write_sequence;
	uint32_t request_length;
	uint32_t captured_length;
	uint16_t target;
	uint8_t node;
	uint8_t logical_node;
	uint8_t motor_index;
	uint8_t inner_length;
	uint8_t decoded;
	uint8_t reserved;
	uint8_t raw[SPIKE2_UART_DRIVER_REQUEST_CAPTURE];
} spike2_uart_motor_command_entry_t;

typedef struct spike2_uart_motor_diagnostics {
	uint64_t total_commands;
	uint64_t malformed_commands;
	spike2_uart_motor_command_entry_t
		entries[SPIKE2_UART_MOTOR_COMMAND_COUNT];
} spike2_uart_motor_diagnostics_t;

/* Actuated motor state, keyed by (logical node, motor selector) and allocated
 * on first Configure. One verified user today (Black Knight's flail, node 9
 * motor 0); the slot count is headroom, not a hard-coded single-mech design.
 * Originally mirrored the retired Spike 1 motor-slot structure;
 * minus the homed flag and per-opcode counters this fix does not need. */
#define SPIKE2_UART_MOTOR_SLOT_COUNT 4u

#define SPIKE2_MOTOR_PHASE_IDLE 0u
#define SPIKE2_MOTOR_PHASE_AWAIT_MOVING 1u
#define SPIKE2_MOTOR_PHASE_AWAIT_COMPLETE 2u

typedef struct {
	uint8_t used;
	uint8_t configured;
	uint8_t node;
	uint8_t motor;
	uint8_t phase;
	int16_t current_position;
	int16_t target_position;
	/* Position is interpolated from real elapsed time (spike2_uart_t's
	 * now_ms), not from how many times Status happens to be polled: a
	 * real BKSOR capture (2026-09-04) showed the game send Home/Away and
	 * poll Status exactly once, then never again, matching how a real DC
	 * motor needs no further commands to keep running. move_started_ms/
	 * move_started_position anchor the interpolation; full_range_ms is
	 * this move's speed converted to "ms to cross the full 0-100 range",
	 * so velocity depends only on commanded speed, not on this move's
	 * distance -- see spike2_motor_schedule() in spike2_uart.c. */
	int16_t move_started_position;
	uint32_t full_range_ms;
	uint64_t move_started_ms;
	/* Away's "keep spinning" mode: wraps the interpolated position into
	 * [0, 100) forever instead of counting toward a fixed target, so a
	 * later Home (always an absolute seek to 0) never has to cross however
	 * far Away happened to climb -- see spike2_motor_interpolate() in
	 * spike2_uart.c for why an unbounded position was tried and rejected. */
	uint8_t continuous;
	/* Switch-targeted mode (machine_profile_t.motor_block_switch_targets):
	 * Configure names node-local home/away switch bits; Go/Home/Away name a
	 * target bit, and the board drives toward it until the host closes it.
	 * sw_last is the last position switch seen closed (starts at home);
	 * drive is the published direction (+1 away, -1 home, 0 stopped), and
	 * move_drive the direction of the move in flight, which the tick
	 * re-asserts should drive ever disagree with it. */
	uint8_t switch_targeted;
	uint8_t sw_home;
	uint8_t sw_away;
	uint8_t sw_target;
	uint8_t sw_last;
	int8_t drive;
	int8_t move_drive;
	/* The board gives up when the target has not closed within Go's u16
	 * millisecond budget (Batman 66: crane 2000, turntable 8500); 0 = none.
	 * deadline_ms (0 = unarmed) is armed from budget_ms by the first host
	 * tick after the move command, never from the stale clock a Go finds. */
	uint16_t budget_ms;
	uint64_t deadline_ms;
	/* The first Status after a Go/Home/Away reports MOVING even when the
	 * target switch is already closed, keeping the wire contract that MOVING
	 * precedes completion. Without it, Batman 66's service motor test
	 * flagged a Go to the current position (observed 2026-09-28). */
	uint8_t moving_owed;
	/* Latched move result, reported with Status until the next move command.
	 * 0x0020 arrived at the Go target, 0x0008 / 0x0010 arrived at the home /
	 * away switch for Home / Away, 0x0040 the board gave up (budget spent).
	 * Verified against Batman 66 1.14.0's turntable and crane Status parsers,
	 * which read these instead of READY: 0x0008 there means "ended at HOME". */
	uint16_t result;
	uint16_t arrive_bits;
	/* The raw Configure switch bytes and the move target's, decoded as the
	 * pinnode 1.33.0 firmware's switch-reference evaluator does (Elvira's
	 * House of Horrors LE 1.13.0 image, 0x40e0): 0x40 names a switch, bits 0-5
	 * select it, and bit 7 is the raw level that counts as arrival -- clear =
	 * closed, set = open (Kiki's closed switch reads raw 0). The firmware's
	 * Configure handler (0x516c) stores both bytes on every Configure, which
	 * is how a game retargets a single-switch cam motor between moves. */
	uint8_t sw_home_ref;
	uint8_t sw_away_ref;
	uint8_t sw_target_ref;
	/* 0x58 runs the H-bridge for node ticks, independent of position
	 * contacts. The host owns those contacts; the game may Stop early. */
	uint8_t timed_drive;
	uint8_t timed_supported;
	uint8_t timed_phase;
	uint8_t timed_clock_valid;
	uint8_t timed_accel;
	uint8_t timed_brake;
	uint8_t timed_enable_lp;
	uint16_t timed_ticks;
	uint16_t timed_stop_delay;
	uint16_t timed_disable_delay;
	uint32_t timed_rate;
	uint32_t timed_fraction;
	uint64_t timed_clock_ms;
	nodebus_pinnode_lamp_t timed_outputs[2];
	/* Spinner model (a pacing row with optos): the motor turns at
	 * full_range_ms per 100 units in move_drive's direction from
	 * move_started_position; spin_units counts the units already evaluated
	 * for arrival. result holds the firmware's status bits; sw_last is the
	 * last opto a Go reached; sw_target_ref the Go target (0 = open-ended
	 * spin). watchdog_ref is Configure byte 6: each closing of that opto
	 * reloads the move countdown (watchdog_ms, 0 = none) from
	 * watchdog_reload_ms. opto_published / opto_published_valid are the
	 * opto levels last handed to set_switch. */
	uint8_t spinner;
	uint8_t watchdog_ref;
	uint8_t opto_published;
	uint8_t opto_published_valid;
	uint32_t spin_units;
	uint32_t watchdog_reload_ms;
	uint64_t watchdog_ms;
} spike2_uart_motor_slot_t;

typedef struct {
	uint64_t sequence;
	uint64_t write_sequence;
	uint64_t input_scan_sequence;
	uint64_t write_syscall_sequence;
	uint64_t request_hash;
	uint64_t first_read_sequence;
	uint64_t last_read_sequence;
	uint64_t first_read_syscall_sequence;
	uint64_t last_read_syscall_sequence;
	uint64_t last_discard_syscall_sequence;
	uint32_t write_tid;
	uint32_t write_syscall_number;
	uint32_t write_pc;
	uint32_t request_length;
	uint32_t response_length;
	uint32_t captured_length;
	uint32_t pending_before;
	uint32_t pending_after;
	uint32_t bytes_consumed;
	uint32_t bytes_discarded;
	uint32_t read_calls;
	uint32_t coalesced_read_calls;
	uint32_t first_read_tid;
	uint32_t first_read_pc;
	uint32_t first_read_destination_address;
	uint32_t first_read_requested;
	uint32_t first_read_returned;
	uint32_t last_read_tid;
	uint32_t last_read_pc;
	uint32_t last_read_destination_address;
	uint32_t last_read_requested;
	uint32_t last_read_returned;
	uint32_t discard_calls;
	uint32_t last_discard_tid;
	uint32_t last_discard_pc;
	int32_t queue_result;
	uint8_t node;
	uint8_t command;
	uint8_t reserved[2];
	uint8_t response[SPIKE2_UART_INPUT_RESPONSE_CAPTURE];
} spike2_uart_input_response_entry_t;

typedef struct spike2_uart_input_response_diagnostics {
	uint32_t entry_count;
	uint64_t total_responses;
	uint64_t overwritten_responses;
	uint64_t dropped_responses;
	uint64_t total_uart_reads;
	uint64_t total_uart_discards;
	uint64_t untracked_consumed_bytes;
	uint32_t pending_uart_bytes;
	uint32_t pending_input_bytes;
	spike2_uart_input_response_entry_t
		entries[SPIKE2_UART_INPUT_RESPONSE_CAPACITY];
} spike2_uart_input_response_diagnostics_t;

/* One contiguous response-tag run copied by a selected UART read. A sequence
 * of zero is ordinary untagged traffic; UINT64_MAX is deliberately ignored
 * traffic while a reply filter is active. Other sequences identify entries in
 * the selected-reply ledger. source_identity packs the addressed request's
 * node in bits 8..15 and command in bits 0..7 when available. */
typedef struct {
	uint64_t response_sequence;
	uint32_t byte_count;
	uint32_t source_identity;
} spike2_uart_read_tag_run_t;

/* A bounded, opt-in witness of one guest UART read. This is separate from the
 * reply ledger: it proves exactly which tagged FIFO bytes a particular guest
 * read syscall received, including mixed reads. */
typedef struct {
	uint64_t sequence;
	uint64_t uart_read_sequence;
	uint64_t syscall_sequence;
	uint32_t tid;
	uint32_t syscall_number;
	uint32_t pc;
	uint32_t link_register;
	uint32_t destination_address;
	uint32_t requested_length;
	uint32_t returned_length;
	uint32_t captured_length;
	uint32_t tag_run_count;
	uint32_t tag_run_overflow;
	uint8_t bytes[SPIKE2_UART_READ_PROVENANCE_CAPTURE];
	spike2_uart_read_tag_run_t
		tag_runs[SPIKE2_UART_READ_TAG_RUN_CAPACITY];
} spike2_uart_read_provenance_entry_t;

typedef struct spike2_uart_read_provenance_diagnostics {
	uint32_t entry_count;
	uint32_t requested_length_min;
	uint32_t requested_length_max;
	uint32_t destination_enabled;
	uint32_t destination_address;
	uint64_t total_records;
	uint64_t overwritten_records;
	uint64_t total_uart_reads;
	uint64_t window_generation;
	uint64_t cleared_window_records;
	spike2_uart_read_provenance_entry_t
		entries[SPIKE2_UART_READ_PROVENANCE_CAPACITY];
} spike2_uart_read_provenance_diagnostics_t;

typedef uint32_t (*spike2_uart_send_counter_fn)(void *user, uint8_t node);
/* Reads the loaded per-node firmware version through profile-verified guest
 * records. Returns nonzero only when all fixed-layout reads succeed; callers
 * retain the profile fallback on failure. */
typedef int (*spike2_uart_firmware_version_fn)(
	void *user, uint8_t node, uint8_t *v1, uint8_t *v2, uint8_t *v3,
	uint8_t *v0);
typedef uint64_t (*spike2_uart_fill_inputs_fn)(
	void *user, uint8_t node, uint8_t bytes[16]);
typedef uint16_t (*spike2_uart_sample_sensor_fn)(void *user, uint8_t node, uint8_t base);
typedef uint64_t (*spike2_uart_monotonic_ns_fn)(void *user);
typedef int (*spike2_uart_qr_pending_fn)(
	void *user, uint16_t *length, uint8_t *status);
typedef size_t (*spike2_uart_qr_chunk_fn)(
	void *user, uint16_t offset, uint8_t requested,
	uint8_t *destination, size_t capacity);
typedef void (*spike2_uart_stepper_home_fn)(
	void *user, uint8_t node, uint8_t stepper_index);
typedef void (*spike2_uart_stepper_stop_fn)(
	void *user, uint8_t node, uint8_t stepper_index);
typedef void (*spike2_uart_stepper_move_fn)(
	void *user, uint8_t node, uint8_t stepper_index, int16_t step_delta);
/* Host-poll service for stepper models (spike2_uart_motor_tick): lets a
 * ramped stepper publish its running position on the host's clock even while
 * the guest is not polling the node. */
typedef void (*spike2_uart_stepper_service_fn)(void *user, uint64_t now_ms);
/* Raw 0x31 speed/accel/decel: u16 on pinnode, u32 on TMC5041.
 * Values stay in board units; the input profile selects any motion model. */
typedef void (*spike2_uart_stepper_move_ramp_fn)(
	void *user, uint8_t node, uint8_t stepper_index, int16_t step_delta,
	uint32_t speed, uint32_t accel, uint32_t decel);
typedef int (*spike2_uart_stepper_status_fn)(
	void *user, uint8_t node, uint8_t stepper_index, uint8_t body[5]);
/* Read-only fallback, also used for externally owned status queries. */
typedef int (*spike2_uart_stepper_home_active_fn)(
	void *user, uint8_t node, uint8_t stepper_index);
/* Motor-position sink for the node-bus motor block (0x51-0x58): a node-bus
 * motor is a closed loop the node board runs by itself, so the modelled
 * position is the only thing a host can follow. node is the logical
 * (profile-mapped) node. This callback retains the historical motor-event shape. */
typedef void (*spike2_uart_motor_event_fn)(
	void *user, uint8_t node, uint8_t motor, int16_t position);
/* Side-effect-free read of one node-local switch as the guest last scanned
 * it: 1 closed, 0 open, negative unknown. Used by switch-targeted motors. */
typedef int (*spike2_uart_switch_closed_fn)(
	void *user, uint8_t node, uint8_t bit);
/* Sets a node-local switch the runtime owns (a spinner motor's position
 * optos). Called only from spike2_uart_motor_tick(). Returns 0 when applied,
 * positive to retry on a later tick, negative when it can never apply. */
typedef int (*spike2_uart_set_switch_fn)(
	void *user, uint8_t node, uint8_t bit, int closed);
typedef int (*spike2_uart_node_request_preflight_fn)(
	void *user, uint8_t node, uint8_t command);
typedef int (*spike2_uart_node_request_route_fn)(
	void *user,
	const uint8_t *request,
	size_t request_length,
	uint8_t node,
	uint32_t role,
	uint8_t command,
	uint8_t response_size,
	spike2_uart_node_route_t *route);
typedef void (*spike2_uart_node_request_blocked_fn)(
	void *user, uint64_t blocked_nanoseconds);
typedef void (*spike2_uart_node_request_reset_fn)(void *user);

typedef struct {
	const machine_profile_t *profile;
	nodebus_output_sink_t *output_sink;
	void *callback_user;
	spike2_uart_send_counter_fn read_send_counter;
	spike2_uart_firmware_version_fn read_firmware_version;
	spike2_uart_fill_inputs_fn fill_inputs;
	/* Observe the next serialized image without consuming queued switch edges.
	 * Returns and clears a separate physical-edge notification bitmap.
	 * Polling must never call fill_inputs: that commits one scan to the guest. */
	spike2_uart_fill_inputs_fn peek_inputs;
	spike2_uart_sample_sensor_fn sample_sensor;
	/* Suppressed replies may only use these observational callbacks. They must
	 * not consume scans/notifications or service mechanisms. Missing observers
	 * retain cached inputs/invalid sensor defaults, never call consuming hooks. */
	void (*observe_inputs)(void *user, uint8_t node, uint8_t bytes[16]);
	spike2_uart_sample_sensor_fn observe_sensor;
	spike2_uart_monotonic_ns_fn monotonic_ns;
	spike2_uart_qr_pending_fn qr_pending;
	spike2_uart_qr_chunk_fn qr_chunk;
	spike2_uart_qr_pending_fn observe_qr_pending;
	spike2_uart_qr_chunk_fn observe_qr_chunk;
	/* Hide the profile-declared QR reader from enumeration and route direct
	 * requests through the existing absent-node behavior. */
	uint8_t qr_reader_disconnected;
	/* Effective optional-node selection supplied by the runtime. A direct
	 * UART caller without a mask uses each profile slot's default. */
	uint64_t optional_feature_mask;
	uint8_t optional_feature_mask_valid;
	spike2_uart_stepper_home_fn stepper_home;
	spike2_uart_stepper_stop_fn stepper_stop;
	spike2_uart_stepper_move_fn stepper_move;
	/* Optional: preferred over stepper_move when the 0x31 frame carries its
	 * speed/accel/decel words. */
	spike2_uart_stepper_move_ramp_fn stepper_move_ramp;
	spike2_uart_stepper_service_fn stepper_service;
	spike2_uart_stepper_home_active_fn stepper_home_active;
	spike2_uart_stepper_status_fn stepper_status;
	spike2_uart_stepper_status_fn observe_stepper_status;
	spike2_uart_motor_event_fn motor_event;
	spike2_uart_switch_closed_fn switch_closed;
	spike2_uart_set_switch_fn set_switch;
	void *node_request_user;
	spike2_uart_node_request_preflight_fn node_request_preflight;
	spike2_uart_node_request_route_fn node_request_route;
	spike2_uart_node_request_blocked_fn node_request_blocked;
	spike2_uart_node_request_reset_fn node_request_reset;
	/* Development-only, opt-in provenance capture for one non-input node
	 * response. This tags FIFO metadata only; the guest wire reply is
	 * byte-for-byte identical to normal emulation. */
	uint8_t reply_trace_enabled;
	uint8_t reply_trace_node;
	uint8_t reply_trace_command;
	/* Optional, bounded read provenance for guest read requests whose requested
	 * byte count falls in this inclusive range. */
	uint8_t read_trace_enabled;
	uint8_t read_trace_destination_enabled;
	uint32_t read_trace_requested_length_min;
	uint32_t read_trace_requested_length_max;
	uint32_t read_trace_destination_address;
	/* Called under the UART lock. The sink resolves a selected stored frame
	 * independently of transport and animation; callbacks must not reenter UART. */
	void (*lcd_frame)(void *user, uint8_t node, uint8_t panel,
		uint32_t frame, uint8_t brightness, uint64_t now_ns);
	/* Read-only metadata lookup; suppressed LCD replies also call it. */
	void (*lcd_media_info)(void *user, uint8_t node, spike2_lcd_media_info_t *info);
	/* Node-bus contract of the reference runtime: a guest write is never
	 * refused on host lighting state. When the output sink declines the
	 * whole-write reservation, dispatch the bytes anyway; sink entry points
	 * self-scope and refuse individually with no mechanism effect. 0 keeps
	 * the reservation gate (write returns 0, the kernel retries). */
	int admit_without_sink_reservation;
} spike2_uart_config_t;

typedef struct {
	uint8_t used, node, base, threshold_latched;
	uint8_t threshold_reported, threshold_changed;
	uint16_t word, previous, reference, threshold;
	int32_t motion;
	int16_t velocity;
	uint64_t window;
} spike2_uart_sensor_t;

/* LPC812 digital sampler state. All times are 2 kHz controller ticks. */
typedef struct {
	uint32_t elapsed, next_sample;
	uint16_t delay, request_age;
	uint8_t enabled, slot, raw, starting, clock_valid;
	uint8_t automatic, limit, remaining, captured, detect_skip, grab_skip;
} spike2_uart_magnet_t;

/* Per-runtime raw /dev/ttymxc1 state. The guest's write syscall supplies one
 * complete raw request, matching the Spike 2 game API. Responses are queued as
 * unframed bytes and drained by the guest's subsequent read syscall. Access is
 * intentionally allocation-free; the emulator scheduler serializes device
 * calls for a runtime. */
typedef struct spike2_uart {
	spike2_uart_config_t config;
	/* Board catalog of the profile's platform, resolved at init. */
	const struct nodebus_provider *boards;
	/* Wire-addressed board state; included in runtime reset/checkpoints. */
	struct {
		uint32_t message_count, faults;
		uint16_t qr_length; /* Last announced scan, for completion notification. */
		uint8_t traffic_flags;
		uint8_t service_mask[8];
		uint8_t sampled_inputs[16];
		spike2_uart_magnet_t magnet;
		/* Electrical configuration retained even though host input callbacks
		 * deliver logical contacts after debounce. Included in checkpoints. */
		nodebus_pin_input_t input_filter;
	} nodes[SPIKE2_UART_BLOCKED_SLOT_COUNT];
	uint32_t bridge_status;
	uint8_t bridge_control_flags; /* 07/08 readback bits in bridge command 0a. */
	nodebus_bridge_lamp_t bridge_lamp;
	uint8_t responses[SPIKE2_UART_RESPONSE_CAPACITY];
	uint64_t response_sequences[SPIKE2_UART_RESPONSE_CAPACITY];
	uint32_t response_source_identities[SPIKE2_UART_RESPONSE_CAPACITY];
	size_t response_head;
	size_t response_length;
	uint64_t dropped_responses;
	uint64_t output_errors;
	uint64_t uart_write_sequence;
	/* Writes dispatched while the output sink refused the whole-write
	 * reservation (admit_without_sink_reservation). */
	uint64_t sink_reservation_refusals;
	uint64_t driver_command_sequence;
	uint32_t driver_command_write_index;
	uint32_t driver_command_count;
	spike2_uart_driver_command_entry_t
		driver_commands[SPIKE2_UART_DRIVER_COMMAND_CAPACITY];
	uint64_t motor_command_total;
	uint64_t motor_malformed_commands;
	spike2_uart_motor_command_entry_t
		motor_commands[SPIKE2_UART_MOTOR_COMMAND_COUNT];
	spike2_uart_motor_slot_t motor_slots[SPIKE2_UART_MOTOR_SLOT_COUNT];
	/* Real elapsed time, advanced only by spike2_uart_motor_tick(). Motor
	 * position interpolation reads this instead of counting Status polls. */
	uint64_t now_ms;
	spike2_lcd_t lcd[SPIKE2_UART_BLOCKED_SLOT_COUNT];
	uint8_t lcd_used[SPIKE2_UART_BLOCKED_SLOT_COUNT];
	/* Lazily enabled by 0x61, as in the LPC1313 sensor handler. Stored here
	 * so reset/checkpoint lifetime is the same as the owning node transport. */
	spike2_uart_sensor_t sensors[32];
	uint64_t input_response_sequence;
	uint32_t input_response_write_index;
	uint32_t input_response_count;
	spike2_uart_input_response_entry_t
		input_responses[SPIKE2_UART_INPUT_RESPONSE_CAPACITY];
	uint64_t uart_read_sequence;
	uint64_t uart_discard_sequence;
	uint64_t untracked_consumed_bytes;
	uint64_t read_provenance_sequence;
	uint64_t read_provenance_window_generation;
	uint64_t read_provenance_cleared_window_records;
	uint32_t read_provenance_write_index;
	uint32_t read_provenance_count;
	spike2_uart_read_provenance_entry_t
		read_provenance[SPIKE2_UART_READ_PROVENANCE_CAPACITY];
	/* Request metadata copied while a synchronous write is decoded. Node
	 * replies are generated by that write and device access is serialized. */
	uint64_t active_write_sequence;
	uint64_t active_request_hash;
	uint32_t active_request_length;
	uint8_t active_inner_length;
	spike2_uart_write_context_t active_write_context;
	int active_write_context_valid;
	/* -1 = dynamic KIKI_LOG_NODEBUS lookup (standalone tests), 0/1 = cached. */
	int8_t log_nodebus_cached;
	/* Bitmask of subsystems with periodic host-tick work (motors, sensors,
	 * LCD inserts, steppers). Zero lets host output polling skip uart_lock. */
	atomic_uint_least32_t periodic_tick_mask;
	/* Latest host wall clock observed by periodic polling so motor commands
	 * arriving before the first locked tick never anchor at timestamp zero. */
	atomic_uint_least64_t host_now_ms;
} spike2_uart_t;

#define SPIKE2_UART_TICK_MOTOR  (UINT32_C(1) << 0)
#define SPIKE2_UART_TICK_SENSOR (UINT32_C(1) << 1)
#define SPIKE2_UART_TICK_LCD    (UINT32_C(1) << 2)
#define SPIKE2_UART_TICK_STEPPER (UINT32_C(1) << 3)

static inline void spike2_uart_note_host_time_ms(
	spike2_uart_t *uart, uint64_t now_ms)
{
	if (uart)
		atomic_store_explicit(
			&uart->host_now_ms, now_ms, memory_order_release);
}

static inline int spike2_uart_has_periodic_tick(const spike2_uart_t *uart)
{
	return uart && atomic_load_explicit(
		&((spike2_uart_t *)uart)->periodic_tick_mask,
		memory_order_acquire) != 0;
}

void spike2_uart_init(
	spike2_uart_t *uart, const spike2_uart_config_t *config);
void spike2_uart_reset(spike2_uart_t *uart);
void spike2_uart_lcd_tick(spike2_uart_t *uart, uint64_t now_ns);
/* Serialized with guest UART commands; no ring publication or manual-ID alias. */
void spike2_uart_lighting_tick(spike2_uart_t *uart, uint64_t now_ns);
void spike2_uart_lcd_rebase(spike2_uart_t *uart, uint64_t captured_ns,
	uint64_t now_ns);

/* Returns request_length when the complete write was accepted, or zero for an
 * invalid call, pending bounded lighting service, or an externally-owned
 * request whose lossless host ring is full. No bytes or UART sequence are
 * consumed on zero; the caller retains the complete write for retry.
 * Call spike2_uart_preflight_write() before mutating guest-visible write state
 * so an embedding can wait and retry without incrementing UART sequence. */
size_t spike2_uart_write(
	spike2_uart_t *uart, const uint8_t *request, size_t request_length);

/* The context is copied with a driver command and may be NULL for callers
 * outside an emulated syscall. The write remains allocation-free. */
size_t spike2_uart_write_with_context(
	spike2_uart_t *uart, const uint8_t *request, size_t request_length,
	const spike2_uart_write_context_t *context);

/* Returns SPIKE2_UART_NODE_REQUEST_WOULD_BLOCK only for a valid addressed
 * request selected by a full externally-owned capture ring. The check performs
 * no UART mutation and is safe to retry while the device lock is held. */
int spike2_uart_preflight_write(
	const spike2_uart_t *uart,
	const uint8_t *request,
	size_t request_length);

/* Records one completed host-space wait in node-I/O diagnostics. */
void spike2_uart_note_node_request_blocked(
	spike2_uart_t *uart, uint64_t blocked_nanoseconds);

/* Copies the retained driver-command ring oldest to newest. The caller must
 * serialize this operation with writes and reset. */
int spike2_uart_driver_command_diagnostics(
	const spike2_uart_t *uart,
	spike2_uart_driver_command_diagnostics_t *diagnostics);

/* Copies the per-opcode motor-block observations. Every counter stays zero on a
 * machine that never sends the block, which is the expected result until a
 * capture proves otherwise. The caller must serialize this operation with
 * writes and reset. */
int spike2_uart_motor_diagnostics(
	const spike2_uart_t *uart,
	spike2_uart_motor_diagnostics_t *diagnostics);

/* Advances real elapsed time and interpolates every in-progress motor slot's
 * position from it, firing motor_event for any that changed -- independent of
 * whether the game has polled Status again. Call this from a host-driven tick
 * (e.g. once per kiki_runtime_poll_outputs()), not only in response to guest
 * UART traffic: a real motor keeps running once commanded, and some titles
 * poll Status only once per Home/Away, relying on that real-world behavior
 * rather than repeated polling. now_ms must be non-decreasing across calls. */
void spike2_uart_motor_tick(spike2_uart_t *uart, uint64_t now_ms);
/* Stops switch-targeted motors absent from the restored state, re-publishes
 * every restored switch-targeted motor's drive direction and re-arms an
 * in-flight move's budget from the next tick. Call after restoring a
 * spike2_uart_t wholesale (a checkpoint restore): the output is an
 * edge-published direction, so the host still holds whatever it last received,
 * which need not match the restored slot, and the restored deadline belongs
 * to the capture's clock. previous_slots is the pre-restore slot array
 * (SPIKE2_UART_MOTOR_SLOT_COUNT entries). Caller excludes all UART access. */
void spike2_uart_motor_resync(
	spike2_uart_t *uart, const spike2_uart_motor_slot_t *previous_slots);
/* Sample enabled serial sensors between guest polls, using the host clock. */
void spike2_uart_sensor_tick(spike2_uart_t *uart);

/* Copies the bounded input-response ring oldest to newest. The generated
 * active-low bytes retain their source scan and are updated as tagged FIFO
 * bytes are read, coalesced, split, or discarded. The caller must serialize
 * this operation with device access and reset. */
int spike2_uart_input_response_diagnostics(
	const spike2_uart_t *uart,
	spike2_uart_input_response_diagnostics_t *diagnostics);

/* Copies the bounded selected-read ring oldest to newest. The caller must
 * serialize this operation with reads and reset. */
int spike2_uart_read_provenance_diagnostics(
	const spike2_uart_t *uart,
	spike2_uart_read_provenance_diagnostics_t *diagnostics);
/* Starts a fresh selected-read diagnostic window without changing the UART
 * FIFO, pending replies, trace selection, or guest-visible transport state.
 * The caller must serialize this operation with reads and reset. */
void spike2_uart_clear_read_provenance(spike2_uart_t *uart);

size_t spike2_uart_read(
	spike2_uart_t *uart, uint8_t *destination, size_t capacity);
size_t spike2_uart_read_with_context(
	spike2_uart_t *uart, uint8_t *destination, size_t capacity,
	const spike2_uart_read_context_t *context);
size_t spike2_uart_discard_with_context(
	spike2_uart_t *uart, const spike2_uart_read_context_t *context);
size_t spike2_uart_pending(const spike2_uart_t *uart);

#ifdef __cplusplus
}
#endif

#endif
