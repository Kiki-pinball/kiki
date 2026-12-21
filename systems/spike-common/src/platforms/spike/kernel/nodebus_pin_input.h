#ifndef KIKI_NODEBUS_PIN_INPUT_H
#define KIKI_NODEBUS_PIN_INPUT_H

#include <stddef.h>
#include <stdint.h>

/* Completed scans for the exact LPC1112/101 and LPC1313 applications.
 * Counts are completed input scans, not milliseconds. Raw one means open.
 * This electrical model is separate from already accepted host contacts. */
typedef struct {
	uint8_t high[64], low[64], remaining[64], settling;
	uint64_t levels, previous, pending;
} nodebus_pin_input_t;

void nodebus_pin_input_init(nodebus_pin_input_t *state);
void nodebus_pin_input_init_1313(nodebus_pin_input_t *state);
/* 70: index, reload while high, reload while low. Short payloads are rejected
 * atomically; out-of-range indexes are accepted no-ops, as in the firmware. */
int nodebus_pin_input_configure(nodebus_pin_input_t *state,
	const uint8_t *payload, size_t length);
/* One explicitly completed raw scan. Returns changed bits. The caller owns
 * acquisition/cadence and notification masking. Do not feed host logical edges
 * through this function or synthesize scans from UART polling frequency. */
uint64_t nodebus_pin_input_scan(nodebus_pin_input_t *state, uint64_t raw, unsigned count);

#endif
