#ifndef KIKI_NODEBUS_PIN_DRIVER_H
#define KIKI_NODEBUS_PIN_DRIVER_H

#include "platforms/spike/kernel/nodebus_driver_control.h"
#include "platforms/spike/kernel/nodebus_driver_pattern.h"
#include "platforms/spike/kernel/nodebus_driver_service.h"
#include "platforms/spike/kernel/nodebus_pin_lighting.h"

/* All state is copied with the same node's LP state under its owner's lock.
 * Receive time belongs exclusively to LP. GPIO values are output-register
 * latches, not sampled input pins; known bits distinguish unwritten storage.
 * PWM values remain raw compares, with reset generations separate from values.
 * This is a serialized firmware service model, not MCU/IRQ or timer simulation. */
typedef struct {
	nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS];
	nodebus_pinnode_driver_fade_t fades[NODEBUS_DRIVER_ROWS];
	nodebus_driver_pattern_buffer_t pattern;
	/* Exact 1.42/1.43 command45 writes only the first byte of ten 46-byte records.
	 * Retain the observed bytes; no program execution is inferred from them. */
	uint8_t program_kinds[10];
	nodebus_driver_control_t control;
	/* Raw input bits: zero is a closed contact. Notifications use raw values. */
	uint64_t levels, history, registered, pending_changes, signal_mask;
	/* Input replies have their own previous image, separate from reflex scan
 * history. Physical inputs remain distinct from controller-registered bits. */
	uint64_t physical_levels, input_previous, input_suppressed;
	uint64_t timer_resets[2];
	uint32_t startup_ticks, recovery_ticks, diagnostics;
	uint32_t current_input_tick, asserted_input_tick;
	uint16_t enabled, gpio[3], gpio_known[3], pwm[4];
	/* F0 can clear this latch while pending_changes remains nonzero. Mask
	 * writes do not reconstruct it. The enclosing nominal clock supplies ticks. */
	uint8_t layout, pwm_known, service_requested;
} nodebus_pin_driver_t;

enum {
	NODEBUS_PIN_EFFECT_GPIO = 1,
	NODEBUS_PIN_EFFECT_PWM,
	NODEBUS_PIN_EFFECT_TIMER_RESET,
	NODEBUS_PIN_EFFECT_SIGNAL,
};
typedef struct {
	uint32_t value;
	uint16_t mask;
	uint8_t kind, index;
} nodebus_pin_effect_t;

/* Ordered effects are returned to the enclosing owner, never dispatched from
 * within its lock. GPIO index is port, PWM index is timer match0/5/6/7's ordinal;
 * timer reset is an explicit phase-reset event. SIGNAL is the original helper
 * request, not its bus/interrupt delivery. Max frame:18 signals+9 outputs+1 LED. */
typedef struct {
	nodebus_pin_effect_t effects[32];
	uint8_t effect_count;
	uint8_t reply[10], reply_length;
	/* Sidecar carrier duty, independent of the retained raw register effects.
	 * Denominator zero means no output service (for example startup). GPIO
	 * pulse density is a steady carrier equivalent, not a finite-window mean.
	 * PWM uses the selected timer's reset-match period. */
	uint32_t drive_numerator[9], drive_denominator[9];
	nodebus_driver_notification_t notifications[18];
	uint8_t notification_count;
	/* Ordinary one-tick checks that actually won this frame's output selection. */
	uint16_t self_test_mask;
} nodebus_pin_driver_event_t;

/* Layout is selected from the exact immutable application descriptor. Zero
 * constructs an unsupported driver partition; unknown nonzero layouts fail.
 * Construction supplies deterministic storage and qualified startup defaults. */
int nodebus_pin_driver_init(nodebus_pin_driver_t *state, unsigned layout);
/* Warm driver initialization preserves pattern, input bookkeeping, reload,
 * diagnostics, GPIO latches and the enclosing LP partition. */
int nodebus_pin_driver_initialize(nodebus_pin_driver_t *state);
int nodebus_pin_driver_valid(const nodebus_pin_driver_t *state, unsigned layout);
void nodebus_pin_driver_request_service(nodebus_pin_driver_t *state);
uint16_t nodebus_pin_driver_input_age(const nodebus_pin_driver_t *state, int requested);

/* Normalized driver commands. Return1 handled,2 recycle-interlocked,0 unsupported,
 * -1 invalid. Invalid/unsupported calls preserve state and event. Event is
 * required and disjoint. Pattern selectors must be0..8; flag-bearing selectors
 * have unsafe original fade indexing and are not accepted by this command API.
 * The separate typed pattern helper can configure flags without unsafe indexing.
 * PIN142/PIN143 command45 instead requires a subcommand byte:0 requires an index0..9
 * and value,1/2 are inert, and other subcommands set the firmware diagnostic. */
int nodebus_pin_driver_command(nodebus_pin_driver_t *state, uint8_t command,
	const uint8_t *payload, size_t length, nodebus_pin_driver_event_t *event);
/* Driver phase only: the owner publishes LP first and performs LP frame_end
 * afterward. scan_inputs==0 skips reflex scanning, not global notifications.
 * Inputs and all effects are processed in configured row order. */
int nodebus_pin_driver_service(nodebus_pin_driver_t *state,
	nodebus_pin_lighting_t *lighting, int scan_inputs, nodebus_pin_driver_event_t *event);
/* Low-input shutdown body, separate from IRQ acknowledgement/auxiliary timer
 * plumbing. The exact layout selects the original GPIO aliases. */
int nodebus_pin_driver_shutdown(nodebus_pin_driver_t *state,
	nodebus_pin_lighting_t *lighting, nodebus_pin_driver_event_t *event);
/* Return known output bits; values are raw PWM or logical active-low GPIO. */
uint16_t nodebus_pin_driver_outputs(const nodebus_pin_driver_t *state, uint16_t values[9]);
/* Qualified 10/11/12 input payloads, before optional ROL cipher/checksums.
 * Command11 consumes only the pending bits represented by this read; repeated
 * notifications coalesce in the firmware bitmap rather than an unbounded FIFO. */
int nodebus_pin_driver_read_inputs(nodebus_pin_driver_t *state, uint8_t command,
	uint8_t raw[8]);

#endif
