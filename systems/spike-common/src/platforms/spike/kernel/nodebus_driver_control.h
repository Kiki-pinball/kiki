#ifndef KIKI_NODEBUS_DRIVER_CONTROL_H
#define KIKI_NODEBUS_DRIVER_CONTROL_H

#include <stddef.h>
#include <stdint.h>

/* Plain LPC1313 driver configuration. Raw timer registers are retained: 42
 * does not restart either counter. Phase, ordinary programs, physical outputs
 * and fault countdowns belong to the enclosing node, not this command model. */
typedef struct {
	uint32_t prescaler[2];
	uint32_t recovery_reload;
	uint16_t reset_match[2];
	uint8_t order[9];
	uint8_t kick_limit;
	uint8_t mode;
} nodebus_driver_control_t;

/* Defaults verified by all five qualified plain LPC1313 applications' startup
 * stores and driver initializers. Reload128 is a separate main startup store;
 * a warm driver initializer preserves the existing reload.
 * This is configuration initialization, not board boot or watchdog restart. */
void nodebus_driver_control_init(nodebus_driver_control_t *state);

/* Complete normalized 42/43/44/48 payload. Return 1 handled, 0 unsupported,
 * -1 invalid. Invalid calls leave state, response bytes and length untouched.
 * 43 invalid setter shapes/permutations are handled with an FF reply and no
 * state mutation. A getter requests 0..9 order bytes plus the current limit.
 * 48 updates the recovery reload only; the active countdown belongs to the
 * enclosing node. Reject short 42/44/48 and oversized 43 getters instead of
 * reproducing original backing-buffer reads. No malformed transport claim.
 * All objects/buffers must be disjoint; the caller serializes the whole event. */
int nodebus_driver_control_command(nodebus_driver_control_t *state, uint8_t command,
	const uint8_t *payload, size_t length, uint8_t *response,
	size_t response_capacity, size_t *response_length);

#endif
