#ifndef KIKI_NODEBUS_WS_LIGHTING_H
#define KIKI_NODEBUS_WS_LIGHTING_H

#include "platforms/spike/kernel/nodebus_lighting.h"
#include "platforms/spike/kernel/nodebus_lamp_command.h"

/* Typed fields of the qualified original 36-byte pattern record. */
typedef struct {
	uint8_t flags, fade, trail, head_palette, tail_palette, spacing;
	uint8_t head_direction, tail_direction;
	uint16_t first, head, tail, last;
	uint16_t delay, boundary_delay, passes, pending, next_mask, retained;
	uint32_t speed, fraction;
} nodebus_ws_pattern_t;

/* WS-only LPC1313 raw state, separate from the bridge's Q8 strip engine.
 * Live time assumes complete interleaved service passes at nominal 60 Hz.
 * MCU interrupt phase and service throughput under load remain unqualified. */
typedef struct {
	nodebus_ws_lamp_t lamps[NODEBUS_LAMP_WS_MAX_EVENTS];
	uint8_t serialized[NODEBUS_LAMP_WS_MAX_EVENTS];
	nodebus_ws_pattern_t patterns[10];
	uint8_t palette[32][3];
	uint16_t pattern_cursor;
	uint16_t receive_ticks;
	uint64_t clock_ms;
	uint16_t phase;
	uint16_t led_count;
	uint16_t input_count;
	uint8_t qualified;
	/* Exact parser of the application: WS1313 or WS1313_143. */
	uint8_t lamp_grammar;
	/* Zero between passes; otherwise the next main-loop channel plus one.
	 * clock_ms/phase remain at the last completed pass while this is nonzero. */
	uint32_t service_cursor;
} nodebus_ws_lighting_t;

void nodebus_ws_lighting_init(nodebus_ws_lighting_t *state, uint64_t now_ms);
/* Explicit physical RX; normalized commands do not imply bus activity. */
void nodebus_ws_lighting_receive(nodebus_ws_lighting_t *state);
/* Tick boundary after serialization; expiry preserves targets and patterns. */
void nodebus_ws_lighting_frame_end(nodebus_ws_lighting_t *state);
int nodebus_ws_lighting_command(nodebus_ws_lighting_t *state, uint8_t command,
	const uint8_t *payload, size_t length);
void nodebus_ws_lighting_advance(nodebus_ws_lighting_t *state, uint64_t now_ms);
/* Resumable projection. Zero means incomplete; retain the candidate and retry
 * with a nondecreasing target. Do not publish it or accept commands until ready.
 * Each budget unit permits one original fade/serialize/pattern slice. */
int nodebus_ws_lighting_service(nodebus_ws_lighting_t *state,
	uint64_t now_ms, uint64_t *budget);
/* Time of the pass being serviced, or the completed observation time. */
uint64_t nodebus_ws_lighting_progress_time(const nodebus_ws_lighting_t *state);
/* Replay work guard. Failure preserves state; budget counts pattern slices. */
int nodebus_ws_lighting_advance_bounded(nodebus_ws_lighting_t *state,
	uint64_t now_ms, uint64_t *budget);
void nodebus_ws_lighting_rebase(nodebus_ws_lighting_t *state,
	uint64_t captured_ms, uint64_t restored_ms);
int nodebus_ws_lighting_pending(const nodebus_ws_lighting_t *state, unsigned channel);
int nodebus_ws_lighting_patterns_active(const nodebus_ws_lighting_t *state);
/* One original main-loop slice: fade, serializer, then one pattern action.
 * Explicit cursors make finite/interrupted scans testable independently of time. */
void nodebus_ws_lighting_slice(nodebus_ws_lighting_t *state, unsigned channel, int reset);

#endif
