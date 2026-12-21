#ifndef KIKI_RUNTIME_SPIKE2_H
#define KIKI_RUNTIME_SPIKE2_H

#include <stddef.h>
#include <stdint.h>

#include "games/game_profile.h"
#include "guest/guest_mem_cpu.h"
#include "platforms/spike/kernel/spike2_input.h"
#include "platforms/spike/kernel/nodebus_output.h"
#include "platforms/spike/kernel/nodebus_frame_time.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	const char *executable_guest_path;
	const char *game_guest_root_path;
	const char *initial_cwd;
	const char *const *environment;
} kiki_runtime_spike2_launch_contract_t;

/* Return the immutable process contract exported by Spike 2's init scripts.
 * The runtime uses this for argv[0], AT_EXECFN, the active-title VFS mount,
 * cwd, and environment rather than approximating a direct ELF launch. */
const kiki_runtime_spike2_launch_contract_t *
kiki_runtime_spike2_launch_contract(void);

/* Internal runtime support: read one little-endian send counter from the
 * profile's guest array. Invalid profiles, nodes, or guest ranges read as zero
 * so malformed UART traffic can never make the host dereference guest VAs. */
uint32_t kiki_runtime_spike2_read_send_counter(
	const machine_profile_t *profile, uint32_t image_base,
	const guest_mem_t *game_memory,
	uint8_t node);

typedef struct {
	uint8_t node;
	uint8_t reader_stage;
	uint8_t firmware_v1;
	uint8_t firmware_v2;
	uint8_t firmware_v3;
	uint8_t firmware_v0;
	uint16_t reserved;
	uint32_t chip_id;
	uint32_t key1;
	uint32_t key2;
	uint32_t node_record_va;
	uint32_t firmware_list_head_va;
	uint32_t firmware_record_va;
	uint32_t classifier_status;
	uint32_t valid_gate;
	uint32_t simple_gate;
} kiki_runtime_spike2_firmware_probe_t;

/* Trace a profile-whitelisted, fixed-layout firmware-record lookup. Stages
 * advance only after each read succeeds: 1=profile, 2=node record,
 * 3=LPC table, 4=list head, 5=matching record, 6=valid record, 7=version. */
int kiki_runtime_spike2_probe_firmware_version(
	const machine_profile_t *profile, uint32_t image_base,
	const guest_mem_t *game_memory,
	uint8_t node,
	kiki_runtime_spike2_firmware_probe_t *probe);

/* Read a Spike 2 node's loaded firmware version from the fixed layout declared
 * in its machine profile. This is observational: invalid anchors, pointers,
 * or records return zero without modifying guest state or output arguments. */
int kiki_runtime_spike2_read_firmware_version(
	const machine_profile_t *profile, uint32_t image_base,
	const guest_mem_t *game_memory,
	uint8_t node,
	uint8_t *v1,
	uint8_t *v2,
	uint8_t *v3,
	uint8_t *v0);

typedef uint64_t (*kiki_runtime_spike2_clock_t)(void *user);

/* Retained values contain no callback, source string or profile pointers. */
typedef struct {
	uint64_t time_ms;
	size_t pulse_cursor;
	uint16_t duration_ms;
	uint8_t slot, index, level, stage, update_motor, shield, shark, native, motor_started;
} kiki_runtime_spike2_driver_event_t;

/* Connect the shared Spike-2 output decoder to profile-declared virtual input
 * acknowledgements and the local reflex shadow. The clock must be monotonic. */
typedef struct {
	spike2_input_t *input;
	nodebus_output_sink_t *output;
	kiki_runtime_spike2_clock_t clock;
	void *clock_user;
	/* UART, SPI scans and host coil delivery can all enter this scheduler.
	 * Reentry by the owning thread retains one service time; other producers
	 * wait. Lock order is UART (when held), feedback, then input/pin state. */
	host_fast_lock_t guard_lock;
	atomic_uintptr_t guard_owner;
	unsigned guard_depth;
	unsigned delivery_depth;
	uint64_t scope_time_ms;
	int scope_ready, applying_driver;
	int applying_frontier, native_group_active, native_group_closed, native_group_timers;
	int completed_time_valid;
	uint8_t motor_retry_pending;
	uint8_t fixed_capacity;
	uint64_t completed_time_ms;
	nodebus_frame_time_t native_group_time;
	/* At most one frame from each node belongs to an exact equal-time group.
	 * Reserve the complete 32*9 semantic bound before any frame can commit. */
	kiki_runtime_spike2_driver_event_t native_events[NODEBUS_LED_SHADOW_SLOTS * 9];
	size_t native_count, native_cursor;
	kiki_runtime_spike2_driver_event_t *events;
	size_t event_head, event_count, event_capacity, delivery_reserve;
	/* Defaults to malloc. Successful storage must be free-compatible. */
	void *(*event_alloc)(size_t bytes);
} kiki_runtime_spike2_feedback_t;

size_t kiki_runtime_spike2_feedback_init(
	kiki_runtime_spike2_feedback_t *feedback,
	spike2_input_t *input,
	nodebus_output_sink_t *output,
	kiki_runtime_spike2_clock_t clock,
	void *clock_user);
/* Preallocate fixed event storage during runtime setup so hot-path coil
 * delivery and UART admission never allocate or reallocate on the heap. */
int kiki_runtime_spike2_feedback_preallocate(
	kiki_runtime_spike2_feedback_t *feedback,
	size_t capacity);
/* Producers/device access must be quiesced before destroying the coordinator. */
void kiki_runtime_spike2_feedback_destroy(kiki_runtime_spike2_feedback_t *feedback);
int kiki_runtime_spike2_feedback_driver_observer(
	uint8_t slot, uint8_t index, const machine_driver_t *driver,
	uint8_t level, uint16_t duration_ms, const char *source, void *user);
int kiki_runtime_spike2_service_driver_feedback(
	kiki_runtime_spike2_feedback_t *feedback);

/* Reserve a host-delivery batch while holding the producer scope. Incomplete
 * old feedback still permits draining existing coils. End always matches begin. */
size_t kiki_runtime_spike2_begin_coil_delivery(kiki_runtime_spike2_feedback_t *feedback, size_t capacity);
void kiki_runtime_spike2_end_coil_delivery(kiki_runtime_spike2_feedback_t *feedback);

/* Restore a normalized checkpoint while device access is quiesced. Discard
 * post-capture callback records while retaining live storage/guard/bindings. */
void kiki_runtime_spike2_rebase_input_clock(spike2_input_t *input,
	uint64_t captured_at_ms, uint64_t restored_at_ms);

/* Stepper-block callbacks shared by the runtime's UART config and its tests:
 * advance the input model to now_ms, apply the command, and publish the
 * resulting mech position to the output sink. */
void kiki_runtime_spike2_stepper_home(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms,
	uint8_t node, uint8_t index);
void kiki_runtime_spike2_stepper_move(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms,
	uint8_t node, uint8_t index, int16_t step_delta);
void kiki_runtime_spike2_stepper_stop(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms,
	uint8_t node, uint8_t index);
int kiki_runtime_spike2_stepper_status(spike2_input_t *input,
	uint64_t now_ms, uint8_t node, uint8_t index, uint8_t body[5]);
/* A 0x31 move with its speed/accel/decel words. A ramped axis
 * (ramp_units_per_second) runs that trapezoid and publishes its running
 * position as it travels instead of the target at the command. */
void kiki_runtime_spike2_stepper_move_ramp(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms,
	uint8_t node, uint8_t index, int16_t step_delta,
	uint32_t speed, uint32_t accel, uint32_t decel);
/* Advance every stepper to now_ms and publish each ramped axis' running
 * position when it changed. Cheap; call on the guest's input-poll cadence. */
void kiki_runtime_spike2_stepper_publish(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms);

#ifdef __cplusplus
}
#endif

#endif
