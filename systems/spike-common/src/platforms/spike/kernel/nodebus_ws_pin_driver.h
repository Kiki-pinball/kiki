#ifndef KIKI_NODEBUS_WS_PIN_DRIVER_H
#define KIKI_NODEBUS_WS_PIN_DRIVER_H

#include "platforms/spike/kernel/nodebus_pin_driver.h"

/* Combined LPC1313 applications reuse the typed ordinary program, fade,
 * control and output-register storage, but not plain-pin frame service.
 * Normal combined frames do not evaluate the stored reflex configuration.
 * Input words preserve the original notifier's aliases: its word offset is
 * index/2, while its bit is index%16. This is not a flat 16-bit bitmap. */
typedef struct {
	nodebus_pin_driver_t state;
	uint16_t input_words[16];
	uint8_t pending_irq_flags;
} nodebus_ws_pin_driver_t;

enum {
	NODEBUS_WS_PIN_INPUT_LOGICAL = 0,
	NODEBUS_WS_PIN_INPUT_REGISTERED = 2,
	NODEBUS_WS_PIN_INPUT_SUPPRESSED = 4,
	NODEBUS_WS_PIN_INPUT_SIGNAL = 6,
	NODEBUS_WS_PIN_INPUT_CHANGES = 8,
	NODEBUS_WS_PIN_INPUT_PREVIOUS = 10,
	NODEBUS_WS_PIN_INPUT_PHYSICAL = 12,
};

typedef struct {
	nodebus_pin_driver_event_t driver;
	uint8_t enable_lamps;
} nodebus_ws_pin_driver_event_t;

/* BASE/EXTENDED select the exact combined 47/48-byte configuration grammar.
 * Construction supplies deterministic storage, startup60 and reload6.
 * Warm initialization preserves input words, reload, diagnostics and GPIO. */
int nodebus_ws_pin_driver_init(nodebus_ws_pin_driver_t *state, unsigned layout);
int nodebus_ws_pin_driver_initialize(nodebus_ws_pin_driver_t *state);
int nodebus_ws_pin_driver_valid(const nodebus_ws_pin_driver_t *state);
void nodebus_ws_pin_driver_request_service(nodebus_ws_pin_driver_t *state);
int nodebus_ws_pin_driver_command(nodebus_ws_pin_driver_t *state, uint8_t command,
	const uint8_t *payload, size_t length, nodebus_pin_driver_event_t *event);
/* Original main's NULL-input service: ordinary programs, notifications, fade
 * overrides and final inhibition. No plain-pin reflex or driver patterns run.
 * The enclosing owner publishes WS first, then calls this, then expires RX. */
int nodebus_ws_pin_driver_service(nodebus_ws_pin_driver_t *state,
	int receive_active, nodebus_ws_pin_driver_event_t *event);
/* Data bytes of original 10/11/12, excluding the separately qualified age
 * tail and wire cipher. Both input readers retain six zero padding bytes. */
int nodebus_ws_pin_driver_read_inputs(nodebus_ws_pin_driver_t *state,
	uint8_t command, uint8_t raw[8]);

#endif
