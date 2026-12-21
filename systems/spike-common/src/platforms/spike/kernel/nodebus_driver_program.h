#ifndef KIKI_NODEBUS_DRIVER_PROGRAM_H
#define KIKI_NODEBUS_DRIVER_PROGRAM_H

#include <stdint.h>

/* Plain LPC1313 active ordinary waveform. This is not a complete reflex row:
 * saved rules, switch edges, notifications and recovery are owned by the node.
 * No clock, output callback, physical mask or fade ownership lives here. */
typedef struct {
	uint16_t kick_level, hold_level;
	uint16_t kick_ticks, hold_ticks;
	uint16_t gpio_accumulator;
	uint16_t delay_ticks, recycle_ticks, cooldown_ticks;
	uint16_t ramp_current, ramp_step;
} nodebus_driver_program_t;

/* Typed long-40 waveform, after payload validation. Return zero when the
 * original recycle interlock rejects it, leaving the entire state unchanged.
 * On acceptance the caller releases fade ownership. GPIO carry is retained.
 * This is not short-40 preset activation or the complete 40/41 wire parser. */
int nodebus_driver_program_set(nodebus_driver_program_t *program,
	uint8_t kick, uint16_t kick_ticks, uint8_t hold, uint16_t hold_ticks,
	uint16_t ramp_step, uint16_t delay_ticks);

/* Run in configured service order with used_kicks initially zero per frame.
 * Admission precedes local-rule evaluation: blocked rows freeze these counters,
 * but the enclosing owner still selects pattern/fade and applies inhibition.
 * Admitted rows decrement their three counters before local rules run. */
int nodebus_driver_program_begin(nodebus_driver_program_t *program,
	uint8_t used_kicks, uint8_t kick_limit, int receive_active);

/* After admitted begin and local rules, select the ordinary candidate. A kick
 * consumes budget even on its final service, at zero power, or under a later
 * mask/override. The caller must not recheck admission for a newly triggered
 * kick. Return raw PWM compare or a logical GPIO pulse; idle/delay returns zero.
 * program and used_kicks must be nonnull, disjoint and caller-serialized. */
uint16_t nodebus_driver_program_tick(nodebus_driver_program_t *program,
	int pwm, uint8_t *used_kicks);
/* Also retain the selected Q8 amplitude before GPIO pulse modulation. This
 * describes this service, including its final kick/hold tick; it cannot be
 * reconstructed from the already-decremented counters afterward. */
uint16_t nodebus_driver_program_tick_level(nodebus_driver_program_t *program,
	int pwm, uint8_t *used_kicks, uint16_t *level);

#endif
