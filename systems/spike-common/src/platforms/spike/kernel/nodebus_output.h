#ifndef KIKI_EMU_NODEBUS_OUTPUT_H
#define KIKI_EMU_NODEBUS_OUTPUT_H

/* Internal output decoder shared by the node-bus transports.
 * Physical addresses resolve through the selected game/version profile;
 * host presentation and table-object mapping are outside this interface. */

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include "platforms/spike/kernel/nodebus_service_scope.h"

#include "api/kiki_coil_ring.h"
#include "api/kiki_output_ring.h"
#include "games/game_profile.h"
#include "platforms/spike/kernel/nodebus_coil_program.h"
#include "platforms/spike/kernel/nodebus_pin_lamp_clock.h"
#include "platforms/spike/kernel/nodebus_pin_clock.h"
#include "platforms/spike/kernel/nodebus_ws_lighting.h"
#include "platforms/spike/kernel/nodebus_ws_pin_clock.h"

#define NODEBUS_REFLEX_DRIVER_CAPACITY 64u
#define NODEBUS_REFLEX_NODE_CAPACITY 32u
#define NODEBUS_REFLEX_SWITCH_WORDS 2u
#define NODEBUS_DRIVER_SHADOW_SLOTS 32u
#define NODEBUS_DRIVER_SHADOW_INDEXES 64u
#define NODEBUS_STEPPER_SLOTS 32u
#define NODEBUS_STEPPER_CHANNELS 8u
#define NODEBUS_LED_SHADOW_SLOTS 32u
#define NODEBUS_LED_SHADOW_INDEXES 96u
#define NODEBUS_RESOLVED_LAMP_CAPACITY 1024u

typedef struct {
	uint16_t lp_idx;
	uint16_t manual_id;
	uint16_t next_in_slot;
	uint8_t slot;
	uint8_t is_gi;
} nodebus_resolved_lamp_t;

typedef struct {
	uint32_t manual_id;
	uint8_t slot;
	uint8_t index;
	atomic_uint_least64_t configuration;
	atomic_uint_least64_t applied_configuration;
	atomic_uint_least32_t state;
	atomic_uint_least64_t transition_due_ms;
	atomic_uint_least32_t reconcile;
	/* Qualified pin-node short CoilConfig clears. These fields and the
	 * generic rule state are serialized with timed_lock. The sequence floor
	 * invalidates only this driver's queued local events, never CPU drives. */
	uint8_t short_clear_supported;
	uint8_t clear_pending;
	uint8_t cpu_owned;
	uint64_t local_event_floor;
	/* Software-released rule (profile software_released_reflex_drivers):
	 * state, deadline and the fields below change only under timed_lock.
	 * software_hold_ms = the rule's hold length (0 = none); the hold ends at
	 * the kick deadline + it unless software_renewed_due_ms equals that kick
	 * deadline (a game drive renewed the kick after it ended). */
	uint8_t software_release;
	uint32_t software_hold_ms;
	uint64_t software_renewed_due_ms;
	/* UART publishes one complete rule atomically. Input setters and the
	 * coil consumer serialize the short deadline transition with timed_lock.
	 * Notification delivery belongs solely to the coil consumer. */
	uint8_t timed_mode;
	host_fast_lock_t timed_lock;
	atomic_uint_least64_t timed_configuration;
	atomic_uint_least32_t timed_cancel;
	uint32_t timed_seen_cancel;
	uint64_t timed_active_rule;
	uint64_t timed_kick_due;
	uint64_t timed_end_due;
	uint8_t timed_phase;
	uint8_t timed_reported_reference;
} nodebus_reflex_driver_t;

/* Called with device access quiesced during checkpoint restore. */
void nodebus_reflex_rebase_clock(nodebus_reflex_driver_t *driver,
	uint64_t captured_ms, uint64_t restored_ms);

typedef struct {
	nodebus_reflex_driver_t drivers[NODEBUS_REFLEX_DRIVER_CAPACITY];
	size_t driver_count;
	uint8_t has_short_clear;
	uint8_t has_timed_mode;
	uint8_t has_software_release;
	kiki_coil_ring_t events;
	atomic_uint_least32_t switch_closed
		[NODEBUS_REFLEX_NODE_CAPACITY][NODEBUS_REFLEX_SWITCH_WORDS];
} nodebus_reflex_t;

/* Servo-kind drivers carry position/park commands. The coil ring has no
 * position channel, so the runtime connects this optional observer to devbus. */
typedef void (*nodebus_servo_observer_t)(
	uint8_t slot,
	uint8_t index,
	uint8_t active,
	uint16_t position,
	uint16_t duration_ms,
	const char *source,
	void *user);

/* An optional board may publish aggregate RGB letter changes to devbus. */
typedef void (*nodebus_topper_letter_observer_t)(
	uint8_t slot,
	uint8_t index,
	const char *letter,
	uint8_t active,
	uint8_t level,
	const char *source,
	void *user);

/* fade/fade_time preserve the command's fade selection and raw time byte.
 * The receiving application owns its integer arithmetic and service cadence;
 * the compatibility level table's 16 ms/count interpolation is not firmware
 * timing. The intermediate states do not appear on the bus, so `level` remains
 * the target. Both fields are zero where the frame carries no fade. */
typedef void (*nodebus_lamp_observer_t)(
	uint8_t slot,
	uint16_t index,
	uint8_t active,
	uint8_t level,
	uint8_t fade,
	uint8_t fade_time,
	const char *source,
	void *user);

/* Profile-declared driver acknowledgements and motor-kind drivers with
 * end-position sensors need feedback switches driven when the wire fires.
 * The decode path cannot reach
 * the input device, so each changed decoded non-servo driver wire state
 * publishes through an optional observer, even when the wire is absent from
 * the friendly driver inventory. NULL by default, like the servo observer. */
/* Return nonzero once the observer owns the complete event, including a retry
 * record. Zero refuses ownership; producers reserve before committing output. */
typedef int (*nodebus_driver_observer_t)(
	uint8_t slot,
	uint8_t index,
	const machine_driver_t *driver,
	uint8_t level,
	uint16_t duration_ms,
	const char *source,
	void *user);

/* Suppress repeated non-energizing writes, but deliver every energizing write.
 * This shadow does not expire pulse state; deduplicating an identical positive
 * level here would drop a later fire after the previous pulse ended. */
typedef struct {
	const char *source;
	uint16_t duration_ms;
	uint8_t valid;
	uint8_t level;
} nodebus_driver_shadow_t;

typedef struct nodebus_output_sink {
	const machine_profile_t *profile;
	/* Board catalog of the profile's platform, resolved once at init. */
	const struct nodebus_provider *boards;
	kiki_output_ring_t *output_ring;
	kiki_coil_ring_t *coil_ring;
	nodebus_servo_observer_t servo_observer;
	void *servo_observer_user;
	nodebus_topper_letter_observer_t topper_observer;
	void *topper_observer_user;
	nodebus_lamp_observer_t lamp_observer;
	void *lamp_observer_user;
	/* Offline packet queries capture decoded lamps without publishing output. */
	uint8_t lamp_observer_only;
	uint8_t board_motor_level;
	uint16_t board_motor_duration_ms;
	/* Offline contexts use recorded configuration and never create capture logs. */
	uint8_t offline_replay;
	uint8_t replay_processing_disabled;
	nodebus_driver_observer_t driver_observer;
	void *driver_observer_user;
	/* Guest-device-thread command hook for profile-owned motor feedback.
	 * Called before actuation, so elapsed motion precedes a replacement rule. */
	/* Returns 2 when configured cam feedback owns the short-fire output. */
	int (*motor_command_observer)(uint8_t slot, uint8_t command,
		const uint8_t *payload, size_t length, void *user);
	void *motor_command_user;
	void (*reflex_switch_observer)(uint8_t slot, uint8_t bit, int closed, void *user);
	void *reflex_switch_user;
	/* Cold input image from the owning platform, including its virtual table.
	 * Invoked only with device access quiesced, before driver scan history. */
	void (*initial_inputs)(void *user, uint8_t slot, uint8_t raw[8]);
	void *initial_inputs_user;
	uint64_t optional_feature_mask;
	uint8_t optional_feature_mask_valid;
	/* Pointer-free, fixed storage for one optional board projection.
	 * Preserve it with the other output state when copying a checkpoint. */
	uint8_t board_mapped;
	uint8_t board_slot;
	uint8_t board_state[256];
	nodebus_driver_shadow_t driver_shadow
		[NODEBUS_DRIVER_SHADOW_SLOTS][NODEBUS_DRIVER_SHADOW_INDEXES];
	/* Brightness history and a separate inhibit mask. Qualified plain pin nodes
	 * honor inhibition from startup without inventing a brightness target.
	 * Unqualified Spike 2 pin nodes gate after brightness control begins; their
	 * earlier mask-only writes retain legacy direct on/off semantics. */
	uint8_t led_pwm_valid[NODEBUS_LED_SHADOW_SLOTS][NODEBUS_LED_SHADOW_INDEXES];
	uint8_t led_pwm_level[NODEBUS_LED_SHADOW_SLOTS][NODEBUS_LED_SHADOW_INDEXES];
	uint8_t led_masked[NODEBUS_LED_SHADOW_SLOTS][NODEBUS_LED_SHADOW_INDEXES];
	/* Running position of each stepper mech, in wire units. See
	 * nodebus_output_emit_stepper_move. */
	int32_t stepper_position[NODEBUS_STEPPER_SLOTS][NODEBUS_STEPPER_CHANNELS];
	nodebus_reflex_t reflex;
	nodebus_coil_program_t coil_program;
	/* Host clock anchoring lamp fades in the output ring's level table. */
	uint64_t (*clock_fn)(void *);
	void *clock_user;
	/* Acquire before pin state; successful writes retain this through end_write.
	 * The mechanism scheduler services preceding inputs within this scope. */
	nodebus_service_scope_t service_scope;
	/* Qualified application/Spike 2 FE rates per logical node. Unqualified
	 * slots retain the 1000-Hz compatibility rate. */
	uint16_t node_tick_hz[NODEBUS_REFLEX_NODE_CAPACITY];
	/* Accepted LP state precedes asynchronous presentation. The lock protects
	 * only these banks/revision; observers never run while it is held. */
	nodebus_pin_lamp_clock_t pin_lamps[NODEBUS_LED_SHADOW_SLOTS];
	/* Exact plain LPC1313 applications have one LP/driver clock. pin_lamps is
	 * their derived LP projection only; other applications keep its old owner. */
	nodebus_pin_clock_t pin_nodes[NODEBUS_LED_SHADOW_SLOTS];
	/* Combined WS/pin nodes have a separate frame/input owner. Neither the
	 * plain LP bank nor the WS-only convenience clock services this state. */
	nodebus_ws_pin_clock_t ws_pin_nodes[NODEBUS_LED_SHADOW_SLOTS];
	kiki_coil_ring_t pin_events;
	uint8_t pin_published[NODEBUS_LED_SHADOW_SLOTS][9];
	/* Semantic changes include unmapped rows; host publication has its own shadow. */
	uint8_t pin_feedback_levels[NODEBUS_LED_SHADOW_SLOTS][9];
	struct { uint8_t slot, bit, value; } pin_notifications[1024];
	uint16_t pin_notification_head;
	atomic_uint_least16_t pin_notification_count;
	atomic_uint_least64_t pin_notification_drops;
	nodebus_ws_lighting_t ws_lamps[NODEBUS_LED_SHADOW_SLOTS];
	atomic_uint_least64_t pin_lamp_revision;
	nodebus_pin_clock_t pin_sample_cache[NODEBUS_LED_SHADOW_SLOTS];
	nodebus_pin_lamp_clock_t pin_projection_cache[NODEBUS_LED_SHADOW_SLOTS];
	uint64_t pin_sample_revision;
	uint32_t pin_sample_valid;
	nodebus_ws_pin_clock_t ws_pin_sample_cache[NODEBUS_LED_SHADOW_SLOTS];
	uint64_t ws_pin_sample_revision;
	uint32_t ws_pin_sample_valid;
	/* Derived observation cache, never authoritative or restored. Replay of
	 * long-running patterns resumes here while producer state stays read-pure. */
	nodebus_ws_lighting_t ws_sample_cache[NODEBUS_LED_SHADOW_SLOTS];
	uint64_t ws_revision[NODEBUS_LED_SHADOW_SLOTS];
	uint64_t ws_sample_revision[NODEBUS_LED_SHADOW_SLOTS];
	uint32_t ws_sample_valid;
	/* Immutable owned pin-output slot mask (set at init/reset) and
	 * pre-resolved profile lamp table grouped by slot in profile order. */
	uint32_t pin_output_owned_mask;
	uint16_t slot_lamp_head[NODEBUS_LED_SHADOW_SLOTS];
	uint16_t resolved_lamp_count;
	uint8_t resolved_lamp_overflow;
	size_t resolved_overflow_start;
	nodebus_resolved_lamp_t resolved_lamps[NODEBUS_RESOLVED_LAMP_CAPACITY];
	/* Serialized UART producer scope; never an observer clock override. */
	uint64_t accept_time_ms;
	uint8_t accept_time_valid;
	/* -1 = dynamic KIKI_LOG_NODEBUS lookup (standalone tests), 0/1 = cached. */
	int8_t log_nodebus_cached;
	/* Must remain last: checkpoint copying excludes this synchronization object. */
	host_fast_lock_t pin_lamp_lock;
} nodebus_output_sink_t;

/* Copy with device access quiesced; destination synchronization is preserved. */
void nodebus_output_sink_copy(nodebus_output_sink_t *destination, const nodebus_output_sink_t *source);
/* Read-only permission for a simple held-button reflex. 1=armed, 0=disarmed, 2=CPU drive,
 * -1=unsupported/busy/stale. No input injection, clock advance or queue drain. */
int nodebus_output_switch_rule(nodebus_output_sink_t *sink, uint8_t slot,
	uint8_t bit, uint8_t driver, uint64_t now_ms);
/* Caller quiesces producers and device readers. An incomplete capture retains
 * derived WS progress. Pin clocks may advance with their ordered delivery queues;
 * destination stays intact until all clocks reach the captured timestamp. */
int nodebus_output_capture_lamps(nodebus_output_sink_t *destination,
	nodebus_output_sink_t *source, uint64_t captured_ms);
void nodebus_output_rebase_lamps(nodebus_output_sink_t *sink, uint64_t captured_ms, uint64_t restored_ms);
/* Pure level projection shared by the runtime and normalized replay. */
/* Zero leaves output buffers untouched while a bounded projection catches up.
 * Resume with nondecreasing times. Earlier internal queries cannot evict a
 * newer cache and may require more work than this bounded call permits. */
int nodebus_output_read_levels(void *source, uint64_t now_ms,
	uint8_t *lamps, size_t lamp_capacity, uint8_t *gi, size_t gi_capacity,
	uint64_t *sequence, uint32_t *active_fades);
/* Caller-serialized lighting replay only. Preflight WS and pin banks atomically;
 * failure preserves owners and caches. Pin actuator/input effects are discarded
 * in this isolated replay, which has no non-light consumer. */
int nodebus_output_prepare_replay_lamps(nodebus_output_sink_t *sink, uint64_t now_ms);
/* Advance the old context and apply the next recorded presence atomically.
 * Refusal leaves authoritative clocks and configuration unchanged. */
int nodebus_output_prepare_replay_context(nodebus_output_sink_t *sink, uint64_t now_ms,
	uint8_t mask_valid, uint64_t mask);
/* Serialized producer: finish bounded clock work before accepting UART bytes.
 * Zero accepts nothing; retry after yielding. One owns the admission timestamp
 * until end_write, including every command in a coalesced transport write. */
int nodebus_output_begin_write(nodebus_output_sink_t *sink);
/* A completed normalized command produces at most one immediate driver
 * notification. Reserve the entire write before mutating the transport parser. */
int nodebus_output_begin_write_reserved(nodebus_output_sink_t *sink, size_t notifications);
void nodebus_output_end_write(nodebus_output_sink_t *sink);
/* Physical node-UART activity, independent of address/checksum acceptance.
 * Caller supplies receiving slots; absent/disabled/unqualified banks are inert.
 * Drives qualified plain-pin and WS-only lamp inactivity, not driver ownership.
 * Returns zero for a refused standalone receive; an enclosing accepted write
 * already reserves its service and capacity. */
int nodebus_output_receive_lighting(nodebus_output_sink_t *sink, uint32_t receiving_slots);
/* Accepted decrypted node command; call before queuing presentation.
 * Zero requests retry before command mutation. One consumes the request,
 * including a bounded malformed or unimplemented command. */
int nodebus_output_accept_lighting(nodebus_output_sink_t *sink, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length);
/* Same single accepted operation, optionally returning native handler effects
 * and reply bytes to the enclosing transport. Never re-execute for a reply. */
int nodebus_output_accept_command_result(nodebus_output_sink_t *sink, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length, nodebus_pin_driver_event_t *result);
/* Asynchronous presentation of a command already passed to accept_lighting. */
int nodebus_output_decode_accepted_request(nodebus_output_sink_t *sink,
	const uint8_t *request, size_t request_length);

void nodebus_output_sink_set_clock(
	nodebus_output_sink_t *sink,
	uint64_t (*clock_fn)(void *),
	void *clock_user);

void nodebus_output_sink_init(
	nodebus_output_sink_t *sink,
	const machine_profile_t *profile,
	kiki_output_ring_t *output_ring,
	kiki_coil_ring_t *coil_ring);
/* Checked live context change. Zero retains the old context: finish pending
 * service/drain affected outputs, or release active drivers, before retrying.
 * Accepted changes freeze absent combined owners without resetting firmware.
 * Packet-only observers apply metadata without live clock service. */
int nodebus_output_sink_set_optional_context(nodebus_output_sink_t *sink,
	uint8_t mask_valid, uint64_t mask);
int nodebus_output_sink_set_optional_features(
	nodebus_output_sink_t *sink,
	uint64_t optional_feature_mask);
void nodebus_output_sink_reset(nodebus_output_sink_t *sink);
/* Bind during cold initialization with writers quiesced; seed input levels and
 * scan history now and after subsequent sink resets. Does not run a scan. */
void nodebus_output_sink_set_input_source(nodebus_output_sink_t *sink,
	void (*read_initial)(void *user, uint8_t slot, uint8_t raw[8]), void *user);
void nodebus_output_set_node_tick_hz(nodebus_output_sink_t *sink,
	uint8_t node, uint16_t ticks_per_second);
void nodebus_output_set_servo_observer(
	nodebus_output_sink_t *sink,
	nodebus_servo_observer_t observer,
	void *user);
void nodebus_output_set_topper_letter_observer(
	nodebus_output_sink_t *sink,
	nodebus_topper_letter_observer_t observer,
	void *user);
void nodebus_output_set_lamp_observer(
	nodebus_output_sink_t *sink,
	nodebus_lamp_observer_t observer,
	void *user);
void nodebus_output_set_driver_observer(
	nodebus_output_sink_t *sink,
	nodebus_driver_observer_t observer,
	void *user);

/* Publishes one already-validated physical switch edge to the node-board
 * reflex model. The host's high-frequency setter calls this only when the
 * input layer reports a changed level. This setter and poll_reflex must run on
 * the same serialized host simulation thread. The path is fixed-size,
 * serializes qualified program state with the UART producer, and does not
 * write the guest-UART SPSC coil ring. */
int nodebus_output_set_switch(
	nodebus_output_sink_t *sink, uint8_t node, uint8_t bit_index, int closed,
	uint64_t now_ms);
/* Atomic raw input image admission for qualified pin owners. Zero preserves
 * the requested inputs and asks the producer to retry before publishing them.
 * The previous trajectory may advance and queue outputs while catching up.
 * Unqualified nodes return one; their existing post-publication observer owns
 * compatibility reflex semantics. */
int nodebus_output_admit_switches(nodebus_output_sink_t *sink, uint8_t node,
	uint64_t mask, uint64_t levels, uint64_t now_ms);
/* Selected native input read, after producer admission. Zero preserves raw.
 * A preview copies state; consumption advances the firmware reply bitmap.
 * pending returns the remaining service-enabled bits; age is the pre-acknowledgement
 * age/status word for 10/11 (not part of 12's wire body). No clock is advanced. */
int nodebus_output_read_pin_inputs(nodebus_output_sink_t *sink, uint8_t node,
	uint8_t command, uint8_t raw[8], int consume, uint64_t *pending, uint16_t *age);
/* The request latch is separate from retained input changes for both owners.
 * Inspection never acknowledges the request or advances a clock. */
int nodebus_output_pin_service_requested(nodebus_output_sink_t *sink, uint8_t node, uint8_t *requested);
/* Post-publication notification for producers that used admit_switches.
 * Qualified owners already committed the input and must not replay a possibly
 * delayed notification over a newer input. Compatibility owners still need it. */
void nodebus_output_observe_admitted_switch(nodebus_output_sink_t *sink,
	uint8_t node, uint8_t bit_index, int closed, uint64_t now_ms);
size_t nodebus_output_poll_reflex(
	nodebus_output_sink_t *sink,
	kiki_coil_event_t *events,
	size_t capacity,
	uint64_t now_ms);
size_t nodebus_output_pending_reflex(const nodebus_output_sink_t *sink);
/* Called by the sole coil consumer for both decoded and expiry events. */
int nodebus_output_note_coil_delivery(nodebus_output_sink_t *sink,
	const kiki_coil_event_t *event);

uint64_t nodebus_output_dropped_reflex(const nodebus_output_sink_t *sink);

int nodebus_output_emit_lamp(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint16_t index,
	uint8_t active,
	uint8_t level);

int nodebus_output_emit_driver(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	uint8_t level,
	uint16_t duration_ms);

/* Locally generated motor expiry/extension, distinct from a CPU command. */
int nodebus_output_emit_motor_feedback(nodebus_output_sink_t *sink,
	uint8_t slot, uint8_t index, uint8_t level, uint16_t duration_ms);

/* Stepper mechs. The node-bus stepper block (0x31 move / 0x34 home) is decoded
 * by the UART layer, which synthesizes the mech's limit switches back to the
 * guest; these publish the same movement to the host as KIKI_OUTPUT_MOTOR so a
 * consumer can animate the mech from its position.
 * Identity is the profile driver row at the mech's slot and channel, which must
 * be motor/servo kind. Unprofiled mechs publish no event. */
/* Publish a position model's absolute target without narrowing it to a wire
 * delta: interrupting a move can put consecutive targets >32767 steps apart. */
int nodebus_output_emit_stepper_target(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	int32_t target);

int nodebus_output_emit_stepper_move(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	int16_t step_delta);

int nodebus_output_emit_stepper_home(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index);

/* Decode one normalized node request:
 *   [0x80|node][len][cmd][payload...][checksum][response-size]
 * Implements lamp 0x4C/0x72/0x80-0xBF/0xC0 plus coil 0x40/0x41/0x45/0x46/0x4D
 * grammars. The long 0x41
 * CoilConfig form updates the local reflex model without direct actuation.
 * Spike 2 supplies its UART request; another transport removes its cipher
 * envelope and supplies the same inner-frame layout. Transport validation stays in those
 * callers. */
int nodebus_output_decode_request(
	nodebus_output_sink_t *sink,
	const uint8_t *request,
	size_t request_length);

#endif
