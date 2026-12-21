#include "api/kiki_node_bridge.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define KIKI_NODE_ADDRESS_COUNT 128u

typedef struct {
	uint8_t configured;
	uint32_t flags;
	uint32_t capture_commands[KIKI_NODE_COMMAND_MASK_WORDS];
	uint32_t suppress_commands[KIKI_NODE_COMMAND_MASK_WORDS];
	uint8_t wait_for_host;
	atomic_uint_least64_t pending_sequence;
} kiki_node_claim_t;

typedef struct {
	uint64_t sequence;
	uint64_t transport_epoch;
	uint32_t node;
	uint32_t role;
	uint32_t command;
	uint32_t response_size;
	uint32_t flags;
	uint32_t request_length;
	uint32_t response_rule_id;
	uint64_t response_generation;
	uint8_t request[SPIKE2_UART_REQUEST_CAPACITY];
} kiki_node_request_entry_t;

typedef struct {
	atomic_uint_least64_t head;
	atomic_uint_least64_t tail;
	kiki_node_request_entry_t
		entries[KIKI_NODE_EXTERNAL_REQUEST_CAPACITY];
} kiki_node_external_ring_t;

typedef struct {
	atomic_uint_least64_t head;
	atomic_uint_least64_t tail;
	kiki_node_request_entry_t
		entries[KIKI_NODE_OBSERVATION_REQUEST_CAPACITY];
} kiki_node_observation_ring_t;

typedef struct {
	uint32_t node;
	uint32_t command;
	uint32_t selector_offset;
	uint32_t selector_length;
	uint32_t specificity;
	uint8_t selector_mask[KIKI_NODE_RESPONSE_SELECTOR_CAPACITY];
	uint8_t selector_value[KIKI_NODE_RESPONSE_SELECTOR_CAPACITY];
	atomic_uint_least32_t snapshot_sequence;
	atomic_uint snapshot_initialized;
	atomic_uint body_length;
	atomic_uint_least64_t generation;
	atomic_uchar body[KIKI_NODE_RESPONSE_BODY_CAPACITY];
} kiki_node_response_rule_entry_t;

struct kiki_node_bridge {
	const machine_profile_t *profile;
	kiki_node_claim_t claims[KIKI_NODE_ADDRESS_COUNT];
	uint32_t claim_count;
	uint32_t sealed;
	uint8_t has_wait_for_host;
	kiki_node_response_rule_entry_t
		response_rules[KIKI_NODE_RESPONSE_RULE_CAPACITY];
	uint32_t response_rule_count;
	kiki_node_external_ring_t external;
	kiki_node_observation_ring_t observation;
	atomic_uint_least64_t next_sequence;
	atomic_uint_least64_t acknowledged_sequence;
	uint64_t last_polled_sequence;
	atomic_uint_least64_t transport_epoch;
	atomic_uint_least64_t observation_drops;
	atomic_uint_least64_t blocked_writer_count;
	atomic_uint_least64_t blocked_writer_time_ns;
	atomic_uint observation_resynchronization_required;
};

static int32_t bridge_error(
	const char **error, int32_t status, const char *message)
{
	if (error)
		*error = message;
	return status;
}

static int command_selected(
	const uint32_t mask[KIKI_NODE_COMMAND_MASK_WORDS], uint8_t command)
{
	return (mask[command >> 5u] & (UINT32_C(1) << (command & 31u))) != 0;
}

static int mask_is_empty(
	const uint32_t mask[KIKI_NODE_COMMAND_MASK_WORDS])
{
	for (size_t index = 0; index < KIKI_NODE_COMMAND_MASK_WORDS; index++)
		if (mask[index] != 0)
			return 0;
	return 1;
}

static uint8_t profile_wire_slot(
	const machine_nodebus_profile_t *nodebus,
	const machine_nodebus_slot_t *slot)
{
	if (!slot)
		return 0;
	if (nodebus && nodebus->slot_aliases) {
		for (size_t index = 0; index < nodebus->slot_alias_count; index++)
			if (nodebus->slot_aliases[index].logical_slot == slot->slot)
				return nodebus->slot_aliases[index].wire_slot;
	}
	return slot->slot;
}

static const machine_nodebus_slot_t *profile_slot(
	const machine_profile_t *profile, uint32_t node)
{
	const machine_nodebus_profile_t *nodebus =
		profile ? profile->nodebus : NULL;
	if (!nodebus || !nodebus->populated_slots)
		return NULL;
	for (size_t index = 0; index < nodebus->populated_slot_count; index++) {
		const machine_nodebus_slot_t *slot =
			&nodebus->populated_slots[index];
		if (profile_wire_slot(nodebus, slot) == node)
			return slot;
	}
	return NULL;
}

static uint32_t popcount_byte(uint8_t value)
{
	uint32_t count = 0;
	while (value) {
		value &= (uint8_t)(value - 1u);
		count++;
	}
	return count;
}

static uint32_t selector_specificity(
	const kiki_node_response_rule_t *rule)
{
	uint32_t specificity = 0;
	for (uint32_t index = 0; index < rule->selector_length; index++)
		specificity += popcount_byte(rule->selector_mask[index]);
	return specificity;
}

static int selector_domains_overlap(
	const kiki_node_response_rule_entry_t *existing,
	const kiki_node_response_rule_t *candidate)
{
	uint32_t first = existing->selector_offset <
		candidate->selector_offset
		? existing->selector_offset : candidate->selector_offset;
	uint32_t existing_end =
		existing->selector_offset + existing->selector_length;
	uint32_t candidate_end =
		candidate->selector_offset + candidate->selector_length;
	uint32_t last = existing_end > candidate_end
		? existing_end : candidate_end;
	for (uint32_t offset = first; offset < last; offset++) {
		uint8_t existing_mask = 0;
		uint8_t existing_value = 0;
		if (offset >= existing->selector_offset &&
		    offset < existing_end) {
			uint32_t index = offset - existing->selector_offset;
			existing_mask = existing->selector_mask[index];
			existing_value = existing->selector_value[index];
		}
		uint8_t candidate_mask = 0;
		uint8_t candidate_value = 0;
		if (offset >= candidate->selector_offset &&
		    offset < candidate_end) {
			uint32_t index = offset - candidate->selector_offset;
			candidate_mask = candidate->selector_mask[index];
			candidate_value = candidate->selector_value[index];
		}
		if (((existing_value ^ candidate_value) &
		     existing_mask & candidate_mask) != 0)
			return 0;
	}
	return 1;
}

static int selector_matches(
	const kiki_node_response_rule_entry_t *rule,
	const uint8_t *request,
	size_t request_length)
{
	if ((size_t)rule->selector_offset + rule->selector_length >
	    request_length)
		return 0;
	for (uint32_t index = 0; index < rule->selector_length; index++) {
		uint8_t observed = request[rule->selector_offset + index];
		if (((observed ^ rule->selector_value[index]) &
		     rule->selector_mask[index]) != 0)
			return 0;
	}
	return 1;
}

static int read_response_snapshot(
	const kiki_node_response_rule_entry_t *rule,
	spike2_uart_node_route_t *route)
{
	for (;;) {
		uint32_t before = atomic_load_explicit(
			&rule->snapshot_sequence, memory_order_acquire);
		if (before & 1u)
			continue;
		uint32_t initialized = atomic_load_explicit(
			&rule->snapshot_initialized, memory_order_relaxed);
		uint32_t body_length = atomic_load_explicit(
			&rule->body_length, memory_order_relaxed);
		uint64_t generation = atomic_load_explicit(
			&rule->generation, memory_order_relaxed);
		uint8_t body[KIKI_NODE_RESPONSE_BODY_CAPACITY];
		if (body_length > sizeof(body))
			return -1;
		for (uint32_t index = 0; index < body_length; index++)
			body[index] = atomic_load_explicit(
				&rule->body[index], memory_order_relaxed);
		atomic_thread_fence(memory_order_acquire);
		uint32_t after = atomic_load_explicit(
			&rule->snapshot_sequence, memory_order_acquire);
		if (before != after || (after & 1u))
			continue;
		if (!initialized)
			return -1;
		route->has_response = 1;
		route->response_body_length = (uint8_t)body_length;
		route->response_generation = generation;
		if (body_length != 0)
			memcpy(route->response_body, body, body_length);
		return 0;
	}
}

static kiki_node_response_rule_entry_t *matching_response_rule(
	kiki_node_bridge_t *bridge,
	uint8_t node,
	uint8_t command,
	const uint8_t *request,
	size_t request_length)
{
	kiki_node_response_rule_entry_t *best = NULL;
	for (uint32_t index = 0; index < bridge->response_rule_count; index++) {
		kiki_node_response_rule_entry_t *rule =
			&bridge->response_rules[index];
		if (rule->node != node || rule->command != command ||
		    !selector_matches(rule, request, request_length))
			continue;
		if (!best || rule->specificity > best->specificity)
			best = rule;
	}
	return best;
}

kiki_node_bridge_t *kiki_node_bridge_create(
	const machine_profile_t *profile)
{
	kiki_node_bridge_t *bridge =
		(kiki_node_bridge_t *)calloc(1, sizeof(*bridge));
	if (!bridge)
		return NULL;
	bridge->profile = profile;
	atomic_init(&bridge->external.head, 0);
	atomic_init(&bridge->external.tail, 0);
	atomic_init(&bridge->observation.head, 0);
	atomic_init(&bridge->observation.tail, 0);
	atomic_init(&bridge->next_sequence, 0);
	atomic_init(&bridge->acknowledged_sequence, 0);
	for (size_t index = 0; index < KIKI_NODE_ADDRESS_COUNT; index++)
		atomic_init(&bridge->claims[index].pending_sequence, 0);
	atomic_init(&bridge->transport_epoch, 1);
	atomic_init(&bridge->observation_drops, 0);
	atomic_init(&bridge->blocked_writer_count, 0);
	atomic_init(&bridge->blocked_writer_time_ns, 0);
	atomic_init(
		&bridge->observation_resynchronization_required, 0);
	for (size_t index = 0;
	     index < KIKI_NODE_RESPONSE_RULE_CAPACITY; index++) {
		atomic_init(
			&bridge->response_rules[index].snapshot_sequence, 0);
		atomic_init(
			&bridge->response_rules[index].snapshot_initialized, 0);
		atomic_init(
			&bridge->response_rules[index].body_length, 0);
		atomic_init(
			&bridge->response_rules[index].generation, 0);
		for (size_t byte = 0;
		     byte < KIKI_NODE_RESPONSE_BODY_CAPACITY; byte++)
			atomic_init(
				&bridge->response_rules[index].body[byte], 0);
	}
	return bridge;
}

void kiki_node_bridge_destroy(kiki_node_bridge_t *bridge)
{
	free(bridge);
}

int kiki_node_bridge_has_claims(const kiki_node_bridge_t *bridge)
{
	return bridge && bridge->claim_count != 0;
}

int kiki_node_bridge_has_pending_host_request(const kiki_node_bridge_t *bridge)
{
	if (!bridge || !bridge->has_wait_for_host)
		return 0;
	uint64_t acknowledged = atomic_load_explicit(
		&bridge->acknowledged_sequence, memory_order_acquire);
	for (size_t index = 0; index < KIKI_NODE_ADDRESS_COUNT; index++) {
		if (!bridge->claims[index].wait_for_host)
			continue;
		if (atomic_load_explicit(
			    &bridge->claims[index].pending_sequence,
			    memory_order_acquire) > acknowledged)
			return 1;
	}
	return 0;
}

int32_t kiki_node_bridge_configure_board(
	kiki_node_bridge_t *bridge,
	const kiki_node_board_config_t *config,
	const char **error)
{
	if (error)
		*error = NULL;
	if (!bridge || !config ||
	    config->struct_size < sizeof(*config) ||
	    config->config_version != KIKI_NODE_BOARD_CONFIG_VERSION)
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"invalid custom node-board configuration");
	if (bridge->sealed)
		return bridge_error(
			error, KIKI_STATUS_INVALID_STATE,
			"custom node-board claims are immutable after runtime start");
	if (config->node == 0 || config->node >= KIKI_NODE_ADDRESS_COUNT)
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"custom node-board address must be in the range 1..127");
	if (config->flags != KIKI_NODE_BOARD_FLAG_OBSERVATION &&
	    config->flags != KIKI_NODE_BOARD_FLAG_EXTERNAL_OWNER &&
	    config->flags != (KIKI_NODE_BOARD_FLAG_EXTERNAL_OWNER |
	                      KIKI_NODE_BOARD_FLAG_WAIT_FOR_HOST))
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"custom node-board policy must be observation, external owner, "
			"or external owner with host ordering");
	if (mask_is_empty(config->capture_commands))
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"custom node-board capture mask must not be empty");
	if (bridge->claims[config->node].configured)
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"custom node-board address is already claimed");
	for (size_t index = 0; index < KIKI_NODE_COMMAND_MASK_WORDS; index++)
		if ((config->suppress_commands[index] &
		     ~config->capture_commands[index]) != 0)
			return bridge_error(
				error, KIKI_STATUS_INVALID_ARGUMENT,
				"custom node-board suppression must be a capture subset");
	if (config->flags == KIKI_NODE_BOARD_FLAG_OBSERVATION &&
	    !mask_is_empty(config->suppress_commands))
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"observation-only node boards cannot suppress built-in handling");
	if ((config->flags & KIKI_NODE_BOARD_FLAG_EXTERNAL_OWNER) != 0 &&
	    !profile_slot(bridge->profile, config->node))
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"externally-owned node board is absent from the machine profile");

	kiki_node_claim_t *claim = &bridge->claims[config->node];
	claim->configured = 1;
	claim->flags = config->flags & ~KIKI_NODE_BOARD_FLAG_WAIT_FOR_HOST;
	claim->wait_for_host =
		(config->flags & KIKI_NODE_BOARD_FLAG_WAIT_FOR_HOST) != 0;
	if (claim->wait_for_host)
		bridge->has_wait_for_host = 1;
	memcpy(
		claim->capture_commands, config->capture_commands,
		sizeof(claim->capture_commands));
	memcpy(
		claim->suppress_commands, config->suppress_commands,
		sizeof(claim->suppress_commands));
	bridge->claim_count++;
	return KIKI_STATUS_OK;
}

int32_t kiki_node_bridge_configure_response_rule(
	kiki_node_bridge_t *bridge,
	const kiki_node_response_rule_t *rule,
	uint32_t *rule_id,
	const char **error)
{
	if (error)
		*error = NULL;
	if (!bridge || !rule || !rule_id ||
	    rule->struct_size < sizeof(*rule) ||
	    rule->rule_version != KIKI_NODE_RESPONSE_RULE_VERSION ||
	    rule->node == 0 || rule->node >= KIKI_NODE_ADDRESS_COUNT ||
	    rule->command > UINT8_MAX ||
	    rule->selector_length > KIKI_NODE_RESPONSE_SELECTOR_CAPACITY ||
	    rule->selector_offset > SPIKE2_UART_REQUEST_CAPACITY ||
	    rule->selector_length >
		    SPIKE2_UART_REQUEST_CAPACITY - rule->selector_offset)
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"invalid custom node response rule");
	*rule_id = 0;
	if (bridge->sealed)
		return bridge_error(
			error, KIKI_STATUS_INVALID_STATE,
			"custom node response rules are immutable after runtime start");
	if (bridge->response_rule_count >= KIKI_NODE_RESPONSE_RULE_CAPACITY)
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"custom node response rule capacity is exhausted");
	kiki_node_claim_t *claim = &bridge->claims[rule->node];
	if (!claim->configured ||
	    claim->flags != KIKI_NODE_BOARD_FLAG_EXTERNAL_OWNER ||
	    !command_selected(claim->capture_commands, (uint8_t)rule->command) ||
	    !profile_slot(bridge->profile, rule->node))
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"custom node response requires a captured external-owner command");
	uint32_t specificity = selector_specificity(rule);
	if (rule->selector_length != 0 && specificity == 0)
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"custom node response selector mask must constrain at least one bit");
	for (uint32_t index = 0; index < bridge->response_rule_count; index++) {
		const kiki_node_response_rule_entry_t *existing =
			&bridge->response_rules[index];
		if (existing->node == rule->node &&
		    existing->command == rule->command &&
		    existing->specificity == specificity &&
		    selector_domains_overlap(existing, rule))
			return bridge_error(
				error, KIKI_STATUS_INVALID_ARGUMENT,
				"equal-specificity custom node response rules overlap");
	}

	kiki_node_response_rule_entry_t *destination =
		&bridge->response_rules[bridge->response_rule_count];
	destination->node = rule->node;
	destination->command = rule->command;
	destination->selector_offset = rule->selector_offset;
	destination->selector_length = rule->selector_length;
	destination->specificity = specificity;
	memcpy(
		destination->selector_mask, rule->selector_mask,
		sizeof(destination->selector_mask));
	memcpy(
		destination->selector_value, rule->selector_value,
		sizeof(destination->selector_value));
	bridge->response_rule_count++;
	*rule_id = bridge->response_rule_count;
	return KIKI_STATUS_OK;
}

int32_t kiki_node_bridge_set_response(
	kiki_node_bridge_t *bridge,
	const kiki_node_response_t *response,
	const char **error)
{
	if (error)
		*error = NULL;
	if (!bridge || !response ||
	    response->struct_size < sizeof(*response) ||
	    response->response_version != KIKI_NODE_RESPONSE_VERSION ||
	    response->rule_id == 0 ||
	    response->rule_id > bridge->response_rule_count ||
	    response->body_length > KIKI_NODE_RESPONSE_BODY_CAPACITY)
		return bridge_error(
			error, KIKI_STATUS_INVALID_ARGUMENT,
			"invalid custom node response snapshot");
	kiki_node_response_rule_entry_t *rule =
		&bridge->response_rules[response->rule_id - 1u];
	uint32_t sequence = atomic_load_explicit(
		&rule->snapshot_sequence, memory_order_relaxed);
	atomic_store_explicit(
		&rule->snapshot_sequence, sequence + 1u, memory_order_release);
	atomic_thread_fence(memory_order_release);
	atomic_store_explicit(
		&rule->body_length, response->body_length,
		memory_order_relaxed);
	atomic_store_explicit(
		&rule->generation, response->generation,
		memory_order_relaxed);
	for (uint32_t index = 0;
	     index < KIKI_NODE_RESPONSE_BODY_CAPACITY; index++)
		atomic_store_explicit(
			&rule->body[index],
			index < response->body_length
				? response->body[index] : 0,
			memory_order_relaxed);
	atomic_store_explicit(
		&rule->snapshot_initialized, 1u, memory_order_relaxed);
	atomic_store_explicit(
		&rule->snapshot_sequence, sequence + 2u, memory_order_release);
	return KIKI_STATUS_OK;
}

int32_t kiki_node_bridge_validate_start(
	const kiki_node_bridge_t *bridge, const char **error)
{
	if (error)
		*error = NULL;
	if (!bridge)
		return KIKI_STATUS_OK;
	for (uint32_t index = 0; index < bridge->response_rule_count; index++) {
		spike2_uart_node_route_t route;
		memset(&route, 0, sizeof(route));
		if (read_response_snapshot(
		        &bridge->response_rules[index], &route) != 0)
			return bridge_error(
				error, KIKI_STATUS_INVALID_STATE,
				"every custom node response rule needs an initialized snapshot");
	}
	return KIKI_STATUS_OK;
}

void kiki_node_bridge_seal(kiki_node_bridge_t *bridge)
{
	if (bridge)
		bridge->sealed = 1;
}

static int bridge_preflight(
	void *user, uint8_t node, uint8_t command)
{
	kiki_node_bridge_t *bridge = (kiki_node_bridge_t *)user;
	if (!bridge || node >= KIKI_NODE_ADDRESS_COUNT)
		return SPIKE2_UART_NODE_REQUEST_READY;
	const kiki_node_claim_t *claim = &bridge->claims[node];
	if (!claim->configured ||
	    claim->flags != KIKI_NODE_BOARD_FLAG_EXTERNAL_OWNER ||
	    !command_selected(claim->capture_commands, command))
		return SPIKE2_UART_NODE_REQUEST_READY;
	if (claim->wait_for_host &&
	    atomic_load_explicit(&claim->pending_sequence, memory_order_acquire) >
	    atomic_load_explicit(&bridge->acknowledged_sequence, memory_order_acquire))
		return SPIKE2_UART_NODE_REQUEST_WOULD_BLOCK;
	uint64_t head = atomic_load_explicit(
		&bridge->external.head, memory_order_acquire);
	uint64_t tail = atomic_load_explicit(
		&bridge->external.tail, memory_order_relaxed);
	return tail - head >= KIKI_NODE_EXTERNAL_REQUEST_CAPACITY
		? SPIKE2_UART_NODE_REQUEST_WOULD_BLOCK
		: SPIKE2_UART_NODE_REQUEST_READY;
}

static int publish_external(
	kiki_node_bridge_t *bridge,
	const kiki_node_request_entry_t *event)
{
	uint64_t tail = atomic_load_explicit(
		&bridge->external.tail, memory_order_relaxed);
	uint64_t head = atomic_load_explicit(
		&bridge->external.head, memory_order_acquire);
	if (tail - head >= KIKI_NODE_EXTERNAL_REQUEST_CAPACITY)
		return -1;
	bridge->external.entries[
		tail % KIKI_NODE_EXTERNAL_REQUEST_CAPACITY] = *event;
	atomic_store_explicit(
		&bridge->external.tail, tail + 1u, memory_order_release);
	return 0;
}

static void publish_observation(
	kiki_node_bridge_t *bridge,
	const kiki_node_request_entry_t *event)
{
	uint64_t tail = atomic_load_explicit(
		&bridge->observation.tail, memory_order_relaxed);
	uint64_t head = atomic_load_explicit(
		&bridge->observation.head, memory_order_acquire);
	if (tail - head >= KIKI_NODE_OBSERVATION_REQUEST_CAPACITY) {
		atomic_fetch_add_explicit(
			&bridge->observation_drops, 1u, memory_order_relaxed);
		atomic_store_explicit(
			&bridge->observation_resynchronization_required,
			1u, memory_order_release);
		return;
	}
	bridge->observation.entries[
		tail % KIKI_NODE_OBSERVATION_REQUEST_CAPACITY] = *event;
	atomic_store_explicit(
		&bridge->observation.tail, tail + 1u, memory_order_release);
}

static int bridge_route(
	void *user,
	const uint8_t *request,
	size_t request_length,
	uint8_t node,
	uint32_t role,
	uint8_t command,
	uint8_t response_size,
	spike2_uart_node_route_t *route)
{
	kiki_node_bridge_t *bridge = (kiki_node_bridge_t *)user;
	if (!bridge || !request || !route ||
	    node >= KIKI_NODE_ADDRESS_COUNT ||
	    request_length > SPIKE2_UART_REQUEST_CAPACITY)
		return 0;
	const kiki_node_claim_t *claim = &bridge->claims[node];
	if (!claim->configured ||
	    !command_selected(claim->capture_commands, command))
		return 0;

	route->suppress = command_selected(
		claim->suppress_commands, command);
	if (response_size >= 2 &&
	    claim->flags == KIKI_NODE_BOARD_FLAG_EXTERNAL_OWNER) {
		kiki_node_response_rule_entry_t *rule =
			matching_response_rule(
				bridge, node, command, request, request_length);
		if (rule &&
		    read_response_snapshot(rule, route) == 0)
			route->response_rule_id = (uint32_t)(
				rule - bridge->response_rules) + 1u;
	}

	kiki_node_request_entry_t event;
	memset(&event, 0, sizeof(event));
	event.sequence = atomic_fetch_add_explicit(
		&bridge->next_sequence, 1u, memory_order_relaxed) + 1u;
	event.transport_epoch = atomic_load_explicit(
		&bridge->transport_epoch, memory_order_acquire);
	event.node = node;
	event.role = role;
	event.command = command;
	event.response_size = response_size;
	event.flags = claim->flags;
	event.request_length = (uint32_t)request_length;
	event.response_rule_id = route->response_rule_id;
	event.response_generation = route->response_generation;
	memcpy(event.request, request, request_length);
	if (claim->flags == KIKI_NODE_BOARD_FLAG_EXTERNAL_OWNER) {
		if (publish_external(bridge, &event) != 0)
			return SPIKE2_UART_NODE_REQUEST_WOULD_BLOCK;
		if (claim->wait_for_host && route->suppress)
			atomic_store_explicit(
				&bridge->claims[node].pending_sequence,
				event.sequence, memory_order_release);
	} else {
		publish_observation(bridge, &event);
	}

	return SPIKE2_UART_NODE_REQUEST_READY;
}

static void bridge_note_blocked(
	void *user, uint64_t blocked_nanoseconds)
{
	kiki_node_bridge_t *bridge = (kiki_node_bridge_t *)user;
	if (!bridge)
		return;
	atomic_fetch_add_explicit(
		&bridge->blocked_writer_count, 1u, memory_order_relaxed);
	atomic_fetch_add_explicit(
		&bridge->blocked_writer_time_ns,
		blocked_nanoseconds, memory_order_relaxed);
}

static void bridge_reset(void *user)
{
	kiki_node_bridge_t *bridge = (kiki_node_bridge_t *)user;
	if (!bridge)
		return;
	/* The host load/start lifecycle serializes reset with host polling. Keep
	 * next_sequence monotonic: after reset, a new pending sequence must exceed
	 * every acknowledgement from the previous transport epoch. */
	bridge->last_polled_sequence = 0;
	atomic_store_explicit(&bridge->acknowledged_sequence, 0, memory_order_release);
	for (size_t index = 0; index < KIKI_NODE_ADDRESS_COUNT; index++)
		atomic_store_explicit(
			&bridge->claims[index].pending_sequence, 0, memory_order_release);
	atomic_store_explicit(&bridge->external.head, 0, memory_order_relaxed);
	atomic_store_explicit(&bridge->external.tail, 0, memory_order_release);
	atomic_store_explicit(
		&bridge->observation.head, 0, memory_order_relaxed);
	atomic_store_explicit(
		&bridge->observation.tail, 0, memory_order_release);
	atomic_store_explicit(
		&bridge->observation_drops, 0, memory_order_relaxed);
	atomic_store_explicit(
		&bridge->blocked_writer_count, 0, memory_order_relaxed);
	atomic_store_explicit(
		&bridge->blocked_writer_time_ns, 0, memory_order_relaxed);
	atomic_store_explicit(
		&bridge->observation_resynchronization_required,
		0, memory_order_release);
	uint64_t epoch = atomic_fetch_add_explicit(
		&bridge->transport_epoch, 1u, memory_order_acq_rel) + 1u;
	if (epoch == 0)
		atomic_store_explicit(
			&bridge->transport_epoch, 1u, memory_order_release);
}

void kiki_node_bridge_bind_uart(
	kiki_node_bridge_t *bridge, spike2_uart_config_t *config)
{
	if (!config)
		return;
	config->node_request_user = bridge;
	config->node_request_preflight = bridge ? bridge_preflight : NULL;
	config->node_request_route = bridge ? bridge_route : NULL;
	config->node_request_blocked = bridge ? bridge_note_blocked : NULL;
	config->node_request_reset = bridge ? bridge_reset : NULL;
}

static const kiki_node_request_entry_t *peek_external(
	const kiki_node_bridge_t *bridge, uint64_t *head)
{
	*head = atomic_load_explicit(
		&bridge->external.head, memory_order_relaxed);
	uint64_t tail = atomic_load_explicit(
		&bridge->external.tail, memory_order_acquire);
	if (*head == tail)
		return NULL;
	return &bridge->external.entries[
		*head % KIKI_NODE_EXTERNAL_REQUEST_CAPACITY];
}

static const kiki_node_request_entry_t *peek_observation(
	const kiki_node_bridge_t *bridge, uint64_t *head)
{
	*head = atomic_load_explicit(
		&bridge->observation.head, memory_order_relaxed);
	uint64_t tail = atomic_load_explicit(
		&bridge->observation.tail, memory_order_acquire);
	if (*head == tail)
		return NULL;
	return &bridge->observation.entries[
		*head % KIKI_NODE_OBSERVATION_REQUEST_CAPACITY];
}

int32_t kiki_node_bridge_poll(
	kiki_node_bridge_t *bridge,
	kiki_node_request_t *requests,
	size_t request_capacity,
	uint8_t *request_bytes,
	size_t request_byte_capacity,
	size_t *request_count,
	size_t *request_bytes_written,
	int *external_requests_drained)
{
	if (!bridge || !requests || request_capacity == 0 ||
	    !request_bytes || !request_count || !request_bytes_written)
		return KIKI_STATUS_INVALID_ARGUMENT;
	*request_count = 0;
	*request_bytes_written = 0;
	if (request_byte_capacity < SPIKE2_UART_REQUEST_CAPACITY)
		return KIKI_STATUS_BUFFER_TOO_SMALL;
	if (external_requests_drained)
		*external_requests_drained = 0;
	/* Draining only copies the request: its host callback has not run yet.
	 * A subsequent poll is the host's acknowledgement that the prior batch
	 * and its response publications are complete. Wake a blocked writer even
	 * when there is no new event to drain in this call. */
	uint64_t acknowledged = atomic_exchange_explicit(
		&bridge->acknowledged_sequence, bridge->last_polled_sequence,
		memory_order_acq_rel);
	if (external_requests_drained && acknowledged != bridge->last_polled_sequence)
		*external_requests_drained = 1;
	while (*request_count < request_capacity) {
		uint64_t external_head = 0;
		uint64_t observation_head = 0;
		const kiki_node_request_entry_t *external =
			peek_external(bridge, &external_head);
		const kiki_node_request_entry_t *observation =
			peek_observation(bridge, &observation_head);
		const kiki_node_request_entry_t *source = NULL;
		int take_external = 0;
		if (external && (!observation ||
		    external->sequence < observation->sequence)) {
			source = external;
			take_external = 1;
		} else if (observation) {
			source = observation;
		}
		if (!source)
			break;
		if (source->request_length >
		    request_byte_capacity - *request_bytes_written)
			break;

		kiki_node_request_t *destination =
			&requests[*request_count];
		memset(destination, 0, sizeof(*destination));
		destination->struct_size = sizeof(*destination);
		destination->request_version = KIKI_NODE_REQUEST_VERSION;
		destination->sequence = source->sequence;
		destination->transport_epoch = source->transport_epoch;
		destination->node = source->node;
		destination->role = source->role;
		destination->command = source->command;
		destination->response_size = source->response_size;
		destination->flags = source->flags;
		destination->request_offset =
			(uint32_t)*request_bytes_written;
		destination->request_length = source->request_length;
		destination->response_rule_id = source->response_rule_id;
		destination->response_generation =
			source->response_generation;
		memcpy(
			request_bytes + *request_bytes_written,
			source->request, source->request_length);
		*request_bytes_written += source->request_length;
		(*request_count)++;
		if (take_external) {
			bridge->last_polled_sequence = source->sequence;
			atomic_store_explicit(
				&bridge->external.head,
				external_head + 1u, memory_order_release);
			if (external_requests_drained)
				*external_requests_drained = 1;
		} else {
			atomic_store_explicit(
				&bridge->observation.head,
				observation_head + 1u, memory_order_release);
		}
	}
	return KIKI_STATUS_OK;
}

void kiki_node_bridge_get_stats(
	const kiki_node_bridge_t *bridge, kiki_node_io_stats_t *stats)
{
	if (!stats)
		return;
	uint32_t struct_size = stats->struct_size;
	memset(stats, 0, sizeof(*stats));
	stats->struct_size = struct_size;
	stats->stats_version = KIKI_NODE_IO_STATS_VERSION;
	if (!bridge)
		return;
	uint64_t external_head = atomic_load_explicit(
		&bridge->external.head, memory_order_acquire);
	uint64_t external_tail = atomic_load_explicit(
		&bridge->external.tail, memory_order_acquire);
	uint64_t observation_head = atomic_load_explicit(
		&bridge->observation.head, memory_order_acquire);
	uint64_t observation_tail = atomic_load_explicit(
		&bridge->observation.tail, memory_order_acquire);
	stats->pending_external_requests =
		(uint32_t)(external_tail - external_head);
	stats->pending_observation_requests =
		(uint32_t)(observation_tail - observation_head);
	stats->observation_drops = atomic_load_explicit(
		&bridge->observation_drops, memory_order_relaxed);
	stats->blocked_writer_count = atomic_load_explicit(
		&bridge->blocked_writer_count, memory_order_relaxed);
	stats->blocked_writer_time_ns = atomic_load_explicit(
		&bridge->blocked_writer_time_ns, memory_order_relaxed);
	stats->transport_epoch = atomic_load_explicit(
		&bridge->transport_epoch, memory_order_acquire);
	stats->observation_resynchronization_required =
		atomic_load_explicit(
			&bridge->observation_resynchronization_required,
			memory_order_acquire);
}
