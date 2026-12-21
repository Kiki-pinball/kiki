#include "platforms/spike/kernel/nodebus_driver_program.h"

int nodebus_driver_program_set(nodebus_driver_program_t *p,
	uint8_t kick, uint16_t kick_ticks, uint8_t hold, uint16_t hold_ticks,
	uint16_t ramp_step, uint16_t delay_ticks)
{
	if (p->recycle_ticks && (p->kick_ticks || p->hold_ticks) && (kick || hold))
		return 0;
	p->kick_level = kick ? (uint16_t)kick + 1 : 0;
	p->hold_level = hold ? (uint16_t)hold + 1 : 0;
	p->kick_ticks = kick_ticks;
	p->hold_ticks = hold_ticks;
	p->delay_ticks = delay_ticks;
	p->recycle_ticks = 0;
	p->cooldown_ticks = 0;
	p->ramp_current = 0;
	p->ramp_step = ramp_step;
	return 1;
}

int nodebus_driver_program_begin(nodebus_driver_program_t *p,
	uint8_t used_kicks, uint8_t kick_limit, int receive_active)
{
	if (!receive_active || (used_kicks >= kick_limit && p->kick_ticks)) return 0;
	if (p->delay_ticks) --p->delay_ticks;
	if (p->recycle_ticks) --p->recycle_ticks;
	if (p->cooldown_ticks) --p->cooldown_ticks;
	return 1;
}

static uint16_t kick_level(nodebus_driver_program_t *p)
{
	if (!p->ramp_step) return p->kick_level;
	uint32_t next = (uint32_t)p->ramp_current + p->ramp_step;
	if ((p->ramp_current >> 8) >= p->kick_level || next > UINT16_MAX ||
		(next >> 8) >= p->kick_level) {
		/* Original Q8 storage wraps at target 256. Preserve that waveform. */
		p->ramp_current = (uint16_t)((uint32_t)p->kick_level << 8);
		return p->kick_level;
	}
	p->ramp_current = (uint16_t)next;
	return (uint16_t)(next >> 8);
}

uint16_t nodebus_driver_program_tick(nodebus_driver_program_t *p,
	int pwm, uint8_t *used_kicks)
{
	uint16_t level;
	return nodebus_driver_program_tick_level(p, pwm, used_kicks, &level);
}

uint16_t nodebus_driver_program_tick_level(nodebus_driver_program_t *p,
	int pwm, uint8_t *used_kicks, uint16_t *selected)
{
	*selected = 0;
	if (p->delay_ticks) return 0;
	uint16_t level;
	if (p->kick_ticks) {
		--p->kick_ticks;
		++*used_kicks;
		level = kick_level(p);
	} else if (p->hold_ticks) {
		--p->hold_ticks;
		level = p->hold_level;
	} else {
		return 0;
	}
	*selected = level;
	if (pwm) return level;
	uint16_t sum = (uint16_t)(p->gpio_accumulator + level);
	p->gpio_accumulator = sum & 255;
	return (sum & 0xff00) != 0;
}
