#ifndef KIKI_NODEBUS_LAMP_COMMAND_H
#define KIKI_NODEBUS_LAMP_COMMAND_H

#include <stddef.h>
#include <stdint.h>

/* A compact list can repeat a channel once per normalized payload byte.
 * Event capacity is independent of the number of physical channels. */
#define NODEBUS_LAMP_COMMAND_MAX_EVENTS 253u
#define NODEBUS_LAMP_BRIDGE_MAX_EVENTS 506u
#define NODEBUS_LAMP_WS_MAX_EVENTS 464u

typedef enum {
	NODEBUS_LAMP_GRAMMAR_COMPAT,
	NODEBUS_LAMP_GRAMMAR_PIN1112,
	NODEBUS_LAMP_GRAMMAR_PIN1313,
	NODEBUS_LAMP_GRAMMAR_BRIDGE0985,
	NODEBUS_LAMP_GRAMMAR_WS1313,
	NODEBUS_LAMP_GRAMMAR_PIN1112_143,
	NODEBUS_LAMP_GRAMMAR_PIN1313_143,
	NODEBUS_LAMP_GRAMMAR_WS1313_143,
} nodebus_lamp_grammar_t;

/* Preserve the exact grammar in state; normalize only capacity/family checks. */
nodebus_lamp_grammar_t nodebus_lamp_grammar_base(nodebus_lamp_grammar_t grammar);

typedef struct {
	uint16_t channel;
	uint8_t level;
	uint8_t time;
} nodebus_lamp_command_t;

enum {
	NODEBUS_LAMP_PARSE_INVALID = -1,
	NODEBUS_LAMP_PARSE_UNSUPPORTED = 0,
	NODEBUS_LAMP_PARSE_OK = 1,
};

/* Pure target grammar: no mapping, masks, clock, observers or output state.
 * The caller must apply tuples only after OK. On failure count is zero and
 * scratch contents are unspecified. Duplicates retain their wire order.
 * COMPAT preserves the existing 96-channel/96-event/five-bank 80-BF grammar; only
 * qualified PIN1313 accepts C0-CF. BRIDGE0985 accepts a 506-byte normalized
 * payload and preserves the original explicit-list uint8 count truncation.
 * WS1313 accepts five compact banks bounded to 464 scalar channels, C0
 * contiguous targets and C1 inclusive RGB ranges (up to 462 events from six
 * bytes). Its normalized payload limit remains 253 bytes.
 * WS1313_143 is the exact WS-only 1.43 parser: it rejects reserved low bits
 * and a nested mode escape in the embedded control byte, and no longer bounds
 * the bank itself. Channels at or above 464 stay rejected as a whole command.
 * See lighting-firmware.md for provenance. */
int nodebus_lamp_command_parse(nodebus_lamp_grammar_t grammar,
	uint8_t command, const uint8_t *payload, size_t length,
	nodebus_lamp_command_t *events, size_t capacity, size_t *count);

#endif
