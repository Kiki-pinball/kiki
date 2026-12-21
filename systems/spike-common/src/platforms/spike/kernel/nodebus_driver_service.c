#include "platforms/spike/kernel/nodebus_driver_service.h"

static uint64_t reference_mask(uint8_t reference)
{
	return reference & 0x40 ? UINT64_C(1) << (reference & 63) : 0;
}

static int reference_level(uint8_t reference, uint64_t levels)
{
	uint64_t mask = reference_mask(reference);
	return (mask & (reference & 0x80 ? levels : ~levels)) != 0;
}

static int reference_edge(uint8_t reference, const nodebus_driver_inputs_t *inputs)
{
	return (inputs->changed & reference_mask(reference)) &&
		reference_level(reference, inputs->levels);
}

static int condition(const nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS], uint8_t encoded)
{
	unsigned selector = (encoded >> 1) & 7, index = encoded >> 4;
	if (!selector || selector > 5) return 1;
	if (index >= NODEBUS_DRIVER_ROWS) return 0;
	const nodebus_driver_program_t *p = &rows[index].active;
	uint16_t value;
	switch (selector) {
	case 1: value = (uint16_t)(p->kick_ticks + p->hold_ticks); break;
	case 2: value = p->kick_ticks; break;
	case 3: value = p->hold_ticks; break;
	case 4: value = p->recycle_ticks; break;
	default: value = p->delay_ticks; break;
	}
	return (value == 0) ^ (encoded & 1);
}

static void clear_local(nodebus_driver_row_t *row, nodebus_pinnode_driver_fade_t *fade)
{
	nodebus_pinnode_driver_fade_release(fade);
	row->active.kick_level = row->active.hold_level = 0;
	row->active.kick_ticks = row->active.hold_ticks = 0;
	if (row->flags & 1) {
		if (row->flags & 32) {
			for (unsigned i = 0; i < 5; ++i) row->rule.trigger_references[i] = 0;
			row->flags &= (uint8_t)~32u;
		}
		row->flags = (uint8_t)((row->flags & ~1u) | 16u);
	}
}

static void repeat(nodebus_driver_row_t *row, const nodebus_driver_inputs_t *inputs)
{
	nodebus_driver_program_t *p = &row->active;
	nodebus_driver_rule_t *rule = &row->rule;
	uint8_t reference = rule->cutoff_reference;
	if (rule->repeats_remaining && reference_mask(reference)) {
		if (p->kick_ticks) {
			if (p->hold_ticks) --p->hold_ticks;
			if (inputs->changed & reference_mask(reference)) {
				if (reference_level(reference, inputs->levels)) row->flags &= (uint8_t)~6u;
				else row->flags |= 4;
			}
			if ((row->flags & 4) && !p->hold_ticks) {
				if (p->kick_ticks > rule->cutoff_kick_ticks) p->kick_ticks = rule->cutoff_kick_ticks;
				row->flags = (uint8_t)((row->flags & ~6u) | 10u);
			}
		} else if (reference_edge(reference, inputs)) {
			p->kick_level = row->saved_kick_level;
			p->hold_level = row->saved_hold_level;
			p->kick_ticks = row->saved_kick_ticks;
			p->hold_ticks = 0;
			--rule->repeats_remaining;
			row->flags |= 8;
		}
	}
	if (!p->kick_ticks) p->hold_ticks = UINT16_MAX;
}

static void reflex(nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS],
	nodebus_pinnode_driver_fade_t fades[NODEBUS_DRIVER_ROWS], unsigned index,
	nodebus_driver_config_layout_t layout, const nodebus_driver_inputs_t *inputs)
{
	nodebus_driver_row_t *row = &rows[index];
	nodebus_driver_program_t *p = &row->active;
	nodebus_driver_rule_t *rule = &row->rule;
	for (unsigned i = 0; i < 2; ++i) {
		if (reference_edge(rule->recycle_references[i], inputs) &&
			condition(rows, rule->recycle_conditions[i])) {
			if (p->recycle_ticks < row->recycle_minimum_ticks[i])
				p->recycle_ticks = row->recycle_minimum_ticks[i];
			break;
		}
	}
	/* The first reference is always decoded; disabled later references do not
 * replace it. An unmatched final enabled reference still controls recycling
 * and the held-trigger path below. */
	uint8_t selected = rule->trigger_references[0];
	int activate = 0;
	for (unsigned i = 0; i < 5; ++i) {
		uint8_t reference = rule->trigger_references[i];
		if (i && !reference_mask(reference)) continue;
		selected = reference;
		if (!reference_edge(reference, inputs) || !condition(rows, rule->trigger_conditions[i])) continue;
		if (rule->window_count != rule->window_skip) {
			++rule->window_count;
			rule->window_ticks = rule->window_reload_ticks;
		} else {
			rule->window_ticks = 0;
			rule->window_count = 0;
			row->flags &= (uint8_t)~2u;
			activate = 1;
		}
		break;
	}
	if (!reference_mask(selected)) {
		if (row->flags & 1) clear_local(row, &fades[index]);
	} else {
		if (p->recycle_ticks && (inputs->changed & reference_mask(selected)) &&
			p->recycle_ticks < row->saved_recycle_ticks) p->recycle_ticks = row->saved_recycle_ticks;
		if (!p->recycle_ticks && activate) {
			if (rule->disable_after_triggers && !--rule->disable_after_triggers) row->flags |= 32;
			if (rule->activations_remaining && nodebus_driver_row_activate(row, &fades[index], 1)) {
				--rule->activations_remaining;
				rule->repeats_remaining = rule->repeat_count;
				if (nodebus_driver_config_extended(layout) && rule->recycle_clamp_driver < NODEBUS_DRIVER_ROWS) {
					uint16_t *other = &rows[rule->recycle_clamp_driver].active.recycle_ticks;
					if (*other > 25) *other = 25;
				}
			}
			p->cooldown_ticks = row->saved_cooldown_ticks;
		} else if (row->flags & 1) {
			if (!rule->cutoff_kick_ticks) {
				if (!p->kick_ticks && !p->hold_ticks) clear_local(row, &fades[index]);
			} else if (reference_level(selected, inputs->levels)) {
				repeat(row, inputs);
			} else if (rule->activations_remaining) {
				clear_local(row, &fades[index]);
			}
		}
	}
	if (reference_edge(row->stop_references[0], inputs) || reference_edge(row->stop_references[1], inputs)) {
		if (p->kick_ticks) {
			p->kick_ticks = row->stop_delay_ticks;
			p->hold_ticks = 0;
		} else if (p->hold_ticks > row->stop_delay_ticks) {
			p->hold_ticks = row->stop_delay_ticks;
		}
		if (row->flags & 1) row->flags = (uint8_t)((row->flags & ~1u) | 16u);
	}
}

static void notify(nodebus_driver_service_result_t *result, nodebus_driver_inputs_t *inputs,
	uint8_t reference, int value)
{
	unsigned index = reference & 63;
	result->notifications[result->notification_count++] = (nodebus_driver_notification_t){1, index, value != 0, 1};
	if (inputs) {
		uint64_t mask = UINT64_C(1) << index;
		inputs->levels = (inputs->levels & ~mask) | (value ? mask : 0);
	}
}

int nodebus_driver_rows_tick(nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS],
	nodebus_pinnode_driver_fade_t fades[NODEBUS_DRIVER_ROWS],
	nodebus_driver_config_layout_t layout, const uint8_t order[NODEBUS_DRIVER_ROWS],
	uint8_t kick_limit, int receive_active, nodebus_driver_inputs_t *inputs,
	nodebus_driver_service_result_t *result)
{
	if (!rows || !fades || !order || !result ||
		(!nodebus_driver_config_valid(layout))) return -1;
	unsigned seen = 0;
	for (unsigned i = 0; i < NODEBUS_DRIVER_ROWS; ++i) {
		if (order[i] >= NODEBUS_DRIVER_ROWS || (seen & (1u << order[i]))) return -1;
		seen |= 1u << order[i];
	}
	*result = (nodebus_driver_service_result_t){0};
	for (unsigned slot = 0; slot < NODEBUS_DRIVER_ROWS; ++slot)
		(void)nodebus_driver_row_service(rows, fades, layout, order[slot],
			kick_limit, receive_active, inputs, result);
	return 1;
}

int nodebus_driver_row_service(nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS],
	nodebus_pinnode_driver_fade_t fades[NODEBUS_DRIVER_ROWS],
	nodebus_driver_config_layout_t layout, unsigned index, uint8_t kick_limit,
	int receive_active, nodebus_driver_inputs_t *inputs,
	nodebus_driver_service_result_t *result)
{
	if (!rows || !fades || !result || index >= NODEBUS_DRIVER_ROWS ||
		result->notification_count > 2 * NODEBUS_DRIVER_ROWS - 2 ||
		(!nodebus_driver_config_valid(layout))) return -1;
	nodebus_driver_row_t *row = &rows[index];
	nodebus_driver_rule_t *rule = &row->rule;
	int was_recycling = row->active.recycle_ticks != 0;
	if (nodebus_driver_program_begin(&row->active, result->used_kicks, kick_limit, receive_active)) {
		if (rule->window_ticks && !--rule->window_ticks) rule->window_count = 0;
		if (!row->active.cooldown_ticks) rule->activations_remaining = rule->activation_limit;
		if (inputs) reflex(rows, fades, index, layout, inputs);
		result->ordinary[index] = nodebus_driver_program_tick_level(&row->active,
			(0xe1u & (1u << index)) != 0, &result->used_kicks, &result->ordinary_level[index]);
	}
	unsigned transitions = row->flags & 24;
	if ((rule->notification_references[0] & 0x40) && (transitions == 8 || transitions == 16))
		notify(result, inputs, rule->notification_references[0], transitions == 16);
	row->flags &= (uint8_t)~24u;
	int recycling = row->active.recycle_ticks != 0;
	if ((rule->notification_references[1] & 0x40) && recycling != was_recycling)
		notify(result, inputs, rule->notification_references[1], recycling);
	return 1;
}
