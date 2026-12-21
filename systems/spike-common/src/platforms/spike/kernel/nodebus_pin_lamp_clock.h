#ifndef KIKI_NODEBUS_PIN_LAMP_CLOCK_H
#define KIKI_NODEBUS_PIN_LAMP_CLOCK_H

#include "platforms/spike/kernel/nodebus_pin_lighting.h"

/* Live LP arithmetic under a continuously serviced nominal 1280 Hz schedule.
 * This is not the MCU main loop: interrupted scans and physical
 * publication remain separate. Never use this clock to service driver state. */
typedef struct {
	nodebus_pin_lighting_t lighting;
	uint64_t clock_ms;
	uint16_t phase;
	/* Expiry initializes current state after this frame's publication. Retain
	 * that projected frame until the next nominal service opportunity. */
	uint8_t expiry_pending;
	uint8_t expiry_levels[NODEBUS_PIN_LIGHTING_CHANNELS];
} nodebus_pin_lamp_clock_t;

void nodebus_pin_lamp_clock_advance(nodebus_pin_lamp_clock_t *bank, uint64_t now_ms);
void nodebus_pin_lamp_clock_rebase(nodebus_pin_lamp_clock_t *bank,
	uint64_t captured_ms, uint64_t restored_ms);
/* Steady digital pulse density projected to a host byte, not optical output.
 * Excluded channels retain their generated bit rather than continuing to fade. */
uint8_t nodebus_pin_lamp_clock_level(const nodebus_pin_lamp_clock_t *bank, unsigned channel);

#endif
