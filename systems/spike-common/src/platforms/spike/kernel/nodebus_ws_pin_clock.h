#ifndef KIKI_NODEBUS_WS_PIN_CLOCK_H
#define KIKI_NODEBUS_WS_PIN_CLOCK_H

#include "platforms/spike/kernel/nodebus_frame_time.h"
#include "platforms/spike/kernel/nodebus_ws_lighting.h"
#include "platforms/spike/kernel/nodebus_ws_pin_driver.h"

/* A distinct combined node: one 60-Hz frame and one WS receive counter.
 * Reuse WS slices/commands, never the WS-only bulk service or its convenience
 * clock fields. target_ms/phase/pending_frames are the sole frame clock here.
 * A bounded partial scan is retained until its driver/expiry boundary commits.
 * Observational copies must evaluate this whole owner, discarding their effects
 * explicitly; they cannot become authoritative command or capture state. */
typedef struct {
	nodebus_ws_lighting_t lighting;
	nodebus_ws_pin_driver_t driver;
	uint64_t target_ms, pending_frames;
	/* Nominal ISR count at target_ms, independent of the unserviced suffix. */
	uint32_t logical_ticks;
	uint16_t phase;
	/* Zero between frames; otherwise next slice+1, or UINT32_MAX after scan. */
	uint32_t scan_cursor;
	/* The qualified initializer/recovery mask; physical transmission is separate. */
	uint8_t lamp_enabled[58];
} nodebus_ws_pin_clock_t;

int nodebus_ws_pin_clock_init(nodebus_ws_pin_clock_t *clock,
	unsigned layout, uint64_t now_ms);
int nodebus_ws_pin_clock_valid(const nodebus_ws_pin_clock_t *clock);
int nodebus_ws_pin_clock_prepare(nodebus_ws_pin_clock_t *clock, uint64_t now_ms);
int nodebus_ws_pin_clock_next(const nodebus_ws_pin_clock_t *clock,
	nodebus_frame_time_t *time);
/* Budget units count individual WS slices and one driver/expiry boundary.
 * Returns1 completed,0 retained partial/invalid. Effects remain untouched until
 * completion. The enclosing live owner reserves a whole effect batch first. */
int nodebus_ws_pin_clock_step(nodebus_ws_pin_clock_t *clock,
	nodebus_pin_driver_event_t *event, uint64_t *budget);
int nodebus_ws_pin_clock_rebase(nodebus_ws_pin_clock_t *clock, uint64_t restored_ms);

#endif
