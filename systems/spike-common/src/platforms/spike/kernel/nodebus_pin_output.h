#ifndef KIKI_NODEBUS_PIN_OUTPUT_H
#define KIKI_NODEBUS_PIN_OUTPUT_H

#include "platforms/spike/kernel/nodebus_output.h"
#include "platforms/spike/kernel/nodebus_frame_time.h"

/* Caller holds the output sink's pin_lamp_lock for all mutations. */
int nodebus_pin_output_owned(const nodebus_output_sink_t *sink, unsigned slot);
int nodebus_pin_output_combined(const nodebus_output_sink_t *sink, unsigned slot);
int nodebus_pin_output_active(const nodebus_output_sink_t *sink, unsigned slot);
int nodebus_output_slot_enabled(const nodebus_output_sink_t *sink, uint8_t slot);
uint64_t nodebus_pin_output_target(const nodebus_output_sink_t *sink, unsigned slot);
uint64_t nodebus_pin_output_pending(const nodebus_output_sink_t *sink, unsigned slot);
int nodebus_pin_output_prepare(nodebus_output_sink_t *sink, unsigned slot, uint64_t now);
int nodebus_pin_output_next(const nodebus_output_sink_t *sink, unsigned slot, nodebus_frame_time_t *time);
int nodebus_pin_output_rebase(nodebus_output_sink_t *sink, unsigned slot, uint64_t now);
int nodebus_pin_output_command(uint8_t command);
typedef struct {
	uint8_t count;
	struct { uint8_t index, level; } rows[9];
} nodebus_pin_output_changes_t;
/* Global scheduler boundary: these acquire pin_lamp_lock themselves. Next
 * prepares horizons and returns 1=frame, 0=complete, -1=invalid clock.
 * Equal times select ascending logical slots. Step reserves complete host
 * effects and returns semantic changes, without running callbacks. */
int nodebus_output_next_pin_frame(nodebus_output_sink_t *sink, uint64_t now,
	unsigned *slot, nodebus_frame_time_t *time);
int nodebus_output_step_pin_frame(nodebus_output_sink_t *sink, unsigned slot,
	nodebus_frame_time_t time, nodebus_pin_output_changes_t *changes);
int nodebus_output_step_pin_frame_budget(nodebus_output_sink_t *sink, unsigned slot,
	nodebus_frame_time_t time, nodebus_pin_output_changes_t *changes, uint64_t *budget);
/* Combined step + peek next due frame in one pin_lamp_lock acquisition.
 * Returns 1 if stepped (setting *next_status = 1/0/-1 and *next_slot/*next_time
 * when *next_status == 1), 0 if step was refused. */
int nodebus_output_step_and_next_pin_frame(nodebus_output_sink_t *sink, uint64_t now,
	unsigned slot, nodebus_frame_time_t time, nodebus_pin_output_changes_t *changes,
	uint64_t *budget, int *next_status, unsigned *next_slot, nodebus_frame_time_t *next_time);
int nodebus_output_has_pin_notifications(const nodebus_output_sink_t *sink);
void nodebus_output_drain_pin_notifications(nodebus_output_sink_t *sink);
/* Caller holds pin_lamp_lock, and has reserved the returned semantic batch. */
int nodebus_pin_output_step(nodebus_output_sink_t *sink, unsigned slot,
	nodebus_pin_output_changes_t *changes);
int nodebus_pin_output_step_budget(nodebus_output_sink_t *sink, unsigned slot,
	nodebus_pin_output_changes_t *changes, uint64_t *budget);
int nodebus_pin_output_advance(nodebus_output_sink_t *sink, unsigned slot, uint64_t now, uint64_t budget);
int nodebus_pin_output_advance_budget(nodebus_output_sink_t *sink, unsigned slot, uint64_t now, uint64_t *budget);
void nodebus_pin_output_sync(nodebus_output_sink_t *sink, unsigned slot);
void nodebus_pin_output_notify(nodebus_output_sink_t *sink, unsigned slot, const nodebus_pin_driver_event_t *event);
void nodebus_pin_output_inputs(nodebus_output_sink_t *sink);
/* Projection-only copies: no queue, notification, observer or authoritative mutation. */
int nodebus_pin_output_project(nodebus_pin_clock_t *clock,
	nodebus_pin_lamp_clock_t *projection, uint64_t now, uint64_t *budget);
int nodebus_pin_output_project_combined(nodebus_ws_pin_clock_t *clock,
	uint64_t now, uint64_t *budget);

#endif
