#include "platforms/spike/kernel/nodebus_driver_pattern.h"

#include <string.h>

int nodebus_driver_pattern_load(nodebus_driver_pattern_buffer_t *buffer,
	const uint8_t *payload, size_t length)
{
	if (!buffer || !payload || length < 129 || length > 253 || payload[0] >= 4)
		return 0;
	memcpy(buffer->bytes + (size_t)payload[0] * 128u, payload + 1, 128);
	return 1;
}

int nodebus_driver_pattern_set(nodebus_driver_pattern_t *p,
	uint8_t index, uint8_t flags, uint16_t bits, uint8_t repeat,
	size_t buffer_length)
{
	if (!p || index >= 9 || (flags & 0x0f) ||
	    ((uint32_t)bits + 7u) / 8u > buffer_length)
		return 0;
	*p = (nodebus_driver_pattern_t){
		.remaining = bits, .index = index, .flags = flags,
		.repeat = repeat, .countdown = 1
	};
	return 1;
}

int nodebus_driver_pattern_tick(nodebus_driver_pattern_t *p,
	uint8_t index, const uint8_t *bytes, size_t length,
	int enabled, int receive_active, uint16_t *output)
{
	if (!p || !output || index >= 9 || p->index >= 9 || (p->flags & 0x0f))
		return -1;
	if (!p->remaining || index != p->index)
		return 0;
	uint32_t end = (uint32_t)p->position + p->remaining;
	if (end > UINT16_MAX || !bytes || (end + 7u) / 8u > length)
		return -1;
	*output = 0;
	if (!receive_active && !(p->flags & 0x80)) {
		if (p->flags & 0x40) p->remaining = 0;
		return 1;
	}
	uint16_t bit = (uint16_t)((bytes[p->position / 8u] >>
		(7u - p->position % 8u)) & 1u);
	p->countdown = (uint8_t)(p->countdown - 1u);
	if (!p->countdown) {
		p->countdown = (uint8_t)(p->repeat + 1u);
		++p->position;
		--p->remaining;
	}
	*output = enabled ? bit : 0;
	return 1;
}
