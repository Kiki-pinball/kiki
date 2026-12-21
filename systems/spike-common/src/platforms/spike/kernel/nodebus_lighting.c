#include "platforms/spike/kernel/nodebus_lighting.h"
#include <math.h>
#include <string.h>

static void fade_tick(uint16_t *current, uint16_t target, uint16_t *step)
{
	if (*step) {
		*current = (uint16_t)(*current + *step);
		uint16_t difference = (uint16_t)(target - *current);
		if ((*step ^ difference) & 0x8000u) {
			*current = target;
			*step = 0;
		}
	}
}

void nodebus_pinnode_lamp_set(nodebus_pinnode_lamp_t *lamp,
	uint8_t level, uint8_t raw_time)
{
	lamp->target = level ? (uint16_t)(((uint16_t)level + 1u) << 7) : 0;
	if (!raw_time) {
		lamp->current = lamp->target;
		lamp->step = 0;
		return;
	}
	int32_t coefficient = 51200 / raw_time;
	if (coefficient >= 32768)
		coefficient -= 65536;
	int32_t difference = (int32_t)lamp->target - lamp->current;
	int64_t product = (int64_t)coefficient * difference;
	/* ARM ASR rounds down. Avoid implementation-defined signed right shift. */
	int32_t step = product >= 0 ? (int32_t)(product / 1048576)
		: -(int32_t)((-product + 1048575) / 1048576);
	if (!step)
		step = difference > 0 ? 1 : -1;
	lamp->step = (uint16_t)step;
}

void nodebus_pinnode_lamp_tick(nodebus_pinnode_lamp_t *lamp, int enabled)
{
	fade_tick(&lamp->current, lamp->target, &lamp->step);
	if (lamp->current > 1023)
		lamp->accumulator = (uint16_t)(lamp->accumulator + lamp->current);
	lamp->bit = (uint8_t)(enabled && (lamp->accumulator & 0x8000u));
	lamp->accumulator &= 0x7fffu;
}

void nodebus_pinnode_driver_fade_set(nodebus_pinnode_driver_fade_t *driver,
	uint8_t level, uint8_t raw_time)
{
	nodebus_pinnode_lamp_set(&driver->fade, level, raw_time);
	driver->fade.accumulator = 0;
	driver->owns_output = 1;
}

void nodebus_pinnode_driver_fade_release(nodebus_pinnode_driver_fade_t *driver)
{
	driver->owns_output = 0;
}

int nodebus_pinnode_driver_fade_tick(nodebus_pinnode_driver_fade_t *driver,
	int pwm, int enabled, int receive_active, uint16_t *output)
{
	if (!driver->owns_output || !receive_active) return 0;
	if (pwm) {
		fade_tick(&driver->fade.current, driver->fade.target, &driver->fade.step);
		*output = enabled ? driver->fade.current >> 7 : 0;
	} else {
		nodebus_pinnode_lamp_tick(&driver->fade, enabled);
		*output = driver->fade.bit;
	}
	return 1;
}

uint64_t nodebus_pinnode_lamp_advance(nodebus_pinnode_lamp_t *lamp,
	uint64_t ticks, int enabled)
{
	uint64_t pulses = 0;
	/* A nonzero wrapping step visits the signed crossing half of the 16-bit
	 * circle within one cycle (at most 65,536 services). Preserve every fade
	 * update: raw values above 32,768 have the opposite pulse-density slope. */
	while (ticks && lamp->step) {
		nodebus_pinnode_lamp_tick(lamp, enabled);
		pulses += lamp->bit;
		--ticks;
	}
	if (!ticks)
		return pulses;
	/* A caller can supply an arbitrary accumulator, including its high bit.
	 * The original service consumes it once before retaining only 15 bits. */
	nodebus_pinnode_lamp_tick(lamp, enabled);
	pulses += lamp->bit;
	if (!--ticks)
		return pulses;
	if (lamp->current <= 1023) {
		lamp->bit = 0;
		return pulses;
	}
	uint32_t increment = lamp->current & 0x7fffu;
	uint32_t accumulator = lamp->accumulator;
	/* Divide before multiplying, even for UINT64_MAX services. */
	uint64_t carries = (ticks / 32768u) * increment +
		((ticks % 32768u) * increment + accumulator) / 32768u;
	uint32_t previous = (uint32_t)(accumulator +
		((ticks - 1u) % 32768u) * increment) & 0x7fffu;
	lamp->bit = (uint8_t)(enabled && ((previous + lamp->current) & 0x8000u));
	lamp->accumulator = (uint16_t)((accumulator +
		(ticks % 32768u) * increment) & 0x7fffu);
	if (enabled)
		pulses += lamp->current & 0x8000u ? ticks - carries : carries;
	return pulses;
}

void nodebus_ws_lamp_set(nodebus_ws_lamp_t *lamp,
	uint8_t level, uint8_t raw_time)
{
	lamp->target = level ? (uint16_t)(((uint16_t)level + 1u) << 7) : 0;
	if (!raw_time) {
		lamp->current = lamp->target;
		lamp->step = 0;
		return;
	}
	int32_t difference = (int32_t)lamp->target - lamp->current;
	/* Preserve ARM's low 32 product bits without C signed overflow. */
	uint32_t product_bits = (uint32_t)((int64_t)(34133 / raw_time) * difference);
	int64_t product = product_bits & 0x80000000u
		? (int64_t)product_bits - 4294967296LL : product_bits;
	int32_t step = product >= 0 ? (int32_t)(product / 32768)
		: -(int32_t)((-product + 32767) / 32768);
	if (!step)
		step = difference > 0 ? 1 : -1;
	lamp->step = (uint16_t)step;
}

void nodebus_ws_lamp_tick(nodebus_ws_lamp_t *lamp)
{
	fade_tick(&lamp->current, lamp->target, &lamp->step);
}

void nodebus_ws_driver_fade_set(nodebus_pinnode_driver_fade_t *driver,
	uint8_t level, uint8_t raw_time)
{
	nodebus_ws_lamp_t lamp = {
		driver->fade.current, driver->fade.target, driver->fade.step};
	nodebus_ws_lamp_set(&lamp, level, raw_time);
	driver->fade.current = lamp.current;
	driver->fade.target = lamp.target;
	driver->fade.step = lamp.step;
	driver->fade.accumulator = 0;
	driver->owns_output = 1;
}

void nodebus_ws_lamp_advance(nodebus_ws_lamp_t *lamp, uint64_t ticks)
{
	if (!ticks || !lamp->step) return;
	/* The first service may start in either signed half of the wrapping
	 * difference. After it survives, the next crossing is monotonic up to
	 * that half-circle's boundary, so its exact distance needs no tick loop. */
	nodebus_ws_lamp_tick(lamp);
	if (!--ticks || !lamp->step) return;
	uint32_t difference = (uint16_t)(lamp->target - lamp->current);
	uint32_t until_crossing;
	if (lamp->step & 0x8000u) {
		uint32_t magnitude = 65536u - lamp->step;
		until_crossing = (65536u - difference + magnitude - 1u) / magnitude;
	} else {
		until_crossing = difference / lamp->step + 1u;
	}
	if (ticks >= until_crossing) {
		lamp->current = lamp->target;
		lamp->step = 0;
	} else {
		lamp->current = (uint16_t)(lamp->current + ticks * lamp->step);
	}
}

uint8_t nodebus_ws_lamp_value(const nodebus_ws_lamp_t *lamp)
{
	uint16_t shifted = lamp->current >> 7;
	return shifted ? (uint8_t)(shifted - 1) : 0;
}

void nodebus_bridge_lamp_init(nodebus_bridge_lamp_t *lamp)
{
	*lamp = (nodebus_bridge_lamp_t){0};
	lamp->current = lamp->target = 65280;
	lamp->cached_current = 255;
	lamp->pwm_period = 65535;
	lamp->pwm_compare = 65280;
}

void nodebus_bridge_lamp_set(nodebus_bridge_lamp_t *lamp,
	uint8_t level, uint8_t selector)
{
	lamp->target = (uint16_t)((255u - level) << 8);
	lamp->step = selector ? (uint16_t)(4096u / selector) : 0;
	if (!selector)
		lamp->current = lamp->target;
}

int nodebus_bridge_lamp_command(nodebus_bridge_lamp_t *lamp, uint8_t command,
	const uint8_t *payload, size_t length)
{
	if (command == 0x09 && length == 2)
		nodebus_bridge_lamp_set(lamp, payload[0], payload[1]);
	else if (command == 0x0b && length == 1)
		nodebus_bridge_lamp_set_shift(lamp, payload[0]);
	else if (command != 0x0a || length != 0)
		return 0;
	return 1;
}

void nodebus_bridge_lamp_advance(nodebus_bridge_lamp_t *lamp, uint64_t now_ns)
{
	if (!lamp->clock_valid) {
		lamp->clock_ns = now_ns;
		lamp->clock_valid = 1;
		return;
	}
	if (now_ns <= lamp->clock_ns)
		return;
	uint64_t elapsed = now_ns - lamp->clock_ns;
	lamp->clock_ns = now_ns;
	/* Divide before multiplying: even UINT64_MAX elapsed nanoseconds is safe.
	 * phase retains fractional tick time, including while no fade is active. */
	const uint32_t period = 24001000;
	uint64_t ticks = (elapsed / period) * 24u;
	uint64_t fraction = (elapsed % period) * 24u + lamp->phase;
	ticks += fraction / period;
	lamp->phase = (uint32_t)(fraction % period);
	if (!ticks)
		return;
	uint16_t first_serviced_current = lamp->current;
	if (lamp->step) {
		int32_t difference = (int32_t)lamp->target - lamp->current;
		uint32_t distance = (uint32_t)(difference < 0 ? -difference : difference);
		first_serviced_current = distance < lamp->step ? lamp->target
			: difference > 0 ? (uint16_t)(lamp->current + lamp->step)
			: (uint16_t)(lamp->current - lamp->step);
		uint32_t finish = distance / lamp->step + 1u;
		if (ticks >= finish) {
			lamp->current = lamp->target;
			lamp->step = 0;
		} else {
			uint32_t movement = (uint32_t)ticks * lamp->step;
			lamp->current = difference > 0
				? (uint16_t)(lamp->current + movement)
				: (uint16_t)(lamp->current - movement);
		}
	}
	/* A monotonic fade may finish on an old invalidation/cache value after
	 * intermediate services already replaced it. Preserve those writes even
	 * when many ticks are advanced together. A single distinct serviced value
	 * retains the original cache comparison, including sentinel collisions. */
	if (lamp->cached_current != lamp->current ||
	    first_serviced_current != lamp->current) {
		lamp->cached_current = lamp->current;
		lamp->pwm_compare = lamp->shift < 32
			? (uint16_t)((uint32_t)lamp->current >> lamp->shift) : 0;
	}
}

void nodebus_bridge_lamp_set_shift(nodebus_bridge_lamp_t *lamp, uint8_t shift)
{
	lamp->shift = shift;
	lamp->pwm_period = shift < 32 ? (uint16_t)(65535u >> shift) : 0;
	/* Original invalidation forces the next service to refresh PWM compare. */
	lamp->cached_current = (uint16_t)~lamp->current;
}

void nodebus_bridge_lamp_rebase(nodebus_bridge_lamp_t *lamp,
	uint64_t captured_ns, uint64_t restored_ns)
{
	nodebus_bridge_lamp_advance(lamp, captured_ns);
	lamp->clock_ns = restored_ns;
}

uint8_t nodebus_bridge_lamp_value(const nodebus_bridge_lamp_t *lamp)
{
	return (uint8_t)(255u - (lamp->current >> 8));
}
