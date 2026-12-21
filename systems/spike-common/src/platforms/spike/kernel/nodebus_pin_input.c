#include "platforms/spike/kernel/nodebus_pin_input.h"
#include <string.h>

void nodebus_pin_input_init(nodebus_pin_input_t *s)
{
	memset(s, 0, sizeof(*s));
	memset(s->high, 2, 64);
	memset(s->low, 2, 64);
	memset(s->remaining, 2, 64);
	s->settling = 255;
}

void nodebus_pin_input_init_1313(nodebus_pin_input_t *s)
{
	nodebus_pin_input_init(s);
	/* 1.33.0 LPC1313, 0x4810..0x4814 writes 0xd5 to 0x10000c00. */
	s->settling = 213;
}

int nodebus_pin_input_configure(nodebus_pin_input_t *s, const uint8_t *p, size_t length)
{
	if (!s || !p || length < 3) return -1;
	if (p[0] < 64) {
		s->high[p[0]] = p[1] ? p[1] : 1;
		s->low[p[0]] = p[2] ? p[2] : 1;
	}
	return 1;
}

uint64_t nodebus_pin_input_scan(nodebus_pin_input_t *s, uint64_t raw, unsigned count)
{
	if (s->settling) {
		if (!--s->settling) {
			s->levels = raw;
			s->previous = ~raw;
			s->pending = 0;
		}
		return 0;
	}
	uint64_t changed = 0;
	if (count > 64) count = 64;
	for (unsigned i = 0; i < count; ++i) {
		uint64_t bit = UINT64_C(1) << i;
		if ((raw ^ s->levels) & bit) {
			if (--s->remaining[i]) continue;
			s->levels ^= bit;
			changed |= bit;
		}
		s->remaining[i] = (raw & bit) ? s->high[i] : s->low[i];
	}
	s->pending |= changed;
	return changed;
}
