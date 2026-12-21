#ifndef KIKI_NODEBUS_PIN_CLOCK_H
#define KIKI_NODEBUS_PIN_CLOCK_H

#include "platforms/spike/kernel/nodebus_pin_store.h"

/* A nominal complete-scan schedule for a plain LPC1313 node. The one receive
 * counter lives in node.lighting. Scheduling a timestamp never runs effects;
 * the caller drains individual frames before accepting another external event.
 * This does not establish physical interrupt phase or interrupted scan timing.
 * Pointer-free state may be copied for observation without publishing effects.
 * The enclosing owner validates checkpoint identity/node state before restore;
 * these scheduling functions are not checkpoint admission validators. */
typedef struct {
	nodebus_pin_node_t node;
	/* target_ms is the scheduled endpoint, not partially drained progress. */
	uint64_t target_ms, pending_frames;
	/* Nominal ISR count at target_ms, independent of the unserviced suffix. */
	uint32_t logical_ticks;
	uint16_t phase;
} nodebus_pin_clock_t;

/* Split nominal time avoids overflow when a restored clock is near UINT64_MAX.
 * Naturally reachable phases locate every frame on a 1/32-ms boundary. */
typedef struct {
	uint64_t ms;
	uint8_t fraction_32;
} nodebus_pin_time_t;

/* Observe the first unserviced frame, without preparing or consuming work.
 * Zero preserves the destination, including malformed/underflowing clocks. */
int nodebus_pin_clock_next(const nodebus_pin_clock_t *clock, nodebus_pin_time_t *time);
int nodebus_pin_time_compare(nodebus_pin_time_t left, nodebus_pin_time_t right);

/* The enclosing owner selects BASE/EXTENDED from an exact application identity.
 * Other layouts fail without changing state; combined WS/pin is not supported. */
int nodebus_pin_clock_init(nodebus_pin_clock_t *clock, unsigned layout, uint64_t now_ms);
/* Schedule complete nominal 1280-Hz frames, retaining the fractional phase.
 * Reject rewind, arithmetic overflow or a new target while frames are pending,
 * without changing state. Repeating the pending target is a harmless retry. */
int nodebus_pin_clock_prepare(nodebus_pin_clock_t *clock, uint64_t now_ms);
/* Consume exactly one pending frame and return its ordered raw effects:
 * finish the current LP scan, publish LP, service drivers, then receive expiry.
 * Zero preserves both arguments. No observer or host callback runs here.
 * The caller must retain returned effects until delivery succeeds; another
 * step consumes another frame rather than retrying the previous effects. */
int nodebus_pin_clock_step(nodebus_pin_clock_t *clock, nodebus_pin_frame_t *frame);
/* Warm clock relocation only after the caller drained the capture timestamp.
 * Preserve all node state and fractional phase; do not discard pending work. */
int nodebus_pin_clock_rebase(nodebus_pin_clock_t *clock, uint64_t restored_ms);

#endif
