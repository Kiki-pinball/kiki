#ifndef KIKI_NODEBUS_PIN_STORE_H
#define KIKI_NODEBUS_PIN_STORE_H

#include "games/game_profile.h"
#include "platforms/spike/kernel/nodebus_pin_lighting.h"
#include "platforms/spike/kernel/nodebus_pin_driver.h"

#define NODEBUS_PIN_STORE_SLOTS 32u

typedef struct nodebus_pin_store nodebus_pin_store_t;

typedef struct {
	nodebus_pin_lighting_t lighting;
	nodebus_pin_driver_t driver;
} nodebus_pin_node_t;

typedef struct {
	uint16_t wire[NODEBUS_PIN_LIGHTING_WORDS];
	uint8_t word_count;
	nodebus_pin_driver_event_t driver;
} nodebus_pin_frame_t;

/* Pointer-free checkpoint data. The revision identifies serialized store
 * events; it is not a wire-command count or a wall-clock timestamp. Copies
 * can be evaluated independently without consuming the authoritative state. */
typedef struct {
	nodebus_pin_node_t nodes[NODEBUS_PIN_STORE_SLOTS];
	char application_sha256[NODEBUS_PIN_STORE_SLOTS][65];
	uint64_t revision;
	/* Ordered replay cursor; unlike revision, both rewind on restore. Zero
	 * sequence places the checkpoint before the first ordered event. */
	uint64_t event_time_ns, event_sequence;
	uint32_t qualified_slots;
} nodebus_pin_snapshot_t;

typedef enum {
	NODEBUS_PIN_EVENT_CLOCK = 1,
	NODEBUS_PIN_EVENT_RECEIVE,
	NODEBUS_PIN_EVENT_COMMAND,
	NODEBUS_PIN_EVENT_LP_SERVICE,
	NODEBUS_PIN_EVENT_FRAME,
	NODEBUS_PIN_EVENT_INPUTS,
	NODEBUS_PIN_EVENT_DRIVER_INITIALIZE,
	NODEBUS_PIN_EVENT_SHUTDOWN,
	NODEBUS_PIN_EVENT_LP_INITIALIZE,
} nodebus_pin_event_kind_t;

typedef struct {
	uint64_t time_ns, sequence;
	nodebus_pin_event_kind_t kind;
	uint8_t slot;
	union {
		uint32_t receiving_slots;
		struct { const uint8_t *payload; size_t length; uint8_t command; } request;
		struct { uint64_t mask, levels; } inputs;
		/* FRAME: scan reflex inputs. LP_INITIALIZE: enable all channels. */
		uint8_t enabled;
	} data;
} nodebus_pin_event_t;

typedef struct {
	uint32_t receiving_slots;
	/* handled distinguishes an unsupported application/command from a valid
	 * LP opportunity that serviced no channel. command_status retains the
	 * command parser's accepted/interlocked result (1/2), unsupported (0), or
	 * malformed (-1) result. A bounded command retains its event position. */
	int handled, command_status, serviced;
	nodebus_pin_frame_t frame;
} nodebus_pin_event_result_t;

/* Exact application selection happens once at construction. This private
 * owner does not register transport callbacks, select optional presence,
 * invent a service schedule, or publish host output-ring events. */
struct nodebus_provider;
nodebus_pin_store_t *nodebus_pin_store_create(const struct nodebus_provider *boards,
	const machine_nodebus_profile_t *profile);
/* The caller must quiesce all users before destroying the owner. */
void nodebus_pin_store_destroy(nodebus_pin_store_t *store);
/* Primitive reconstruction, not wire F1. Refuses once ordered ingress begins;
 * destroy/recreate for a new ordered session, or restore an explicit checkpoint. */
void nodebus_pin_store_reset(nodebus_pin_store_t *store);

/* Atomic, caller-ordered event ingress. Sequence starts at 1 and must be exactly
 * the saved sequence+1; equal timestamps retain this explicit order. Clock is
 * an ordering watermark only: elapsed time never invents channel/frame work.
 * Return 1 for a consumed envelope, including malformed/unsupported bounded
 * commands (handled=0, command_status=-1/0),
 * or -1 for malformed/out-of-order input with state and result untouched.
 * A rejected command does not undo a separately accepted RECEIVE event.
 * INPUTS patches only mask bits, without debounce, history or notification
 * bookkeeping. Warm initialization returns final state, no invented write trace.
 * Arguments/results must be disjoint; caller owns payload until return.
 * Cursor exhaustion rejects further events. Revision exhaustion rejects every
 * mutation; create a new owner rather than wrapping either ordering identity. */
int nodebus_pin_store_apply(nodebus_pin_store_t *store, const nodebus_pin_event_t *event,
	nodebus_pin_event_result_t *result);

/* Untimed convenience mutations below are for primitive composition. They
 * reject after ordered ingress begins, even after restoring an earlier untimed
 * snapshot. Do not mix untimed producers into an ordered stream. */
/* UART activity and addressed commands are deliberately separate events.
 * The owner supplies the physically present receiving slots. A command does
 * not imply UART activity (and receive does not imply a valid command). */
int nodebus_pin_store_receive(nodebus_pin_store_t *store, uint32_t receiving_slots);
int nodebus_pin_store_command(nodebus_pin_store_t *store, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length);
/* Optional reply/effects copy; no external callback runs under the node lock. */
int nodebus_pin_store_request(nodebus_pin_store_t *store, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length, nodebus_pin_driver_event_t *event);
/* Inject the current raw input vector without pretending to run a debounce scan. */
int nodebus_pin_store_set_raw_inputs(nodebus_pin_store_t *store, uint8_t slot, uint64_t levels);
int nodebus_pin_store_driver_initialize(nodebus_pin_store_t *store, uint8_t slot);
int nodebus_pin_store_shutdown(nodebus_pin_store_t *store, uint8_t slot, nodebus_pin_driver_event_t *event);

/* Explicit main-loop events. The caller owns chronological event order and
 * timing; these methods never read the host clock. Service returns whether
 * one LP channel ran; frame/publication returns its fixed wire-word count.
 * The frame publishes LP, services drivers, then handles receive expiry under
 * the same lock. publish is a frame with input scanning enabled; frame exposes
 * ordered driver effects as well. Both retain exactly one receive counter. */
int nodebus_pin_store_service(nodebus_pin_store_t *store, uint8_t slot);
size_t nodebus_pin_store_frame(nodebus_pin_store_t *store, uint8_t slot,
	int scan_inputs, nodebus_pin_frame_t *frame);
size_t nodebus_pin_store_publish(nodebus_pin_store_t *store, uint8_t slot,
	uint16_t wire[NODEBUS_PIN_LIGHTING_WORDS]);

int nodebus_pin_store_copy(nodebus_pin_store_t *store, nodebus_pin_snapshot_t *snapshot);
/* Nonmutating preflight before an enclosing checkpoint changes guest state.
 * The caller still quiesces writers between validation and restore. */
int nodebus_pin_store_validate(nodebus_pin_store_t *store, const nodebus_pin_snapshot_t *snapshot);
/* Same-owner checkpoint restore: the enclosing runtime verifies instance,
 * profile and clock identity. Reject incompatible exact applications and model
 * sets atomically, including applications with equal LP grammar/capacity.
 * Revision advances from the live owner; it is never rewound to the saved
 * revision. The synchronization object is neither copied nor replaced. */
int nodebus_pin_store_restore(nodebus_pin_store_t *store, const nodebus_pin_snapshot_t *snapshot);

#endif
