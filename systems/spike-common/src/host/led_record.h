#ifndef KIKI_LED_RECORD_H
#define KIKI_LED_RECORD_H

#include <stddef.h>
#include <stdint.h>

/* One packet's effective physical lamp targets, before profile mapping. The
 * platform decoder remains the sole parser. Recording never publishes output. */
typedef struct kiki_led_record kiki_led_record_t;

/* Returns NULL when KIKI_LOG_NODEBUS is disabled or allocation fails. */
kiki_led_record_t *kiki_led_record_begin(void);
kiki_led_record_t *kiki_led_record_begin_always(void);
void kiki_led_record_item(kiki_led_record_t *record, uint16_t index,
	uint8_t level, uint8_t fade, uint8_t fade_time);
void kiki_led_record_context(kiki_led_record_t *record,
	uint8_t optional_mask_valid, uint64_t optional_mask, int processing_disabled);
/* Diagnostic transport observations share the replay file, but are not lamp
 * output records. Bytes are complete at the named layer (wire or normalized
 * payload); consumers must never decode envelopes and output records twice. */
void kiki_nodebus_record(const char *platform, const char *profile_id,
	const char *domain, const char *stage, int slot, int command,
	const uint8_t *bytes, size_t length);
void kiki_nodebus_record_always(const char *platform, const char *profile_id,
	const char *domain, const char *stage, int slot, int command,
	const uint8_t *bytes, size_t length);
/* Applied host switch edge on the Nodebus run clock. Caller filters failed
 * and repeated setters. A switch edge is not a replay lighting command. */
void kiki_switch_input_record(const char *platform, const char *profile_id,
	const char *address, const char *manual_id, const char *name,
	uint8_t channel, uint8_t bit_index, int closed);
void kiki_switch_input_record_always(const char *platform, const char *profile_id,
	const char *address, const char *manual_id, const char *name,
	uint8_t channel, uint8_t bit_index, int closed);
/* Clean, pre-decode node input with configuration, independent of known opcodes. */
void kiki_nodebus_input_record(const char *platform, const char *profile_id,
	uint8_t slot, uint8_t command, const uint8_t *payload, size_t length,
	uint8_t optional_valid, uint64_t optional_mask, int processing_disabled);
void kiki_nodebus_input_record_always(const char *platform, const char *profile_id,
	uint8_t slot, uint8_t command, const uint8_t *payload, size_t length,
	uint8_t optional_valid, uint64_t optional_mask, int processing_disabled);
/* Payload excludes command and checksum. Complete frees the packet recorder.
 * truncated marks unavailable raw bytes; result is the live decoder result. */
void kiki_led_record_complete(kiki_led_record_t *record,
	const char *platform, const char *profile_id, uint8_t slot, uint8_t command,
	const uint8_t *payload, size_t length, int truncated, int result);

#endif
