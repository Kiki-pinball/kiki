#include "host/led_record.h"
#include "host/run_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* An 8-bit inner length includes command/checksum: a maximum-width mask
 * contains 253 bytes and emits 2024 targets. Never silently clip evidence. */
#define LED_RECORD_MAX_ITEMS (253u * 8u)

struct kiki_led_record {
	size_t count;
	int overflow;
	uint8_t optional_mask_valid;
	uint64_t optional_mask;
	int processing_disabled;
	struct {
		uint16_t index;
		uint8_t level, fade, fade_time;
	} items[LED_RECORD_MAX_ITEMS];
};

void kiki_led_record_context(kiki_led_record_t *record,
	uint8_t optional_mask_valid, uint64_t optional_mask, int processing_disabled)
{
	if (!record) return;
	record->optional_mask_valid = optional_mask_valid;
	record->optional_mask = optional_mask;
	record->processing_disabled = processing_disabled;
}

static int led_record_env_enabled(void)
{
	const char *enabled = getenv("KIKI_LOG_NODEBUS");
	return enabled && enabled[0] && strcmp(enabled, "0") != 0;
}

void kiki_nodebus_record_always(const char *platform, const char *profile_id,
	const char *domain, const char *stage, int slot, int command,
	const uint8_t *bytes, size_t length)
{
	if ((length && !bytes) || length > 65536u) {
		kiki_run_log_printf("led_decode.log", "[nodebus_record] capture-error invalid-length\n");
		return;
	}
	size_t capacity = 512u + length * 3u;
	char *line = malloc(capacity);
	if (!line) {
		kiki_run_log_printf("led_decode.log", "[nodebus_record] capture-error out-of-memory\n");
		return;
	}
	size_t used = (size_t)snprintf(line, capacity,
		"[nodebus_record] %.24s format=2 platform=%.32s profile=%.160s "
		"domain=%.24s slot=%d cmd=0x%02x length=%zu bytes=[",
		stage, platform ? platform : "unknown", profile_id ? profile_id : "unknown",
		domain, slot, (unsigned)(command < 0 ? 256 : command), length);
	for (size_t i = 0; i < length; ++i)
		used += (size_t)snprintf(line + used, capacity - used, "%s%02x", i ? " " : "", bytes[i]);
	(void)snprintf(line + used, capacity - used, "]\n");
	kiki_run_log_printf("led_decode.log", "%s", line);
	free(line);
}

void kiki_nodebus_record(const char *platform, const char *profile_id,
	const char *domain, const char *stage, int slot, int command,
	const uint8_t *bytes, size_t length)
{
	if (!led_record_env_enabled())
		return;
	kiki_nodebus_record_always(
		platform, profile_id, domain, stage, slot, command, bytes, length);
}

kiki_led_record_t *kiki_led_record_begin_always(void)
{
	kiki_led_record_t *record = calloc(1, sizeof(*record));
	if (!record)
		kiki_run_log_printf("led_decode.log",
			"[led_capture] recording failed: out of memory\n");
	return record;
}

kiki_led_record_t *kiki_led_record_begin(void)
{
	if (!led_record_env_enabled())
		return NULL;
	return kiki_led_record_begin_always();
}

void kiki_nodebus_input_record_always(const char *platform, const char *profile_id,
	uint8_t slot, uint8_t command, const uint8_t *payload, size_t length,
	uint8_t optional_valid, uint64_t optional_mask, int processing_disabled)
{
	if (length > 253 || (length && !payload)) return;
	char line[1400];
	size_t used = (size_t)snprintf(line, sizeof(line),
		"[nodebus_record] replay-input format=2 platform=%.32s profile=%.160s "
		"domain=node slot=%u cmd=0x%02x optional_valid=%u optional_mask=0x%llx "
		"processing_disabled=%d length=%zu bytes=[",
		platform ? platform : "unknown", profile_id ? profile_id : "unknown",
		slot, command, optional_valid, (unsigned long long)optional_mask,
		processing_disabled, length);
	for (size_t i = 0; i < length; ++i)
		used += (size_t)snprintf(line + used, sizeof(line) - used,
			"%s%02x", i ? " " : "", payload[i]);
	(void)snprintf(line + used, sizeof(line) - used, "]\n");
	kiki_run_log_printf("led_decode.log", "%s", line);
}

void kiki_nodebus_input_record(const char *platform, const char *profile_id,
	uint8_t slot, uint8_t command, const uint8_t *payload, size_t length,
	uint8_t optional_valid, uint64_t optional_mask, int processing_disabled)
{
	if (!led_record_env_enabled())
		return;
	kiki_nodebus_input_record_always(
		platform, profile_id, slot, command, payload, length,
		optional_valid, optional_mask, processing_disabled);
}

void kiki_led_record_item(kiki_led_record_t *record, uint16_t index,
	uint8_t level, uint8_t fade, uint8_t fade_time)
{
	if (!record)
		return;
	if (record->count == LED_RECORD_MAX_ITEMS) {
		record->overflow = 1;
		return;
	}
	size_t i = record->count++;
	record->items[i].index = index;
	record->items[i].level = level;
	record->items[i].fade = fade;
	record->items[i].fade_time = fade_time;
}

void kiki_led_record_complete(kiki_led_record_t *record,
	const char *platform, const char *profile_id, uint8_t slot, uint8_t command,
	const uint8_t *payload, size_t length, int truncated, int result)
{
	if (!record)
		return;
	/* Raw bytes need three characters each; each item plus its fade tuple
	 * fits in 32 characters, including separators and maximum uint16 index. */
	size_t capacity = 512u + length * 3u + record->count * 32u;
	char *line = malloc(capacity);
	if (!line) {
		kiki_run_log_printf("led_decode.log",
			"[led_capture] recording failed: out of memory\n");
		free(record);
		return;
	}
	size_t used = (size_t)snprintf(line, capacity,
		"[led_decode] %s slot=%u inner_cmd=0x%02x "
		"format=1 platform=%.32s profile=%.160s result=%d "
		"targets=effective overflow=%d optional_valid=%u optional_mask=0x%llx "
		"processing_disabled=%d bytes=[",
		record->overflow ? "incomplete" :
		(record->count ? "parsed" : "no-events"), slot, command,
		platform ? platform : "unknown", profile_id ? profile_id : "unknown",
		result, record->overflow, record->optional_mask_valid,
		(unsigned long long)record->optional_mask, record->processing_disabled);
	for (size_t i = 0; i < length; i++)
		used += (size_t)snprintf(line + used, capacity - used,
			"%s%02x", i ? " " : "", payload[i]);
	if (truncated)
		used += (size_t)snprintf(line + used, capacity - used, " ...");
	used += (size_t)snprintf(line + used, capacity - used, "] items=[");
	for (size_t i = 0; i < record->count; i++)
		used += (size_t)snprintf(line + used, capacity - used,
			"%s%u:%u", i ? " " : "", record->items[i].index,
			record->items[i].level);
	used += (size_t)snprintf(line + used, capacity - used, "] fades=[");
	for (size_t i = 0; i < record->count; i++)
		used += (size_t)snprintf(line + used, capacity - used,
			"%s%u:%u:%u", i ? " " : "", record->items[i].index,
			record->items[i].fade, record->items[i].fade_time);
	(void)snprintf(line + used, capacity - used, "]\n");
	kiki_run_log_printf("led_decode.log", "%s", line);
	free(line);
	free(record);
}

void kiki_switch_input_record_always(const char *platform, const char *profile_id,
	const char *address, const char *manual_id, const char *name,
	uint8_t channel, uint8_t bit_index, int closed)
{
	kiki_run_log_fprintf(stderr, "switch_input.log",
		"[switch] host_switch %s id=%s \"%s\" closed=%u ch=%u bit=%u platform=%s profile=%s\n",
		address ? address : "?", manual_id ? manual_id : "?", name ? name : "unprofiled",
		closed ? 1u : 0u, (unsigned)channel, (unsigned)bit_index,
		platform ? platform : "unknown", profile_id ? profile_id : "unknown");
}

void kiki_switch_input_record(const char *platform, const char *profile_id,
	const char *address, const char *manual_id, const char *name,
	uint8_t channel, uint8_t bit_index, int closed)
{
	if (!led_record_env_enabled())
		return;
	kiki_switch_input_record_always(
		platform, profile_id, address, manual_id, name,
		channel, bit_index, closed);
}
