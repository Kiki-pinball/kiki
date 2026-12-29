#include "platforms/spike/kernel/nodebus_driver_row.h"

static void cpu_ownership(nodebus_driver_row_t *row)
{
	if (row->flags & 1) row->flags = (uint8_t)((row->flags & ~1u) | 16u);
}

int nodebus_driver_row_activate(nodebus_driver_row_t *row,
	nodebus_pinnode_driver_fade_t *fade, int local)
{
	if (row->active.recycle_ticks) return 0;
	row->self_test = 0;
	row->active.kick_level = row->saved_kick_level;
	row->active.hold_level = row->saved_hold_level;
	row->active.kick_ticks = row->saved_kick_ticks;
	row->active.hold_ticks = row->saved_hold_ticks;
	row->active.delay_ticks = row->saved_delay_ticks;
	row->active.recycle_ticks = row->saved_recycle_ticks;
	row->active.cooldown_ticks = row->saved_cooldown_ticks;
	row->active.ramp_current = 0;
	if (local) row->flags |= 9;
	else cpu_ownership(row);
	nodebus_pinnode_driver_fade_release(fade);
	return 1;
}

static uint16_t little16(const uint8_t *bytes)
{
	return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

size_t nodebus_driver_config_payload_size(nodebus_driver_config_layout_t layout,
	const uint8_t *payload, size_t length)
{
	if (!payload || !length || length > 253 || payload[0] >= NODEBUS_DRIVER_ROWS)
		return 0;
	if (!nodebus_driver_config_valid(layout))
		return 0;
	if (nodebus_driver_config_extended(layout) && length == 1) return 1;
	size_t prefix = nodebus_driver_config_extended(layout) ? 48u : 47u;
	return length >= prefix ? prefix : 0;
}

int nodebus_driver_rows_configure(nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS],
	nodebus_pinnode_driver_fade_t fades[NODEBUS_DRIVER_ROWS],
	nodebus_driver_config_layout_t layout, const uint8_t *payload, size_t length,
	nodebus_driver_notification_t *notification)
{
	if (!rows || !fades || !notification ||
		!nodebus_driver_config_payload_size(layout, payload, length))
		return -1;
	int clear = length == 1;
	nodebus_driver_row_t *row = &rows[payload[0]];
	nodebus_driver_rule_t *rule = &row->rule;
	nodebus_pinnode_driver_fade_release(&fades[payload[0]]);
	const uint8_t zero[48] = {0};
	const uint8_t *p = clear ? zero : payload;
	row->saved_kick_level = p[1] ? (uint16_t)p[1] + 1 : 0;
	row->saved_hold_level = p[4] ? (uint16_t)p[4] + 1 : 0;
	row->saved_kick_ticks = little16(p + 2);
	row->saved_hold_ticks = little16(p + 5);
	row->active.ramp_step = little16(p + 7);
	row->saved_delay_ticks = little16(p + 9);
	row->saved_recycle_ticks = little16(p + 11);
	row->saved_cooldown_ticks = little16(p + 13);
	row->stop_delay_ticks = little16(p + 15);
	row->recycle_minimum_ticks[0] = little16(p + 17);
	row->recycle_minimum_ticks[1] = little16(p + 19);
	rule->window_reload_ticks = little16(p + 21);
	for (unsigned i = 0; i < 5; ++i) {
		unsigned offset = i < 3 ? i : i + 3;
		rule->trigger_references[i] = p[23 + offset];
		rule->trigger_conditions[i] = p[35 + (i < 3 ? i : i + 1)];
	}
	rule->cutoff_reference = p[26];
	row->stop_references[0] = p[27];
	rule->recycle_references[0] = p[28];
	row->stop_references[1] = p[31];
	rule->recycle_references[1] = p[32];
	rule->notification_references[0] = p[33];
	rule->notification_references[1] = p[34];
	rule->recycle_conditions[0] = p[38];
	rule->recycle_conditions[1] = p[41];
	rule->window_skip = p[42];
	rule->disable_after_triggers = p[43];
	rule->repeat_count = p[44];
	rule->cutoff_kick_ticks = p[45];
	rule->activation_limit = p[46] ? p[46] : 255;
	if (nodebus_driver_config_extended(layout)) rule->recycle_clamp_driver = p[47];
	*notification = (nodebus_driver_notification_t){0};
	if (p[33] & 0x40)
		*notification = (nodebus_driver_notification_t){1, p[33] & 63, 1, 0};
	return 1;
}

int nodebus_driver_is_self_test(uint8_t command, const uint8_t *payload, size_t length)
{
	if (command != 0x40 || !payload || length < 9 || payload[1] != 0xff || payload[2] != 1)
		return 0;
	for (size_t i = 3; i < length; ++i)
		if (payload[i]) return 0;
	return 1;
}

int nodebus_driver_rows_command(nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS],
	nodebus_pinnode_driver_fade_t fades[NODEBUS_DRIVER_ROWS], uint8_t command,
	const uint8_t *payload, size_t length)
{
	if (command != 0x40 && command != 0x4d) return -2;
	if (!rows || !fades || !payload || !length || length > 253 ||
		payload[0] >= NODEBUS_DRIVER_ROWS || (command == 0x40 && length > 1 && length < 9))
		return -1;
	nodebus_driver_row_t *row = &rows[payload[0]];
	nodebus_pinnode_driver_fade_t *fade = &fades[payload[0]];
	if (command == 0x40 && length == 1)
		return nodebus_driver_row_activate(row, fade, 0);
	uint8_t kick = 0, hold = 0, stop_reference = 0;
	uint16_t kick_ticks = 0, hold_ticks = 0, ramp = 0, delay = 0, stop_delay = 0;
	if (command == 0x40) {
		kick = payload[1]; hold = payload[4];
		kick_ticks = little16(payload + 2); hold_ticks = little16(payload + 5);
		ramp = little16(payload + 7);
		if (length >= 11) delay = little16(payload + 9);
		if (length >= 14) {
			stop_reference = payload[11];
			stop_delay = little16(payload + 12);
		}
	}
	if (!nodebus_driver_program_set(&row->active, kick, kick_ticks, hold,
		hold_ticks, ramp, delay)) return 0;
	row->saved_delay_ticks = delay;
	row->saved_recycle_ticks = row->saved_cooldown_ticks = 0;
	row->stop_delay_ticks = stop_delay;
	row->recycle_minimum_ticks[0] = row->recycle_minimum_ticks[1] = 0;
	row->stop_references[0] = stop_reference;
	row->stop_references[1] = 0;
	cpu_ownership(row);
	nodebus_pinnode_driver_fade_release(fade);
	return 1;
}
