#ifndef KIKI_NODEBUS_PIN_LIGHTING_H
#define KIKI_NODEBUS_PIN_LIGHTING_H

#include "platforms/spike/kernel/nodebus_lamp_command.h"
#include "platforms/spike/kernel/nodebus_lighting.h"

#define NODEBUS_PIN_LIGHTING_CHANNELS 96u
#define NODEBUS_PIN_LIGHTING_WORDS 6u
#define NODEBUS_PIN_LIGHTING_RECEIVE_TICKS 6400u

/* Pointer-free application state. The device owner supplies serialized UART,
 * command, channel-service and output-frame events. This layer does not invent
 * CPU iteration timing, a watchdog restart, or a command for output overrides.
 * Each lamp's bit retains its generated output. Published words use ascending
 * channel order; wire publication is reversed by nodebus_pin_lighting_publish. */
typedef struct {
	nodebus_pinnode_lamp_t lamps[NODEBUS_PIN_LIGHTING_CHANNELS];
	uint16_t enabled[NODEBUS_PIN_LIGHTING_WORDS];
	uint16_t published[NODEBUS_PIN_LIGHTING_WORDS];
	uint16_t receive_ticks;
	uint16_t led_count;
	uint16_t input_count;
	uint16_t scan_cursor;
	uint8_t capacity;
	uint8_t grammar;
	uint8_t restart_scan;
} nodebus_pin_lighting_t;

/* Deterministic zero-storage construction plus the qualified startup count
 * stores and initializer(1). This is not a claim about cold physical SRAM or
 * full watchdog boot. Unknown models return zero without changing storage. */
int nodebus_pin_lighting_init(nodebus_pin_lighting_t *state,
	nodebus_lamp_grammar_t grammar);

/* Firmware lamp initializer, not command F1. Preserves targets, published
 * words, scan counts and receive timer. Argument zero also preserves masks. */
void nodebus_pin_lighting_initialize(nodebus_pin_lighting_t *state, int enable_all);

/* UART receive interrupt, before framing/address checks. A bridge-local request
 * is not node UART activity. Initial state is disarmed until this is called. */
void nodebus_pin_lighting_receive(nodebus_pin_lighting_t *state);

/* Complete normalized command before mutation: 14 configuration, 72 inhibition,
 * 80-BF targets, and qualified plain1313 C0-CF. Unsupported commands, including
 * F1 watchdog restart and 4C driver fading, do not mutate this LP state. */
int nodebus_pin_lighting_command(nodebus_pin_lighting_t *state,
	uint8_t command, const uint8_t *payload, size_t length);

/* One main-loop channel-service opportunity. Returns one only when a channel
 * was serviced, not the firmware's prior-scan completion status. Completion
 * waits for publication before starting a new scan. Input-scan completion and
 * the combined main-loop diagnostic flags belong to the device owner. */
int nodebus_pin_lighting_service(nodebus_pin_lighting_t *state);

uint16_t nodebus_pin_lighting_generated_word(const nodebus_pin_lighting_t *state,
	unsigned word);

/* Publication phase only. It does not decrement receive_ticks or reset the
 * scan. The owner services drivers after this phase, then calls frame_end,
 * all within one serialized frame event. The optional wire array has capacity
 * NODEBUS_PIN_LIGHTING_WORDS and must not overlap state. Returns 4 or 6. */
size_t nodebus_pin_lighting_publish_words(nodebus_pin_lighting_t *state, uint16_t *wire);
/* After driver service: decrement receive time, run the LP initializer on
 * expiry, and request a new scan. Exactly one call per completed frame. */
void nodebus_pin_lighting_frame_end(nodebus_pin_lighting_t *state);
/* Complete LP-only event, equivalent to publish_words then frame_end. A node
 * owner that also services drivers must use the separate phases above. */
size_t nodebus_pin_lighting_publish(nodebus_pin_lighting_t *state, uint16_t *wire);

#endif
