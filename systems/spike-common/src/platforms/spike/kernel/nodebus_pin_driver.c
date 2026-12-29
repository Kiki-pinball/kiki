#include "platforms/spike/kernel/nodebus_pin_driver.h"

#include <string.h>

static int supported(unsigned layout)
{
	return nodebus_driver_config_valid(layout);
}

static void effect(nodebus_pin_driver_event_t *event, uint8_t kind,
	uint8_t index, uint16_t mask, uint32_t value)
{
	event->effects[event->effect_count++] = (nodebus_pin_effect_t){value, mask, kind, index};
}

static void gpio(nodebus_pin_driver_t *s, nodebus_pin_driver_event_t *event,
	uint8_t port, uint16_t mask, uint32_t value)
{
	s->gpio[port] = (uint16_t)((s->gpio[port] & ~mask) | (value & mask));
	s->gpio_known[port] |= mask;
	effect(event, NODEBUS_PIN_EFFECT_GPIO, port, mask, value);
}

static void pwm(nodebus_pin_driver_t *s, nodebus_pin_driver_event_t *event,
	uint8_t index, uint16_t value)
{
	s->pwm[index] = value;
	s->pwm_known |= (uint8_t)(1u << index);
	effect(event, NODEBUS_PIN_EFFECT_PWM, index, 0, value);
}

static void reset_timer(nodebus_pin_driver_t *s, nodebus_pin_driver_event_t *event, uint8_t timer)
{
	++s->timer_resets[timer];
	effect(event, NODEBUS_PIN_EFFECT_TIMER_RESET, timer, 0, 0);
}

static void notification(nodebus_pin_driver_t *s, nodebus_pin_driver_event_t *event,
	const nodebus_driver_notification_t *n)
{
	uint64_t mask = UINT64_C(1) << n->index;
	s->registered |= mask;
	if (!n->force_change && !!(s->levels & mask) == !!n->value) return;
	s->levels = (s->levels & ~mask) | (n->value ? mask : 0);
	s->pending_changes |= mask;
	event->notifications[event->notification_count++] = *n;
	if (s->signal_mask & mask) {
		nodebus_pin_driver_request_service(s);
		effect(event, NODEBUS_PIN_EFFECT_SIGNAL, 0, 0, 1);
	}
}

int nodebus_pin_driver_init(nodebus_pin_driver_t *s, unsigned layout)
{
	if (!s || (layout && !supported(layout))) return 0;
	memset(s, 0, sizeof(*s));
	s->layout = (uint8_t)layout;
	if (!layout) return 1;
	s->control.recovery_reload = 128;
	return nodebus_pin_driver_initialize(s);
}

int nodebus_pin_driver_initialize(nodebus_pin_driver_t *s)
{
	if (!s || !supported(s->layout)) return 0;
	uint32_t reload = s->control.recovery_reload;
	nodebus_driver_control_init(&s->control);
	s->control.recovery_reload = reload;
	memset(s->rows, 0, sizeof(s->rows));
	memset(s->fades, 0, sizeof(s->fades));
	memset(s->pwm, 0, sizeof(s->pwm));
	s->pwm_known = 15;
	++s->timer_resets[0]; ++s->timer_resets[1];
	s->enabled = UINT16_MAX;
	s->startup_ticks = 1280;
	s->recovery_ticks = 0;
	return 1;
}

static int row_is_zero(const nodebus_driver_row_t *r, const nodebus_pinnode_driver_fade_t *f)
{
	const nodebus_driver_program_t *p = &r->active;
	const nodebus_driver_rule_t *rule = &r->rule;
	if (p->kick_level | p->hold_level | p->kick_ticks | p->hold_ticks | p->gpio_accumulator |
		p->delay_ticks | p->recycle_ticks | p->cooldown_ticks | p->ramp_current | p->ramp_step |
		r->saved_kick_level | r->saved_hold_level | r->saved_kick_ticks | r->saved_hold_ticks |
		r->saved_delay_ticks | r->saved_recycle_ticks | r->saved_cooldown_ticks | r->stop_delay_ticks |
		r->flags | r->self_test | rule->window_ticks | rule->window_reload_ticks | rule->cutoff_kick_ticks |
		rule->cutoff_reference | rule->repeat_count | rule->repeats_remaining | rule->activation_limit |
		rule->activations_remaining | rule->disable_after_triggers | rule->window_count |
		rule->window_skip | rule->recycle_clamp_driver | f->fade.current | f->fade.target |
		f->fade.step | f->fade.accumulator | f->fade.bit | f->owns_output) return 0;
	for (unsigned i = 0; i < 5; ++i)
		if (rule->trigger_references[i] | rule->trigger_conditions[i]) return 0;
	for (unsigned i = 0; i < 2; ++i)
		if (r->recycle_minimum_ticks[i] | r->stop_references[i] | rule->recycle_references[i] |
			rule->recycle_conditions[i] | rule->notification_references[i]) return 0;
	return 1;
}

/* Unsupported partitions contain no semantic state. C padding is not part of
 * the checkpoint contract and must not determine whether a copy is accepted. */
static int unsupported_is_zero(const nodebus_pin_driver_t *s)
{
	const nodebus_driver_pattern_t *p = &s->pattern.playback;
	if (s->levels | s->history | s->registered | s->pending_changes | s->signal_mask |
		s->physical_levels | s->input_previous | s->input_suppressed |
		s->startup_ticks | s->recovery_ticks | s->diagnostics | s->current_input_tick | s->asserted_input_tick |
		s->enabled | s->layout | s->pwm_known | s->service_requested |
		s->control.recovery_reload | s->control.kick_limit | s->control.mode |
		p->remaining | p->position | p->index | p->flags | p->repeat | p->countdown) return 0;
	for (unsigned i = 0; i < 9; ++i)
		if (s->control.order[i] || !row_is_zero(&s->rows[i], &s->fades[i])) return 0;
	for (unsigned i = 0; i < 2; ++i)
		if (s->timer_resets[i] | s->control.prescaler[i] | s->control.reset_match[i]) return 0;
	for (unsigned i = 0; i < 3; ++i)
		if (s->gpio[i] | s->gpio_known[i]) return 0;
	for (unsigned i = 0; i < 4; ++i) if (s->pwm[i]) return 0;
	for (unsigned i = 0; i < sizeof(s->pattern.bytes); ++i) if (s->pattern.bytes[i]) return 0;
	for (unsigned i = 0; i < sizeof(s->program_kinds); ++i) if (s->program_kinds[i]) return 0;
	return 1;
}

int nodebus_pin_driver_read_inputs(nodebus_pin_driver_t *s, uint8_t command, uint8_t raw[8])
{
	if (!s || !raw || !supported(s->layout)) return 0;
	uint64_t value;
	if (command == 0x11) {
		value = (s->levels & ~s->pending_changes) | (~s->input_previous & s->pending_changes);
		s->pending_changes &= ~(s->input_previous ^ s->levels);
		s->service_requested = 0;
		if (s->pending_changes & s->signal_mask) nodebus_pin_driver_request_service(s);
		s->input_previous = value;
		value &= ~s->input_suppressed;
	} else if (command == 0x10) {
		s->service_requested = 0;
		s->input_previous = s->physical_levels;
		value = s->physical_levels & ~s->input_suppressed;
	} else if (command == 0x12) value = s->signal_mask;
	else return 0;
	for (unsigned byte = 0; byte < 8; ++byte) raw[byte] = (uint8_t)(value >> (byte * 8));
	return 1;
}

void nodebus_pin_driver_request_service(nodebus_pin_driver_t *s)
{
	if (!s->service_requested) s->asserted_input_tick = s->current_input_tick;
	s->service_requested = 1;
}

uint16_t nodebus_pin_driver_input_age(const nodebus_pin_driver_t *s, int requested)
{
	uint32_t elapsed = s->current_input_tick - s->asserted_input_tick;
	return (uint16_t)((elapsed > 0x7fffu ? 0x7fffu : elapsed) | (requested ? 0 : 0x8000u));
}

int nodebus_pin_driver_valid(const nodebus_pin_driver_t *s, unsigned layout)
{
	if (!s || s->layout != layout || s->service_requested > 1 || (layout && !supported(layout))) return 0;
	if (!layout) return unsupported_is_zero(s);
	unsigned seen = 0;
	for (unsigned i = 0; i < 9; ++i) {
		if (s->control.order[i] >= 9 || (seen & (1u << s->control.order[i]))) return 0;
		seen |= 1u << s->control.order[i];
		if (s->rows[i].self_test > 1 || s->fades[i].owns_output > 1 || s->fades[i].fade.bit > 1) return 0;
	}
	const nodebus_driver_pattern_t *p = &s->pattern.playback;
	if (nodebus_driver_config_records(layout)) {
		if (p->remaining | p->position | p->index | p->flags | p->repeat | p->countdown) return 0;
	} else {
		for (unsigned i = 0; i < sizeof(s->program_kinds); ++i) if (s->program_kinds[i]) return 0;
	}
	if (p->index >= 9 || (p->flags & 15) ||
		(uint32_t)p->position + p->remaining > 8u * sizeof(s->pattern.bytes) || s->pwm_known > 15) return 0;
	for (unsigned i = 0; i < 3; ++i)
		if ((s->gpio[i] | s->gpio_known[i]) & 0xf000) return 0;
	return 1;
}

int nodebus_pin_driver_command(nodebus_pin_driver_t *s, uint8_t command,
	const uint8_t *payload, size_t length, nodebus_pin_driver_event_t *event)
{
	if (!s || !event || (!payload && length) || length > 253) return -1;
	if (!supported(s->layout)) return 0;
	nodebus_pin_driver_event_t next = {0};
	int result;
	if (command == 0x40 || command == 0x4d) {
		result = nodebus_driver_rows_command(s->rows, s->fades, command, payload, length);
		if (result < 0) return result;
		/* Tag only an accepted drive on this 1280 Hz board. The combined
		 * WS/pin board shares the row decoder but its ticks last 1/60 s. */
		if (result)
			s->rows[payload[0]].self_test = (uint8_t)nodebus_driver_is_self_test(command, payload, length);
		*event = next;
		return result ? 1 : 2;
	} else if (command == 0x41) {
		nodebus_driver_notification_t n;
		/* Validate before retiring either reference: invalid commands are atomic.
		 * The original 1.39 handler retires reference 0 to raw 1 and reference
		 * 1 to raw 0, in that order, only when its index is removed/replaced.
		 * Polarity-only changes retain the old reference. Older layouts do
		 * not perform these retirement writes. */
		if (!nodebus_driver_config_payload_size(s->layout, payload, length)) return -1;
		if (nodebus_driver_config_retires_notifications(s->layout)) {
			const nodebus_driver_rule_t *old = &s->rows[payload[0]].rule;
			for (unsigned i = 0; i < 2; ++i) {
				uint8_t before = old->notification_references[i];
				uint8_t after = length == 1 ? 0 : payload[33 + i];
				if ((before & 0x40) && (!(after & 0x40) || ((before ^ after) & 63))) {
					nodebus_driver_notification_t retired = {1, before & 63, i == 0, 0};
					notification(s, &next, &retired);
				}
			}
		}
		result = nodebus_driver_rows_configure(s->rows, s->fades,
			(nodebus_driver_config_layout_t)s->layout, payload, length, &n);
		if (result < 0) return result;
		if (n.valid) notification(s, &next, &n);
	} else if (command == 0x45) {
		if (nodebus_driver_config_records(s->layout)) {
			if (!length) return -1;
			if (payload[0] == 0) {
				if (length < 3 || payload[1] >= sizeof(s->program_kinds)) return -1;
				s->program_kinds[payload[1]] = payload[2];
			} else if (payload[0] > 2) {
				s->diagnostics |= UINT32_C(0x20000);
			}
		} else {
			if (length < 4 || payload[0] >= 9 || !nodebus_driver_pattern_set(&s->pattern.playback,
				payload[0], 0,
				(uint16_t)(payload[1] | (uint16_t)payload[2] << 8), payload[3], sizeof(s->pattern.bytes))) return -1;
			nodebus_pinnode_driver_fade_release(&s->fades[payload[0]]);
		}
	} else if (command == 0x46) {
		if (length < 2) return -1;
		s->enabled = (uint16_t)~(payload[0] | (uint16_t)payload[1] << 8);
	} else if (command == 0x4c) {
		if (length < 3 || payload[0] >= 9) return -1;
		nodebus_pinnode_driver_fade_set(&s->fades[payload[0]], payload[1], payload[2]);
	} else if (command == 0xf4) {
		if (!nodebus_driver_pattern_load(&s->pattern, payload, length)) return -1;
	} else if (command == 0x71) {
		if (length < 8) return -1;
		s->signal_mask = 0;
		for (unsigned byte = 0; byte < 8; ++byte)
			s->signal_mask |= (uint64_t)payload[byte] << (byte * 8);
	} else if (command == 0xf0) {
		if (length < 1) return -1;
		if (payload[0] & 0x10u) {
			s->service_requested = 0;
			if (payload[0] & 1u) nodebus_pin_driver_request_service(s);
		}
	} else {
		size_t reply_length = 0;
		result = nodebus_driver_control_command(&s->control, command, payload, length,
			next.reply, sizeof(next.reply), &reply_length);
		if (result <= 0) return result;
		next.reply_length = (uint8_t)reply_length;
	}
	*event = next;
	return 1;
}

static const uint8_t gpio_ports[9] = {0, 2, 0, 0, 1, 0, 0, 0, 1};
static const uint16_t gpio_masks[9] = {0, 1, 64, 128, 1, 0, 0, 0, 1024};

int nodebus_pin_driver_service(nodebus_pin_driver_t *s, nodebus_pin_lighting_t *lp,
	int scan_inputs, nodebus_pin_driver_event_t *event)
{
	if (!s || !lp || !event || !supported(s->layout) ||
		!nodebus_pin_driver_valid(s, s->layout)) return 0;
	*event = (nodebus_pin_driver_event_t){0};
	if (s->startup_ticks) {
		--s->startup_ticks;
		gpio(s, event, 1, 256, s->startup_ticks ? UINT32_MAX : 0);
		return 1;
	}
	nodebus_driver_inputs_t inputs = {s->levels, s->levels ^ s->history};
	if (scan_inputs) s->history = s->levels;
	if (s->recovery_ticks && !--s->recovery_ticks) {
		gpio(s, event, 1, 256, 0);
		s->diagnostics |= 0x10000;
		if (!s->control.mode) {
			s->enabled = UINT16_MAX;
			for (unsigned i = 0; i < 6; ++i) lp->enabled[i] = UINT16_MAX;
		}
	}
	nodebus_driver_service_result_t service = {0};
	for (unsigned slot = 0; slot < 9; ++slot) {
		unsigned index = s->control.order[slot], first = service.notification_count;
		(void)nodebus_driver_row_service(s->rows, s->fades,
			(nodebus_driver_config_layout_t)s->layout, index, s->control.kick_limit,
			lp->receive_ticks != 0, scan_inputs ? &inputs : NULL, &service);
		for (unsigned i = first; i < service.notification_count; ++i)
			notification(s, event, &service.notifications[i]);
		uint16_t value = service.ordinary[index];
		uint32_t numerator = service.ordinary_level[index], denominator = 256;
		/* A blocked row can wait several frames for its one allotted kick. */
		int self_test = s->rows[index].self_test && numerator;
		if (self_test) s->rows[index].self_test = 0;
		int is_pwm = (0xe1u >> index) & 1u;
		int enabled = (s->enabled & (1u << index)) != 0;
		if (!nodebus_driver_config_records(s->layout) &&
		    nodebus_driver_pattern_tick(&s->pattern.playback, (uint8_t)index,
			s->pattern.bytes, sizeof(s->pattern.bytes), enabled, lp->receive_ticks != 0, &value) == 1) {
			self_test = 0;
			numerator = value;
			denominator = 1;
		}
		if (nodebus_pinnode_driver_fade_tick(&s->fades[index], is_pwm,
			enabled, lp->receive_ticks != 0, &value)) {
			self_test = 0;
			unsigned current = s->fades[index].fade.current;
			numerator = current <= 1023 ? 0 : current <= 32768 ? current : 65536 - current;
			denominator = 32768;
		}
		if (is_pwm) {
			numerator = value;
			denominator = (uint32_t)s->control.reset_match[index ? 1 : 0] + 1;
		}
		if (!enabled) value = 0;
		if (enabled && self_test) event->self_test_mask |= (uint16_t)(1u << index);
		event->drive_numerator[index] = enabled ? numerator : 0;
		event->drive_denominator[index] = denominator;
		if ((0xe1u >> index) & 1u) pwm(s, event, index ? (uint8_t)(index - 4) : 0, value);
		else gpio(s, event, gpio_ports[index], gpio_masks[index], value ? 0 : UINT32_MAX);
	}
	return 1;
}

int nodebus_pin_driver_shutdown(nodebus_pin_driver_t *s, nodebus_pin_lighting_t *lp,
	nodebus_pin_driver_event_t *event)
{
	if (!s || !lp || !event || !supported(s->layout)) return 0;
	*event = (nodebus_pin_driver_event_t){0};
	for (unsigned i = 0; i < 9; ++i) {
		nodebus_driver_row_t *row = &s->rows[i];
		row->self_test = 0;
		row->active.kick_level = row->active.hold_level = 0;
		row->active.kick_ticks = row->active.hold_ticks = 0;
		nodebus_pinnode_driver_fade_release(&s->fades[i]);
		if (row->flags & 1) {
			if (row->flags & 32) {
				memset(row->rule.trigger_references, 0, sizeof(row->rule.trigger_references));
				row->flags &= (uint8_t)~32u;
			}
			row->flags = (uint8_t)((row->flags & ~1u) | 16u);
		}
	}
	/* LPC13xx GPIODATA address bits13:2 select the written port bits.
	 * The newer aliases are different pins, not synonyms for the older ones. */
	if (s->layout == NODEBUS_DRIVER_CONFIG_BASE) {
		const uint8_t ports[] = {0, 2, 0, 0, 1, 1, 1, 1, 1};
		const uint16_t masks[] = {2048, 1, 64, 128, 1, 2, 4, 8, 1024};
		for (unsigned i = 0; i < 9; ++i) gpio(s, event, ports[i], masks[i], UINT32_MAX);
	} else {
		gpio(s, event, 2, 4, UINT32_MAX);
		gpio(s, event, 0, 1, UINT32_MAX); gpio(s, event, 0, 1, UINT32_MAX);
		gpio(s, event, 1, 2, UINT32_MAX); gpio(s, event, 1, 2, UINT32_MAX);
	}
	pwm(s, event, 0, 0); reset_timer(s, event, 0);
	for (unsigned i = 1; i < 4; ++i) pwm(s, event, (uint8_t)i, 0);
	reset_timer(s, event, 1);
	gpio(s, event, 1, 256, UINT32_MAX);
	if (!s->startup_ticks) {
		s->diagnostics |= 0x80;
		s->recovery_ticks = s->control.recovery_reload;
		if (s->control.mode != 2) {
			s->enabled = 0;
			memset(lp->enabled, 0, sizeof(lp->enabled));
		}
	}
	return 1;
}

uint16_t nodebus_pin_driver_outputs(const nodebus_pin_driver_t *s, uint16_t values[9])
{
	if (!s || !values || !supported(s->layout)) return 0;
	uint16_t known = 0;
	for (unsigned i = 0; i < 9; ++i) {
		if ((0xe1u >> i) & 1u) {
			unsigned p = i ? i - 4 : 0;
			values[i] = s->pwm[p];
			if (s->pwm_known & (1u << p)) known |= (uint16_t)(1u << i);
		} else {
			values[i] = !(s->gpio[gpio_ports[i]] & gpio_masks[i]);
			if (s->gpio_known[gpio_ports[i]] & gpio_masks[i]) known |= (uint16_t)(1u << i);
		}
	}
	return known;
}
