#ifndef KIKI_NODEBUS_LIGHTING_PROFILE_H
#define KIKI_NODEBUS_LIGHTING_PROFILE_H

#include "games/game_profile.h"
#include "platforms/spike/kernel/nodebus_lamp_command.h"

/* Every lookup takes the session's board catalog (nodebus_provider_for_platform,
 * resolved once per session). NULL selects the built-in catalog only. */
struct nodebus_provider;

enum {
	NODEBUS_LIGHTING_PIN1112 = 1,
	NODEBUS_LIGHTING_PIN1313 = 2,
	NODEBUS_LIGHTING_WS_PIN1313 = 3,
};

typedef struct {
	const char *sha256;
	uint32_t chip_id;
	uint16_t channels;
	uint16_t tick_hz;
	uint8_t model;
	uint8_t firmware_v1, firmware_v2, firmware_v3, firmware_v0;
	/* Zero is unqualified; otherwise a nodebus_driver_config_layout_t value.
	 * Selected by exact application, independently of LP grammar or version. */
	uint8_t driver_layout;
	/* Original UART payload capacity, excluding command and checksum. */
	uint8_t receive_payload_capacity;
	/* Exact application grammar, independently of the physical lamp model. */
	uint8_t lamp_grammar;
	/* Command 70 and completed input scan compared with this exact image. */
	uint8_t input_filter;
} nodebus_lighting_application_t;

/* No role/version inference. Both exact image selection and declared chip
 * identity must agree; unknown, conflicting or absent metadata returns NULL.
 * Optional presence remains the transport/decoder owner's responsibility. */
const nodebus_lighting_application_t *nodebus_lighting_application_for_slot(
	const struct nodebus_provider *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot);
/* Exact LPC1112/101 and Home LPC1313 input scanner and command 70 support. */
int nodebus_pin_input_for_slot(const struct nodebus_provider *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot);

/* Distinct exact combined application identity. This never selects the plain
 * pin-node 96-channel bank or its 1280-Hz service. Presence remains separate. */
const nodebus_lighting_application_t *nodebus_ws_pin_application_for_slot(
	const struct nodebus_provider *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot);

/* Original WS-only UART and invalid-C-command qualification. */
#define NODEBUS_WS_RECEIVE_PAYLOAD_CAPACITY 129u
#define NODEBUS_WS_INVALID_COMMAND_FAULT UINT32_C(0x20000)
/* Separate WS-only qualification: never selects pin driver semantics. */
int nodebus_ws_lighting_for_slot(const struct nodebus_provider *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot);
/* Exact WS-only or combined WS/pin receiver, invalid-C diagnostic and FF
 * read-clear capability. This does not select a lamp or driver service owner. */
int nodebus_ws_protocol_for_slot(const struct nodebus_provider *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot);
/* Exact compact-lamp grammar of the slot's WS receiver; COMPAT when the slot
 * has no qualified WS application. */
nodebus_lamp_grammar_t nodebus_ws_lamp_grammar_for_slot(
	const struct nodebus_provider *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot);
/* Exact receiver capacity. Unknown or older applications retain 129 bytes. */
uint8_t nodebus_ws_receive_payload_capacity_for_slot(
	const struct nodebus_provider *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot);

#endif
