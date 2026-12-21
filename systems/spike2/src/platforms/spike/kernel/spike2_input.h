#ifndef KIKI_EMU_SPIKE2_INPUT_H
#define KIKI_EMU_SPIKE2_INPUT_H

#include <stdatomic.h>
#include <stdint.h>
#include "host/host_spin.h"
#include "platforms/spike/kernel/nodebus_service_scope.h"

#include "games/game_profile.h"
#include "platforms/spike/kernel/spike_switch.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SPIKE2_INPUT_CHANNEL_COUNT 32u
#define SPIKE2_INPUT_WORDS_PER_CHANNEL 4u
#define SPIKE2_INPUT_BYTES_PER_CHANNEL 16u
#define SPIKE2_INPUT_MANUAL_ID_CABINET UINT32_C(0x80000000)
#define SPIKE2_INPUT_NUMERIC_ID_COUNT 128u
#define SPIKE2_INPUT_CABINET_ID_COUNT 32u
#define SPIKE2_INPUT_UNMAPPED UINT16_MAX
#define SPIKE2_INPUT_PENDING_MAX 255u
#define SPIKE2_INPUT_STEPPER_CHANNEL_COUNT 8u
#define SPIKE2_INPUT_BATCH_MAX 128u

typedef struct {
	uint32_t encoded_manual_id;
	uint32_t channel;
	uint32_t bit_index;
	uint32_t desired_closed;
	uint32_t visible_closed;
	uint32_t pending_transitions;
	uint64_t setter_calls;
	uint64_t changed_setter_calls;
	uint64_t serialized_scans;
	uint64_t serialized_closed_scans;
	uint64_t serialized_transitions;
	uint64_t serialized_closed_runs;
	uint64_t last_transition_scan;
	uint64_t last_closed_scan;
} spike2_input_diagnostics_t;

typedef struct {
	uint8_t channel;
	uint8_t bit_index;
	uint8_t changed;
} spike2_input_set_result_t;

typedef struct {
	uint32_t encoded_manual_id;
	int closed;
} spike2_input_switch_state_t;

#define SPIKE2_INPUT_MOTOR_POSITION_CAPACITY 8u
typedef struct {
	uint8_t energized;
	uint8_t between;
	uint8_t position;
	int8_t direction;
	uint64_t deadline_ms;
	/* Units of 1/32 ms retain the verified 1280 Hz node tick exactly. */
	uint64_t drive_end_32; /* 0 = open-ended. */
	uint64_t kick_end_32;
	uint64_t power_start_32;
	uint16_t stop_delay_ticks;
	uint8_t stop_reference;
	uint8_t node_timed;
	uint8_t stop_pending;
	uint8_t refresh_pending;
	uint8_t power_level;
	uint8_t hold_level;
	uint8_t configured_drive[6]; /* 0x41 kick/hold, replayed by short 0x40. */
} spike2_input_motor_position_state_t;

typedef struct {
	int32_t position, start, target;
	uint64_t started_ms, due_ms;
	uint8_t moving, homing, calibrated, home_completed;
	/* Trapezoid of the move in progress (ramped axes only): rates in steps/s
	 * and steps/s^2, phase lengths in seconds; ramp = 0 for a constant-speed
	 * or homing move. next_* hold the fields of the 0x31 being started. */
	uint8_t ramp, next_valid;
	uint32_t next_speed, next_accel, next_decel;
	uint16_t next_tick_hz; /* 0 uses the profile's captured-traffic clock. */
	double ramp_accel, ramp_decel, ramp_peak;
	double ramp_t_accel, ramp_t_cruise, ramp_t_decel;
} spike2_input_stepper_position_state_t;

/* Pre-publication admission: return zero to retain the old input image.
 * UINT64_MAX requests the owner's current acceptance time. Other timestamps
 * are scheduled mechanism edges. No observer may reenter this input object. */
typedef int (*spike2_input_admission_t)(uint8_t channel, uint64_t mask,
	uint64_t levels, uint64_t time_ms, void *user);

enum { SPIKE2_INPUT_RETRY = -2 };

typedef struct {
	const machine_profile_t *profile;
	spike2_input_admission_t admission;
	void *admission_user;
	/* Enter before scan_guard so pending mechanisms can publish their inputs. */
	nodebus_service_scope_t service_scope;
	/* A batch setter and one node-image producer share this guard so a guest
	 * scan cannot observe only a prefix of a physical multi-switch transfer.
	 * Ordinary single-switch setters retain their allocation-free path and the
	 * host contract already requires all setters to be serialized. */
	host_fast_lock_t scan_guard;
	/* Physical edge notifications are independent of queued guest scans.
	 * Only the node's 64 service-mask inputs participate. */
	atomic_uint_least64_t service_changes[SPIKE2_INPUT_CHANNEL_COUNT];
	atomic_uint_least32_t desired_closed
		[SPIKE2_INPUT_CHANNEL_COUNT][SPIKE2_INPUT_WORDS_PER_CHANNEL];
	atomic_uint_least32_t pending_transitions
		[SPIKE2_INPUT_CHANNEL_COUNT][128];
	atomic_uint_least64_t dropped_transitions;
	atomic_uint_least32_t visible_closed
		[SPIKE2_INPUT_CHANNEL_COUNT][SPIKE2_INPUT_WORDS_PER_CHANNEL];
	atomic_uint_least64_t setter_calls
		[SPIKE2_INPUT_CHANNEL_COUNT][128];
	atomic_uint_least64_t changed_setter_calls
		[SPIKE2_INPUT_CHANNEL_COUNT][128];
	atomic_uint_least64_t serialized_scans[SPIKE2_INPUT_CHANNEL_COUNT];
	atomic_uint_least64_t serialized_closed_scans
		[SPIKE2_INPUT_CHANNEL_COUNT][128];
	atomic_uint_least64_t serialized_transitions
		[SPIKE2_INPUT_CHANNEL_COUNT][128];
	atomic_uint_least64_t serialized_closed_runs
		[SPIKE2_INPUT_CHANNEL_COUNT][128];
	atomic_uint_least64_t last_transition_scan
		[SPIKE2_INPUT_CHANNEL_COUNT][128];
	atomic_uint_least64_t last_closed_scan
		[SPIKE2_INPUT_CHANNEL_COUNT][128];
	/* Immutable target-ownership cache built from the profile at init.
	 * 0 = absent, 1 = one host-inaccessible Virtual row, 2 = invalid or
	 * ambiguous. */
	uint8_t driver_feedback_target_state
		[MACHINE_SPIKE2_FEEDBACK_CHANNEL_COUNT]
		[MACHINE_SPIKE2_FEEDBACK_BITS_PER_CHANNEL];
	/* Profile-declared driver acknowledgements are mechanism-owned switch
	 * pulses. Deadlines use the host runtime's monotonic millisecond
	 * clock and are serviced before the next serialized input scan. The
	 * per-wire guard keeps deadline publication and switch state transitions
	 * in one ownership transaction. Kiki invokes note and
	 * service on its guest device thread, so the guard is normally uncontended;
	 * other host adapters may invoke them concurrently. */
	atomic_uint_least64_t driver_feedback_release_ms
		[MACHINE_SPIKE2_FEEDBACK_CHANNEL_COUNT]
		[MACHINE_SPIKE2_FEEDBACK_BITS_PER_CHANNEL];
	atomic_uint_least8_t driver_feedback_busy
		[MACHINE_SPIKE2_FEEDBACK_CHANNEL_COUNT]
		[MACHINE_SPIKE2_FEEDBACK_BITS_PER_CHANNEL];
	uint16_t numeric_wires[SPIKE2_INPUT_NUMERIC_ID_COUNT];
	uint16_t cabinet_wires[SPIKE2_INPUT_CABINET_ID_COUNT];
	int8_t stepper_first_move_sign
		[SPIKE2_INPUT_CHANNEL_COUNT][SPIKE2_INPUT_STEPPER_CHANNEL_COUNT];
	/* machine_stepper_status_t channels: the position in steps, the position
	 * a pending command ends at, and when the completion is reported. The
	 * clock is whatever spike2_input_stepper_tick was last given. */
	int32_t stepper_status_position
		[SPIKE2_INPUT_CHANNEL_COUNT][SPIKE2_INPUT_STEPPER_CHANNEL_COUNT];
	int32_t stepper_status_target
		[SPIKE2_INPUT_CHANNEL_COUNT][SPIKE2_INPUT_STEPPER_CHANNEL_COUNT];
	uint64_t stepper_status_due_ms
		[SPIKE2_INPUT_CHANNEL_COUNT][SPIKE2_INPUT_STEPPER_CHANNEL_COUNT];
	uint8_t stepper_status_pending
		[SPIKE2_INPUT_CHANNEL_COUNT][SPIKE2_INPUT_STEPPER_CHANNEL_COUNT];
	uint64_t stepper_status_now_ms;
	spike2_input_stepper_position_state_t stepper_positions
		[SPIKE2_INPUT_CHANNEL_COUNT][SPIKE2_INPUT_STEPPER_CHANNEL_COUNT];
	uint64_t shield_motor_rearm_ms;
	uint8_t shield_motor_closed;
	uint64_t shark_motor_rearm_ms;
	uint8_t shark_motor_raised;
	/* machine_motor_position_feedback_t rows: whether the driver is energized,
	 * whether the cam sits between two positions, the position index, the
	 * travel direction, and when the next switch edge is due. */
	spike2_input_motor_position_state_t
		motor_positions[SPIKE2_INPUT_MOTOR_POSITION_CAPACITY];
} spike2_input_t;

/* Private, serialized guest-device-thread interface. The caller services old
 * motion first. Only profile-declared cam motors consume these commands.
 * Returns 0 for no match, 1 for a matching command, 2 when a configured
 * short start owns output publication through refresh_pending. */
int spike2_input_note_motor_command(spike2_input_t *input, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length, uint64_t now_ms);

/* Called inside the per-wire feedback ownership transaction after the input
 * level changes. Implementations must be bounded and non-blocking, and must
 * not call back into spike2_input. */
typedef void (*spike2_input_wire_observer_t)(
	uint8_t channel, uint8_t bit, int closed, uint64_t now_ms, void *user);

void spike2_input_init(
	spike2_input_t *input, const machine_profile_t *profile);
void spike2_input_reset(spike2_input_t *input);


/* Manual numeric IDs are passed unchanged. Cabinet IDs C1..C31 are encoded as
 * SPIKE2_INPUT_MANUAL_ID_CABINET | number so callers never marshal strings on
 * the real-time input path. Returns zero on success and -1 for an unknown ID. */
int spike2_input_set_switch(
	spike2_input_t *input, uint32_t encoded_manual_id, int closed);
int spike2_input_set_switch_with_result(
	spike2_input_t *input, uint32_t encoded_manual_id, int closed,
	spike2_input_set_result_t *result);
/* Validate and publish one bounded same-node group of numeric switch levels
 * without allowing that node's guest scan between entries. Cross-node groups,
 * duplicate wires, and unknown IDs are rejected before any state changes.
 * `results` may be NULL. */
int spike2_input_set_switch_batch(
	spike2_input_t *input, const spike2_input_switch_state_t *states,
	size_t count, spike2_input_set_result_t *results);
/* Convenience path for tools and service controls whose canonical manual IDs
 * are strings such as C9 or profile-declared T1. Numeric IDs retain the allocation-free setter for a
 * host's high-frequency simulation loop. */
int spike2_input_set_switch_id(
	spike2_input_t *input, const char *manual_id, int closed);
int spike2_input_set_switch_id_with_result(
	spike2_input_t *input, const char *manual_id, int closed,
	spike2_input_set_result_t *result);
/* Controller notification only: requires a unique profile wire with no manual
 * ID. Physical contacts cannot be driven through this internal path. */
int spike2_input_set_controller_notification(
	spike2_input_t *input, uint8_t channel, uint8_t bit, int closed);
uint64_t spike2_input_dropped_transitions(const spike2_input_t *input);
int spike2_input_get_diagnostics(
	const spike2_input_t *input, uint32_t encoded_manual_id,
	spike2_input_diagnostics_t *diagnostics);
/* String-manual-ID convenience variant, mirroring spike2_input_set_switch_id.
 * Numeric/cabinet IDs use the encoded lookup; other exact profile manual IDs
 * use their declared wire and report encoded_manual_id == UINT32_MAX. */
int spike2_input_get_diagnostics_id(
	const spike2_input_t *input, const char *manual_id,
	spike2_input_diagnostics_t *diagnostics);
/* Side-effect-free read of one wire as the guest's last input scan saw it
 * (visible, not merely requested), so a caller never acts on a switch before
 * the game could have seen it. Returns 1 closed, 0 open, -1 out of range. Any
 * thread may call it: one relaxed word load, ordered with nothing else. */
int spike2_input_wire_visible_closed(
	const spike2_input_t *input, uint8_t channel, uint8_t bit);

/* Apply profile-declared switch feedback for Spike-2 SPI stepper commands.
 * Unknown node/channel pairs are intentional no-ops. */
void spike2_input_stepper_home(
	spike2_input_t *input, uint8_t node, uint8_t stepper_index);
void spike2_input_stepper_move(
	spike2_input_t *input, uint8_t node, uint8_t stepper_index,
	int16_t step_delta);
/* A 0x31 move with its raw speed/accel/decel words. A measured-position axis
 * with ramp_units_per_second runs that trapezoid; anything else behaves as
 * spike2_input_stepper_move. */
void spike2_input_stepper_move_ramp(
	spike2_input_t *input, uint8_t node, uint8_t stepper_index,
	int16_t step_delta, uint32_t speed, uint32_t accel, uint32_t decel);
/* Same qualified ramp model, with the clock actually advertised to the guest.
 * A zero rate preserves the profile fallback for direct/captured callers. */
void spike2_input_stepper_move_ramp_at_rate(
	spike2_input_t *input, uint8_t node, uint8_t stepper_index,
	int16_t step_delta, uint32_t speed, uint32_t accel, uint32_t decel,
	uint16_t tick_hz);
/* Ramped measured-position axes only: the running (unwrapped) position as of
 * the last tick. Returns 0 for every other channel. */
int spike2_input_stepper_running_position(
	const spike2_input_t *input, uint8_t node, uint8_t index, int32_t *position);
/* Returns nonzero when the profile-declared home/reset sensor is currently
 * requested closed. Unknown node/channel pairs report open. */
/* Advance the machine_stepper_status_t completion timers to now_ms: every
 * command whose settle time has elapsed closes its at-destination and stopped
 * wires and places its notch opto. Bounded; safe to call on any host or guest
 * cadence. Returns the number of completions reported. */
int spike2_input_stepper_tick(spike2_input_t *input, uint64_t now_ms);

/* Return 1 only for a profile-declared measured-position channel. */
int spike2_input_stepper_read_status(
	const spike2_input_t *input, uint8_t node, uint8_t index, uint8_t body[5]);
/* Preview the live status at now_ms, including home-only fallback, without
 * advancing any axis or publishing feedback. Caller serializes device access. */
int spike2_input_stepper_observe_status(const spike2_input_t *input,
	uint64_t now_ms, uint8_t node, uint8_t index, uint8_t body[5]);
/* Stop a measured-position axis at its last serviced position. */
int spike2_input_stepper_stop(spike2_input_t *input, uint8_t node, uint8_t index);
/* Preserve remaining motion across checkpoint restore, with access quiesced. */
void spike2_input_rebase_stepper_positions(spike2_input_t *input,
	uint64_t captured_at_ms, uint64_t restored_at_ms);
int spike2_input_stepper_target(
	const spike2_input_t *input, uint8_t node, uint8_t index, int32_t *target);

int spike2_input_stepper_home_active(
	const spike2_input_t *input, uint8_t node, uint8_t stepper_index);

/* Count invalid profile declarations up front so an embedding runtime can
 * report configuration failures before a mechanism first fires. */
size_t spike2_input_invalid_driver_feedback_count(
	const spike2_input_t *input);

/* Start or extend profile-declared virtual switch acknowledgements for an
 * energizing driver write. Unknown drivers and invalid, host-addressable, or
 * non-Virtual targets are fail-closed no-ops. Returns mappings affected or
 * RETRY before a refused mapping; retained multi-mapping callers use progress. */
int spike2_input_note_driver(
	spike2_input_t *input, uint8_t slot, uint8_t driver_index,
	uint64_t now_ms, spike2_input_wire_observer_t observer, void *user);

/* Resume one retained callback's acknowledgement mappings. RETRY leaves the
 * refused mapping/input/deadline untouched; cursor records accepted mappings. */
int spike2_input_note_driver_progress(spike2_input_t *input,
	uint8_t slot, uint8_t driver_index, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user, size_t *cursor);
int spike2_input_is_shield_motor(const machine_driver_t *driver);
int spike2_input_is_shark_motor(const machine_driver_t *driver);
int spike2_input_note_shark_motor(spike2_input_t *input, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user);

/* Move Godzilla's bidirectional shield motor to its opposite endpoint from
 * the profile-declared rest position; kick/hold writes for the same move are
 * debounced. Returns endpoint switches changed or RETRY with phase preserved. */
int spike2_input_note_shield_motor(
	spike2_input_t *input, const machine_driver_t *driver, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user);

/* Earliest retained acknowledgement release, or zero when none is pending. */
uint64_t spike2_input_next_driver_feedback_ms(const spike2_input_t *input);

/* Reanchor retained acknowledgement and shield rearm deadlines after restore.
 * Preserve input levels and inactive zero deadlines. Future durations saturate
 * on overflow; elapsed pulses become due at the restored instant (at least 1
 * because zero means inactive). Capture normally services elapsed pulses first. */
void spike2_input_rebase_driver_feedback(spike2_input_t *input,
	uint64_t captured_at_ms, uint64_t restored_at_ms);

/* Release acknowledgements in deadline order on the embedding runtime's clock.
 * Observers receive the scheduled time. Returns mappings released, or RETRY
 * with the refused deadline retained before any later release is applied. */
int spike2_input_service_driver_feedback(
	spike2_input_t *input, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user);

/* Count invalid machine_motor_position_feedback_t declarations up front. */
size_t spike2_input_invalid_motor_position_count(
	const spike2_input_t *input);

/* A profile-declared cam-switch motor's driver changed level: a non-zero
 * level starts (or keeps) the motor turning, zero stops it where it is.
 * Service elapsed motor motion with its wire observer before this call so a
 * release/refresh cannot discard unserviced edges. Unknown drivers are no-ops.
 * Returns the number of motor rows matched. */
int spike2_input_note_motor_level(
	spike2_input_t *input, uint8_t slot, uint8_t driver_index, uint8_t level,
	uint16_t duration_ms, uint64_t now_ms);

/* After restoring input state, preserve remaining motor times on the host's
 * monotonic clock. Call while device access is quiesced for the restore. */
void spike2_input_rebase_motor_positions(
	spike2_input_t *input, uint64_t captured_at_ms, uint64_t restored_at_ms);

/* Advance every energized cam-switch motor to now_ms: the current position
 * switch opens leave_ms after the drive began and the next one closes
 * travel_ms later, repeating while the drive lasts. Returns edges reported. */
int spike2_input_service_motor_positions(
	spike2_input_t *input, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user);
/* Settle only zero-delay departures for this native drive at its frame
 * frontier. The ms label may round upward; unrelated timers remain untouched. */
int spike2_input_settle_motor_start(spike2_input_t *input, uint8_t slot,
	uint8_t driver_index, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user);

/* Fills one node's active-low 128-bit switch response. A complete transition
 * Each queued transition for a wire is exposed on a separate guest scan. This
 * preserves repeated spinner pulses as well as normally-open and
 * normally-closed round trips between the game's slower node polls. */
/* Observe the next guest image without consuming pending switch transitions
 * or changing scan diagnostics. Return and clear a separate bitmap of physical
 * edges since the previous peek; queued scan edges remain untouched. */
uint64_t spike2_input_peek_node(spike2_input_t *input, uint8_t node,
	uint8_t bytes[SPIKE2_INPUT_BYTES_PER_CHANNEL]);

/* Pure preview: preserves physical-edge notifications as well as scan queues.
 * Device/mechanism service remains the caller's responsibility. */
void spike2_input_observe_node(spike2_input_t *input, uint8_t node,
	uint8_t bytes[SPIKE2_INPUT_BYTES_PER_CHANNEL]);

void spike2_input_fill_node(
	spike2_input_t *input,
	uint8_t node,
	uint8_t bytes[SPIKE2_INPUT_BYTES_PER_CHANNEL]);

/* Identical to spike2_input_fill_node, but returns the serialized scan number
 * for diagnostics that must correlate a generated wire image with its guest
 * transport. Invalid calls return zero and leave the destination unchanged. */
uint64_t spike2_input_fill_node_with_sequence(
	spike2_input_t *input,
	uint8_t node,
	uint8_t bytes[SPIKE2_INPUT_BYTES_PER_CHANNEL]);

/* Sample a serial sensor's coherent physical word, coalescing only these
 * twelve level inputs. Ordinary contact pulse queues are not consumed. */
uint16_t spike2_input_sample_sensor(spike2_input_t *input, uint8_t node, uint8_t base);
/* Read the same physical word without coalescing queues or visible levels. */
uint16_t spike2_input_observe_sensor(spike2_input_t *input, uint8_t node, uint8_t base);

#ifdef __cplusplus
}
#endif

#endif
