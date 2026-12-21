#ifndef KIKI_NODEBUS_LIGHTING_H
#define KIKI_NODEBUS_LIGHTING_H

#include <stdint.h>
#include <stddef.h>

/* Qualified LPC1313 and LPC1112 pin-node arithmetic for shared pin nodes.
 * The caller owns board selection, clock, scan limits and output gating.
 * Evidence: docs/platforms/spike/lighting-firmware.md. */
typedef struct {
	uint16_t current;
	uint16_t target;
	uint16_t step;
	uint16_t accumulator;
	uint8_t bit;
} nodebus_pinnode_lamp_t;

void nodebus_pinnode_lamp_set(nodebus_pinnode_lamp_t *lamp,
	uint8_t level, uint8_t raw_time);
/* One original channel-service invocation, not a host display frame. */
void nodebus_pinnode_lamp_tick(nodebus_pinnode_lamp_t *lamp, int enabled);
/* Same state as repeated channel service; returns the count of enabled high
 * output bits. This is digital pulse accounting, not optical brightness.
 * A steady tail is evaluated arithmetically, so long idle gaps are bounded. */
uint64_t nodebus_pinnode_lamp_advance(nodebus_pinnode_lamp_t *lamp,
	uint64_t ticks, int enabled);

/* Plain LPC1313 driver fade state, separate from LP and ordinary kick/hold
 * programs. A 4C setter claims the output; releasing it preserves its fade.
 * The enclosing driver arbiter must continue servicing the ordinary program
 * even while this owner supplies the physical output. This is not board boot,
 * command framing, a scheduler or an output-ring producer. */
typedef struct {
	nodebus_pinnode_lamp_t fade;
	uint8_t owns_output;
} nodebus_pinnode_driver_fade_t;

void nodebus_pinnode_driver_fade_set(nodebus_pinnode_driver_fade_t *driver,
	uint8_t level, uint8_t raw_time);
/* Combined WS/pin driver setter: same ownership storage, but the WS reciprocal
 * formula. Board selection and its shared receive/service clock remain external. */
void nodebus_ws_driver_fade_set(nodebus_pinnode_driver_fade_t *driver,
	uint8_t level, uint8_t raw_time);
void nodebus_pinnode_driver_fade_release(nodebus_pinnode_driver_fade_t *driver);
/* One service invocation. Return zero without changing state or output when
 * released or receive-inactive. The caller retains the ordinary/pattern
 * candidate: a receive-independent pattern can still drive this output.
 * The fade ownership flag is retained across receive inactivity.
 * Otherwise output is raw current>>7 for
 * PWM (it can exceed 256), or the logical GPIO pulse bit (before active-low
 * electrical conversion). Inhibition gates output but advances the fade and
 * GPIO accumulator; a zero receive gate skips this fade selection entirely.
 * PWM service leaves the pulse accumulator alone. No optical normalization. */
int nodebus_pinnode_driver_fade_tick(nodebus_pinnode_driver_fade_t *driver,
	int pwm, int enabled, int receive_active, uint16_t *output);

/* Qualified LPC1313 WS2812-only and combined applications. Their reciprocal
 * table, service cadence and byte serializer differ from the pin-node path. */
typedef struct {
	uint16_t current;
	uint16_t target;
	uint16_t step;
} nodebus_ws_lamp_t;

void nodebus_ws_lamp_set(nodebus_ws_lamp_t *lamp,
	uint8_t level, uint8_t raw_time);
void nodebus_ws_lamp_tick(nodebus_ws_lamp_t *lamp);
void nodebus_ws_lamp_advance(nodebus_ws_lamp_t *lamp, uint64_t ticks);
uint8_t nodebus_ws_lamp_value(const nodebus_ws_lamp_t *lamp);

/* netbridge 0.5.0 backbox PWM, distinct from node LP channels. The clock
 * assumes a continuously serviced 24 MHz bridge, 24,001 cycles per tick;
 * it does not emulate missed firmware main-loop iterations. Pointer-free
 * state is checkpointable; callers serialize mutation and sampling. */
typedef struct nodebus_bridge_lamp {
	uint64_t clock_ns;
	uint32_t phase;
	uint16_t current;
	uint16_t target;
	uint16_t step;
	uint16_t cached_current;
	uint16_t pwm_period;
	uint16_t pwm_compare;
	uint8_t shift;
	uint8_t clock_valid;
} nodebus_bridge_lamp_t;

void nodebus_bridge_lamp_init(nodebus_bridge_lamp_t *lamp);
/* Normalized lighting commands only. Returns zero for unsupported/invalid
 * command shapes without mutation; the raw UART owns its framing rules. */
int nodebus_bridge_lamp_command(nodebus_bridge_lamp_t *lamp, uint8_t command,
	const uint8_t *payload, size_t length);
void nodebus_bridge_lamp_set(nodebus_bridge_lamp_t *lamp,
	uint8_t level, uint8_t selector);
void nodebus_bridge_lamp_set_shift(nodebus_bridge_lamp_t *lamp, uint8_t shift);
void nodebus_bridge_lamp_advance(nodebus_bridge_lamp_t *lamp, uint64_t now_ns);
void nodebus_bridge_lamp_rebase(nodebus_bridge_lamp_t *lamp,
	uint64_t captured_ns, uint64_t restored_ns);
uint8_t nodebus_bridge_lamp_value(const nodebus_bridge_lamp_t *lamp);

#endif
