#include "platforms/spike/kernel/nodebus_pin_output.h"

#include <stdlib.h>

int nodebus_pin_output_owned(const nodebus_output_sink_t *sink, unsigned slot)
{
	return sink && slot < NODEBUS_LED_SHADOW_SLOTS &&
		(sink->pin_nodes[slot].node.driver.layout || sink->ws_pin_nodes[slot].driver.state.layout);
}

int nodebus_pin_output_combined(const nodebus_output_sink_t *sink, unsigned slot)
{
	return sink && slot < NODEBUS_LED_SHADOW_SLOTS && sink->ws_pin_nodes[slot].driver.state.layout;
}

int nodebus_pin_output_active(const nodebus_output_sink_t *sink, unsigned slot)
{
	return nodebus_pin_output_owned(sink, slot) &&
		(!nodebus_pin_output_combined(sink, slot) || nodebus_output_slot_enabled(sink, (uint8_t)slot));
}

uint64_t nodebus_pin_output_target(const nodebus_output_sink_t *sink, unsigned slot)
{
	return nodebus_pin_output_combined(sink, slot) ? sink->ws_pin_nodes[slot].target_ms : sink->pin_nodes[slot].target_ms;
}

uint64_t nodebus_pin_output_pending(const nodebus_output_sink_t *sink, unsigned slot)
{
	return nodebus_pin_output_combined(sink, slot) ? sink->ws_pin_nodes[slot].pending_frames : sink->pin_nodes[slot].pending_frames;
}

int nodebus_pin_output_prepare(nodebus_output_sink_t *sink, unsigned slot, uint64_t now)
{
	return nodebus_pin_output_combined(sink, slot) ? nodebus_ws_pin_clock_prepare(&sink->ws_pin_nodes[slot], now)
		: nodebus_pin_clock_prepare(&sink->pin_nodes[slot], now);
}

int nodebus_pin_output_next(const nodebus_output_sink_t *sink, unsigned slot, nodebus_frame_time_t *time)
{
	if (nodebus_pin_output_combined(sink, slot)) return nodebus_ws_pin_clock_next(&sink->ws_pin_nodes[slot], time);
	nodebus_pin_time_t pin;
	if (!nodebus_pin_clock_next(&sink->pin_nodes[slot], &pin)) return 0;
	*time = (nodebus_frame_time_t){pin.ms, (uint8_t)(pin.fraction_32 * 3u)};
	return 1;
}

int nodebus_pin_output_rebase(nodebus_output_sink_t *sink, unsigned slot, uint64_t now)
{
	return nodebus_pin_output_combined(sink, slot) ? nodebus_ws_pin_clock_rebase(&sink->ws_pin_nodes[slot], now)
		: nodebus_pin_clock_rebase(&sink->pin_nodes[slot], now);
}

int nodebus_pin_output_command(uint8_t command)
{
	return (command >= 0x40 && command <= 0x46) || command == 0x48 ||
		command == 0x4c || command == 0x4d || command == 0x71 || command == 0xf0 || command == 0xf4;
}

void nodebus_pin_output_sync(nodebus_output_sink_t *sink, unsigned slot)
{
	if (nodebus_pin_output_combined(sink, slot)) return;
	nodebus_pin_lamp_clock_t *projection = &sink->pin_lamps[slot];
	const nodebus_pin_clock_t *clock = &sink->pin_nodes[slot];
	projection->lighting = clock->node.lighting;
	projection->clock_ms = clock->target_ms;
	projection->phase = clock->phase;
}

void nodebus_pin_output_notify(nodebus_output_sink_t *sink, unsigned slot,
	const nodebus_pin_driver_event_t *event)
{
	/* Combined notifications already mutate their aliased firmware bank.
	 * A host contact callback would incorrectly feed them into physical input. */
	if (nodebus_pin_output_combined(sink, slot)) return;
	uint16_t count = (uint16_t)atomic_load_explicit(
		&sink->pin_notification_count, memory_order_relaxed);
	for (unsigned i = 0; i < event->notification_count; ++i) {
		if (count == 1024) {
			atomic_fetch_add_explicit(&sink->pin_notification_drops, 1, memory_order_relaxed);
			continue;
		}
		unsigned at = (sink->pin_notification_head + count++) % 1024;
		sink->pin_notifications[at].slot = (uint8_t)slot;
		sink->pin_notifications[at].bit = event->notifications[i].index;
		sink->pin_notifications[at].value = event->notifications[i].value;
	}
	atomic_store_explicit(&sink->pin_notification_count, count, memory_order_release);
}

static void publish(nodebus_output_sink_t *sink, unsigned slot,
	const nodebus_pin_driver_event_t *event, nodebus_pin_output_changes_t *changes)
{
	for (unsigned row = 0; row < 9; ++row) {
		const nodebus_pin_driver_t *driver_state = nodebus_pin_output_combined(sink, slot)
			? &sink->ws_pin_nodes[slot].driver.state : &sink->pin_nodes[slot].node.driver;
		unsigned index = driver_state->control.order[row];
		uint32_t denominator = event->drive_denominator[index];
		if (!denominator) continue;
		uint32_t numerator = event->drive_numerator[index];
		uint8_t level = numerator >= denominator ? 255 :
			(uint8_t)((numerator * 255u + denominator / 2) / denominator);
		/* The 1280 Hz board has performed the check, including its GPIO/PWM
		 * writes. A 0.78 ms tap must not move a mechanism or kick a VPX ball.
		 * Project zero so a previously published drive can still release. */
		if (event->self_test_mask & (1u << index)) level = 0;
		if (changes && level != sink->pin_feedback_levels[slot][index]) {
			unsigned at = changes->count++;
			changes->rows[at].index = (uint8_t)index;
			changes->rows[at].level = level;
		}
		if (changes || nodebus_pin_output_combined(sink, slot))
			sink->pin_feedback_levels[slot][index] = level;
		if (level == sink->pin_published[slot][index]) continue;
		for (size_t i = 0; sink->profile && i < sink->profile->driver_count; ++i) {
			const machine_driver_t *driver = &sink->profile->drivers[i];
			if (driver->slot != slot || driver->dr_idx != index ||
			    driver->kind == MACHINE_DRIVER_SERVO || !driver->manual_id || !*driver->manual_id) continue;
			char *end;
			unsigned long id = strtoul(driver->manual_id, &end, 10);
			if (*end || id > UINT32_MAX) continue;
			if (kiki_coil_ring_push(&sink->pin_events, (uint32_t)id, level, 0) == KIKI_COIL_RING_PUSHED)
				sink->pin_published[slot][index] = level;
			break;
		}
	}
}

static int project_frame(nodebus_pin_clock_t *clock, nodebus_pin_lamp_clock_t *projection,
	nodebus_pin_frame_t *frame)
{
	projection->expiry_pending = 0;
	/* Publication precedes expiry, including its final fade step. */
	if (clock->node.lighting.receive_ticks == 1) {
		nodebus_pin_lighting_t lp = clock->node.lighting;
		while (nodebus_pin_lighting_service(&lp)) {}
		projection->lighting = lp;
		for (unsigned i = 0; i < lp.capacity; ++i)
			projection->expiry_levels[i] = nodebus_pin_lamp_clock_level(projection, i);
		projection->expiry_pending = 1;
	}
	if (!nodebus_pin_clock_step(clock, frame)) return 0;
	projection->lighting = clock->node.lighting;
	projection->clock_ms = clock->target_ms;
	projection->phase = clock->phase;
	return 1;
}

int nodebus_pin_output_project(nodebus_pin_clock_t *clock,
	nodebus_pin_lamp_clock_t *projection, uint64_t now, uint64_t *budget)
{
	if (!clock->node.driver.layout) return 1;
	for (;;) {
		if (!clock->pending_frames) {
			if (now <= clock->target_ms) return 1;
			if (!nodebus_pin_clock_prepare(clock, now)) return 0;
		}
		while (clock->pending_frames && *budget) {
			nodebus_pin_frame_t frame;
			if (!project_frame(clock, projection, &frame)) return 0;
			--*budget;
		}
		if (clock->pending_frames) return 0;
	}
}

int nodebus_pin_output_advance(nodebus_output_sink_t *sink, unsigned slot, uint64_t now, uint64_t budget)
{
	return nodebus_pin_output_advance_budget(sink, slot, now, &budget);
}

int nodebus_pin_output_advance_budget(nodebus_output_sink_t *sink, unsigned slot, uint64_t now, uint64_t *budget)
{
	if (!nodebus_pin_output_active(sink, slot)) return 1;
	if (sink->service_scope.native_frames) {
		/* The coordinator owns all live stepping. A caller may only verify
		 * that no unserviced frame remains at its admitted horizon. */
		if (!nodebus_pin_output_pending(sink, slot)) return nodebus_pin_output_target(sink, slot) == now;
		nodebus_frame_time_t next;
		return nodebus_pin_output_next(sink, slot, &next) &&
			nodebus_frame_time_compare(next, (nodebus_frame_time_t){now, 0}) > 0;
	}
	for (;;) {
		if (!nodebus_pin_output_pending(sink, slot)) {
			if (now <= nodebus_pin_output_target(sink, slot)) return 1;
			if (!nodebus_pin_output_prepare(sink, slot, now)) return 0;
		}
		while (nodebus_pin_output_pending(sink, slot) && *budget) {
			/* Reserve one complete service result before advancing firmware.
			 * A stalled consumer retains the exact unserviced clock suffix;
			 * it must not lose a short pulse and merely converge to OFF. */
			if (kiki_coil_ring_pending(&sink->pin_events) > KIKI_COIL_RING_CAPACITY - 9 ||
			    atomic_load_explicit(&sink->pin_notification_count, memory_order_relaxed) > 1024 - 18) return 0;
			if (!nodebus_pin_output_step_budget(sink, slot, NULL, budget)) return 0;
		}
		if (nodebus_pin_output_pending(sink, slot)) return 0;
	}
}

int nodebus_pin_output_step(nodebus_output_sink_t *sink, unsigned slot,
	nodebus_pin_output_changes_t *changes)
{
	uint64_t budget = 65536;
	return nodebus_pin_output_step_budget(sink, slot, changes, &budget);
}

int nodebus_pin_output_step_budget(nodebus_output_sink_t *sink, unsigned slot,
	nodebus_pin_output_changes_t *changes, uint64_t *budget)
{
	if (!nodebus_pin_output_active(sink, slot) || !budget || !*budget ||
	    kiki_coil_ring_pending(&sink->pin_events) > KIKI_COIL_RING_CAPACITY - 9 ||
	    atomic_load_explicit(&sink->pin_notification_count, memory_order_relaxed) > 1024 - 18) return 0;
	nodebus_pin_driver_event_t event;
	if (nodebus_pin_output_combined(sink, slot)) {
		if (!nodebus_ws_pin_clock_step(&sink->ws_pin_nodes[slot], &event, budget)) return 0;
	} else {
		nodebus_pin_frame_t frame;
		if (!project_frame(&sink->pin_nodes[slot], &sink->pin_lamps[slot], &frame)) return 0;
		--*budget;
		event = frame.driver;
	}
	if (changes) *changes = (nodebus_pin_output_changes_t){0};
	nodebus_pin_output_notify(sink, slot, &event);
	publish(sink, slot, &event, changes);
	nodebus_pin_output_sync(sink, slot);
	return 1;
}

void nodebus_pin_output_inputs(nodebus_output_sink_t *sink)
{
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot)
		if (nodebus_pin_output_owned(sink, slot)) {
			uint64_t levels = atomic_load_explicit(&sink->reflex.switch_closed[slot][0], memory_order_relaxed);
			levels |= (uint64_t)atomic_load_explicit(&sink->reflex.switch_closed[slot][1], memory_order_relaxed) << 32;
			if (nodebus_pin_output_combined(sink, slot)) {
				/* Semantic cold input boundary after the original startup sync;
				 * electrical acquisition and elapsed debounce are separate. */
				nodebus_ws_pin_driver_t *driver = &sink->ws_pin_nodes[slot].driver;
				driver->input_words[NODEBUS_WS_PIN_INPUT_LOGICAL] = (uint16_t)~levels;
				driver->input_words[NODEBUS_WS_PIN_INPUT_PHYSICAL] = (uint16_t)~levels;
				driver->input_words[NODEBUS_WS_PIN_INPUT_PREVIOUS] = (uint16_t)levels;
				driver->input_words[NODEBUS_WS_PIN_INPUT_REGISTERED] = 0;
				driver->input_words[NODEBUS_WS_PIN_INPUT_CHANGES] = 0;
				driver->input_words[NODEBUS_WS_PIN_INPUT_SIGNAL] = UINT16_MAX;
				continue;
			}
			/* The host stores closed contacts; firmware references compare raw
			 * input pins (zero is closed). Seed history with the cold input image
			 * so its first service does not invent an edge for resting contacts. */
			sink->pin_nodes[slot].node.driver.levels = ~levels;
			sink->pin_nodes[slot].node.driver.history = ~levels;
			sink->pin_nodes[slot].node.driver.physical_levels = ~levels;
			sink->pin_nodes[slot].node.driver.input_previous = levels;
			sink->pin_nodes[slot].node.driver.signal_mask = UINT64_MAX;
		}
	/* Remove the former subset owner, including on runtime reset. */
	size_t count = 0;
	for (size_t i = 0; i < sink->coil_program.count; ++i)
		if (!nodebus_pin_output_owned(sink, sink->coil_program.drivers[i].slot))
			sink->coil_program.drivers[count++] = sink->coil_program.drivers[i];
	sink->coil_program.count = count;
}

int nodebus_pin_output_project_combined(nodebus_ws_pin_clock_t *clock,
	uint64_t now, uint64_t *budget)
{
	if (!clock->driver.state.layout) return 1;
	for (;;) {
		if (!clock->pending_frames) {
			if (now <= clock->target_ms) return now == clock->target_ms;
			if (!nodebus_ws_pin_clock_prepare(clock, now)) return 0;
		}
		while (clock->pending_frames && *budget) {
			nodebus_pin_driver_event_t discarded;
			if (!nodebus_ws_pin_clock_step(clock, &discarded, budget)) return 0;
		}
		if (clock->pending_frames) return 0;
	}
}
