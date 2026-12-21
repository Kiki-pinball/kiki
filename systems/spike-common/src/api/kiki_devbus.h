#ifndef KIKI_EMU_DEVBUS_H
#define KIKI_EMU_DEVBUS_H

#include "api/kiki_runtime.h"
#include "games/game_profile.h"

typedef struct kiki_devbus kiki_devbus_t;
typedef struct kiki_devbus_checkpoint kiki_devbus_checkpoint_t;

kiki_devbus_t *kiki_devbus_create(const machine_profile_t *profile);
void kiki_devbus_destroy(kiki_devbus_t *devbus);
void kiki_devbus_reset(kiki_devbus_t *devbus, const machine_profile_t *profile);
kiki_devbus_checkpoint_t *kiki_devbus_checkpoint_create(
	const kiki_devbus_t *devbus);
int kiki_devbus_checkpoint_restore(
	kiki_devbus_t *devbus, const kiki_devbus_checkpoint_t *checkpoint);
size_t kiki_devbus_checkpoint_payload_bytes(
	const kiki_devbus_checkpoint_t *checkpoint);
void kiki_devbus_checkpoint_destroy(kiki_devbus_checkpoint_t *checkpoint);

void kiki_devbus_note_switch(
	kiki_devbus_t *devbus, const machine_switch_t *sw, int closed,
	const char *source);
void kiki_devbus_note_lamp(
	kiki_devbus_t *devbus, uint8_t slot, uint16_t index,
	uint8_t active, uint8_t level, uint8_t fade, uint8_t fade_time,
	const char *source);
void kiki_devbus_note_driver(
	kiki_devbus_t *devbus, uint8_t slot, uint8_t index,
	uint8_t level, uint16_t duration_ms, const char *source);
void kiki_devbus_note_servo(
	kiki_devbus_t *devbus, uint8_t slot, uint8_t index, uint8_t active,
	uint16_t position, uint16_t duration_ms, const char *source);
void kiki_devbus_note_topper(
	kiki_devbus_t *devbus, uint8_t slot, uint8_t index,
	const char *letter, uint8_t active, uint8_t level, const char *source);
void kiki_devbus_note_hardware_outputs(
	kiki_devbus_t *devbus, const uint8_t bytes[8], const char *source);

size_t kiki_devbus_poll(
	kiki_devbus_t *devbus, kiki_devbus_event_t *events, size_t capacity);
size_t kiki_devbus_snapshot_outputs(
	const kiki_devbus_t *devbus, kiki_devbus_event_t *entries, size_t capacity,
	size_t *total_entries);
uint64_t kiki_devbus_sequence(const kiki_devbus_t *devbus);
uint64_t kiki_devbus_total_events(const kiki_devbus_t *devbus);
uint64_t kiki_devbus_dropped_events(const kiki_devbus_t *devbus);

#endif
