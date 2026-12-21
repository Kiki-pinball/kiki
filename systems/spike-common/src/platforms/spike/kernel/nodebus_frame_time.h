#ifndef KIKI_NODEBUS_FRAME_TIME_H
#define KIKI_NODEBUS_FRAME_TIME_H

#include <stdint.h>

/* Exact nominal frame time shared by 1280-Hz plain pin and 60-Hz combined
 * WS/pin owners. Their periods are 75/96 ms and 1600/96 ms respectively.
 * Keep the whole milliseconds separate so late restored clocks cannot
 * overflow a multiplication by the common denominator. */
typedef struct {
	uint64_t ms;
	uint8_t fraction_96;
} nodebus_frame_time_t;

static inline int nodebus_frame_time_compare(nodebus_frame_time_t left,
	nodebus_frame_time_t right)
{
	if (left.ms != right.ms) return left.ms < right.ms ? -1 : 1;
	return (left.fraction_96 > right.fraction_96) -
		(left.fraction_96 < right.fraction_96);
}

#endif
