#ifndef KIKI_NODEBUS_DRIVER_PATTERN_H
#define KIKI_NODEBUS_DRIVER_PATTERN_H

#include <stddef.h>
#include <stdint.h>

/* One shared engine per qualified plain LPC1313 node. The enclosing node owns
 * the mutable pattern bytes, ordinary programs, fades, service clock and lock.
 * Pointer-free state can be copied with those objects in one checkpoint.
 * Evidence: lighting-firmware.md, "Driver pattern playback". */
typedef struct {
	uint16_t remaining;
	uint16_t position;
	uint8_t index;
	uint8_t flags;
	uint8_t repeat;
	uint8_t countdown;
} nodebus_driver_pattern_t;

/* The five qualified plain LPC1313 applications place a separate live input
 * mapping table immediately after these four pages. The original F4 handler
 * has no bounds check; this owned extent deliberately excludes that table. */
#define NODEBUS_DRIVER_PATTERN_BYTES 512u
typedef struct {
	nodebus_driver_pattern_t playback;
	uint8_t bytes[NODEBUS_DRIVER_PATTERN_BYTES];
} nodebus_driver_pattern_buffer_t;

/* Complete normalized F4 payload: page followed by at least 128 bytes.
 * Accept pages 0..3 and lengths 129..253, copying exactly 128 bytes. Extra
 * payload bytes are ignored, as in the qualified handler. Playback metadata
 * is retained. Invalid calls return zero without mutation. Buffer and payload
 * must be disjoint; qualification and serialization belong to the node owner. */
int nodebus_driver_pattern_load(nodebus_driver_pattern_buffer_t *buffer,
	const uint8_t *payload, size_t length);

/* Typed configuration, not the original unsafe wire setter. Index and flags
 * are separate: never use a flag-bearing selector as a fade-record index.
 * The caller releases the selected fade owner only after this succeeds.
 * Validate the requested span against the caller's qualified buffer capacity;
 * this helper does not establish a board's F4 page count or load any bytes.
 * Invalid arguments return zero without mutation. Count zero replaces the
 * engine with an inactive one. Zero initialization is also an inactive state. */
int nodebus_driver_pattern_set(nodebus_driver_pattern_t *pattern,
	uint8_t index, uint8_t flags, uint16_t bits, uint8_t repeat,
	size_t buffer_length);

/* One selected driver's service, after ordinary progression and before fade
 * selection. Return 1 when the pattern supplies output, 0 when it does not
 * (leaving output untouched), or -1 for invalid state/buffer without mutation.
 * Output is a raw 0/1 PWM compare or logical GPIO bit, not a normalized level.
 * Inhibition gates output without pausing. At receive zero: 80 continues,
 * otherwise 40 cancels, otherwise pause. A fade override must not skip this
 * service. The final bit still owns this service; the next one returns zero.
 * Bytes are read afresh so an F4 update does not reset playback. Pattern state,
 * backing bytes and output must be pairwise disjoint; callers serialize access. */
int nodebus_driver_pattern_tick(nodebus_driver_pattern_t *pattern,
	uint8_t index, const uint8_t *bytes, size_t length,
	int enabled, int receive_active, uint16_t *output);

#endif
