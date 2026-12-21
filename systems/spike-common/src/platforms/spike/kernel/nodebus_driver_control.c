#include "platforms/spike/kernel/nodebus_driver_control.h"

#include <string.h>

void nodebus_driver_control_init(nodebus_driver_control_t *state)
{
	if (!state) return;
	memset(state, 0, sizeof(*state));
	state->prescaler[0] = 15;
	state->prescaler[1] = 15;
	state->reset_match[0] = 255;
	state->reset_match[1] = 255;
	state->recovery_reload = 128;
	static const uint8_t default_order[9] = {0, 5, 6, 7, 1, 2, 3, 4, 8};
	memcpy(state->order, default_order, sizeof(default_order));
	state->kick_limit = 4;
	state->mode = 1;
}

static int valid_order(const uint8_t *payload)
{
	if (!payload[0] || payload[0] > 9) return 0;
	unsigned seen = 0;
	for (unsigned i = 1; i < 10; ++i) {
		if (payload[i] > 8) return 0;
		seen |= 1u << payload[i];
	}
	return seen == 0x1ff;
}

int nodebus_driver_control_command(nodebus_driver_control_t *state, uint8_t command,
	const uint8_t *payload, size_t length, uint8_t *response,
	size_t response_capacity, size_t *response_length)
{
	if (!state || !response_length || (!payload && length) || length > 253)
		return -1;
	if (command == 0x42) {
		if (length < 4) return -1;
		uint32_t prescaler = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8) |
			((uint32_t)payload[2] << 16) | ((uint32_t)payload[3] << 24);
		unsigned selector = length >= 5 ? payload[4] : 255;
		for (unsigned timer = 0; timer < 2; ++timer) {
			if (selector < 2 && selector != timer) continue;
			state->prescaler[timer] = prescaler;
			if (length == 7) {
				uint16_t period = (uint16_t)((uint16_t)payload[5] | ((uint16_t)payload[6] << 8));
				state->reset_match[timer] = (uint16_t)(period - 1u);
			}
		}
	} else if (command == 0x43) {
		if (length == 1 && payload[0] > 9) return -1;
		size_t needed = length == 1 ? (size_t)payload[0] + 1 : 1;
		if (!response || response_capacity < needed) return -1;
		if (length == 1) {
			response[0] = state->kick_limit;
			memcpy(response + 1, state->order, needed - 1);
		} else if (length == 10 && valid_order(payload)) {
			state->kick_limit = payload[0];
			memcpy(state->order, payload + 1, sizeof(state->order));
			response[0] = 0;
		} else {
			response[0] = 255;
		}
		*response_length = needed;
		return 1;
	} else if (command == 0x44) {
		if (!length) return -1;
		state->mode = payload[0];
	} else if (command == 0x48) {
		if (length < 2) return -1;
		uint32_t reload = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8);
		state->recovery_reload = reload ? reload : 1;
	} else {
		return 0;
	}
	*response_length = 0;
	return 1;
}
