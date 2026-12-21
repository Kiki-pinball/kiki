#include "platforms/spike/kernel/nodebus_pin_lamp_clock.h"

static void advance_channels(nodebus_pin_lamp_clock_t *bank, uint64_t ticks)
{
	for (unsigned channel = 0; channel < bank->lighting.led_count; ++channel) {
		int enabled = (bank->lighting.enabled[channel / 16] >> (channel % 16)) & 1u;
		(void)nodebus_pinnode_lamp_advance(&bank->lighting.lamps[channel], ticks, enabled);
	}
}

static void advance_frames(nodebus_pin_lamp_clock_t *bank, uint64_t ticks)
{
	if (!ticks) return;
	bank->expiry_pending = 0;
	if (bank->lighting.receive_ticks && ticks >= bank->lighting.receive_ticks) {
		uint16_t remaining = bank->lighting.receive_ticks;
		advance_channels(bank, remaining);
		for (unsigned channel = 0; channel < bank->lighting.capacity; ++channel)
			bank->expiry_levels[channel] = nodebus_pin_lamp_clock_level(bank, channel);
		bank->lighting.receive_ticks = 0;
		nodebus_pin_lighting_initialize(&bank->lighting, 0);
		ticks -= remaining;
		bank->expiry_pending = ticks == 0;
	} else if (bank->lighting.receive_ticks) {
		bank->lighting.receive_ticks -= (uint16_t)ticks;
	}
	advance_channels(bank, ticks);
}

void nodebus_pin_lamp_clock_advance(nodebus_pin_lamp_clock_t *bank, uint64_t now_ms)
{
	if (!bank->lighting.capacity || now_ms <= bank->clock_ms) return;
	uint64_t elapsed = now_ms - bank->clock_ms;
	uint64_t seconds = elapsed / 1000u;
	unsigned fraction = (unsigned)(elapsed % 1000u) * 1280u + bank->phase;
	bank->phase = (uint16_t)(fraction % 1000u);
	bank->clock_ms = now_ms;
	/* Split before multiplying so even UINT64_MAX timestamps remain bounded. */
	while (seconds) {
		uint64_t chunk = seconds > UINT64_MAX / 1280u ? UINT64_MAX / 1280u : seconds;
		advance_frames(bank, chunk * 1280u);
		seconds -= chunk;
	}
	advance_frames(bank, fraction / 1000u);
}

void nodebus_pin_lamp_clock_rebase(nodebus_pin_lamp_clock_t *bank,
	uint64_t captured_ms, uint64_t restored_ms)
{
	/* Resolve elapsed service before rebasing, including an epoch restored
	 * earlier than the original anchor. This preserves fractional tick phase. */
	nodebus_pin_lamp_clock_advance(bank, captured_ms);
	bank->clock_ms = restored_ms;
}

uint8_t nodebus_pin_lamp_clock_level(const nodebus_pin_lamp_clock_t *bank, unsigned channel)
{
	if (channel >= bank->lighting.capacity) return 0;
	if (bank->expiry_pending) return bank->expiry_levels[channel];
	const nodebus_pinnode_lamp_t *lamp = &bank->lighting.lamps[channel];
	if (channel >= bank->lighting.led_count) return lamp->bit ? 255 : 0;
	if (!(bank->lighting.enabled[channel / 16] & (1u << (channel % 16))) || lamp->current <= 1023)
		return 0;
	unsigned density = lamp->current <= 32768u ? lamp->current : 65536u - lamp->current;
	return (uint8_t)((density * 255u + 16384u) / 32768u);
}
