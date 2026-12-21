#include "platforms/spike/kernel/nodebus_pin_store.h"
#include "platforms/spike/kernel/nodebus_lighting_profile.h"
#include "host/host_thread.h"

#include <stdlib.h>
#include <string.h>

struct nodebus_pin_store {
	host_mutex_t lock;
	int ordered_only;
	const nodebus_lighting_application_t *applications[NODEBUS_PIN_STORE_SLOTS];
	nodebus_pin_snapshot_t state;
};

static nodebus_lamp_grammar_t application_grammar(const nodebus_lighting_application_t *application)
{
	return (nodebus_lamp_grammar_t)application->lamp_grammar;
}

static int selected(const nodebus_pin_store_t *store, uint8_t slot)
{
	return slot < NODEBUS_PIN_STORE_SLOTS &&
		(store->state.qualified_slots & (UINT32_C(1) << slot)) != 0;
}

nodebus_pin_store_t *nodebus_pin_store_create(const struct nodebus_provider *boards,
	const machine_nodebus_profile_t *profile)
{
	nodebus_pin_store_t *store = calloc(1, sizeof(*store));
	if (!store) return NULL;
	host_mutex_init(&store->lock);
	for (unsigned slot = 0; slot < NODEBUS_PIN_STORE_SLOTS; ++slot) {
		const nodebus_lighting_application_t *application =
			nodebus_lighting_application_for_slot(boards, profile, (uint8_t)slot);
		if (!application) continue;
		if (application->model != NODEBUS_LIGHTING_PIN1112 &&
			application->model != NODEBUS_LIGHTING_PIN1313)
			continue;
		if (nodebus_pin_lighting_init(&store->state.nodes[slot].lighting, application_grammar(application))) {
			(void)nodebus_pin_driver_init(&store->state.nodes[slot].driver, application->driver_layout);
			store->applications[slot] = application;
			memcpy(store->state.application_sha256[slot], application->sha256, 65);
			store->state.qualified_slots |= UINT32_C(1) << slot;
		}
	}
	return store;
}

void nodebus_pin_store_destroy(nodebus_pin_store_t *store)
{
	if (!store) return;
	host_mutex_destroy(&store->lock);
	free(store);
}

void nodebus_pin_store_reset(nodebus_pin_store_t *store)
{
	if (!store) return;
	host_mutex_lock(&store->lock);
	if (store->ordered_only || store->state.revision == UINT64_MAX) {
		host_mutex_unlock(&store->lock);
		return;
	}
	for (unsigned slot = 0; slot < NODEBUS_PIN_STORE_SLOTS; ++slot)
		if (selected(store, (uint8_t)slot)) {
			(void)nodebus_pin_lighting_init(&store->state.nodes[slot].lighting,
				application_grammar(store->applications[slot]));
			(void)nodebus_pin_driver_init(&store->state.nodes[slot].driver,
				store->applications[slot]->driver_layout);
		}
	++store->state.revision;
	host_mutex_unlock(&store->lock);
}

static int valid_event(const nodebus_pin_event_t *event)
{
	if (!event || event->kind < NODEBUS_PIN_EVENT_CLOCK ||
		event->kind > NODEBUS_PIN_EVENT_LP_INITIALIZE) return 0;
	if (event->kind == NODEBUS_PIN_EVENT_CLOCK || event->kind == NODEBUS_PIN_EVENT_RECEIVE)
		return 1;
	if (event->slot >= NODEBUS_PIN_STORE_SLOTS) return 0;
	if (event->kind == NODEBUS_PIN_EVENT_COMMAND)
		return event->data.request.length <= 253 &&
			(!event->data.request.length || event->data.request.payload);
	if (event->kind == NODEBUS_PIN_EVENT_FRAME || event->kind == NODEBUS_PIN_EVENT_LP_INITIALIZE)
		return event->data.enabled <= 1;
	return 1;
}

/* Caller holds lock and validated the envelope. Internal primitives validate
 * a command before mutating it; its outcome is distinct from event acceptance. */
static nodebus_pin_event_result_t apply_locked(nodebus_pin_store_t *store,
	const nodebus_pin_event_t *event)
{
	nodebus_pin_event_result_t result = {0};
	if (event->kind == NODEBUS_PIN_EVENT_CLOCK) {
		result.handled = 1;
		return result;
	}
	if (event->kind == NODEBUS_PIN_EVENT_RECEIVE) {
		result.receiving_slots = event->data.receiving_slots & store->state.qualified_slots;
		for (unsigned slot = 0; slot < NODEBUS_PIN_STORE_SLOTS; ++slot)
			if (result.receiving_slots & (UINT32_C(1) << slot))
				nodebus_pin_lighting_receive(&store->state.nodes[slot].lighting);
		result.handled = result.receiving_slots != 0;
		return result;
	}
	if (!selected(store, event->slot)) return result;
	nodebus_pin_node_t *node = &store->state.nodes[event->slot];
	switch (event->kind) {
	case NODEBUS_PIN_EVENT_COMMAND:
		result.command_status = nodebus_pin_driver_command(&node->driver,
			event->data.request.command, event->data.request.payload,
			event->data.request.length, &result.frame.driver);
		if (!result.command_status)
			result.command_status = nodebus_pin_lighting_command(&node->lighting,
				event->data.request.command, event->data.request.payload, event->data.request.length);
		result.handled = result.command_status > 0;
		break;
	case NODEBUS_PIN_EVENT_LP_SERVICE:
		result.serviced = nodebus_pin_lighting_service(&node->lighting);
		result.handled = 1;
		break;
	case NODEBUS_PIN_EVENT_FRAME:
		result.frame.word_count = (uint8_t)nodebus_pin_lighting_publish_words(
			&node->lighting, result.frame.wire);
		if (node->driver.layout)
			(void)nodebus_pin_driver_service(&node->driver, &node->lighting,
				event->data.enabled, &result.frame.driver);
		nodebus_pin_lighting_frame_end(&node->lighting);
		result.handled = 1;
		break;
	case NODEBUS_PIN_EVENT_INPUTS:
		if (node->driver.layout) {
			node->driver.levels = (node->driver.levels & ~event->data.inputs.mask) |
				(event->data.inputs.levels & event->data.inputs.mask);
			result.handled = 1;
		}
		break;
	case NODEBUS_PIN_EVENT_DRIVER_INITIALIZE:
		result.handled = nodebus_pin_driver_initialize(&node->driver);
		break;
	case NODEBUS_PIN_EVENT_SHUTDOWN:
		result.handled = nodebus_pin_driver_shutdown(&node->driver,
			&node->lighting, &result.frame.driver);
		break;
	case NODEBUS_PIN_EVENT_LP_INITIALIZE:
		nodebus_pin_lighting_initialize(&node->lighting, event->data.enabled);
		result.handled = 1;
		break;
	default:
		break;
	}
	return result;
}

int nodebus_pin_store_apply(nodebus_pin_store_t *store, const nodebus_pin_event_t *event,
	nodebus_pin_event_result_t *result)
{
	if (!store || !valid_event(event)) return -1;
	host_mutex_lock(&store->lock);
	if (store->state.revision == UINT64_MAX || store->state.event_sequence == UINT64_MAX ||
		event->sequence != store->state.event_sequence + 1 || event->time_ns < store->state.event_time_ns) {
		host_mutex_unlock(&store->lock);
		return -1;
	}
	nodebus_pin_event_result_t effects = apply_locked(store, event);
	store->state.event_time_ns = event->time_ns;
	store->state.event_sequence = event->sequence;
	store->ordered_only = 1;
	++store->state.revision;
	if (result) *result = effects;
	host_mutex_unlock(&store->lock);
	return 1;
}

static int apply_untimed(nodebus_pin_store_t *store, const nodebus_pin_event_t *event,
	nodebus_pin_event_result_t *result)
{
	if (!store || !valid_event(event)) return 0;
	host_mutex_lock(&store->lock);
	if (store->ordered_only || store->state.revision == UINT64_MAX) {
		host_mutex_unlock(&store->lock);
		return 0;
	}
	*result = apply_locked(store, event);
	if (result->handled) ++store->state.revision;
	host_mutex_unlock(&store->lock);
	return 1;
}

int nodebus_pin_store_receive(nodebus_pin_store_t *store, uint32_t receiving_slots)
{
	nodebus_pin_event_t event = {.kind = NODEBUS_PIN_EVENT_RECEIVE};
	event.data.receiving_slots = receiving_slots;
	nodebus_pin_event_result_t result;
	return apply_untimed(store, &event, &result) && result.handled;
}

int nodebus_pin_store_command(nodebus_pin_store_t *store, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length)
{
	return nodebus_pin_store_request(store, slot, command, payload, length, NULL);
}

int nodebus_pin_store_request(nodebus_pin_store_t *store, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length, nodebus_pin_driver_event_t *event)
{
	nodebus_pin_event_t input = {.kind = NODEBUS_PIN_EVENT_COMMAND, .slot = slot};
	input.data.request.command = command;
	input.data.request.payload = payload;
	input.data.request.length = length;
	nodebus_pin_event_result_t result;
	if (!apply_untimed(store, &input, &result)) return NODEBUS_LAMP_PARSE_INVALID;
	if (result.handled && event) *event = result.frame.driver;
	return result.command_status;
}

int nodebus_pin_store_set_raw_inputs(nodebus_pin_store_t *store, uint8_t slot, uint64_t levels)
{
	nodebus_pin_event_t event = {.kind = NODEBUS_PIN_EVENT_INPUTS, .slot = slot};
	event.data.inputs.mask = UINT64_MAX;
	event.data.inputs.levels = levels;
	nodebus_pin_event_result_t result;
	return apply_untimed(store, &event, &result) && result.handled;
}

int nodebus_pin_store_driver_initialize(nodebus_pin_store_t *store, uint8_t slot)
{
	nodebus_pin_event_t event = {.kind = NODEBUS_PIN_EVENT_DRIVER_INITIALIZE, .slot = slot};
	nodebus_pin_event_result_t result;
	return apply_untimed(store, &event, &result) && result.handled;
}

int nodebus_pin_store_shutdown(nodebus_pin_store_t *store, uint8_t slot, nodebus_pin_driver_event_t *event)
{
	nodebus_pin_event_t input = {.kind = NODEBUS_PIN_EVENT_SHUTDOWN, .slot = slot};
	nodebus_pin_event_result_t result;
	if (!apply_untimed(store, &input, &result) || !result.handled) return 0;
	if (event) *event = result.frame.driver;
	return 1;
}

int nodebus_pin_store_service(nodebus_pin_store_t *store, uint8_t slot)
{
	nodebus_pin_event_t event = {.kind = NODEBUS_PIN_EVENT_LP_SERVICE, .slot = slot};
	nodebus_pin_event_result_t result;
	return apply_untimed(store, &event, &result) && result.serviced;
}

size_t nodebus_pin_store_frame(nodebus_pin_store_t *store, uint8_t slot,
	int scan_inputs, nodebus_pin_frame_t *frame)
{
	if (scan_inputs != 0 && scan_inputs != 1) return 0;
	nodebus_pin_event_t event = {.kind = NODEBUS_PIN_EVENT_FRAME, .slot = slot};
	event.data.enabled = (uint8_t)scan_inputs;
	nodebus_pin_event_result_t result;
	if (!apply_untimed(store, &event, &result) || !result.handled) return 0;
	if (frame) *frame = result.frame;
	return result.frame.word_count;
}

size_t nodebus_pin_store_publish(nodebus_pin_store_t *store, uint8_t slot,
	uint16_t wire[NODEBUS_PIN_LIGHTING_WORDS])
{
	nodebus_pin_frame_t frame;
	size_t words = nodebus_pin_store_frame(store, slot, 1, &frame);
	if (words && wire) memcpy(wire, frame.wire, words * sizeof(*wire));
	return words;
}

int nodebus_pin_store_copy(nodebus_pin_store_t *store, nodebus_pin_snapshot_t *snapshot)
{
	if (!store || !snapshot) return 0;
	host_mutex_lock(&store->lock);
	*snapshot = store->state;
	host_mutex_unlock(&store->lock);
	return 1;
}

static int compatible(const nodebus_pin_store_t *store, const nodebus_pin_snapshot_t *saved)
{
	const nodebus_pin_snapshot_t *current = &store->state;
	if (current->revision == UINT64_MAX ||
		(!saved->event_sequence && saved->event_time_ns)) return 0;
	if (current->qualified_slots != saved->qualified_slots) return 0;
	if (memcmp(current->application_sha256, saved->application_sha256,
		sizeof(current->application_sha256))) return 0;
	for (unsigned slot = 0; slot < NODEBUS_PIN_STORE_SLOTS; ++slot) {
		if (!(current->qualified_slots & (UINT32_C(1) << slot))) continue;
		if (!nodebus_pin_driver_valid(&saved->nodes[slot].driver,
			store->applications[slot]->driver_layout)) return 0;
		const nodebus_pin_lighting_t *node = &saved->nodes[slot].lighting;
		if (node->grammar != current->nodes[slot].lighting.grammar ||
		    node->capacity != current->nodes[slot].lighting.capacity ||
		    node->led_count > node->capacity || node->input_count > 64 ||
		    node->scan_cursor > node->capacity || node->restart_scan > 1)
			return 0;
		for (unsigned channel = 0; channel < node->capacity; ++channel)
			if (node->lamps[channel].bit > 1) return 0;
	}
	return 1;
}

int nodebus_pin_store_validate(nodebus_pin_store_t *store, const nodebus_pin_snapshot_t *snapshot)
{
	if (!store || !snapshot) return 0;
	host_mutex_lock(&store->lock);
	int accepted = compatible(store, snapshot);
	host_mutex_unlock(&store->lock);
	return accepted;
}

int nodebus_pin_store_restore(nodebus_pin_store_t *store, const nodebus_pin_snapshot_t *snapshot)
{
	if (!store || !snapshot) return 0;
	host_mutex_lock(&store->lock);
	int accepted = compatible(store, snapshot);
	if (accepted) {
		for (unsigned slot = 0; slot < NODEBUS_PIN_STORE_SLOTS; ++slot)
			if (selected(store, (uint8_t)slot))
				store->state.nodes[slot] = snapshot->nodes[slot];
		store->state.event_sequence = snapshot->event_sequence;
		store->state.event_time_ns = snapshot->event_time_ns;
		if (snapshot->event_sequence) store->ordered_only = 1;
		++store->state.revision;
	}
	host_mutex_unlock(&store->lock);
	return accepted;
}
