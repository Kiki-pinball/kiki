#include "platforms/spike/kernel/nodebus_ws_lighting.h"
#include <string.h>

static uint16_t read16(const uint8_t *p)
{
	return (uint16_t)(p[0] | ((unsigned)p[1] << 8));
}

static int signed16(uint16_t value)
{
	return value < 32768 ? value : (int)value - 65536;
}

static int direction(uint8_t value)
{
	return value < 128 ? value : (int)value - 256;
}

static void pattern_enable(nodebus_ws_lighting_t *state, uint16_t mask, int enable)
{
	for (unsigned i = 0; i < 10; ++i)
		if (mask & (1u << i)) {
			if (enable) state->patterns[i].flags |= 1u;
			else state->patterns[i].flags &= (uint8_t)~1u;
		}
}

static void pattern_color(nodebus_ws_lighting_t *state, int pixel, uint8_t palette, uint8_t fade)
{
	/* Original long trails, spacing and single-pixel bounce can generate
	 * addresses outside its arrays. Never reproduce those memory writes. */
	if (pixel < 0 || pixel >= (int)(NODEBUS_LAMP_WS_MAX_EVENTS / 3u) || palette >= 32) return;
	for (unsigned leg = 0; leg < 3; ++leg)
		nodebus_ws_lamp_set(&state->lamps[(unsigned)pixel * 3u + leg], state->palette[palette][leg], fade);
}

static void pattern_slice(nodebus_ws_lighting_t *state, int reset)
{
	if (reset) state->pattern_cursor = 0;
	if (state->pattern_cursor >= 10) return;
	nodebus_ws_pattern_t *p = &state->patterns[state->pattern_cursor];
	if (!(p->flags & 1u)) { ++state->pattern_cursor; return; }
	if (!p->pending) {
		if (p->delay) --p->delay;
		if (!p->delay) {
			uint32_t sum = p->speed + p->fraction;
			p->pending = (uint16_t)(sum >> 16);
			p->fraction = sum & 65535u;
		}
	} else {
		--p->pending;
		if (!(p->flags & 4u)) pattern_color(state, signed16(p->head), p->head_palette, p->fade);
		if (p->trail && signed16(p->tail) >= p->first && signed16(p->tail) <= p->last)
			pattern_color(state, signed16(p->tail), p->tail_palette, p->fade);
		int length = (int)p->last - p->first + 1;
		if (p->spacing) {
			int head = signed16(p->head), tail = signed16(p->tail);
			for (int left = length - p->spacing; left > 0; left -= p->spacing) {
				head += p->spacing;
				if (head > p->last) head -= length;
				pattern_color(state, head, p->head_palette, p->fade);
				if (p->trail) {
					tail += p->spacing;
					if (tail > p->last) tail -= length;
					pattern_color(state, tail, p->tail_palette, p->fade);
				}
			}
		}
		p->head = (uint16_t)(p->head + direction(p->head_direction));
		p->tail = (uint16_t)(p->tail + direction(p->tail_direction));
		if (signed16(p->head) < p->first || signed16(p->head) > p->last) {
			if (p->flags & 2u) {
				p->head_direction = (uint8_t)-direction(p->head_direction);
				p->head = (uint16_t)(p->head + 2 * direction(p->head_direction));
			} else p->head = (uint16_t)(p->head - direction(p->head_direction) * length);
			p->pending = 0;
			p->delay = p->boundary_delay;
			if (p->passes && !--p->passes) {
				if (p->trail) p->flags |= 4u;
				else p->flags &= (uint8_t)~1u;
			}
		}
		if (p->trail && ((direction(p->tail_direction) >= 0 && signed16(p->tail) > p->last) ||
		    (direction(p->tail_direction) < 0 && signed16(p->tail) < p->first))) {
			if (p->flags & 4u) p->flags &= (uint8_t)~1u;
			else if (p->flags & 2u) {
				p->tail_direction = (uint8_t)-direction(p->tail_direction);
				p->tail = (uint16_t)(p->tail + 2 * direction(p->tail_direction));
			} else p->tail = (uint16_t)(p->tail - direction(p->tail_direction) * length);
		}
		if (!(p->flags & 1u)) pattern_enable(state, p->next_mask, 1);
	}
	if (!p->pending) ++state->pattern_cursor;
}

int nodebus_ws_lighting_patterns_active(const nodebus_ws_lighting_t *state)
{
	for (unsigned i = 0; i < 10; ++i)
		if (state->patterns[i].flags & 1u) return 1;
	return 0;
}

void nodebus_ws_lighting_slice(nodebus_ws_lighting_t *state, unsigned channel, int reset)
{
	if (channel < state->led_count) {
		nodebus_ws_lamp_tick(&state->lamps[channel]);
		state->serialized[channel] = nodebus_ws_lamp_value(&state->lamps[channel]);
	}
	pattern_slice(state, reset);
}

void nodebus_ws_lighting_init(nodebus_ws_lighting_t *state, uint64_t now_ms)
{
	memset(state, 0, sizeof(*state));
	state->led_count = NODEBUS_LAMP_WS_MAX_EVENTS;
	state->input_count = 16;
	state->qualified = 1;
	state->lamp_grammar = NODEBUS_LAMP_GRAMMAR_WS1313;
	state->clock_ms = now_ms;
}

void nodebus_ws_lighting_receive(nodebus_ws_lighting_t *state)
{
	if (state->qualified) state->receive_ticks = 300;
}

void nodebus_ws_lighting_frame_end(nodebus_ws_lighting_t *state)
{
	if (!state->receive_ticks || --state->receive_ticks) return;
	/* Original WS-only mode-zero initialization clears all channels, even
	 * configured-out ones. Targets, serialized bytes and patterns survive. */
	for (unsigned i = 0; i < NODEBUS_LAMP_WS_MAX_EVENTS; ++i) {
		state->lamps[i].current = 0;
		state->lamps[i].step = 0;
	}
}

static void advance_channels(nodebus_ws_lighting_t *state, uint64_t ticks)
{
	while (ticks) {
		uint64_t count = ticks;
		if (state->receive_ticks && count > state->receive_ticks) count = state->receive_ticks;
		for (unsigned i = 0; i < state->led_count; ++i) {
			nodebus_ws_lamp_advance(&state->lamps[i], count);
			state->serialized[i] = nodebus_ws_lamp_value(&state->lamps[i]);
		}
		state->pattern_cursor = 10;
		if (state->receive_ticks) {
			state->receive_ticks -= (uint16_t)(count - 1u);
			nodebus_ws_lighting_frame_end(state);
		}
		ticks -= count;
	}
}

int nodebus_ws_lighting_command(nodebus_ws_lighting_t *state, uint8_t command,
	const uint8_t *payload, size_t length)
{
	if (!state || !state->qualified || state->service_cursor || (!payload && length) ||
	    length > NODEBUS_LAMP_COMMAND_MAX_EVENTS) return NODEBUS_LAMP_PARSE_INVALID;
	if (command == 0x72 || command == 0x4c) return NODEBUS_LAMP_PARSE_OK;
	if (command == 0xc2) {
		if (!length) return NODEBUS_LAMP_PARSE_INVALID;
		if ((payload[0] & 0x7fu) >= 10) return NODEBUS_LAMP_PARSE_OK;
		if (length < 16 || payload[1] >= 154 ||
		    payload[2] >= 154 || payload[4] >= 32 || payload[5] >= 32) return NODEBUS_LAMP_PARSE_INVALID;
		nodebus_ws_pattern_t *p = &state->patterns[payload[0] & 0x7fu];
		/* Configuration disables playback and preserves pending and opaque
		 * halfword26. C4 activates it; reconfiguration is not a restart. */
		p->flags = payload[0] & 0x80u ? 2u : 0;
		p->fade = payload[6]; p->trail = payload[3];
		p->head_palette = payload[4]; p->tail_palette = payload[5]; p->spacing = payload[13];
		int step = payload[1] <= payload[2] ? 1 : -1;
		p->head_direction = p->tail_direction = (uint8_t)step;
		p->first = payload[1] < payload[2] ? payload[1] : payload[2];
		p->last = payload[1] > payload[2] ? payload[1] : payload[2];
		p->head = payload[1]; p->tail = (uint16_t)(payload[1] - payload[3] * step);
		p->delay = (uint16_t)(15u * payload[11] / 16u);
		p->boundary_delay = (uint16_t)(15u * payload[12] / 16u);
		p->passes = read16(payload + 9); p->next_mask = read16(payload + 14);
		unsigned speed = read16(payload + 7);
		p->speed = speed ? speed * 1092u : 154u << 16;
		p->fraction = 0;
		return NODEBUS_LAMP_PARSE_OK;
	}
	if (command == 0xc3 || command == 0xc4) {
		if (length < 4) return NODEBUS_LAMP_PARSE_INVALID;
		pattern_enable(state, read16(payload), command == 0xc4);
		return NODEBUS_LAMP_PARSE_OK;
	}
	if (command == 0xcf) {
		if (!length) return NODEBUS_LAMP_PARSE_INVALID;
		if (payload[0] >= 32) return NODEBUS_LAMP_PARSE_OK;
		if (length < 4) return NODEBUS_LAMP_PARSE_INVALID;
		memcpy(state->palette[payload[0]], payload + 1, 3);
		return NODEBUS_LAMP_PARSE_OK;
	}
	if (command == 0x14) {
		if (length < 4) return NODEBUS_LAMP_PARSE_INVALID;
		unsigned leds = payload[0] | ((unsigned)payload[1] << 8);
		unsigned inputs = payload[2] | ((unsigned)payload[3] << 8);
		state->led_count = (uint16_t)(leds > NODEBUS_LAMP_WS_MAX_EVENTS ? NODEBUS_LAMP_WS_MAX_EVENTS : leds);
		state->input_count = (uint16_t)(inputs > 16 ? 16 : inputs);
		return NODEBUS_LAMP_PARSE_OK;
	}
	nodebus_lamp_command_t events[NODEBUS_LAMP_WS_MAX_EVENTS];
	size_t count;
	int result = nodebus_lamp_command_parse((nodebus_lamp_grammar_t)state->lamp_grammar,
		command, payload, length, events, NODEBUS_LAMP_WS_MAX_EVENTS, &count);
	if (result != NODEBUS_LAMP_PARSE_OK) return result;
	/* Setters accept configured-out channels. Only service consults count. */
	for (size_t i = 0; i < count; ++i)
		nodebus_ws_lamp_set(&state->lamps[events[i].channel], events[i].level, events[i].time);
	return NODEBUS_LAMP_PARSE_OK;
}

uint64_t nodebus_ws_lighting_progress_time(const nodebus_ws_lighting_t *state)
{
	return state->clock_ms + (state->service_cursor ? (1000u - state->phase + 59u) / 60u : 0u);
}

int nodebus_ws_lighting_service(nodebus_ws_lighting_t *state,
	uint64_t now_ms, uint64_t *budget)
{
	if (!state->qualified) return 1;
	if (now_ms < state->clock_ms) return 0;
	for (;;) {
		uint64_t elapsed = now_ms - state->clock_ms;
		unsigned fraction = (unsigned)(elapsed % 1000u) * 60u + state->phase;
		uint64_t ticks = (elapsed / 1000u) * 60u + fraction / 1000u;
		if (!ticks) {
			/* A partially serviced pass cannot answer an earlier query. */
			if (state->service_cursor) return 0;
			state->clock_ms = now_ms;
			state->phase = (uint16_t)fraction;
			return 1;
		}
		if (!state->service_cursor && !nodebus_ws_lighting_patterns_active(state)) {
			/* No pattern can replace a target during this interval. Preserve
			 * wrapping fade crossings in constant work per channel. */
			advance_channels(state, ticks);
			state->clock_ms = now_ms;
			state->phase = (uint16_t)(fraction % 1000u);
			return 1;
		}
		if (!*budget) return 0;
		unsigned channel = state->service_cursor ? state->service_cursor - 1u : 0;
		nodebus_ws_lighting_slice(state, channel, channel == 0);
		--*budget;
		++channel;
		if (channel < state->led_count || state->pattern_cursor < 10) {
			state->service_cursor = channel + 1u;
		} else {
			nodebus_ws_lighting_frame_end(state);
			/* Earliest integer millisecond containing the completed 60 Hz
			 * pass. Retain the fractional overshoot for the following pass. */
			unsigned delta = (1000u - state->phase + 59u) / 60u;
			state->clock_ms += delta;
			state->phase = (uint16_t)(state->phase + delta * 60u - 1000u);
			state->service_cursor = 0;
		}
	}
}

static int advance(nodebus_ws_lighting_t *state, uint64_t now_ms, uint64_t *budget)
{
	if (state->service_cursor) {
		uint64_t unlimited = UINT64_MAX;
		return nodebus_ws_lighting_service(state, now_ms, budget ? budget : &unlimited);
	}
	if (!state->qualified || now_ms <= state->clock_ms) return 1;
	uint64_t elapsed = now_ms - state->clock_ms;
	unsigned fraction = (unsigned)(elapsed % 1000u) * 60u + state->phase;
	uint64_t ticks = (elapsed / 1000u) * 60u + fraction / 1000u;
	state->phase = (uint16_t)(fraction % 1000u);
	state->clock_ms = now_ms;
	if (!ticks) return 1;
	/* Exact cycle skipping accelerates repeated states without dropping service.
	 * It is not a work bound: independent shows can have enormous joint periods.
	 * Compare all output and playback state, including
	 * fractional speed and fades; matching pattern positions alone is not enough. */
	nodebus_ws_lighting_t cycle;
	memcpy(&cycle, state, sizeof(cycle));
	uint64_t cycle_power = 1, cycle_length = 0;
	while (ticks && nodebus_ws_lighting_patterns_active(state)) {
		/* Drain one nominal complete pass in original per-slice order. The
		 * first two RGB legs can precede a pattern write in this same pass.
		 * Actual CPU throughput/interrupt truncation is not inferred here. */
		unsigned channel = 0;
		do {
			if (budget) {
				if (!*budget) return 0;
				--*budget;
			}
			nodebus_ws_lighting_slice(state, channel, channel == 0);
			++channel;
		} while (channel < state->led_count || state->pattern_cursor < 10);
		nodebus_ws_lighting_frame_end(state);
		--ticks;
		++cycle_length;
		if (!memcmp(state, &cycle, offsetof(nodebus_ws_lighting_t, clock_ms))) {
			ticks %= cycle_length;
			cycle_length = 0;
		} else if (cycle_length == cycle_power) {
			memcpy(&cycle, state, sizeof(cycle));
			cycle_power *= 2;
			cycle_length = 0;
		}
	}
	if (!ticks) return 1;
	advance_channels(state, ticks);
	return 1;
}

void nodebus_ws_lighting_advance(nodebus_ws_lighting_t *state, uint64_t now_ms)
{
	(void)advance(state, now_ms, NULL);
}

int nodebus_ws_lighting_advance_bounded(nodebus_ws_lighting_t *state,
	uint64_t now_ms, uint64_t *budget)
{
	nodebus_ws_lighting_t next = *state;
	if (!advance(&next, now_ms, budget)) return 0;
	*state = next;
	return 1;
}

void nodebus_ws_lighting_rebase(nodebus_ws_lighting_t *state,
	uint64_t captured_ms, uint64_t restored_ms)
{
	nodebus_ws_lighting_advance(state, captured_ms);
	state->clock_ms = restored_ms;
}

int nodebus_ws_lighting_pending(const nodebus_ws_lighting_t *state, unsigned channel)
{
	return state->qualified && channel < state->led_count &&
		(state->lamps[channel].step ||
		 state->serialized[channel] != nodebus_ws_lamp_value(&state->lamps[channel]));
}
