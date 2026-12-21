#include "platforms/spike/kernel/spike2_input.h"
#include "host/host_spin.h"

#include <stddef.h>
#include <string.h>

static const machine_switch_t *find_switch_named(
	const spike2_input_t *input, const char *name)
{
	if (!input || !input->profile || !input->profile->switches || !name)
		return NULL;
	for (size_t index = 0; index < input->profile->switch_count; ++index) {
		const machine_switch_t *item = &input->profile->switches[index];
		if (item->name && strcmp(item->name, name) == 0)
			return item;
	}
	return NULL;
}

static int parse_encoded_manual_id(const char *text, uint32_t *encoded)
{
	if (!text || !text[0] || !encoded)
		return -1;
	uint32_t value = 0;
	const char *cursor = text;
	uint32_t prefix = 0;
	if (*cursor == 'C' || *cursor == 'c') {
		prefix = SPIKE2_INPUT_MANUAL_ID_CABINET;
		++cursor;
	}
	if (!*cursor)
		return -1;
	for (; *cursor; ++cursor) {
		if (*cursor < '0' || *cursor > '9')
			return -1;
		uint32_t digit = (uint32_t)(*cursor - '0');
		if (value > (UINT32_MAX - digit) / 10u)
			return -1;
		value = value * 10u + digit;
	}
	if (prefix && (value == 0 || value >= SPIKE2_INPUT_MANUAL_ID_CABINET))
		return -1;
	*encoded = prefix | value;
	return 0;
}

static uint16_t find_wire(
	const spike2_input_t *input, uint32_t encoded_manual_id)
{
	if (!input)
		return SPIKE2_INPUT_UNMAPPED;
	uint32_t index =
		encoded_manual_id & ~SPIKE2_INPUT_MANUAL_ID_CABINET;
	if (encoded_manual_id & SPIKE2_INPUT_MANUAL_ID_CABINET)
		return index < SPIKE2_INPUT_CABINET_ID_COUNT
			? input->cabinet_wires[index] : SPIKE2_INPUT_UNMAPPED;
	return index < SPIKE2_INPUT_NUMERIC_ID_COUNT
		? input->numeric_wires[index] : SPIKE2_INPUT_UNMAPPED;
}

/* String IDs such as an accessory's T1 are profile identities, not numeric
 * aliases. Keep the indexed numeric/cabinet path and resolve other IDs only
 * on the string API, through the same admission and edge-queue machinery. */
static uint16_t find_string_wire(const spike2_input_t *input, const char *id)
{
	if (!input || !input->profile || !input->profile->switches || !id || !*id)
		return SPIKE2_INPUT_UNMAPPED;
	for (size_t index = 0; index < input->profile->switch_count; ++index) {
		const machine_switch_t *sw = &input->profile->switches[index];
		if (sw->manual_id && strcmp(sw->manual_id, id) == 0 &&
		    sw->channel < SPIKE2_INPUT_CHANNEL_COUNT && sw->bit_idx < 128)
			return (uint16_t)(((uint16_t)sw->channel << 8) | sw->bit_idx);
	}
	return SPIKE2_INPUT_UNMAPPED;
}

void spike2_input_init(
	spike2_input_t *input, const machine_profile_t *profile)
{
	if (!input)
		return;
	memset(input, 0, sizeof(*input));
	host_fast_lock_init(&input->scan_guard);
	input->profile = profile;
	for (uint32_t index = 0; index < SPIKE2_INPUT_NUMERIC_ID_COUNT; ++index)
		input->numeric_wires[index] = SPIKE2_INPUT_UNMAPPED;
	for (uint32_t index = 0; index < SPIKE2_INPUT_CABINET_ID_COUNT; ++index)
		input->cabinet_wires[index] = SPIKE2_INPUT_UNMAPPED;
	if (profile && profile->switches) {
		for (size_t index = 0; index < profile->switch_count; ++index) {
			const machine_switch_t *item = &profile->switches[index];
			if (item->channel <
				    MACHINE_SPIKE2_FEEDBACK_CHANNEL_COUNT &&
			    item->bit_idx <
				    MACHINE_SPIKE2_FEEDBACK_BITS_PER_CHANNEL) {
				uint8_t *target_state =
					&input->driver_feedback_target_state
						[item->channel][item->bit_idx];
				int valid_target =
					item->manual_id &&
					item->manual_id[0] == '\0' &&
					spike_switch_contains_ignore_case(item->name, "Virtual");
				*target_state =
					*target_state == 0 && valid_target ? 1 : 2;
			}
			uint32_t encoded = 0;
			if (item->channel >= SPIKE2_INPUT_CHANNEL_COUNT ||
			    item->bit_idx >= 128 ||
			    parse_encoded_manual_id(item->manual_id, &encoded) != 0)
				continue;
			uint16_t wire =
				(uint16_t)(((uint16_t)item->channel << 8) | item->bit_idx);
			uint32_t id = encoded & ~SPIKE2_INPUT_MANUAL_ID_CABINET;
			if ((encoded & SPIKE2_INPUT_MANUAL_ID_CABINET) &&
			    id < SPIKE2_INPUT_CABINET_ID_COUNT)
				input->cabinet_wires[id] = wire;
			else if (!(encoded & SPIKE2_INPUT_MANUAL_ID_CABINET) &&
			         id < SPIKE2_INPUT_NUMERIC_ID_COUNT)
				input->numeric_wires[id] = wire;
		}
	}
	for (uint32_t channel = 0; channel < SPIKE2_INPUT_CHANNEL_COUNT; ++channel) {
		for (uint32_t word = 0; word < SPIKE2_INPUT_WORDS_PER_CHANNEL; ++word) {
			atomic_init(&input->desired_closed[channel][word], 0);
			atomic_init(&input->visible_closed[channel][word], 0);
		}
		atomic_init(&input->service_changes[channel], 0);
		atomic_init(&input->serialized_scans[channel], 0);
		for (uint32_t bit = 0; bit < 128; ++bit) {
			atomic_init(&input->pending_transitions[channel][bit], 0);
			atomic_init(&input->setter_calls[channel][bit], 0);
			atomic_init(&input->changed_setter_calls[channel][bit], 0);
			atomic_init(&input->serialized_closed_scans[channel][bit], 0);
			atomic_init(&input->serialized_transitions[channel][bit], 0);
			atomic_init(&input->serialized_closed_runs[channel][bit], 0);
			atomic_init(&input->last_transition_scan[channel][bit], 0);
			atomic_init(&input->last_closed_scan[channel][bit], 0);
		}
	}
	for (uint32_t channel = 0;
	     channel < MACHINE_SPIKE2_FEEDBACK_CHANNEL_COUNT; ++channel) {
		for (uint32_t bit = 0;
		     bit < MACHINE_SPIKE2_FEEDBACK_BITS_PER_CHANNEL; ++bit) {
			atomic_init(
				&input->driver_feedback_release_ms[channel][bit], 0);
			atomic_init(
				&input->driver_feedback_busy[channel][bit], 0);
		}
	}
	atomic_init(&input->dropped_transitions, 0);
	spike2_input_reset(input);
}

static void reset_motor_positions(spike2_input_t *input);

void spike2_input_reset(spike2_input_t *input)
{
	if (!input)
		return;
	nodebus_service_scope_reset_feedback(&input->service_scope);
	host_fast_lock_init(&input->scan_guard);
	input->shield_motor_rearm_ms = 0;
	input->shark_motor_rearm_ms = 0;
	input->shark_motor_raised = 0;
	const machine_switch_t *shield_closed =
		find_switch_named(input, "Shield Motor Closed");
	input->shield_motor_closed = (uint8_t)(
		shield_closed &&
		spike_switch_closed_at_rest(input->profile, shield_closed));
	memset(
		input->stepper_first_move_sign, 0,
		sizeof(input->stepper_first_move_sign));
	memset(input->stepper_status_position, 0,
	       sizeof(input->stepper_status_position));
	memset(input->stepper_status_target, 0,
	       sizeof(input->stepper_status_target));
	memset(input->stepper_status_due_ms, 0,
	       sizeof(input->stepper_status_due_ms));
	memset(input->stepper_status_pending, 0,
	       sizeof(input->stepper_status_pending));
	input->stepper_status_now_ms = 0;
	memset(input->stepper_positions, 0, sizeof(input->stepper_positions));
	for (uint32_t channel = 0; channel < SPIKE2_INPUT_CHANNEL_COUNT; ++channel) {
		for (uint32_t word = 0; word < SPIKE2_INPUT_WORDS_PER_CHANNEL; ++word) {
			atomic_store_explicit(
				&input->desired_closed[channel][word], 0, memory_order_relaxed);
			atomic_store_explicit(
				&input->visible_closed[channel][word], 0, memory_order_relaxed);
		}
		atomic_store_explicit(&input->service_changes[channel], 0, memory_order_relaxed);
		atomic_store_explicit(
			&input->serialized_scans[channel], 0, memory_order_relaxed);
		for (uint32_t bit = 0; bit < 128; ++bit) {
			atomic_store_explicit(
				&input->pending_transitions[channel][bit], 0,
				memory_order_relaxed);
			atomic_store_explicit(
				&input->setter_calls[channel][bit], 0, memory_order_relaxed);
			atomic_store_explicit(
				&input->changed_setter_calls[channel][bit], 0,
				memory_order_relaxed);
			atomic_store_explicit(
				&input->serialized_closed_scans[channel][bit], 0,
				memory_order_relaxed);
			atomic_store_explicit(
				&input->serialized_transitions[channel][bit], 0,
				memory_order_relaxed);
			atomic_store_explicit(
				&input->serialized_closed_runs[channel][bit], 0,
				memory_order_relaxed);
			atomic_store_explicit(
				&input->last_transition_scan[channel][bit], 0,
				memory_order_relaxed);
			atomic_store_explicit(
				&input->last_closed_scan[channel][bit], 0,
				memory_order_relaxed);
		}
	}
	for (uint32_t channel = 0;
	     channel < MACHINE_SPIKE2_FEEDBACK_CHANNEL_COUNT; ++channel) {
		for (uint32_t bit = 0;
		     bit < MACHINE_SPIKE2_FEEDBACK_BITS_PER_CHANNEL; ++bit) {
			atomic_store_explicit(
				&input->driver_feedback_release_ms[channel][bit], 0,
				memory_order_relaxed);
			atomic_store_explicit(
				&input->driver_feedback_busy[channel][bit], 0,
				memory_order_relaxed);
		}
	}
	atomic_store_explicit(
		&input->dropped_transitions, 0, memory_order_relaxed);
	if (!input->profile || !input->profile->switches)
		return;
	for (size_t index = 0; index < input->profile->switch_count; ++index) {
		const machine_switch_t *item = &input->profile->switches[index];
		if (item->channel >= SPIKE2_INPUT_CHANNEL_COUNT || item->bit_idx >= 128 ||
		    !spike_switch_closed_at_rest(input->profile, item))
			continue;
		uint32_t word = item->bit_idx >> 5;
		uint32_t mask = UINT32_C(1) << (item->bit_idx & 31u);
		atomic_fetch_or_explicit(
			&input->desired_closed[item->channel][word], mask,
			memory_order_relaxed);
		atomic_fetch_or_explicit(
			&input->visible_closed[item->channel][word], mask,
			memory_order_relaxed);
	}
	reset_motor_positions(input);
}

int spike2_input_set_switch(
	spike2_input_t *input, uint32_t encoded_manual_id, int closed)
{
	return spike2_input_set_switch_with_result(
		input, encoded_manual_id, closed, NULL);
}

static int set_wire_with_result(
	spike2_input_t *input, uint8_t channel, uint8_t bit, int closed,
	spike2_input_set_result_t *result)
{
	if (!input || channel >= SPIKE2_INPUT_CHANNEL_COUNT || bit >= 128)
		return -1;
	if (result) {
		result->channel = channel;
		result->bit_index = bit;
		result->changed = 0;
	}
	uint32_t word = bit >> 5;
	uint32_t mask = UINT32_C(1) << (bit & 31u);
	atomic_fetch_add_explicit(
		&input->setter_calls[channel][bit], 1, memory_order_relaxed);
	atomic_uint_least32_t *desired =
		&input->desired_closed[channel][word];
	int changed = 0;
	if (closed) {
		uint_least32_t previous = atomic_fetch_or_explicit(
			desired, mask, memory_order_acq_rel);
		changed = (previous & mask) == 0;
	} else {
		uint_least32_t previous = atomic_fetch_and_explicit(
			desired, ~mask, memory_order_acq_rel);
		changed = (previous & mask) != 0;
	}
	if (changed) {
		if (result)
			result->changed = 1;
		atomic_fetch_add_explicit(
			&input->changed_setter_calls[channel][bit], 1,
			memory_order_relaxed);
		atomic_uint_least32_t *pending =
			&input->pending_transitions[channel][bit];
		uint_least32_t count = atomic_load_explicit(
			pending, memory_order_relaxed);
		for (;;) {
			uint_least32_t replacement = count < SPIKE2_INPUT_PENDING_MAX
				? count + 1 : SPIKE2_INPUT_PENDING_MAX - 1;
			if (atomic_compare_exchange_weak_explicit(
				pending, &count, replacement,
				memory_order_release, memory_order_relaxed)) {
				if (replacement < count) {
					/* Collapse an even pair at saturation. The final level and
					 * transition parity remain correct instead of leaving a switch
					 * stuck when overload eventually drains. */
					atomic_fetch_add_explicit(
						&input->dropped_transitions, 2,
						memory_order_relaxed);
				}
				break;
			}
		}
		if (bit < 64)
			atomic_fetch_or_explicit(&input->service_changes[channel],
				UINT64_C(1) << bit, memory_order_release);
	}
	return 0;
}

static void lock_scan_guard(spike2_input_t *input);
static void unlock_scan_guard(spike2_input_t *input);

static int motor_position_row_valid(const machine_motor_position_feedback_t *row);
static size_t motor_position_rows(const spike2_input_t *input);

static int motor_owns_wire(const spike2_input_t *input, uint8_t channel, uint8_t bit)
{
	for (size_t i = 0; i < motor_position_rows(input); ++i) {
		const machine_motor_position_feedback_t *row = &input->profile->motor_position_feedback[i];
		if (!motor_position_row_valid(row) || row->switch_channel != channel) continue;
		for (size_t j = 0; j < row->position_count; ++j)
			if (row->position_bits[j] == bit) return 1;
	}
	return 0;
}

static void unchanged_wire_result(spike2_input_set_result_t *result, uint16_t wire)
{
	if (result) {
		result->channel = (uint8_t)(wire >> 8);
		result->bit_index = (uint8_t)wire;
		result->changed = 0;
	}
}

static int set_switch_wire_with_result(
	spike2_input_t *input, uint16_t wire, int closed,
	spike2_input_set_result_t *result)
{
	if (wire == SPIKE2_INPUT_UNMAPPED)
		return -1;
	uint8_t channel = (uint8_t)(wire >> 8), bit = (uint8_t)wire;
	if (motor_owns_wire(input, channel, bit)) {
		unchanged_wire_result(result, wire);
		return 0;
	}
	uint64_t now_ms = UINT64_MAX;
	if (!nodebus_service_scope_enter(&input->service_scope, &now_ms, 1)) {
		nodebus_service_scope_leave(&input->service_scope);
		return SPIKE2_INPUT_RETRY;
	}
	lock_scan_guard(input);
	if (input->admission && bit < 64 &&
	    !input->admission(channel, UINT64_C(1) << bit,
	        closed ? UINT64_C(1) << bit : 0, now_ms, input->admission_user)) {
		unlock_scan_guard(input);
		nodebus_service_scope_leave(&input->service_scope);
		return SPIKE2_INPUT_RETRY;
	}
	int status = set_wire_with_result(input, channel, bit, closed, result);
	unlock_scan_guard(input);
	nodebus_service_scope_leave(&input->service_scope);
	return status;
}

int spike2_input_set_switch_with_result(
	spike2_input_t *input, uint32_t encoded_manual_id, int closed,
	spike2_input_set_result_t *result)
{
	return set_switch_wire_with_result(
		input, find_wire(input, encoded_manual_id), closed, result);
}

static void lock_scan_guard(spike2_input_t *input)
{
	host_fast_lock(&input->scan_guard);
}

static void unlock_scan_guard(spike2_input_t *input)
{
	host_fast_unlock(&input->scan_guard);
}

static uint16_t sensor_word(spike2_input_t *input, uint8_t node, uint8_t base,
	int consume)
{
	if (!input || node >= SPIKE2_INPUT_CHANNEL_COUNT || base > 116)
		return 0x800;
	uint16_t value = 0;
	lock_scan_guard(input);
	for (unsigned offset = 0; offset < 12; ++offset) {
		unsigned bit = base + offset, word = bit / 32;
		uint32_t mask = UINT32_C(1) << (bit % 32);
		uint32_t desired = atomic_load_explicit(
			&input->desired_closed[node][word], memory_order_relaxed);
		if (!(desired & mask)) value |= (uint16_t)(1u << offset);
		if (!consume) continue;
		/* These twelve bits encode a level, not twelve independent pulses.
		 * Replaying their edge queues can manufacture words never published. */
		atomic_store_explicit(&input->pending_transitions[node][bit], 0,
			memory_order_relaxed);
		if (desired & mask)
			atomic_fetch_or_explicit(&input->visible_closed[node][word], mask,
				memory_order_relaxed);
		else
			atomic_fetch_and_explicit(&input->visible_closed[node][word], ~mask,
				memory_order_relaxed);
	}
	unlock_scan_guard(input);
	return value;
}

uint16_t spike2_input_sample_sensor(spike2_input_t *input, uint8_t node, uint8_t base)
{
	return sensor_word(input, node, base, 1);
}

uint16_t spike2_input_observe_sensor(spike2_input_t *input, uint8_t node, uint8_t base)
{
	return sensor_word(input, node, base, 0);
}

int spike2_input_set_switch_batch(
	spike2_input_t *input, const spike2_input_switch_state_t *states,
	size_t count, spike2_input_set_result_t *results)
{
	uint16_t wires[SPIKE2_INPUT_BATCH_MAX];
	if (!input || !states || count == 0 ||
	    count > SPIKE2_INPUT_BATCH_MAX)
		return -1;
	for (size_t index = 0; index < count; ++index) {
		if (states[index].closed != 0 && states[index].closed != 1)
			return -1;
		wires[index] = find_wire(input, states[index].encoded_manual_id);
		if (wires[index] == SPIKE2_INPUT_UNMAPPED)
			return -1;
		if (index != 0 &&
		    (wires[index] >> 8) != (wires[0] >> 8))
			return -1;
		for (size_t previous = 0; previous < index; ++previous)
			if (wires[previous] == wires[index])
				return -1;
	}

	uint64_t mask = 0, levels = 0;
	for (size_t index = 0; index < count; ++index) {
		unsigned bit = (uint8_t)wires[index];
		if (motor_owns_wire(input, (uint8_t)(wires[index] >> 8), (uint8_t)bit)) continue;
		if (bit >= 64) continue;
		mask |= UINT64_C(1) << bit;
		if (states[index].closed) levels |= UINT64_C(1) << bit;
	}
	uint64_t now_ms = UINT64_MAX;
	if (!nodebus_service_scope_enter(&input->service_scope, &now_ms, 1)) {
		nodebus_service_scope_leave(&input->service_scope);
		return SPIKE2_INPUT_RETRY;
	}
	lock_scan_guard(input);
	if (input->admission && mask && !input->admission((uint8_t)(wires[0] >> 8),
	        mask, levels, now_ms, input->admission_user)) {
		unlock_scan_guard(input);
		nodebus_service_scope_leave(&input->service_scope);
		return SPIKE2_INPUT_RETRY;
	}
	for (size_t index = 0; index < count; ++index) {
		if (motor_owns_wire(input, (uint8_t)(wires[index] >> 8), (uint8_t)wires[index])) {
			unchanged_wire_result(results ? &results[index] : NULL, wires[index]);
			continue;
		}
		(void)set_wire_with_result(
			input, (uint8_t)(wires[index] >> 8),
			(uint8_t)wires[index], states[index].closed,
			results ? &results[index] : NULL);
	}
	unlock_scan_guard(input);
	nodebus_service_scope_leave(&input->service_scope);
	return 0;
}

int spike2_input_set_switch_id(
	spike2_input_t *input, const char *manual_id, int closed)
{
	return spike2_input_set_switch_id_with_result(
		input, manual_id, closed, NULL);
}

int spike2_input_set_switch_id_with_result(
	spike2_input_t *input, const char *manual_id, int closed,
	spike2_input_set_result_t *result)
{
	uint32_t encoded_manual_id = 0;
	if (parse_encoded_manual_id(manual_id, &encoded_manual_id) != 0)
		return set_switch_wire_with_result(
			input, find_string_wire(input, manual_id), closed, result);
	return spike2_input_set_switch_with_result(
		input, encoded_manual_id, closed, result);
}

uint64_t spike2_input_dropped_transitions(const spike2_input_t *input)
{
	return input ? (uint64_t)atomic_load_explicit(
		&input->dropped_transitions, memory_order_relaxed) : 0;
}

int spike2_input_wire_visible_closed(
	const spike2_input_t *input, uint8_t channel, uint8_t bit)
{
	if (!input || channel >= SPIKE2_INPUT_CHANNEL_COUNT ||
	    (uint32_t)(bit >> 5) >= SPIKE2_INPUT_WORDS_PER_CHANNEL)
		return -1;
	uint32_t mask = UINT32_C(1) << (bit & 31u);
	return (atomic_load_explicit(
		&input->visible_closed[channel][bit >> 5], memory_order_relaxed) &
		mask) != 0;
}

static int get_wire_diagnostics(
	const spike2_input_t *input, uint16_t wire, uint32_t encoded_manual_id,
	spike2_input_diagnostics_t *diagnostics)
{
	if (wire == SPIKE2_INPUT_UNMAPPED || !diagnostics)
		return -1;
	uint8_t channel = (uint8_t)(wire >> 8);
	uint8_t bit = (uint8_t)wire;
	uint32_t word = bit >> 5;
	uint32_t mask = UINT32_C(1) << (bit & 31u);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->encoded_manual_id = encoded_manual_id;
	diagnostics->channel = channel;
	diagnostics->bit_index = bit;
	diagnostics->desired_closed =
		(atomic_load_explicit(
			&input->desired_closed[channel][word], memory_order_relaxed) & mask)
		!= 0;
	diagnostics->visible_closed =
		(atomic_load_explicit(
			&input->visible_closed[channel][word], memory_order_relaxed) & mask)
		!= 0;
	diagnostics->pending_transitions = (uint32_t)atomic_load_explicit(
		&input->pending_transitions[channel][bit], memory_order_relaxed);
	diagnostics->setter_calls = (uint64_t)atomic_load_explicit(
		&input->setter_calls[channel][bit], memory_order_relaxed);
	diagnostics->changed_setter_calls = (uint64_t)atomic_load_explicit(
		&input->changed_setter_calls[channel][bit], memory_order_relaxed);
	diagnostics->serialized_scans = (uint64_t)atomic_load_explicit(
		&input->serialized_scans[channel], memory_order_relaxed);
	diagnostics->serialized_closed_scans = (uint64_t)atomic_load_explicit(
		&input->serialized_closed_scans[channel][bit], memory_order_relaxed);
	diagnostics->serialized_transitions = (uint64_t)atomic_load_explicit(
		&input->serialized_transitions[channel][bit], memory_order_relaxed);
	diagnostics->serialized_closed_runs = (uint64_t)atomic_load_explicit(
		&input->serialized_closed_runs[channel][bit], memory_order_relaxed);
	diagnostics->last_transition_scan = (uint64_t)atomic_load_explicit(
		&input->last_transition_scan[channel][bit], memory_order_relaxed);
	diagnostics->last_closed_scan = (uint64_t)atomic_load_explicit(
		&input->last_closed_scan[channel][bit], memory_order_relaxed);
	return 0;
}

int spike2_input_get_diagnostics(
	const spike2_input_t *input, uint32_t encoded_manual_id,
	spike2_input_diagnostics_t *diagnostics)
{
	return get_wire_diagnostics(input, find_wire(input, encoded_manual_id),
		encoded_manual_id, diagnostics);
}

int spike2_input_get_diagnostics_id(
	const spike2_input_t *input, const char *manual_id,
	spike2_input_diagnostics_t *diagnostics)
{
	uint32_t encoded_manual_id = 0;
	if (parse_encoded_manual_id(manual_id, &encoded_manual_id) != 0)
		return get_wire_diagnostics(input, find_string_wire(input, manual_id),
			UINT32_MAX, diagnostics);
	return spike2_input_get_diagnostics(input, encoded_manual_id, diagnostics);
}

static const machine_stepper_feedback_t *find_stepper_feedback(
	const spike2_input_t *input, uint8_t node, uint8_t stepper_index)
{
	if (!input || !input->profile || !input->profile->stepper_feedback)
		return NULL;
	for (size_t index = 0;
	     index < input->profile->stepper_feedback_count; ++index) {
		const machine_stepper_feedback_t *feedback =
			&input->profile->stepper_feedback[index];
		if (feedback->slot == node &&
		    feedback->stepper_index == stepper_index)
			return feedback;
	}
	return NULL;
}

int spike2_input_set_controller_notification(
	spike2_input_t *input, uint8_t channel, uint8_t bit, int closed)
{
	if (!input || !input->profile || !input->profile->switches)
		return -1;
	const machine_switch_t *match = NULL;
	for (size_t i = 0; i < input->profile->switch_count; ++i) {
		const machine_switch_t *row = &input->profile->switches[i];
		if (row->channel != channel || row->bit_idx != bit)
			continue;
		if (match || (row->manual_id && row->manual_id[0]))
			return -1;
		match = row;
	}
	return match ? set_wire_with_result(input, channel, bit, closed, NULL) : -1;
}

static void set_feedback_switch(
	spike2_input_t *input, uint8_t channel, uint8_t bit, int closed)
{
	if (channel == UINT8_MAX || bit == UINT8_MAX)
		return;
	(void)set_wire_with_result(input, channel, bit, closed, NULL);
}

static const machine_stepper_status_t *find_stepper_status(
	const spike2_input_t *input, uint8_t node, uint8_t stepper_index)
{
	if (!input || !input->profile || !input->profile->stepper_status ||
	    node >= SPIKE2_INPUT_CHANNEL_COUNT ||
	    stepper_index >= SPIKE2_INPUT_STEPPER_CHANNEL_COUNT)
		return NULL;
	for (size_t index = 0; index < input->profile->stepper_status_count;
	     ++index) {
		const machine_stepper_status_t *status =
			&input->profile->stepper_status[index];
		if (status->slot == node && status->stepper_index == stepper_index)
			return status;
	}
	return NULL;
}

/* A status-reporting channel starts a command: both motion wires open now
 * and the completion is scheduled settle_ms after the last tick's clock. The
 * target is where the mechanism will be when it reports done. */
static void stepper_status_begin(
	spike2_input_t *input, const machine_stepper_status_t *status,
	int32_t target)
{
	set_feedback_switch(
		input, status->at_destination_channel,
		status->at_destination_bit, 0);
	set_feedback_switch(
		input, status->stopped_channel, status->stopped_bit, 0);
	input->stepper_status_target[status->slot][status->stepper_index] =
		target;
	input->stepper_status_due_ms[status->slot][status->stepper_index] =
		input->stepper_status_now_ms + status->settle_ms;
	input->stepper_status_pending[status->slot][status->stepper_index] = 1;
}

static int32_t stepper_status_wrap(
	const machine_stepper_status_t *status, int32_t position)
{
	if (!status->steps_per_revolution)
		return position;
	int32_t revolution = status->steps_per_revolution;
	position %= revolution;
	if (position < 0)
		position += revolution;
	return position;
}

static const machine_stepper_position_t *find_stepper_position(
	const spike2_input_t *input, uint8_t node, uint8_t index)
{
	if (!input || !input->profile || !input->profile->stepper_positions ||
	    node >= SPIKE2_INPUT_CHANNEL_COUNT ||
	    index >= SPIKE2_INPUT_STEPPER_CHANNEL_COUNT)
		return NULL;
	for (size_t i = 0; i < input->profile->stepper_position_count; ++i) {
		const machine_stepper_position_t *axis =
			&input->profile->stepper_positions[i];
		if (axis->slot == node && axis->stepper_index == index &&
		    axis->minimum_steps <= 0 && axis->maximum_steps >= 0 &&
		    axis->minimum_steps < axis->maximum_steps &&
		    axis->steps_per_second && axis->home_ms && axis->home_closed <= 1)
			return axis;
	}
	return NULL;
}

/* Position as the node reports it: wrapped into [0, revolution) for a
 * free-turning axis, unchanged for a bounded one. */
static int32_t stepper_position_reported(
	const machine_stepper_position_t *axis, int32_t position)
{
	int32_t revolution = axis->steps_per_revolution;
	if (!revolution)
		return position;
	position %= revolution;
	return position < 0 ? position + revolution : position;
}

/* No libm in this library: Newton's square root for the trapezoid peak. */
static double ramp_sqrt(double value)
{
	if (value <= 0.0)
		return 0.0;
	double root = value > 1.0 ? value : 1.0;
	for (int i = 0; i < 64; ++i) {
		double next = 0.5 * (root + value / root);
		if (next >= root)
			break;
		root = next;
	}
	return root;
}

/* Distance (steps) covered t seconds into the state's trapezoid. */
static double ramp_distance(
	const spike2_input_stepper_position_state_t *state, double t)
{
	double t1 = state->ramp_t_accel, t2 = t1 + state->ramp_t_cruise;
	double t3 = t2 + state->ramp_t_decel;
	double d1 = 0.5 * state->ramp_accel * t1 * t1;
	if (t <= 0.0)
		return 0.0;
	if (t < t1)
		return 0.5 * state->ramp_accel * t * t;
	if (t < t2)
		return d1 + state->ramp_peak * (t - t1);
	if (t < t3) {
		double left = t3 - t;
		double total = d1 + state->ramp_peak * state->ramp_t_cruise +
			0.5 * state->ramp_decel * state->ramp_t_decel *
				state->ramp_t_decel;
		return total - 0.5 * state->ramp_decel * left * left;
	}
	return 1e18;
}

/* Plan the node's trapezoid for a distance from the 0x31 words (Jurassic
 * Park LE 1.16.0 0x59b680: speed = v<<16 / k, accel/decel = a<<24 / k^2;
 * it starts the decel at |delta| - v^2/2D, or at |delta| D/(A+D) when v is
 * not reached).
 * Returns the move time in seconds, or a negative value when unusable. */
static double ramp_plan(spike2_input_stepper_position_state_t *state,
	const machine_stepper_position_t *axis, int32_t distance)
{
	double k = state->next_tick_hz
		? state->next_tick_hz : axis->ramp_units_per_second;
	double speed = (double)state->next_speed * k / 65536.0;
	double accel = (double)state->next_accel * k * k / 16777216.0;
	double decel = (double)state->next_decel * k * k / 16777216.0;
	if (speed <= 0.0 || accel <= 0.0 || decel <= 0.0)
		return -1.0;
	double d = distance < 0 ? -(double)distance : (double)distance;
	double accel_distance = speed * speed / (2.0 * accel);
	double decel_distance = speed * speed / (2.0 * decel);
	double peak = speed, cruise = 0.0;
	if (accel_distance + decel_distance <= d)
		cruise = (d - accel_distance - decel_distance) / speed;
	else
		peak = ramp_sqrt(2.0 * d * accel * decel / (accel + decel));
	state->ramp_accel = accel;
	state->ramp_decel = decel;
	state->ramp_peak = peak;
	state->ramp_t_accel = peak / accel;
	state->ramp_t_cruise = cruise;
	state->ramp_t_decel = peak / decel;
	return state->ramp_t_accel + cruise + state->ramp_t_decel;
}

static void stepper_position_switches(spike2_input_t *input,
	const machine_stepper_position_t *axis)
{
	const spike2_input_stepper_position_state_t *state =
		&input->stepper_positions[axis->slot][axis->stepper_index];
	set_feedback_switch(input, axis->home_channel, axis->home_bit,
		(stepper_position_reported(axis, state->position) == 0) ==
			axis->home_closed);
	set_feedback_switch(input, axis->away_channel, axis->away_bit,
		state->position == axis->maximum_steps);
	set_feedback_switch(input, axis->reset_channel, axis->reset_bit,
		state->calibrated);
}

static int advance_stepper_position(spike2_input_stepper_position_state_t *state,
	uint64_t now_ms)
{
	if (!state->moving) return 0;
	if (now_ms >= state->due_ms) {
		state->position = state->target;
		state->moving = 0;
		if (state->homing) {
			state->calibrated = 1;
			state->home_completed = 1;
			state->homing = 0;
		}
		return 1;
	} else if (now_ms > state->started_ms && state->ramp) {
		/* Whole steps along the trapezoid, never past the target. */
		int32_t span = state->target - state->start;
		int32_t magnitude = span < 0 ? -span : span;
		double covered = ramp_distance(state,
			(double)(now_ms - state->started_ms) / 1000.0);
		int32_t steps = covered >= (double)magnitude
			? magnitude : (int32_t)(covered + 1e-9);
		state->position = state->start + (span < 0 ? -steps : steps);
	} else if (now_ms > state->started_ms) {
		state->position = state->start + (int32_t)(
			(int64_t)(state->target - state->start) *
			(int64_t)(now_ms - state->started_ms) /
			(int64_t)(state->due_ms - state->started_ms));
	}
	return 0;
}

static int stepper_position_tick(spike2_input_t *input, uint64_t now_ms)
{
	int completed = 0;
	if (!input->profile || !input->profile->stepper_positions)
		return 0;
	for (size_t i = 0; i < input->profile->stepper_position_count; ++i) {
		const machine_stepper_position_t *axis =
			&input->profile->stepper_positions[i];
		if (!find_stepper_position(input, axis->slot, axis->stepper_index))
			continue;
		spike2_input_stepper_position_state_t *state =
			&input->stepper_positions[axis->slot][axis->stepper_index];
		if (!state->moving)
			continue;
		completed += advance_stepper_position(state, now_ms);
		stepper_position_switches(input, axis);
	}
	return completed;
}

static void stepper_position_begin(spike2_input_t *input,
	const machine_stepper_position_t *axis, int32_t target, int home)
{
	spike2_input_stepper_position_state_t *state =
		&input->stepper_positions[axis->slot][axis->stepper_index];
	if (home && axis->steps_per_revolution) {
		/* Seek the home mark nearest the current shaft angle. */
		int32_t revolution = axis->steps_per_revolution;
		int32_t offset = stepper_position_reported(axis, state->position);
		target = state->position - offset +
			(offset * 2 >= revolution ? revolution : 0);
	}
	if (!axis->steps_per_revolution && target < axis->minimum_steps)
		target = axis->minimum_steps;
	if (!axis->steps_per_revolution && target > axis->maximum_steps)
		target = axis->maximum_steps;
	state->start = state->position;
	state->target = target;
	state->started_ms = input->stepper_status_now_ms;
	int32_t distance = target - state->position;
	if (distance < 0)
		distance = -distance;
	uint64_t duration = home ? axis->home_ms :
		((uint64_t)distance * 1000u + axis->steps_per_second - 1u) /
		axis->steps_per_second;
	state->ramp = 0;
	if (!home && distance && state->next_valid &&
	    axis->ramp_units_per_second) {
		double seconds = ramp_plan(state, axis, distance);
		if (seconds >= 0.0) {
			duration = (uint64_t)(seconds * 1000.0 + 0.999999);
			state->ramp = 1;
		}
	}
	state->next_valid = 0;
	if (duration < 20u)
		duration = 20u;
	state->due_ms = state->started_ms + duration;
	state->moving = 1;
	state->homing = (uint8_t)home;
	state->home_completed = 0;
}

static void stepper_status_body(const machine_stepper_position_t *axis,
	const spike2_input_stepper_position_state_t *state, uint8_t body[5])
{
	uint16_t position =
		(uint16_t)stepper_position_reported(axis, state->position);
	body[0] = (uint8_t)position;
	body[1] = (uint8_t)(position >> 8);
	/* The second counter is not required by this position model. */
	body[2] = body[3] = 0;
	body[4] = 1u | (state->moving ? 2u : 0u) |
		(state->calibrated ? 4u : 0u) |
		(state->homing ? 0x40u : 0u) |
		(state->home_completed ? 0x80u : 0u);
}

int spike2_input_stepper_read_status(const spike2_input_t *input,
	uint8_t node, uint8_t index, uint8_t body[5])
{
	const machine_stepper_position_t *axis =
		body ? find_stepper_position(input, node, index) : NULL;
	if (!axis) return 0;
	stepper_status_body(axis, &input->stepper_positions[node][index], body);
	return 1;
}

int spike2_input_stepper_target(const spike2_input_t *input,
	uint8_t node, uint8_t index, int32_t *target)
{
	if (!target || !find_stepper_position(input, node, index))
		return 0;
	*target = input->stepper_positions[node][index].target;
	return 1;
}

int spike2_input_stepper_stop(spike2_input_t *input, uint8_t node, uint8_t index)
{
	const machine_stepper_position_t *axis = find_stepper_position(input, node, index);
	if (!axis)
		return 0;
	spike2_input_stepper_position_state_t *state = &input->stepper_positions[node][index];
	/* TMC5041 1.37.0 stop clears busy/homing, retaining calibration. */
	state->start = state->target = state->position;
	state->moving = state->homing = 0;
	stepper_position_switches(input, axis);
	return 1;
}

void spike2_input_rebase_stepper_positions(spike2_input_t *input,
	uint64_t captured_at_ms, uint64_t restored_at_ms)
{
	if (!input || !input->profile || !input->profile->stepper_positions)
		return;
	/* Settle to the snapshot instant before changing clock domains. */
	(void)stepper_position_tick(input, captured_at_ms);
	for (size_t i = 0; i < input->profile->stepper_position_count; ++i) {
		const machine_stepper_position_t *axis = &input->profile->stepper_positions[i];
		if (!find_stepper_position(input, axis->slot, axis->stepper_index))
			continue;
		spike2_input_stepper_position_state_t *state =
			&input->stepper_positions[axis->slot][axis->stepper_index];
		if (!state->moving)
			continue;
		uint64_t remaining = state->due_ms - captured_at_ms;
		if (state->ramp) {
			/* A trapezoid keeps its plan and start: only its clock moves. */
			uint64_t elapsed = captured_at_ms - state->started_ms;
			uint64_t duration = state->due_ms - state->started_ms;
			state->started_ms = restored_at_ms >= elapsed
				? restored_at_ms - elapsed : 0;
			state->due_ms = state->started_ms + duration;
			continue;
		}
		state->start = state->position;
		state->started_ms = restored_at_ms;
		state->due_ms = restored_at_ms <= UINT64_MAX - remaining
			? restored_at_ms + remaining : UINT64_MAX;
	}
	input->stepper_status_now_ms = restored_at_ms;
}

int spike2_input_stepper_tick(spike2_input_t *input, uint64_t now_ms)
{
	if (!input)
		return 0;
	input->stepper_status_now_ms = now_ms;
	int completed = stepper_position_tick(input, now_ms);
	if (!input->profile || !input->profile->stepper_status)
		return completed;
	for (size_t index = 0; index < input->profile->stepper_status_count;
	     ++index) {
		const machine_stepper_status_t *status =
			&input->profile->stepper_status[index];
		uint8_t slot = status->slot;
		uint8_t channel = status->stepper_index;
		if (slot >= SPIKE2_INPUT_CHANNEL_COUNT ||
		    channel >= SPIKE2_INPUT_STEPPER_CHANNEL_COUNT ||
		    !input->stepper_status_pending[slot][channel] ||
		    now_ms < input->stepper_status_due_ms[slot][channel])
			continue;
		input->stepper_status_pending[slot][channel] = 0;
		int32_t position = stepper_status_wrap(
			status, input->stepper_status_target[slot][channel]);
		input->stepper_status_position[slot][channel] = position;
		set_feedback_switch(
			input, status->notch_channel, status->notch_bit,
			position == 0);
		set_feedback_switch(
			input, status->at_destination_channel,
			status->at_destination_bit, 1);
		set_feedback_switch(
			input, status->stopped_channel, status->stopped_bit, 1);
		completed++;
	}
	return completed;
}

void spike2_input_stepper_home(
	spike2_input_t *input, uint8_t node, uint8_t stepper_index)
{
	const machine_stepper_position_t *axis =
		find_stepper_position(input, node, stepper_index);
	if (axis) {
		stepper_position_begin(input, axis, 0, 1);
		return;
	}
	const machine_stepper_status_t *status =
		find_stepper_status(input, node, stepper_index);
	if (status) {
		/* Homing runs to the notch: the reported position is step 0. */
		stepper_status_begin(input, status, 0);
		return;
	}
	const machine_stepper_feedback_t *feedback =
		find_stepper_feedback(input, node, stepper_index);
	if (!feedback)
		return;
	set_feedback_switch(
		input, feedback->home_switch_channel,
		feedback->home_switch_bit, 1);
	if (node < SPIKE2_INPUT_CHANNEL_COUNT &&
	    stepper_index < SPIKE2_INPUT_STEPPER_CHANNEL_COUNT)
		input->stepper_first_move_sign[node][stepper_index] = 0;
}

void spike2_input_stepper_move_ramp(
	spike2_input_t *input, uint8_t node, uint8_t stepper_index,
	int16_t step_delta, uint32_t speed, uint32_t accel, uint32_t decel)
{
	spike2_input_stepper_move_ramp_at_rate(input, node, stepper_index,
		step_delta, speed, accel, decel, 0);
}

void spike2_input_stepper_move_ramp_at_rate(
	spike2_input_t *input, uint8_t node, uint8_t stepper_index,
	int16_t step_delta, uint32_t speed, uint32_t accel, uint32_t decel,
	uint16_t tick_hz)
{
	const machine_stepper_position_t *axis =
		find_stepper_position(input, node, stepper_index);
	if (axis && axis->ramp_units_per_second) {
		spike2_input_stepper_position_state_t *state =
			&input->stepper_positions[node][stepper_index];
		state->next_speed = speed;
		state->next_accel = accel;
		state->next_decel = decel;
		state->next_tick_hz = tick_hz;
		state->next_valid = 1;
	}
	spike2_input_stepper_move(input, node, stepper_index, step_delta);
}

int spike2_input_stepper_running_position(
	const spike2_input_t *input, uint8_t node, uint8_t index, int32_t *position)
{
	const machine_stepper_position_t *axis =
		position ? find_stepper_position(input, node, index) : NULL;
	if (!axis || !axis->ramp_units_per_second)
		return 0;
	*position = input->stepper_positions[node][index].position;
	return 1;
}

void spike2_input_stepper_move(
	spike2_input_t *input, uint8_t node, uint8_t stepper_index,
	int16_t step_delta)
{
	const machine_stepper_position_t *axis =
		find_stepper_position(input, node, stepper_index);
	if (axis) {
		/* Firmware 0x31 adds to actual position, including during travel. */
		int32_t target = input->stepper_positions[node][stepper_index].position;
		stepper_position_begin(input, axis, target + step_delta, 0);
		return;
	}
	const machine_stepper_status_t *status =
		find_stepper_status(input, node, stepper_index);
	if (status) {
		int32_t target = input->stepper_status_pending[node][stepper_index]
			? input->stepper_status_target[node][stepper_index]
			: input->stepper_status_position[node][stepper_index];
		stepper_status_begin(input, status, target + step_delta);
		return;
	}
	const machine_stepper_feedback_t *feedback =
		find_stepper_feedback(input, node, stepper_index);
	if (!feedback)
		return;
	set_feedback_switch(
		input, feedback->home_switch_channel,
		feedback->home_switch_bit, 0);
	if (step_delta == 0 || node >= SPIKE2_INPUT_CHANNEL_COUNT ||
	    stepper_index >= SPIKE2_INPUT_STEPPER_CHANNEL_COUNT)
		return;
	int8_t sign = step_delta > 0 ? 1 : -1;
	int8_t *first_sign =
		&input->stepper_first_move_sign[node][stepper_index];
	if (*first_sign == 0)
		*first_sign = sign;
	int first_limit = sign == *first_sign;
	set_feedback_switch(
		input, feedback->first_limit_channel,
		feedback->first_limit_bit, first_limit);
	set_feedback_switch(
		input, feedback->opposite_limit_channel,
		feedback->opposite_limit_bit, !first_limit);
}

int spike2_input_stepper_home_active(
	const spike2_input_t *input, uint8_t node, uint8_t stepper_index)
{
	const machine_stepper_feedback_t *feedback =
		find_stepper_feedback(input, node, stepper_index);
	if (!feedback ||
	    feedback->home_switch_channel >= SPIKE2_INPUT_CHANNEL_COUNT ||
	    feedback->home_switch_bit >= SPIKE2_INPUT_BYTES_PER_CHANNEL * 8u)
		return 0;
	uint32_t word = feedback->home_switch_bit >> 5;
	uint32_t mask = UINT32_C(1) << (feedback->home_switch_bit & 31u);
	return (atomic_load_explicit(
		&input->desired_closed[feedback->home_switch_channel][word],
		memory_order_relaxed) & mask) != 0;
}

/* Project a feedback assignment only when it addresses the selected wire. */
static void preview_feedback(uint8_t channel, uint8_t bit, int value,
	uint8_t target_channel, uint8_t target_bit, int *closed)
{
	if (channel == target_channel && bit == target_bit) *closed = value;
}

int spike2_input_stepper_observe_status(const spike2_input_t *input,
	uint64_t now_ms, uint8_t node, uint8_t index, uint8_t body[5])
{
	if (!input || !body) return 0;
	memset(body, 0, 5);
	const machine_stepper_position_t *axis = find_stepper_position(input, node, index);
	if (axis) {
		spike2_input_stepper_position_state_t state = input->stepper_positions[node][index];
		(void)advance_stepper_position(&state, now_ms);
		stepper_status_body(axis, &state, body);
		return 1;
	}
	const machine_stepper_feedback_t *feedback = find_stepper_feedback(input, node, index);
	if (!feedback || feedback->home_switch_channel >= SPIKE2_INPUT_CHANNEL_COUNT ||
	    feedback->home_switch_bit >= SPIKE2_INPUT_BYTES_PER_CHANNEL * 8u)
		return 1;
	uint8_t channel = feedback->home_switch_channel, bit = feedback->home_switch_bit;
	int closed = spike2_input_stepper_home_active(input, node, index);
	/* A live status call ticks every axis before falling back to this bit.
	 * Preserve that assignment order without publishing any feedback edges. */
	for (size_t i = 0; input->profile->stepper_positions &&
	     i < input->profile->stepper_position_count; ++i) {
		axis = &input->profile->stepper_positions[i];
		if (!find_stepper_position(input, axis->slot, axis->stepper_index)) continue;
		spike2_input_stepper_position_state_t state =
			input->stepper_positions[axis->slot][axis->stepper_index];
		if (!state.moving) continue;
		(void)advance_stepper_position(&state, now_ms);
		preview_feedback(axis->home_channel, axis->home_bit,
			(stepper_position_reported(axis, state.position) == 0) == axis->home_closed,
			channel, bit, &closed);
		preview_feedback(axis->away_channel, axis->away_bit,
			state.position == axis->maximum_steps, channel, bit, &closed);
		preview_feedback(axis->reset_channel, axis->reset_bit,
			state.calibrated, channel, bit, &closed);
	}
	for (size_t i = 0; input->profile->stepper_status &&
	     i < input->profile->stepper_status_count; ++i) {
		const machine_stepper_status_t *status = &input->profile->stepper_status[i];
		uint8_t slot = status->slot, motor = status->stepper_index;
		if (slot >= SPIKE2_INPUT_CHANNEL_COUNT || motor >= SPIKE2_INPUT_STEPPER_CHANNEL_COUNT ||
		    !input->stepper_status_pending[slot][motor] ||
		    now_ms < input->stepper_status_due_ms[slot][motor]) continue;
		int32_t position = stepper_status_wrap(status, input->stepper_status_target[slot][motor]);
		preview_feedback(status->notch_channel, status->notch_bit,
			position == 0, channel, bit, &closed);
		preview_feedback(status->at_destination_channel, status->at_destination_bit,
			1, channel, bit, &closed);
		preview_feedback(status->stopped_channel, status->stopped_bit, 1, channel, bit, &closed);
	}
	if (closed) body[4] = 4;
	return 1;
}

static int driver_feedback_mapping_valid(
	const spike2_input_t *input,
	const machine_driver_switch_feedback_t *feedback)
{
	if (!input || !feedback ||
	    feedback->switch_channel >=
		    MACHINE_SPIKE2_FEEDBACK_CHANNEL_COUNT ||
	    feedback->switch_bit >=
		    MACHINE_SPIKE2_FEEDBACK_BITS_PER_CHANNEL ||
	    feedback->pulse_ms < 20 || feedback->pulse_ms > 5000)
		return 0;
	return input->driver_feedback_target_state[feedback->switch_channel]
		[feedback->switch_bit] == 1;
}

size_t spike2_input_invalid_driver_feedback_count(
	const spike2_input_t *input)
{
	if (!input || !input->profile ||
	    !input->profile->driver_switch_feedback)
		return 0;
	size_t invalid = 0;
	for (size_t index = 0;
	     index < input->profile->driver_switch_feedback_count; ++index)
		if (!driver_feedback_mapping_valid(
			    input,
			    &input->profile->driver_switch_feedback[index]))
			invalid++;
	return invalid;
}

static void lock_driver_feedback(
	spike2_input_t *input, uint8_t channel, uint8_t bit)
{
	atomic_uint_least8_t *busy =
		&input->driver_feedback_busy[channel][bit];
	uint_least8_t expected = 0;
	while (!atomic_compare_exchange_weak_explicit(
		busy, &expected, 1, memory_order_acquire, memory_order_relaxed))
		expected = 0;
}

static void unlock_driver_feedback(
	spike2_input_t *input, uint8_t channel, uint8_t bit)
{
	atomic_store_explicit(
		&input->driver_feedback_busy[channel][bit], 0,
		memory_order_release);
}

int spike2_input_note_driver(
	spike2_input_t *input, uint8_t slot, uint8_t driver_index,
	uint64_t now_ms, spike2_input_wire_observer_t observer, void *user)
{
	size_t cursor = 0;
	return spike2_input_note_driver_progress(input, slot, driver_index,
		now_ms, observer, user, &cursor);
}

int spike2_input_note_driver_progress(
	spike2_input_t *input, uint8_t slot, uint8_t driver_index,
	uint64_t now_ms, spike2_input_wire_observer_t observer, void *user, size_t *cursor)
{
	if (!input || !cursor || !input->profile ||
	    !input->profile->driver_switch_feedback)
		return 0;
	int affected = 0;
	for (size_t index = *cursor;
	     index < input->profile->driver_switch_feedback_count; ++index) {
		const machine_driver_switch_feedback_t *feedback =
			&input->profile->driver_switch_feedback[index];
		if (feedback->driver_slot != slot ||
		    feedback->driver_index != driver_index) {
			*cursor = index + 1;
			continue;
		}
		if (!driver_feedback_mapping_valid(input, feedback)) {
			*cursor = index + 1;
			continue;
		}
		uint64_t pulse_ms = feedback->pulse_ms;
		uint64_t release_ms = now_ms > UINT64_MAX - pulse_ms
			? UINT64_MAX : now_ms + pulse_ms;
		lock_driver_feedback(
			input, feedback->switch_channel, feedback->switch_bit);
		if (input->admission && feedback->switch_bit < 64 &&
		    !input->admission(feedback->switch_channel,
		        UINT64_C(1) << feedback->switch_bit,
		        UINT64_C(1) << feedback->switch_bit, now_ms, input->admission_user)) {
			unlock_driver_feedback(input, feedback->switch_channel, feedback->switch_bit);
			return SPIKE2_INPUT_RETRY;
		}
		atomic_uint_least64_t *deadline =
			&input->driver_feedback_release_ms
				[feedback->switch_channel][feedback->switch_bit];
		uint_least64_t current = atomic_load_explicit(
			deadline, memory_order_relaxed);
		if (current < release_ms)
			atomic_store_explicit(
				deadline, release_ms, memory_order_relaxed);
		spike2_input_set_result_t result;
		(void)set_wire_with_result(
			input, feedback->switch_channel,
			feedback->switch_bit, 1, &result);
		if (observer && result.changed)
			observer(
				feedback->switch_channel, feedback->switch_bit,
				1, now_ms, user);
		unlock_driver_feedback(
			input, feedback->switch_channel, feedback->switch_bit);
		*cursor = index + 1;
		affected++;
	}
	return affected;
}

int spike2_input_is_shield_motor(const machine_driver_t *driver)
{
	return driver && driver->name && spike_switch_contains_ignore_case(driver->name, "Shield Motor");
}

static int note_bidirectional_motor(spike2_input_t *input,
	const char *raised_name, const char *lowered_name, uint64_t *rearm_ms, uint8_t *raised,
	uint64_t now_ms, spike2_input_wire_observer_t observer, void *user)
{
	if (now_ms < *rearm_ms)
		return 0;

	const machine_switch_t *closed_switch =
		find_switch_named(input, raised_name);
	const machine_switch_t *open_switch =
		find_switch_named(input, lowered_name);
	uint32_t closed_id = 0;
	uint32_t open_id = 0;
	if (!closed_switch || !open_switch ||
	    parse_encoded_manual_id(closed_switch->manual_id, &closed_id) != 0 ||
	    parse_encoded_manual_id(open_switch->manual_id, &open_id) != 0)
		return 0;
	/* A declared cam-switch row owns these sensors and models the drive. */
	if (motor_owns_wire(input, closed_switch->channel, closed_switch->bit_idx) ||
	    motor_owns_wire(input, open_switch->channel, open_switch->bit_idx))
		return 0;

	int next_closed = !*raised;
	const spike2_input_switch_state_t states[] = {
		{closed_id, next_closed},
		{open_id, !next_closed},
	};
	spike2_input_set_result_t results[2];
	int status = spike2_input_set_switch_batch(input, states, 2, results);
	if (status != 0)
		return status == SPIKE2_INPUT_RETRY ? status : 0;
	*rearm_ms = now_ms > UINT64_MAX - 250u ? UINT64_MAX : now_ms + 250u;
	*raised = (uint8_t)next_closed;

	int changed = 0;
	for (size_t index = 0; index < 2; ++index) {
		if (!results[index].changed)
			continue;
		changed++;
		if (observer)
			observer(
				results[index].channel, results[index].bit_index,
				states[index].closed, now_ms, user);
	}
	return changed;
}

int spike2_input_note_shield_motor(
	spike2_input_t *input, const machine_driver_t *driver, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user)
{
	if (!input || !spike2_input_is_shield_motor(driver)) return 0;
	return note_bidirectional_motor(input, "Shield Motor Closed", "Shield Motor Open",
		&input->shield_motor_rearm_ms, &input->shield_motor_closed, now_ms, observer, user);
}

int spike2_input_is_shark_motor(const machine_driver_t *driver)
{
	return driver && driver->name && strstr(driver->name, "Shark Motor") != NULL;
}

/* Jaws LE 1.02.0's single Shark Motor Up/Down wire alternates between these
 * two end sensors. This preserves the prior runtime approximation and its
 * 250-ms kick/hold suppression, now as one admitted input batch. A profile
 * motor_position_feedback row that owns either sensor supersedes it. */
int spike2_input_note_shark_motor(spike2_input_t *input, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user)
{
	if (!input) return 0;
	return note_bidirectional_motor(input, "Shark Up-Mag Sw", "Shark Down-Mag Sw",
		&input->shark_motor_rearm_ms, &input->shark_motor_raised, now_ms, observer, user);
}

static const machine_driver_switch_feedback_t *next_driver_feedback(
	const spike2_input_t *input, uint64_t *time_ms)
{
	if (!input || !input->profile ||
	    !input->profile->driver_switch_feedback)
		return NULL;
	const machine_driver_switch_feedback_t *next = NULL;
	for (size_t index = 0;
	     index < input->profile->driver_switch_feedback_count; ++index) {
		const machine_driver_switch_feedback_t *feedback =
			&input->profile->driver_switch_feedback[index];
		if (!driver_feedback_mapping_valid(input, feedback))
			continue;
		uint64_t deadline = atomic_load_explicit(
			&input->driver_feedback_release_ms[feedback->switch_channel][feedback->switch_bit],
			memory_order_relaxed);
		if (deadline && (!next || deadline < *time_ms)) {
			next = feedback;
			*time_ms = deadline;
		}
	}
	return next;
}

uint64_t spike2_input_next_driver_feedback_ms(const spike2_input_t *input)
{
	uint64_t time_ms = 0;
	(void)next_driver_feedback(input, &time_ms);
	return time_ms;
}

static uint64_t rebase_driver_deadline(uint64_t due, uint64_t captured_at_ms, uint64_t restored_at_ms)
{
	if (!due) return 0;
	uint64_t remaining = due > captured_at_ms ? due - captured_at_ms : 0;
	uint64_t rebased = remaining > UINT64_MAX - restored_at_ms
		? UINT64_MAX : restored_at_ms + remaining;
	return rebased;
}

void spike2_input_rebase_driver_feedback(spike2_input_t *input,
	uint64_t captured_at_ms, uint64_t restored_at_ms)
{
	if (!input) return;
	for (unsigned channel = 0; channel < MACHINE_SPIKE2_FEEDBACK_CHANNEL_COUNT; ++channel)
		for (unsigned bit = 0; bit < MACHINE_SPIKE2_FEEDBACK_BITS_PER_CHANNEL; ++bit) {
			atomic_uint_least64_t *deadline = &input->driver_feedback_release_ms[channel][bit];
			uint64_t due = atomic_load_explicit(deadline, memory_order_relaxed);
			if (!due) continue;
			uint64_t rebased = rebase_driver_deadline(due, captured_at_ms, restored_at_ms);
			/* Pulse zero means no retained release; shield zero means rearmed. */
			atomic_store_explicit(deadline, rebased ? rebased : 1, memory_order_relaxed);
		}
	input->shield_motor_rearm_ms = rebase_driver_deadline(
		input->shield_motor_rearm_ms, captured_at_ms, restored_at_ms);
	input->shark_motor_rearm_ms = rebase_driver_deadline(
		input->shark_motor_rearm_ms, captured_at_ms, restored_at_ms);
}

int spike2_input_service_driver_feedback(
	spike2_input_t *input, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user)
{
	int released = 0;
	for (;;) {
		uint64_t due_ms = 0;
		const machine_driver_switch_feedback_t *feedback = next_driver_feedback(input, &due_ms);
		if (!feedback || due_ms > now_ms) return released;
		lock_driver_feedback(
			input, feedback->switch_channel, feedback->switch_bit);
		atomic_uint_least64_t *deadline =
			&input->driver_feedback_release_ms[feedback->switch_channel][feedback->switch_bit];
		uint_least64_t current = atomic_load_explicit(
			deadline, memory_order_relaxed);
		/* A fire can extend the pulse between selection and this wire's lock.
		 * Reselect before publishing so an earlier release remains first. */
		if (current == due_ms) {
			if (input->admission && feedback->switch_bit < 64 &&
			    !input->admission(feedback->switch_channel,
			        UINT64_C(1) << feedback->switch_bit, 0, due_ms, input->admission_user)) {
				unlock_driver_feedback(input, feedback->switch_channel, feedback->switch_bit);
				return SPIKE2_INPUT_RETRY;
			}
			atomic_store_explicit(
				deadline, 0, memory_order_relaxed);
			spike2_input_set_result_t result;
			(void)set_wire_with_result(
				input, feedback->switch_channel,
				feedback->switch_bit, 0, &result);
			if (observer && result.changed)
				observer(
					feedback->switch_channel,
					feedback->switch_bit, 0, due_ms, user);
			released++;
		}
		unlock_driver_feedback(
			input, feedback->switch_channel, feedback->switch_bit);
	}
}

/* ---- Cam-switch motors (machine_motor_position_feedback_t) -------------- */

static int motor_position_row_valid(
	const machine_motor_position_feedback_t *row)
{
	if (!row || row->position_count < 2 ||
	    row->position_count > MACHINE_MOTOR_POSITION_MAX ||
	    row->switch_channel >= SPIKE2_INPUT_CHANNEL_COUNT ||
	    row->rest_position >= row->position_count ||
	    row->travel_ms < 20 || row->travel_ms > 5000 ||
	    row->leave_ms > 5000)
		return 0;
	for (uint8_t a = 0; a < row->position_count; ++a) {
		if (row->position_bits[a] >= 128)
			return 0;
		for (uint8_t b = 0; b < a; ++b)
			if (row->position_bits[a] == row->position_bits[b])
				return 0;
	}
	return 1;
}

static size_t motor_position_rows(const spike2_input_t *input)
{
	if (!input || !input->profile || !input->profile->motor_position_feedback)
		return 0;
	size_t count = input->profile->motor_position_feedback_count;
	return count > SPIKE2_INPUT_MOTOR_POSITION_CAPACITY
		? SPIKE2_INPUT_MOTOR_POSITION_CAPACITY : count;
}

size_t spike2_input_invalid_motor_position_count(const spike2_input_t *input)
{
	if (!input || !input->profile || !input->profile->motor_position_feedback)
		return 0;
	size_t invalid = 0;
	for (size_t index = 0;
	     index < input->profile->motor_position_feedback_count; ++index)
		if (index >= SPIKE2_INPUT_MOTOR_POSITION_CAPACITY ||
		    !motor_position_row_valid(
			    &input->profile->motor_position_feedback[index]))
			invalid++;
	return invalid;
}

static void reset_motor_positions(spike2_input_t *input)
{
	memset(input->motor_positions, 0, sizeof(input->motor_positions));
	size_t rows = motor_position_rows(input);
	for (size_t index = 0; index < rows; ++index) {
		const machine_motor_position_feedback_t *row =
			&input->profile->motor_position_feedback[index];
		spike2_input_motor_position_state_t *state =
			&input->motor_positions[index];
		if (!motor_position_row_valid(row))
			continue;
		state->position = row->rest_position;
		state->direction = 1;
		uint32_t bit = row->position_bits[row->rest_position];
		uint32_t word = bit >> 5;
		uint32_t mask = UINT32_C(1) << (bit & 31u);
		atomic_fetch_or_explicit(
			&input->desired_closed[row->switch_channel][word], mask,
			memory_order_relaxed);
		atomic_fetch_or_explicit(
			&input->visible_closed[row->switch_channel][word], mask,
			memory_order_relaxed);
	}
}

static uint64_t motor_time_32(uint64_t ms)
{
	return ms <= UINT64_MAX / 32u ? ms * 32u : UINT64_MAX;
}

static uint64_t motor_add_time(uint64_t time, uint64_t duration)
{
	return time <= UINT64_MAX - duration ? time + duration : UINT64_MAX;
}

int spike2_input_note_motor_command(spike2_input_t *input, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length, uint64_t now_ms)
{
	if (!payload || !length)
		return 0;
	for (size_t index = 0; index < motor_position_rows(input); ++index) {
		const machine_motor_position_feedback_t *row =
			&input->profile->motor_position_feedback[index];
		spike2_input_motor_position_state_t *state = &input->motor_positions[index];
		if (!motor_position_row_valid(row) || row->driver_slot != slot ||
		    row->driver_index != payload[0])
			continue;
		if (command == 0x41 && length == 47) {
			memcpy(state->configured_drive, payload + 1, sizeof(state->configured_drive));
			state->stop_reference = row->switch_channel == slot ? payload[27] : 0;
			state->stop_delay_ticks = payload[15] | ((uint16_t)payload[16] << 8);
			/* Configuration is inert, even on an already-active switch. It
			 * also must not retime a stop delay loaded by an earlier edge. */
		} else if (command == 0x40 && (length >= 9 || length == 1)) {
			uint8_t saved[9] = {payload[0]};
			int configured = length == 1;
			if (configured) {
				memcpy(saved + 1, state->configured_drive, sizeof(state->configured_drive));
				payload = saved;
			}
			uint16_t kick = payload[2] | ((uint16_t)payload[3] << 8);
			uint16_t hold = payload[5] | ((uint16_t)payload[6] << 8);
			uint8_t level = kick ? payload[1] : (hold ? payload[4] : 0);
			(void)spike2_input_note_motor_level(input, slot, payload[0], level, 0, now_ms);
			state->node_timed = 1;
			state->stop_pending = 0;
			state->refresh_pending = 0;
			state->power_level = level;
			state->hold_level = hold ? payload[4] : 0;
			state->kick_end_32 = motor_add_time(motor_time_32(now_ms), (uint64_t)kick * 25u);
			state->drive_end_32 = motor_add_time(state->kick_end_32,
				state->hold_level ? (uint64_t)hold * 25u : 0);
			state->power_start_32 = !level && state->hold_level
				? state->kick_end_32 : 0;
			/* The full drive replaces the old rule. Its optional delay and
			 * reference occupy bytes 12..13 and 11 in its 14-byte form. */
			if (!configured) {
				state->stop_reference = length >= 14 && row->switch_channel == slot
					? payload[11] : 0;
				state->stop_delay_ticks = length >= 14
					? payload[12] | ((uint16_t)payload[13] << 8) : 0;
			} else {
				/* The configured run owns both the initial output and expiry;
				 * do not let the generic 120 ms short pulse replace its clock. */
				state->refresh_pending = 1;
				return 2;
			}
		} else if (command == 0x4d) {
			state->stop_reference = 0;
			state->stop_delay_ticks = 0;
			state->stop_pending = 0;
			state->refresh_pending = 0;
			state->power_start_32 = 0;
		}
		return 1;
	}
	return 0;
}

static void motor_stop_edge(spike2_input_motor_position_state_t *state,
	uint8_t bit, int closed, uint64_t edge_ms)
{
	uint8_t reference = state->stop_reference;
	/* Kiki serializes closed as raw zero. Bit 7 of the node reference is
	 * the target raw level, not the primary-reflex rule's polarity flag. */
	if (!state->node_timed || !(reference & 0x40u) || (reference & 0x3fu) != bit ||
	    !!(reference & 0x80u) != !closed)
		return;
	uint64_t edge = motor_time_32(edge_ms);
	uint64_t stop = motor_add_time(edge, (uint64_t)state->stop_delay_ticks * 25u);
	if (state->kick_end_32 > edge) {
		if (stop > state->drive_end_32)
			state->refresh_pending = 1;
		state->kick_end_32 = stop;
		state->drive_end_32 = stop;
		state->hold_level = 0;
	} else if (!state->drive_end_32 || stop < state->drive_end_32) {
		state->drive_end_32 = stop;
	}
}

int spike2_input_note_motor_level(
	spike2_input_t *input, uint8_t slot, uint8_t driver_index, uint8_t level,
	uint16_t duration_ms, uint64_t now_ms)
{
	size_t rows = motor_position_rows(input);
	int matched = 0;
	for (size_t index = 0; index < rows; ++index) {
		const machine_motor_position_feedback_t *row =
			&input->profile->motor_position_feedback[index];
		spike2_input_motor_position_state_t *state =
			&input->motor_positions[index];
		if (row->driver_slot != slot || row->driver_index != driver_index ||
		    !motor_position_row_valid(row))
			continue;
		matched++;
		if (level == 0) {
			state->energized = 0;
			state->power_start_32 = 0;
			continue;
		}
		state->node_timed = 0;
		state->power_start_32 = 0;
		state->stop_pending = 0;
		state->refresh_pending = 0;
		state->drive_end_32 = duration_ms
			? motor_add_time(motor_time_32(now_ms), (uint64_t)duration_ms * 32u) : 0;
		if (state->energized)
			continue; /* a kick/hold refresh of the same drive */
		state->energized = 1;
		state->deadline_ms = motor_add_time(now_ms,
			state->between ? row->travel_ms : row->leave_ms);
	}
	return matched;
}

static uint64_t rebase_motor_deadline(
	uint64_t deadline, uint64_t captured_at, uint64_t restored_at)
{
	/* Keep overdue edges ordered relative to power expiry. Collapsing both
	 * onto the restore instant can create an arrival after power was lost.
	 * Keep timed deadlines nonzero because zero also denotes no deadline. */
	if (deadline < captured_at) {
		uint64_t age = captured_at - deadline;
		return restored_at > age ? restored_at - age : 1;
	}
	return motor_add_time(restored_at, deadline - captured_at);
}

void spike2_input_rebase_motor_positions(
	spike2_input_t *input, uint64_t captured_at_ms, uint64_t restored_at_ms)
{
	size_t rows = motor_position_rows(input);
	for (size_t index = 0; index < rows; ++index) {
		spike2_input_motor_position_state_t *state =
			&input->motor_positions[index];
		if (!state->energized && !state->power_start_32)
			continue;
		state->deadline_ms = rebase_motor_deadline(
			state->deadline_ms, captured_at_ms, restored_at_ms);
		/* Zero denotes an open-ended drive, not an overdue deadline. */
		if (state->drive_end_32)
			state->drive_end_32 = rebase_motor_deadline(
				state->drive_end_32, motor_time_32(captured_at_ms), motor_time_32(restored_at_ms));
		if (state->kick_end_32)
			state->kick_end_32 = rebase_motor_deadline(
				state->kick_end_32, motor_time_32(captured_at_ms), motor_time_32(restored_at_ms));
		if (state->power_start_32)
			state->power_start_32 = rebase_motor_deadline(
				state->power_start_32, motor_time_32(captured_at_ms), motor_time_32(restored_at_ms));
	}
}

static int service_motor_positions(
	spike2_input_t *input, uint64_t now_ms, uint32_t selected_rows,
	spike2_input_wire_observer_t observer, void *user)
{
	size_t rows = motor_position_rows(input);
	int edges = 0;
	for (size_t index = 0; index < rows; ++index) {
		if (!(selected_rows & (UINT32_C(1) << index))) continue;
		const machine_motor_position_feedback_t *row =
			&input->profile->motor_position_feedback[index];
		spike2_input_motor_position_state_t *state =
			&input->motor_positions[index];
		if (!motor_position_row_valid(row))
			continue;
		if (state->power_start_32 && motor_time_32(now_ms) >= state->power_start_32) {
			uint64_t start_ms = state->power_start_32 / 32u +
				(state->power_start_32 % 32u != 0);
			state->deadline_ms = motor_add_time(start_ms,
				state->between ? row->travel_ms : row->leave_ms);
			state->power_start_32 = 0;
			state->energized = 1;
			state->power_level = state->hold_level;
			state->refresh_pending = 1;
		}
	}
	/* Merge all mechanisms' scheduled edges. Draining one motor through now
	 * before the next can send an older edge to the same node after its clock
	 * has advanced. Equal timestamps retain profile order. */
	for (;;) {
		size_t selected = rows;
		for (size_t index = 0; index < rows; ++index) {
			if (!(selected_rows & (UINT32_C(1) << index))) continue;
			const machine_motor_position_feedback_t *row =
				&input->profile->motor_position_feedback[index];
			const spike2_input_motor_position_state_t *state = &input->motor_positions[index];
			if (!motor_position_row_valid(row) || !state->energized || state->deadline_ms > now_ms)
				continue;
			if ((state->node_timed || state->drive_end_32) &&
			    (motor_time_32(state->deadline_ms) > state->drive_end_32 ||
			     (motor_time_32(state->deadline_ms) == state->drive_end_32 &&
			      !state->between)))
				continue;
			if (selected == rows || state->deadline_ms < input->motor_positions[selected].deadline_ms)
				selected = index;
		}
		if (selected == rows) break;
		const machine_motor_position_feedback_t *row =
			&input->profile->motor_position_feedback[selected];
		spike2_input_motor_position_state_t *state = &input->motor_positions[selected];
		/* Recheck each selected edge against drive expiry above: an edge can
		 * shorten or extend the next kick deadline. */
		{
			uint64_t edge_ms = state->deadline_ms;
			spike2_input_set_result_t result;
			if (!state->between) {
				uint8_t bit = row->position_bits[state->position];
				if (input->admission && bit < 64 && !input->admission(row->switch_channel,
				        UINT64_C(1) << bit, 0, edge_ms, input->admission_user)) return -2;
				(void)set_wire_with_result(
					input, row->switch_channel,
					row->position_bits[state->position], 0, &result);
				if (result.changed)
					motor_stop_edge(state, row->position_bits[state->position], 0, edge_ms);
				if (observer && result.changed)
					observer(row->switch_channel,
						row->position_bits[state->position], 0, edge_ms,
						user);
				state->between = 1;
				state->deadline_ms = edge_ms <= UINT64_MAX - row->travel_ms
					? edge_ms + row->travel_ms : UINT64_MAX;
				edges++;
				continue;
			}
			int8_t direction = state->direction;
			int next = (int)state->position + direction;
			if (row->wraps) {
				if (next >= (int)row->position_count)
					next = 0;
				else if (next < 0)
					next = (int)row->position_count - 1;
			} else if (next >= (int)row->position_count || next < 0) {
				direction = (int8_t)-direction;
				next = (int)state->position + direction;
			}
			uint8_t bit = row->position_bits[next];
			if (input->admission && bit < 64 && !input->admission(row->switch_channel,
			        UINT64_C(1) << bit, UINT64_C(1) << bit, edge_ms, input->admission_user)) return -2;
			state->direction = direction;
			state->position = (uint8_t)next;
			(void)set_wire_with_result(
				input, row->switch_channel, row->position_bits[state->position],
				1, &result);
			if (result.changed)
				motor_stop_edge(state, row->position_bits[state->position], 1, edge_ms);
			if (observer && result.changed)
				observer(row->switch_channel,
					row->position_bits[state->position], 1, edge_ms, user);
			state->between = 0;
			state->deadline_ms = edge_ms <= UINT64_MAX - row->leave_ms
				? edge_ms + row->leave_ms : UINT64_MAX;
			edges++;
			if (edge_ms == UINT64_MAX) state->energized = 0;
		}
	}
	for (size_t index = 0; index < rows; ++index) {
		if (!(selected_rows & (UINT32_C(1) << index))) continue;
		const machine_motor_position_feedback_t *row = &input->profile->motor_position_feedback[index];
		spike2_input_motor_position_state_t *state = &input->motor_positions[index];
		if (!motor_position_row_valid(row) || !state->energized) continue;
		if ((state->node_timed || state->drive_end_32) &&
		    motor_time_32(now_ms) >= state->drive_end_32) {
			state->energized = 0;
			state->stop_pending = state->node_timed;
		} else if (state->node_timed && motor_time_32(now_ms) >= state->kick_end_32 &&
		           state->power_level != state->hold_level) {
			state->power_level = state->hold_level;
			state->refresh_pending = 1;
		}
	}
	return edges;
}

int spike2_input_service_motor_positions(
	spike2_input_t *input, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user)
{
	return service_motor_positions(input, now_ms, UINT32_MAX, observer, user);
}

int spike2_input_settle_motor_start(spike2_input_t *input, uint8_t slot,
	uint8_t driver_index, uint64_t now_ms,
	spike2_input_wire_observer_t observer, void *user)
{
	uint32_t selected = 0;
	for (size_t i = 0; i < motor_position_rows(input); ++i) {
		const machine_motor_position_feedback_t *row = &input->profile->motor_position_feedback[i];
		const spike2_input_motor_position_state_t *state = &input->motor_positions[i];
		if (row->driver_slot == slot && row->driver_index == driver_index && !row->leave_ms &&
		    state->energized && !state->between && !state->node_timed && state->deadline_ms == now_ms)
			selected |= UINT32_C(1) << i;
	}
	/* A zero-delay departure belongs to the producing frame even when its
	 * integer API label rounds upward. Never service unrelated future timers. */
	return selected ? service_motor_positions(input, now_ms, selected, observer, user) : 0;
}

static uint64_t observe_node(spike2_input_t *input, uint8_t node,
	uint8_t bytes[SPIKE2_INPUT_BYTES_PER_CHANNEL], int clear_changes)
{
	if (!input || !bytes || node >= SPIKE2_INPUT_CHANNEL_COUNT) return 0;
	lock_scan_guard(input);
	for (unsigned word = 0; word < SPIKE2_INPUT_WORDS_PER_CHANNEL; ++word) {
		uint32_t closed = (uint32_t)atomic_load_explicit(
			&input->visible_closed[node][word], memory_order_relaxed);
		for (unsigned bit = 0; bit < 32; ++bit)
			if (atomic_load_explicit(&input->pending_transitions[node][word * 32 + bit],
			        memory_order_acquire))
				closed ^= UINT32_C(1) << bit;
		for (unsigned byte = 0; byte < 4; ++byte)
			bytes[word * 4 + byte] &= (uint8_t)~(closed >> (byte * 8));
	}
	uint64_t changes = clear_changes ? atomic_exchange_explicit(
		&input->service_changes[node], 0, memory_order_acq_rel)
		: atomic_load_explicit(&input->service_changes[node], memory_order_acquire);
	unlock_scan_guard(input);
	return changes;
}

uint64_t spike2_input_peek_node(spike2_input_t *input, uint8_t node,
	uint8_t bytes[SPIKE2_INPUT_BYTES_PER_CHANNEL])
{
	return observe_node(input, node, bytes, 1);
}

void spike2_input_observe_node(spike2_input_t *input, uint8_t node,
	uint8_t bytes[SPIKE2_INPUT_BYTES_PER_CHANNEL])
{
	(void)observe_node(input, node, bytes, 0);
}

void spike2_input_fill_node(
	spike2_input_t *input,
	uint8_t node,
	uint8_t bytes[SPIKE2_INPUT_BYTES_PER_CHANNEL])
{
	(void)spike2_input_fill_node_with_sequence(input, node, bytes);
}

uint64_t spike2_input_fill_node_with_sequence(
	spike2_input_t *input,
	uint8_t node,
	uint8_t bytes[SPIKE2_INPUT_BYTES_PER_CHANNEL])
{
	if (!input || !bytes || node >= SPIKE2_INPUT_CHANNEL_COUNT)
		return 0;
	lock_scan_guard(input);
	uint64_t scan = (uint64_t)atomic_fetch_add_explicit(
		&input->serialized_scans[node], 1, memory_order_relaxed) + 1;
	for (uint32_t word = 0; word < SPIKE2_INPUT_WORDS_PER_CHANNEL; ++word) {
		uint32_t closed = (uint32_t)atomic_load_explicit(
			&input->visible_closed[node][word], memory_order_relaxed);
		for (uint32_t offset = 0; offset < 32; ++offset) {
			uint32_t bit = word * 32u + offset;
			uint32_t mask = UINT32_C(1) << offset;
			atomic_uint_least32_t *pending =
				&input->pending_transitions[node][bit];
			uint_least32_t count = atomic_load_explicit(
				pending, memory_order_acquire);
			if (count != 0) {
				atomic_fetch_sub_explicit(pending, 1, memory_order_acq_rel);
				closed ^= mask;
				atomic_fetch_add_explicit(
					&input->serialized_transitions[node][bit], 1,
					memory_order_relaxed);
				atomic_store_explicit(
					&input->last_transition_scan[node][bit], scan,
					memory_order_relaxed);
				if (closed & mask)
					atomic_fetch_add_explicit(
						&input->serialized_closed_runs[node][bit], 1,
						memory_order_relaxed);
			}
			if (closed & mask) {
				atomic_fetch_add_explicit(
					&input->serialized_closed_scans[node][bit], 1,
					memory_order_relaxed);
				atomic_store_explicit(
					&input->last_closed_scan[node][bit], scan,
					memory_order_relaxed);
			}
		}
		atomic_store_explicit(
			&input->visible_closed[node][word], closed, memory_order_relaxed);
		for (uint32_t byte = 0; byte < 4; ++byte)
			bytes[word * 4u + byte] &=
				(uint8_t)~(closed >> (byte * 8u));
	}
	unlock_scan_guard(input);
	return scan;
}
