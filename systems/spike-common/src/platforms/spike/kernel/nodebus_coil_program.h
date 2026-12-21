#ifndef KIKI_NODEBUS_COIL_PROGRAM_H
#define KIKI_NODEBUS_COIL_PROGRAM_H

#include "api/kiki_coil_ring.h"
#include "games/game_profile.h"
#include "host/host_spin.h"

#define NODEBUS_COIL_PROGRAM_CAPACITY 32u

typedef struct {
	uint32_t manual_id;
	uint8_t slot, index;
	uint8_t kick, hold, trigger, secondary_trigger, notification, require_idle;
	uint8_t coil4, stop_reference, inhibit_ticks, inhibit_notification;
	uint16_t kick_ticks, hold_ticks, recycle_ticks;
	uint8_t active_kick, active_hold, active_notification;
	uint8_t phase, local, masked, published, notification_valid, notification_state;
	uint64_t kick_due, end_due, recycle_due;
} nodebus_coil_program_driver_t;

/* The guest command producer and the host switch/poll producer serialize on
 * this short lock. Every positive command is queued, including equal repeats.
 * All deadlines are in 1/32 ms units (one 1280 Hz firmware tick is 25 units).
 * Checkpoints copy this private state only with device access quiesced. */
typedef struct {
	host_fast_lock_t lock;
	nodebus_coil_program_driver_t drivers[NODEBUS_COIL_PROGRAM_CAPACITY];
	size_t count;
	kiki_coil_ring_t events;
	uint64_t unsupported;
} nodebus_coil_program_t;

/* Controller-only wire setter, like spike2_input_set_controller_notification;
 * it must not reenter the output decoder. Output/mechanism observers instead
 * run through nodebus_output_note_coil_delivery outside the program lock. */
typedef void (*nodebus_program_notify_fn)(uint8_t slot, uint8_t bit,
	int closed, void *user);
typedef struct {
	nodebus_program_notify_fn notify;
	void *user;
} nodebus_program_observers_t;

void nodebus_coil_program_init(nodebus_coil_program_t *program,
	const machine_profile_t *profile);
/* -1: not owned; otherwise handled, even when a shape is unsupported. */
int nodebus_coil_program_command(nodebus_coil_program_t *program, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length, uint64_t now_ms,
	const nodebus_program_observers_t *observers);
void nodebus_coil_program_switch(nodebus_coil_program_t *program, uint8_t slot,
	uint8_t bit, int closed, uint64_t now_ms,
	const nodebus_program_observers_t *observers);
size_t nodebus_coil_program_poll(nodebus_coil_program_t *program,
	kiki_coil_event_t *events, size_t capacity, uint64_t now_ms,
	const nodebus_program_observers_t *observers);
size_t nodebus_coil_program_pending(nodebus_coil_program_t *program);
void nodebus_coil_program_rebase(nodebus_coil_program_t *program,
	uint64_t captured_ms, uint64_t restored_ms);

#endif
