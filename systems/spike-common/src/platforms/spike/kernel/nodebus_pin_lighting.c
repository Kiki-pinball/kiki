#include "platforms/spike/kernel/nodebus_pin_lighting.h"

#include <string.h>

static int valid(const nodebus_pin_lighting_t *state)
{
	if (!state) return 0;
	nodebus_lamp_grammar_t base = nodebus_lamp_grammar_base((nodebus_lamp_grammar_t)state->grammar);
	return (base == NODEBUS_LAMP_GRAMMAR_PIN1112 && state->capacity == 64) ||
		(base == NODEBUS_LAMP_GRAMMAR_PIN1313 && state->capacity == 96);
}

static uint16_t read_le16(const uint8_t *value)
{
	return (uint16_t)((uint16_t)value[0] | ((uint16_t)value[1] << 8));
}

static int service_channel(nodebus_pin_lighting_t *state)
{
	if (state->scan_cursor >= state->led_count || state->scan_cursor >= state->capacity)
		return 0;
	unsigned channel = state->scan_cursor++;
	unsigned word = channel / 16;
	uint16_t bit = (uint16_t)(1u << (channel % 16));
	nodebus_pinnode_lamp_tick(&state->lamps[channel], (state->enabled[word] & bit) != 0);
	return 1;
}

int nodebus_pin_lighting_init(nodebus_pin_lighting_t *state,
	nodebus_lamp_grammar_t grammar)
{
	nodebus_lamp_grammar_t base = nodebus_lamp_grammar_base(grammar);
	if (!state || (base != NODEBUS_LAMP_GRAMMAR_PIN1112 && base != NODEBUS_LAMP_GRAMMAR_PIN1313))
		return 0;
	memset(state, 0, sizeof(*state));
	state->grammar = (uint8_t)grammar;
	state->capacity = base == NODEBUS_LAMP_GRAMMAR_PIN1112 ? 64 : 96;
	state->led_count = state->capacity;
	state->input_count = 64;
	nodebus_pin_lighting_initialize(state, 1);
	return 1;
}

void nodebus_pin_lighting_initialize(nodebus_pin_lighting_t *state, int enable_all)
{
	if (!valid(state)) return;
	for (unsigned channel = 0; channel < state->capacity; ++channel) {
		state->lamps[channel].current = 0;
		state->lamps[channel].step = 0;
		state->lamps[channel].accumulator = 0;
	}
	if (enable_all)
		for (unsigned word = 0; word < state->capacity / 16; ++word)
			state->enabled[word] = UINT16_MAX;
	state->scan_cursor = 0;
	/* Only channel zero's generated bit is reconciled during initialization;
	 * count zero preserves even that bit. Published output is untouched. */
	(void)service_channel(state);
}

void nodebus_pin_lighting_receive(nodebus_pin_lighting_t *state)
{
	if (valid(state)) state->receive_ticks = NODEBUS_PIN_LIGHTING_RECEIVE_TICKS;
}

int nodebus_pin_lighting_command(nodebus_pin_lighting_t *state,
	uint8_t command, const uint8_t *payload, size_t length)
{
	if (!valid(state) || (!payload && length) || length > NODEBUS_LAMP_COMMAND_MAX_EVENTS)
		return NODEBUS_LAMP_PARSE_INVALID;
	if (command == 0x14) {
		if (length < 4) return NODEBUS_LAMP_PARSE_INVALID;
		uint16_t leds = read_le16(payload), inputs = read_le16(payload + 2);
		state->led_count = leds < state->capacity ? leds : state->capacity;
		state->input_count = inputs < 64 ? inputs : 64;
		return NODEBUS_LAMP_PARSE_OK;
	}
	if (command == 0x72) {
		nodebus_lamp_grammar_t base = nodebus_lamp_grammar_base((nodebus_lamp_grammar_t)state->grammar);
		if (base == NODEBUS_LAMP_GRAMMAR_PIN1112 && length < 8)
			return NODEBUS_LAMP_PARSE_INVALID;
		if (base == NODEBUS_LAMP_GRAMMAR_PIN1313 && (length & 1u))
			return NODEBUS_LAMP_PARSE_INVALID;
		size_t words = base == NODEBUS_LAMP_GRAMMAR_PIN1112 ? 4 : length / 2;
		if (words > state->capacity / 16) words = state->capacity / 16;
		for (size_t word = 0; word < words; ++word)
			state->enabled[word] = (uint16_t)~read_le16(payload + 2 * word);
		return NODEBUS_LAMP_PARSE_OK;
	}
	nodebus_lamp_command_t events[NODEBUS_LAMP_COMMAND_MAX_EVENTS];
	size_t count;
	int result = nodebus_lamp_command_parse((nodebus_lamp_grammar_t)state->grammar,
		command, payload, length, events, NODEBUS_LAMP_COMMAND_MAX_EVENTS, &count);
	if (result != NODEBUS_LAMP_PARSE_OK) return result;
	for (size_t item = 0; item < count; ++item)
		nodebus_pinnode_lamp_set(&state->lamps[events[item].channel], events[item].level, events[item].time);
	return NODEBUS_LAMP_PARSE_OK;
}

int nodebus_pin_lighting_service(nodebus_pin_lighting_t *state)
{
	if (!valid(state)) return 0;
	if (state->restart_scan) {
		state->scan_cursor = 0;
		state->restart_scan = 0;
	}
	return service_channel(state);
}

uint16_t nodebus_pin_lighting_generated_word(const nodebus_pin_lighting_t *state,
	unsigned word)
{
	if (!valid(state) || word >= state->capacity / 16) return 0;
	uint16_t generated = 0;
	for (unsigned bit = 0; bit < 16; ++bit)
		if (state->lamps[word * 16 + bit].bit) generated |= (uint16_t)(1u << bit);
	return generated;
}

size_t nodebus_pin_lighting_publish_words(nodebus_pin_lighting_t *state, uint16_t *wire)
{
	if (!valid(state)) return 0;
	size_t words = state->capacity / 16;
	for (size_t word = 0; word < words; ++word) {
		state->published[word] = nodebus_pin_lighting_generated_word(state, (unsigned)word);
		if (wire) wire[words - 1 - word] = state->published[word];
	}
	return words;
}

void nodebus_pin_lighting_frame_end(nodebus_pin_lighting_t *state)
{
	if (!valid(state)) return;
	/* Expiry follows this frame's publication. Its initializer reconciles
	 * channel zero now; the following scan reconciles the other channels. */
	if (state->receive_ticks && !--state->receive_ticks)
		nodebus_pin_lighting_initialize(state, 0);
	state->restart_scan = 1;
}

size_t nodebus_pin_lighting_publish(nodebus_pin_lighting_t *state, uint16_t *wire)
{
	size_t words = nodebus_pin_lighting_publish_words(state, wire);
	if (words) nodebus_pin_lighting_frame_end(state);
	return words;
}
