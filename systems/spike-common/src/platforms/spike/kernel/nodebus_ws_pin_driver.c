#include "platforms/spike/kernel/nodebus_ws_pin_driver.h"

#include <string.h>

static int supported(unsigned layout)
{
	return layout == NODEBUS_DRIVER_CONFIG_BASE || layout == NODEBUS_DRIVER_CONFIG_EXTENDED;
}

int nodebus_ws_pin_driver_init(nodebus_ws_pin_driver_t *s, unsigned layout)
{
	if (!s || !supported(layout)) return 0;
	memset(s, 0, sizeof(*s));
	s->state.layout = (uint8_t)layout;
	s->state.control.recovery_reload = 6;
	return nodebus_ws_pin_driver_initialize(s);
}

int nodebus_ws_pin_driver_initialize(nodebus_ws_pin_driver_t *s)
{
	if (!s || !supported(s->state.layout)) return 0;
	nodebus_pin_driver_t *d = &s->state;
	uint32_t reload = d->control.recovery_reload;
	nodebus_driver_control_init(&d->control);
	d->control.recovery_reload = reload;
	memset(d->rows, 0, sizeof(d->rows));
	memset(d->fades, 0, sizeof(d->fades));
	memset(d->pwm, 0, sizeof(d->pwm));
	d->pwm_known = 15;
	++d->timer_resets[0]; ++d->timer_resets[1];
	d->enabled = UINT16_MAX;
	d->startup_ticks = 60;
	d->recovery_ticks = 0;
	return 1;
}

int nodebus_ws_pin_driver_valid(const nodebus_ws_pin_driver_t *s)
{
	return s && supported(s->state.layout) &&
		nodebus_pin_driver_valid(&s->state, s->state.layout);
}

void nodebus_ws_pin_driver_request_service(nodebus_ws_pin_driver_t *s)
{
	if (!(s->pending_irq_flags & 1u)) s->state.asserted_input_tick = s->state.current_input_tick;
	s->pending_irq_flags |= 1u;
}

static void notification(nodebus_ws_pin_driver_t *s, nodebus_pin_driver_event_t *event,
	const nodebus_driver_notification_t *n)
{
	unsigned index = n->index & 15u, word = index / 2u;
	uint16_t mask = (uint16_t)(1u << index);
	s->input_words[NODEBUS_WS_PIN_INPUT_REGISTERED + word] |= mask;
	uint16_t *logical = &s->input_words[NODEBUS_WS_PIN_INPUT_LOGICAL + word];
	uint16_t value = n->value ? mask : 0;
	if (!n->force_change && (*logical & mask) == value) return;
	*logical = (uint16_t)((*logical & ~mask) | value);
	s->input_words[NODEBUS_WS_PIN_INPUT_CHANGES + word] |= mask;
	event->notifications[event->notification_count++] =
		(nodebus_driver_notification_t){1, (uint8_t)index, n->value, n->force_change};
	if (s->input_words[NODEBUS_WS_PIN_INPUT_SIGNAL + word] & mask) {
		nodebus_ws_pin_driver_request_service(s);
		event->effects[event->effect_count++] = (nodebus_pin_effect_t){1, 0, NODEBUS_PIN_EFFECT_SIGNAL, 0};
	}
}

int nodebus_ws_pin_driver_command(nodebus_ws_pin_driver_t *s, uint8_t command,
	const uint8_t *payload, size_t length, nodebus_pin_driver_event_t *event)
{
	if (!s || !event || (!payload && length) || length > 253 ||
	    !supported(s->state.layout)) return -1;
	nodebus_pin_driver_t *d = &s->state;
	nodebus_pin_driver_event_t next = {0};
	int result;
	if (command == 0x40 || command == 0x4d) {
		result = nodebus_driver_rows_command(d->rows, d->fades, command, payload, length);
		if (result < 0) return -1;
		if (!result) { *event = next; return 2; }
	} else if (command == 0x41) {
		if (!nodebus_driver_config_payload_size((nodebus_driver_config_layout_t)d->layout, payload, length))
			return -1;
		/* These packet fields have no storage in the combined row. Its
		 * three triggers, one stop/recycle and four conditions retain the
		 * common offsets; the shorter record has no window counters. */
		uint8_t p[48] = {0};
		size_t prefix = d->layout == NODEBUS_DRIVER_CONFIG_EXTENDED ? 48u : 47u;
		memcpy(p, payload, length == 1 ? 1 : prefix);
		memset(p + 19, 0, 4); memset(p + 29, 0, 4); memset(p + 39, 0, 5);
		nodebus_driver_notification_t n;
		(void)nodebus_driver_rows_configure(d->rows, d->fades,
			(nodebus_driver_config_layout_t)d->layout, p, length == 1 ? 1 : prefix, &n);
		if (n.valid) notification(s, &next, &n);
	} else if (command == 0x45 || command == 0xf4) {
		/* Exact combined dispatchers perform no mutation for either opcode. */
	} else if (command == 0x46) {
		if (length < 2) return -1;
		d->enabled = (uint16_t)~((uint16_t)payload[0] | ((uint16_t)payload[1] << 8));
	} else if (command == 0x4c) {
		if (length < 3 || payload[0] >= NODEBUS_DRIVER_ROWS) return -1;
		nodebus_ws_driver_fade_set(&d->fades[payload[0]], payload[1], payload[2]);
	} else if (command == 0x71) {
		if (length < 2) return -1;
		s->input_words[NODEBUS_WS_PIN_INPUT_SIGNAL] =
			(uint16_t)((uint16_t)payload[0] | ((uint16_t)payload[1] << 8));
	} else if (command == 0xf0) {
		if (length < 1) return -1;
		if (payload[0] & 0x10u) {
			s->pending_irq_flags &= (uint8_t)~1u;
			if (payload[0] & 1u) nodebus_ws_pin_driver_request_service(s);
		}
	} else {
		size_t reply_length = 0;
		result = nodebus_driver_control_command(&d->control, command, payload, length,
			next.reply, sizeof(next.reply), &reply_length);
		if (result <= 0) return result;
		next.reply_length = (uint8_t)reply_length;
	}
	*event = next;
	return 1;
}

static void gpio(nodebus_pin_driver_t *d, nodebus_pin_driver_event_t *event,
	uint8_t port, uint16_t mask, uint32_t value)
{
	d->gpio[port] = (uint16_t)((d->gpio[port] & ~mask) | (value & mask));
	d->gpio_known[port] |= mask;
	event->effects[event->effect_count++] = (nodebus_pin_effect_t){value, mask, NODEBUS_PIN_EFFECT_GPIO, port};
}

int nodebus_ws_pin_driver_service(nodebus_ws_pin_driver_t *s,
	int receive_active, nodebus_ws_pin_driver_event_t *event)
{
	if (!event || !nodebus_ws_pin_driver_valid(s)) return 0;
	nodebus_pin_driver_t *d = &s->state;
	*event = (nodebus_ws_pin_driver_event_t){0};
	if (d->startup_ticks) { --d->startup_ticks; return 1; }
	if (d->recovery_ticks && !--d->recovery_ticks) {
		d->diagnostics |= 0x10000;
		if (!d->control.mode) { d->enabled = UINT16_MAX; event->enable_lamps = 1; }
	}
	static const uint8_t ports[9] = {0, 2, 0, 0, 1, 0, 0, 0, 1};
	static const uint16_t masks[9] = {0, 1, 64, 128, 1, 0, 0, 0, 1024};
	uint8_t used = 0;
	for (unsigned slot = 0; slot < 9; ++slot) {
		unsigned index = d->control.order[slot];
		nodebus_driver_row_t *row = &d->rows[index];
		int was_recycling = row->active.recycle_ticks != 0;
		int is_pwm = (0xe1u >> index) & 1u;
		uint16_t value = 0, level = 0;
		if (nodebus_driver_program_begin(&row->active, used, d->control.kick_limit, receive_active)) {
			if (!row->active.cooldown_ticks) row->rule.activations_remaining = row->rule.activation_limit;
			value = nodebus_driver_program_tick_level(&row->active, is_pwm, &used, &level);
		}
		unsigned transitions = row->flags & 24u;
		if ((row->rule.notification_references[0] & 0x40) && (transitions == 8 || transitions == 16)) {
			nodebus_driver_notification_t n = {1, row->rule.notification_references[0] & 15u, transitions == 16, 1};
			notification(s, &event->driver, &n);
		}
		row->flags &= (uint8_t)~24u;
		int recycling = row->active.recycle_ticks != 0;
		if ((row->rule.notification_references[1] & 0x40) && recycling != was_recycling) {
			nodebus_driver_notification_t n = {1, row->rule.notification_references[1] & 15u, recycling, 1};
			notification(s, &event->driver, &n);
		}
		int enabled = (d->enabled & (1u << index)) != 0;
		uint32_t numerator = level, denominator = 256;
		if (nodebus_pinnode_driver_fade_tick(&d->fades[index], is_pwm, enabled, receive_active, &value)) {
			unsigned current = d->fades[index].fade.current;
			numerator = current <= 1023 ? 0 : current <= 32768 ? current : 65536 - current;
			denominator = 32768;
		}
		if (is_pwm) { numerator = value; denominator = (uint32_t)d->control.reset_match[index ? 1 : 0] + 1; }
		if (!enabled) value = 0;
		event->driver.drive_numerator[index] = enabled ? numerator : 0;
		event->driver.drive_denominator[index] = denominator;
		if (is_pwm) {
			unsigned p = index ? index - 4 : 0;
			d->pwm[p] = value; d->pwm_known |= (uint8_t)(1u << p);
			event->driver.effects[event->driver.effect_count++] =
				(nodebus_pin_effect_t){value, 0, NODEBUS_PIN_EFFECT_PWM, (uint8_t)p};
		} else gpio(d, &event->driver, ports[index], masks[index], value ? 0 : UINT32_MAX);
	}
	return 1;
}

int nodebus_ws_pin_driver_read_inputs(nodebus_ws_pin_driver_t *s,
	uint8_t command, uint8_t raw[8])
{
	if (!raw || !nodebus_ws_pin_driver_valid(s)) return 0;
	uint16_t value;
	if (command == 0x10) {
		s->pending_irq_flags &= (uint8_t)~1u;
		value = s->input_words[NODEBUS_WS_PIN_INPUT_PHYSICAL];
		s->input_words[NODEBUS_WS_PIN_INPUT_PREVIOUS] = value;
		value &= (uint16_t)~s->input_words[NODEBUS_WS_PIN_INPUT_SUPPRESSED];
	} else if (command == 0x11) {
		s->pending_irq_flags &= (uint8_t)~1u;
		uint16_t levels = s->input_words[NODEBUS_WS_PIN_INPUT_LOGICAL];
		uint16_t changes = s->input_words[NODEBUS_WS_PIN_INPUT_CHANGES];
		uint16_t previous = s->input_words[NODEBUS_WS_PIN_INPUT_PREVIOUS];
		value = (uint16_t)((levels & ~changes) | (~previous & changes));
		s->input_words[NODEBUS_WS_PIN_INPUT_CHANGES] &= (uint16_t)~(previous ^ levels);
		s->input_words[NODEBUS_WS_PIN_INPUT_PREVIOUS] = value;
		value &= (uint16_t)~s->input_words[NODEBUS_WS_PIN_INPUT_SUPPRESSED];
		if (s->input_words[NODEBUS_WS_PIN_INPUT_CHANGES] & s->input_words[NODEBUS_WS_PIN_INPUT_SIGNAL])
			nodebus_ws_pin_driver_request_service(s);
	} else if (command == 0x12) value = s->input_words[NODEBUS_WS_PIN_INPUT_SIGNAL];
	else return 0;
	memset(raw, 0, 8); raw[0] = (uint8_t)value; raw[1] = (uint8_t)(value >> 8);
	return 1;
}
