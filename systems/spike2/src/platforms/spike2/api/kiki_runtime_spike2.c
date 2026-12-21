#include "platforms/spike2/api/kiki_runtime_spike2.h"

#include "api/kiki_guest_resource.h"
#include "loader/profile_rva.h"
#include "platforms/spike/kernel/spike2_i2c.h"
#include "platforms/spike/kernel/nodebus_pin_output.h"

#include "host/run_log.h"
#include "host/host_spin.h"
#include "host/host_thread.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SPIKE2_SEND_COUNTER_COUNT 32u
#define SPIKE2_NODE_RECORD_COUNT 32u
#define SPIKE2_FIRMWARE_RECORD_LIMIT 64u
#define SPIKE2_NODE_RECORD_KEY1_OFFSET 0x58u
#define SPIKE2_FIRMWARE_NEXT_OFFSET 0x3cu

static const char *const spike2_environment[] = {
	"HOME=/root",
	"PATH=/bin:/usr/bin",
	"SPIKE_PATH=/usr/local/spike",
	"LANG=C",
	"LC_ALL=C",
	"GAMES_PATH=/games",
	"DUMP_PATH=/dump",
	"LOG_PATH=/dump/log",
	"SPIKE_MENU=/usr/local/spike/spike_menu/game",
	"DISPLAY_LINK=display.hex",
	"NODEBUS_DEV=/dev/ttyS4",
	"CONSOLE_LOG=/dev/null",
	"CONSOLE_INPUT=/dev/null",
	"DISPLAY_TYPE=LCD",
	"BOOT_DISPLAY=/usr/local/bin/boot_display",
	"DPRINT=/usr/local/bin/dprint",
	"CONAGENT=/games/conagent",
	"GAME=/games/game",
	"LD_PRELOAD=" KIKI_SPIKE2_HEADLESS_GUEST_PATH,
	"GST_PLUGIN_PATH=/usr/lib/kiki-gstreamer-0.10",
	"GST_PLUGIN_SYSTEM_PATH=/usr/lib/kiki-gstreamer-0.10",
	"GST_REGISTRY=/tmp/kiki/gstreamer-registry.bin",
	"GST_REGISTRY_FORK=no",
	NULL,
};

static const kiki_runtime_spike2_launch_contract_t spike2_launch_contract = {
	.executable_guest_path = "/games/game",
	.game_guest_root_path = "/games",
	.initial_cwd = "/games",
	.environment = spike2_environment,
};

#if defined(_MSC_VER)
static __declspec(thread) uint8_t feedback_thread_identity;
#else
static _Thread_local uint8_t feedback_thread_identity;
#endif

static int feedback_lock(kiki_runtime_spike2_feedback_t *feedback)
{
	/* The TLS address is an opaque identity, unique among live threads. Keeping
	 * ownership per scheduler also permits nested scopes for different runtimes. */
	uintptr_t owner = (uintptr_t)&feedback_thread_identity;
	if (atomic_load_explicit(&feedback->guard_owner, memory_order_relaxed) == owner) {
		++feedback->guard_depth;
		return 0;
	}
	host_fast_lock(&feedback->guard_lock);
	atomic_store_explicit(&feedback->guard_owner, owner, memory_order_relaxed);
	feedback->guard_depth = 1;
	return 1;
}

static void feedback_unlock(kiki_runtime_spike2_feedback_t *feedback)
{
	if (!--feedback->guard_depth) {
		atomic_store_explicit(&feedback->guard_owner, 0, memory_order_release);
		host_fast_unlock(&feedback->guard_lock);
	}
}

static void feedback_switch_observer(
	uint8_t channel, uint8_t bit, int closed, uint64_t now_ms, void *user)
{
	kiki_runtime_spike2_feedback_t *feedback =
		(kiki_runtime_spike2_feedback_t *)user;
	if (feedback && feedback->output)
		nodebus_output_set_switch(
			feedback->output, channel, bit, closed, now_ms);
}

static int service_motors(kiki_runtime_spike2_feedback_t *feedback, uint64_t now_ms)
{
	int edges = spike2_input_service_motor_positions(
		feedback->input, now_ms, feedback_switch_observer, feedback);
	if (edges < 0) return edges;
	/* The guest device thread produces both fire and stop in the UART ring.
	 * A slow host therefore observes them in order. Retry a full-ring stop
	 * on the next service instead of silently leaving its motor energized. */
	uint8_t retry_pending = 0;
	for (size_t i = 0; i < SPIKE2_INPUT_MOTOR_POSITION_CAPACITY; ++i) {
		spike2_input_motor_position_state_t *state = &feedback->input->motor_positions[i];
		if ((!state->stop_pending && !state->refresh_pending) || !feedback->output)
			continue;
		const machine_motor_position_feedback_t *row =
			&feedback->input->profile->motor_position_feedback[i];
		uint8_t level = state->energized ? state->power_level : 0;
		uint64_t now_32 = now_ms <= UINT64_MAX / 32u ? now_ms * 32u : UINT64_MAX;
		uint64_t remaining = state->drive_end_32 > now_32
			? state->drive_end_32 - now_32 : 0;
		uint64_t duration = remaining / 32u + (remaining % 32u != 0);
		if (nodebus_output_emit_motor_feedback(feedback->output, row->driver_slot,
			row->driver_index, level,
			duration > UINT16_MAX ? UINT16_MAX : (uint16_t)duration) >= 0) {
			state->stop_pending = 0;
			state->refresh_pending = 0;
		} else {
			retry_pending = 1;
		}
	}
	feedback->motor_retry_pending = retry_pending;
	return edges;
}

static int service_feedback_timers_at_frontier(kiki_runtime_spike2_feedback_t *feedback, uint64_t now_ms)
{
	int serviced = 0;
	for (;;) {
		uint64_t release_ms = spike2_input_next_driver_feedback_ms(feedback->input);
		uint64_t until_ms = release_ms && release_ms < now_ms ? release_ms : now_ms;
		int edges = service_motors(feedback, until_ms);
		if (edges < 0) return edges;
		serviced += edges;
		int releases = spike2_input_service_driver_feedback(
			feedback->input, until_ms, feedback_switch_observer, feedback);
		if (releases < 0) return releases;
		serviced += releases;
		if (until_ms == now_ms) return serviced;
	}
}

static int service_feedback_timers(kiki_runtime_spike2_feedback_t *feedback, uint64_t now_ms)
{
	int previous = feedback->applying_frontier;
	feedback->applying_frontier = feedback->output && feedback->output->service_scope.native_frames;
	int result = service_feedback_timers_at_frontier(feedback, now_ms);
	feedback->applying_frontier = previous;
	return result;
}

static int apply_driver_event(kiki_runtime_spike2_feedback_t *feedback, kiki_runtime_spike2_driver_event_t *event)
{
	int changed = 0;
	if (event->stage == 0) {
		if (event->update_motor && !event->motor_started) {
			(void)spike2_input_note_motor_level(feedback->input, event->slot,
				event->index, event->level, event->duration_ms, event->time_ms);
			event->motor_started = 1;
		}
		if (event->native && event->level) {
			int result = spike2_input_settle_motor_start(feedback->input, event->slot,
				event->index, event->time_ms, feedback_switch_observer, feedback);
			if (result < 0) return result;
			changed += result;
		}
		event->stage = event->level ? 1 : 4;
	}
	if (event->stage == 1) {
		int result = spike2_input_note_driver_progress(feedback->input, event->slot,
			event->index, event->time_ms, feedback_switch_observer, feedback, &event->pulse_cursor);
		if (result < 0) return result;
		changed += result;
		event->stage = 2;
	}
	if (event->stage == 2) {
		static const machine_driver_t shield = {.name = "Shield Motor"};
		int result = event->shield ? spike2_input_note_shield_motor(feedback->input,
			&shield, event->time_ms, feedback_switch_observer, feedback) : 0;
		if (result < 0) return result;
		changed += result;
		event->stage = 3;
	}
	if (event->stage == 3) {
		int result = event->shark ? spike2_input_note_shark_motor(feedback->input,
			event->time_ms, feedback_switch_observer, feedback) : 0;
		if (result < 0) return result;
		changed += result;
		event->stage = 4;
	}
	return changed;
}

static const machine_driver_t *feedback_driver(const kiki_runtime_spike2_feedback_t *feedback,
	unsigned slot, unsigned index)
{
	const machine_profile_t *profile = feedback->input->profile;
	for (size_t i = 0; profile && i < profile->driver_count; ++i)
		if (profile->drivers[i].slot == slot && profile->drivers[i].dr_idx == index)
			return &profile->drivers[i];
	return NULL;
}

static int service_native_frames(kiki_runtime_spike2_feedback_t *feedback,
	uint64_t now_ms, uint64_t *budget)
{
	if (!feedback->output || !feedback->output->service_scope.native_frames) return 0;
	if (feedback->native_group_active && nodebus_frame_time_compare(feedback->native_group_time,
	    (nodebus_frame_time_t){now_ms, 0}) > 0) return SPIKE2_INPUT_RETRY;
	int serviced = 0;
	int outer_next_valid = 0;
	int outer_next_status = 0;
	unsigned outer_next_slot = 0;
	nodebus_frame_time_t outer_next_time = {0};
	for (;;) {
		int have_cached_next = 0;
		unsigned cached_slot = 0;
		nodebus_frame_time_t cached_time = {0};
		if (!feedback->native_group_active) {
			/* Commands can fill notifications without producing a coil event.
			 * Drain that earlier work before reserving the next complete group. */
			if (nodebus_output_has_pin_notifications(feedback->output)) {
				nodebus_output_drain_pin_notifications(feedback->output);
				outer_next_valid = 0;
			}
			unsigned slot = 0;
			nodebus_frame_time_t time = {0};
			int next;
			if (outer_next_valid) {
				next = outer_next_status;
				slot = outer_next_slot;
				time = outer_next_time;
				outer_next_valid = 0;
			} else {
				next = nodebus_output_next_pin_frame(feedback->output, now_ms, &slot, &time);
			}
			if (next < 0) return SPIKE2_INPUT_RETRY;
			if (!next) return serviced;
			/* Frame-at-T precedes the input edge at exactly T, as external
			 * admission already does. Fractional frames follow earlier ms edges. */
			uint64_t before = time.ms - (!time.fraction_96 && time.ms != 0);
			int edges = service_feedback_timers(feedback, before);
			if (edges < 0) return edges;
			serviced += edges;
			feedback->native_group_time = time;
			feedback->native_group_active = 1;
			feedback->native_group_closed = feedback->native_group_timers = 0;
			feedback->native_count = feedback->native_cursor = 0;
			if (edges == 0) {
				have_cached_next = 1;
				cached_slot = slot;
				cached_time = time;
			}
		} else {
			outer_next_valid = 0;
		}
		while (!feedback->native_group_closed) {
			unsigned slot = 0;
			nodebus_frame_time_t time = {0};
			int next;
			if (have_cached_next) {
				next = 1;
				slot = cached_slot;
				time = cached_time;
				have_cached_next = 0;
			} else {
				next = nodebus_output_next_pin_frame(feedback->output, now_ms, &slot, &time);
			}
			if (next < 0) return SPIKE2_INPUT_RETRY;
			if (!next || nodebus_frame_time_compare(time, feedback->native_group_time) != 0) {
				feedback->native_group_closed = 1;
				outer_next_valid = 1;
				outer_next_status = next;
				outer_next_slot = slot;
				outer_next_time = time;
				break;
			}
			if (!*budget || feedback->native_count > NODEBUS_LED_SHADOW_SLOTS * 9 - 9)
				return SPIKE2_INPUT_RETRY;
			nodebus_pin_output_changes_t changes;
			int next_status = 0;
			unsigned next_slot = 0;
			nodebus_frame_time_t next_time = {0};
			if (!nodebus_output_step_and_next_pin_frame(feedback->output, now_ms,
			    slot, time, &changes, budget, &next_status, &next_slot, &next_time))
				return SPIKE2_INPUT_RETRY;
			for (unsigned i = 0; i < changes.count; ++i) {
				const machine_driver_t *driver = feedback_driver(feedback, slot, changes.rows[i].index);
				feedback->native_events[feedback->native_count++] = (kiki_runtime_spike2_driver_event_t){
					.time_ms = time.ms + (time.fraction_96 != 0),
					.slot = (uint8_t)slot, .index = changes.rows[i].index, .level = changes.rows[i].level,
					.update_motor = 1, .native = 1,
					.shield = (uint8_t)spike2_input_is_shield_motor(driver),
					.shark = (uint8_t)spike2_input_is_shark_motor(driver),
				};
			}
			if (next_status < 0) return SPIKE2_INPUT_RETRY;
			if (!next_status || nodebus_frame_time_compare(next_time, feedback->native_group_time) != 0) {
				feedback->native_group_closed = 1;
				outer_next_valid = 1;
				outer_next_status = next_status;
				outer_next_slot = next_slot;
				outer_next_time = next_time;
				break;
			}
			have_cached_next = 1;
			cached_slot = next_slot;
			cached_time = next_time;
		}
		if (nodebus_output_has_pin_notifications(feedback->output)) {
			nodebus_output_drain_pin_notifications(feedback->output);
			outer_next_valid = 0;
		}
		if (!feedback->native_group_timers) {
			if (!feedback->native_group_time.fraction_96) {
				int edges = service_feedback_timers(feedback, feedback->native_group_time.ms);
				if (edges < 0) return edges;
				serviced += edges;
				if (edges) outer_next_valid = 0;
			}
			feedback->native_group_timers = 1;
		}
		while (feedback->native_cursor < feedback->native_count) {
			outer_next_valid = 0;
			kiki_runtime_spike2_driver_event_t *event = &feedback->native_events[feedback->native_cursor];
			uint64_t previous_time = feedback->scope_time_ms;
			feedback->scope_time_ms = event->time_ms;
			feedback->applying_driver = feedback->applying_frontier = 1;
			int result = apply_driver_event(feedback, event);
			feedback->applying_driver = feedback->applying_frontier = 0;
			feedback->scope_time_ms = previous_time;
			if (result < 0) return result;
			serviced += result;
			++feedback->native_cursor;
		}
		feedback->native_group_active = 0;
		feedback->native_count = feedback->native_cursor = 0;
	}
}

static int service_feedback(kiki_runtime_spike2_feedback_t *feedback, uint64_t now_ms)
{
	int serviced = 0;
	if (feedback->completed_time_valid && now_ms < feedback->completed_time_ms) return SPIKE2_INPUT_RETRY;
	size_t event_budget = 4096;
	uint64_t frame_budget = 4096;
	while (feedback->event_count) {
		/* A nested observer may append and grow storage. Keep the active record
		 * by value, then write progress back through the current head. */
		kiki_runtime_spike2_driver_event_t event = feedback->events[feedback->event_head];
		if (event.time_ms > now_ms) break;
		if (!event_budget--) return SPIKE2_INPUT_RETRY;
		int edges = service_native_frames(feedback, event.time_ms, &frame_budget);
		if (edges < 0) return edges;
		serviced += edges;
		edges = service_feedback_timers(feedback, event.time_ms);
		if (edges < 0) return edges;
		serviced += edges;
		uint64_t scope_time = feedback->scope_time_ms;
		feedback->scope_time_ms = event.time_ms;
		feedback->applying_driver = feedback->applying_frontier = 1;
		int result = apply_driver_event(feedback, &event);
		feedback->applying_driver = feedback->applying_frontier = 0;
		feedback->scope_time_ms = scope_time;
		feedback->events[feedback->event_head] = event;
		if (result < 0) return result;
		serviced += result;
		feedback->event_head = (feedback->event_head + 1u) % feedback->event_capacity;
		--feedback->event_count;
	}
	int result = service_native_frames(feedback, now_ms, &frame_budget);
	if (result < 0) return result;
	serviced += result;
	result = service_feedback_timers(feedback, now_ms);
	if (result < 0) return result;
	feedback->completed_time_valid = 1;
	feedback->completed_time_ms = now_ms;
	return serviced + result;
}

static int feedback_reserve_capacity(
	kiki_runtime_spike2_feedback_t *feedback, size_t count, int for_delivery)
{
	if (!feedback->input) return 1;
	size_t limit = SIZE_MAX / sizeof(*feedback->events);
	if (feedback->event_count > limit || count > limit - feedback->event_count) return 0;
	size_t needed = feedback->event_count + count;
	size_t usable_capacity = feedback->event_capacity;
	if (feedback->fixed_capacity && !for_delivery && !feedback->delivery_depth &&
	    feedback->delivery_reserve < usable_capacity)
		usable_capacity -= feedback->delivery_reserve;
	if (needed <= usable_capacity) return 1;
	if (feedback->fixed_capacity) return 0;
	size_t capacity = feedback->event_capacity ? feedback->event_capacity : 32;
	while (capacity < needed)
		capacity = capacity <= limit / 2 ? capacity * 2 : needed;
	kiki_runtime_spike2_driver_event_t *events = feedback->event_alloc(capacity * sizeof(*events));
	if (!events) return 0;
	for (size_t i = 0; i < feedback->event_count; ++i)
		events[i] = feedback->events[(feedback->event_head + i) % feedback->event_capacity];
	free(feedback->events);
	feedback->events = events;
	feedback->event_capacity = capacity;
	feedback->event_head = 0;
	return 1;
}

static int feedback_reserve(void *user, size_t count)
{
	return feedback_reserve_capacity(user, count, 0);
}

static size_t feedback_pending(void *user)
{
	kiki_runtime_spike2_feedback_t *feedback = user;
	(void)feedback_lock(feedback);
	size_t pending = feedback->event_count + feedback->native_count - feedback->native_cursor +
		(feedback->native_group_active != 0);
	feedback_unlock(feedback);
	return pending;
}

static void feedback_reset(void *user)
{
	kiki_runtime_spike2_feedback_t *feedback = user;
	(void)feedback_lock(feedback);
	feedback->event_head = feedback->event_count = 0;
	feedback->native_count = feedback->native_cursor = 0;
	feedback->native_group_active = feedback->native_group_closed = feedback->native_group_timers = 0;
	feedback->completed_time_valid = 0;
	feedback->motor_retry_pending = 0;
	feedback->scope_ready = 1;
	feedback_unlock(feedback);
}

static int feedback_enter(void *user, uint64_t *time_ms, int use_clock)
{
	kiki_runtime_spike2_feedback_t *feedback = user;
	if (!feedback_lock(feedback)) {
		if (use_clock) *time_ms = feedback->scope_time_ms;
		return feedback->scope_ready || feedback->applying_driver || feedback->applying_frontier;
	}
	if (use_clock && feedback->clock)
		*time_ms = feedback->clock(feedback->clock_user);
	feedback->scope_time_ms = *time_ms;
	feedback->scope_ready = !feedback->input || service_feedback(feedback, *time_ms) >= 0;
	return feedback->scope_ready;
}

void kiki_runtime_spike2_rebase_input_clock(spike2_input_t *input,
	uint64_t captured_at_ms, uint64_t restored_at_ms)
{
	if (input) nodebus_service_scope_reset_feedback(&input->service_scope);
	spike2_input_rebase_driver_feedback(input, captured_at_ms, restored_at_ms);
	spike2_input_rebase_motor_positions(input, captured_at_ms, restored_at_ms);
	spike2_input_rebase_stepper_positions(input, captured_at_ms, restored_at_ms);
}

static void feedback_leave(void *user)
{
	feedback_unlock(user);
}

static int feedback_motor_command(uint8_t slot, uint8_t command,
	const uint8_t *payload, size_t length, void *user)
{
	kiki_runtime_spike2_feedback_t *feedback = user;
	if (!feedback || !feedback->input || !feedback->clock)
		return 0;
	uint64_t now_ms = 0;
	int result = 0;
	if (feedback_enter(feedback, &now_ms, 1)) {
		result = spike2_input_note_motor_command(
			feedback->input, slot, command, payload, length, now_ms);
		if (result == 2) (void)service_motors(feedback, now_ms);
	}
	feedback_leave(feedback);
	return result;
}

static void feedback_reflex_switch(uint8_t slot, uint8_t bit, int closed, void *user)
{
	kiki_runtime_spike2_feedback_t *feedback = user;
	if (feedback && feedback->input)
		(void)spike2_input_set_controller_notification(feedback->input, slot, bit, closed);
}

static int feedback_input_admission(uint8_t channel, uint64_t mask,
	uint64_t levels, uint64_t time_ms, void *user)
{
	kiki_runtime_spike2_feedback_t *feedback = user;
	if (!feedback || !feedback->output) return 1;
	if (time_ms == UINT64_MAX)
		time_ms = feedback->clock ? feedback->clock(feedback->clock_user) : 0;
	return nodebus_output_admit_switches(feedback->output, channel, mask, levels, time_ms);
}

static void initial_input_image(void *user, uint8_t node, uint8_t raw[8])
{
	uint8_t image[SPIKE2_INPUT_BYTES_PER_CHANNEL];
	memset(image, 0xff, sizeof(image));
	spike2_input_observe_node(user, node, image);
	memcpy(raw, image, 8);
}

static int feedback_input_at_frontier(void *user)
{
	kiki_runtime_spike2_feedback_t *feedback = user;
	return atomic_load_explicit(&feedback->guard_owner, memory_order_relaxed) ==
		(uintptr_t)&feedback_thread_identity && feedback->applying_frontier;
}

size_t kiki_runtime_spike2_feedback_init(
	kiki_runtime_spike2_feedback_t *feedback,
	spike2_input_t *input,
	nodebus_output_sink_t *output,
	kiki_runtime_spike2_clock_t clock,
	void *clock_user)
{
	if (!feedback)
		return 0;
	feedback->input = input;
	feedback->output = output;
	feedback->clock = clock;
	feedback->clock_user = clock_user;
	host_fast_lock_init(&feedback->guard_lock);
	atomic_init(&feedback->guard_owner, 0);
	feedback->guard_depth = 0;
	feedback->delivery_depth = 0;
	feedback->scope_time_ms = 0;
	feedback->scope_ready = 1;
	feedback->applying_driver = 0;
	feedback->applying_frontier = 0;
	feedback->native_group_active = feedback->native_group_closed = feedback->native_group_timers = 0;
	feedback->completed_time_valid = 0;
	feedback->motor_retry_pending = 0;
	feedback->fixed_capacity = 0;
	feedback->native_count = feedback->native_cursor = 0;
	feedback->events = NULL;
	feedback->event_head = feedback->event_count = feedback->event_capacity = 0;
	feedback->delivery_reserve = 0;
	feedback->event_alloc = malloc;
	nodebus_service_scope_t scope = {
		.enter = feedback_enter, .leave = feedback_leave, .user = feedback,
		.reserve_feedback = feedback_reserve, .pending_feedback = feedback_pending, .reset_feedback = feedback_reset,
		.native_frames = input && output, .input_at_frontier = feedback_input_at_frontier,
	};
	if (input) {
		input->admission = feedback_input_admission;
		input->admission_user = feedback;
		input->service_scope = scope;
	}
	if (output) {
		output->service_scope = scope;
		output->motor_command_observer = feedback_motor_command;
		output->motor_command_user = feedback;
		output->reflex_switch_observer = feedback_reflex_switch;
		output->reflex_switch_user = feedback;
		if (input)
			nodebus_output_sink_set_input_source(output, initial_input_image, input);
	}
	return spike2_input_invalid_driver_feedback_count(input) +
	       spike2_input_invalid_motor_position_count(input);
}

int kiki_runtime_spike2_feedback_preallocate(
	kiki_runtime_spike2_feedback_t *feedback,
	size_t capacity)
{
	if (!feedback || !capacity) return 0;
	(void)feedback_lock(feedback);
	int ok = 1;
	if (capacity > feedback->event_capacity) {
		size_t limit = SIZE_MAX / sizeof(*feedback->events);
		if (capacity > limit) {
			ok = 0;
		} else {
			kiki_runtime_spike2_driver_event_t *events =
				feedback->event_alloc(capacity * sizeof(*events));
			if (!events) {
				ok = 0;
			} else {
				for (size_t i = 0; i < feedback->event_count; ++i)
					events[i] = feedback->events[(feedback->event_head + i) % feedback->event_capacity];
				free(feedback->events);
				feedback->events = events;
				feedback->event_capacity = capacity;
				feedback->event_head = 0;
			}
		}
	}
	if (ok) {
		feedback->fixed_capacity = 1;
		feedback->delivery_reserve = feedback->event_capacity > KIKI_COIL_RING_CAPACITY
			? KIKI_COIL_RING_CAPACITY : 0;
	}
	feedback_unlock(feedback);
	return ok;
}

void kiki_runtime_spike2_feedback_destroy(kiki_runtime_spike2_feedback_t *feedback)
{
	if (!feedback) return;
	free(feedback->events);
	feedback->events = NULL;
	feedback->event_head = feedback->event_count = feedback->event_capacity = 0;
	feedback->delivery_reserve = 0;
	feedback->fixed_capacity = 0;
	feedback->delivery_depth = 0;
}

int kiki_runtime_spike2_feedback_driver_observer(
	uint8_t slot, uint8_t index, const machine_driver_t *driver,
	uint8_t level, uint16_t duration_ms, const char *source, void *user)
{
	kiki_runtime_spike2_feedback_t *feedback =
		(kiki_runtime_spike2_feedback_t *)user;
	if (!feedback || !feedback->input || !feedback->clock)
		return 1;
	/* These are notifications of this scheduler's own retained outputs, not
	 * new drive commands. Exclude them before entering the scheduler. */
	if (source && (strcmp(source, "nodebus_41_config") == 0 ||
	    strcmp(source, "node_motor_refresh") == 0 || strcmp(source, "node_motor_stop") == 0 ||
	    strcmp(source, "node_pin_drive") == 0 || strcmp(source, "node_pin_stop") == 0))
		return 1;
	int outer = feedback_lock(feedback);
	uint64_t now_ms = outer ? feedback->clock(feedback->clock_user) : feedback->scope_time_ms;
	if (outer) feedback->scope_time_ms = now_ms;
	if (!feedback_reserve(feedback, 1)) { feedback_leave(feedback); return 0; }
	size_t at = (feedback->event_head + feedback->event_count++) % feedback->event_capacity;
	feedback->events[at] = (kiki_runtime_spike2_driver_event_t){
		.time_ms = now_ms, .duration_ms = duration_ms, .slot = slot, .index = index, .level = level,
		.update_motor = !source || strcmp(source, "nodebus_40_long") != 0,
		.shield = (uint8_t)spike2_input_is_shield_motor(driver),
		.shark = (uint8_t)spike2_input_is_shark_motor(driver),
	};
	if (!feedback->applying_driver && !feedback->applying_frontier)
		feedback->scope_ready = service_feedback(feedback, now_ms) >= 0;
	feedback_leave(feedback);
	return 1;
}

size_t kiki_runtime_spike2_begin_coil_delivery(kiki_runtime_spike2_feedback_t *feedback, size_t capacity)
{
	if (!feedback || !feedback->input || !feedback->clock) return capacity;
	if (capacity > KIKI_COIL_RING_CAPACITY) capacity = KIKI_COIL_RING_CAPACITY;
	int outer = feedback_lock(feedback);
	if (outer) {
		feedback->scope_time_ms = feedback->clock(feedback->clock_user);
		feedback->scope_ready = service_feedback(feedback, feedback->scope_time_ms) >= 0;
	}
	++feedback->delivery_depth;
	if (feedback->fixed_capacity) {
		size_t avail = feedback->event_count < feedback->event_capacity
			? feedback->event_capacity - feedback->event_count : 0;
		if (capacity > avail) capacity = avail;
	}
	return feedback_reserve_capacity(feedback, capacity, 1) ? capacity : 0;
}

void kiki_runtime_spike2_end_coil_delivery(kiki_runtime_spike2_feedback_t *feedback)
{
	if (!feedback || !feedback->input || !feedback->clock) return;
	if (feedback->delivery_depth) --feedback->delivery_depth;
	if (feedback->guard_depth == 1) {
		int already_current = feedback->scope_ready &&
			feedback->completed_time_valid &&
			feedback->completed_time_ms == feedback->scope_time_ms &&
			!feedback->event_count &&
			!feedback->native_group_active &&
			!feedback->motor_retry_pending &&
			(!feedback->output || !nodebus_output_has_pin_notifications(feedback->output));
		if (!already_current)
			feedback->scope_ready = service_feedback(feedback, feedback->scope_time_ms) >= 0;
	}
	feedback_leave(feedback);
}

int kiki_runtime_spike2_service_driver_feedback(
	kiki_runtime_spike2_feedback_t *feedback)
{
	if (!feedback || !feedback->input || !feedback->clock)
		return 0;
	int outer = feedback_lock(feedback);
	uint64_t now_ms = outer ? feedback->clock(feedback->clock_user) : feedback->scope_time_ms;
	if (outer) feedback->scope_time_ms = now_ms;
	int serviced = outer ? service_feedback(feedback, now_ms) : 0;
	if (outer) feedback->scope_ready = serviced >= 0;
	feedback_leave(feedback);
	return serviced;
}

/* The UART decodes the stepper block into switch feedback for the guest; the
 * output sink turns the same movement into a host-visible mech position. */

/* A ramped axis publishes where the node has got to, not where it is going:
 * returns 1 for such an axis (published or unchanged), 0 otherwise. */
static int publish_running(spike2_input_t *input,
	nodebus_output_sink_t *output, uint8_t node, uint8_t index)
{
	int32_t position;
	if (!spike2_input_stepper_running_position(input, node, index, &position) ||
	    node >= NODEBUS_STEPPER_SLOTS || index >= NODEBUS_STEPPER_CHANNELS)
		return 0;
	if (position != output->stepper_position[node][index])
		(void)nodebus_output_emit_stepper_target(output, node, index,
			position);
	return 1;
}

static void stepper_home(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms,
	uint8_t node, uint8_t index)
{
	(void)spike2_input_stepper_tick(input, now_ms);
	spike2_input_stepper_home(input, node, index);
	if (publish_running(input, output, node, index))
		return;
	/* A position axis homes to its own target: 0 when bounded, the nearest
	 * whole revolution when free-turning, so the host never sees a spin back
	 * through every revolution it ran. */
	int32_t target;
	if (spike2_input_stepper_target(input, node, index, &target)) {
		(void)nodebus_output_emit_stepper_target(output, node, index, target);
		return;
	}
	(void)nodebus_output_emit_stepper_home(output, node, index);
}

static void publish_move(spike2_input_t *input,
	nodebus_output_sink_t *output, uint8_t node, uint8_t index,
	int16_t step_delta)
{
	if (publish_running(input, output, node, index))
		return;
	int32_t target;
	if (spike2_input_stepper_target(input, node, index, &target)) {
		(void)nodebus_output_emit_stepper_target(output, node, index, target);
		return;
	}
	(void)nodebus_output_emit_stepper_move(output, node, index, step_delta);
}

static void stepper_move(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms,
	uint8_t node, uint8_t index, int16_t step_delta)
{
	(void)spike2_input_stepper_tick(input, now_ms);
	spike2_input_stepper_move(input, node, index, step_delta);
	publish_move(input, output, node, index, step_delta);
}

static void stepper_move_ramp(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms,
	uint8_t node, uint8_t index, int16_t step_delta,
	uint32_t speed, uint32_t accel, uint32_t decel)
{
	(void)spike2_input_stepper_tick(input, now_ms);
	/* The game's pinnode builder scales v/k and a/k^2 using FE. Only the
	 * profile's already-qualified ramp model consumes this clock; fixed-speed
	 * TMC axes remain unchanged. */
	uint16_t tick_hz = output && output->profile && output->profile->platform &&
		strcmp(output->profile->platform, "spike2") == 0 &&
		node < NODEBUS_REFLEX_NODE_CAPACITY ? output->node_tick_hz[node] : 0;
	spike2_input_stepper_move_ramp_at_rate(input, node, index, step_delta,
		speed, accel, decel, tick_hz);
	publish_move(input, output, node, index, step_delta);
}

static void stepper_stop(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms,
	uint8_t node, uint8_t index)
{
	(void)spike2_input_stepper_tick(input, now_ms);
	if (!spike2_input_stepper_stop(input, node, index))
		return;
	if (publish_running(input, output, node, index))
		return;
	int32_t target;
	if (spike2_input_stepper_target(input, node, index, &target))
		(void)nodebus_output_emit_stepper_target(output, node, index, target);
}

static int stepper_status(spike2_input_t *input,
	uint64_t now_ms, uint8_t node, uint8_t index, uint8_t body[5])
{
	(void)spike2_input_stepper_tick(input, now_ms);
	return spike2_input_stepper_read_status(input, node, index, body);
}

static void stepper_publish(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms)
{
	if (!input || !output || !input->profile)
		return;
	(void)spike2_input_stepper_tick(input, now_ms);
	if (!input->profile->stepper_positions) return;
	for (size_t i = 0; i < input->profile->stepper_position_count; ++i) {
		const machine_stepper_position_t *axis =
			&input->profile->stepper_positions[i];
		if (axis->ramp_units_per_second)
			(void)publish_running(input, output, axis->slot,
				axis->stepper_index);
	}
}

static int begin_stepper_service(spike2_input_t *input, uint64_t *now_ms)
{
	if (!input) return 0;
	if (nodebus_service_scope_enter(&input->service_scope, now_ms, 1)) return 1;
	nodebus_service_scope_leave(&input->service_scope);
	return 0;
}

void kiki_runtime_spike2_stepper_home(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms, uint8_t node, uint8_t index)
{
	if (!begin_stepper_service(input, &now_ms)) return;
	stepper_home(input, output, now_ms, node, index);
	nodebus_service_scope_leave(&input->service_scope);
}

void kiki_runtime_spike2_stepper_move(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms,
	uint8_t node, uint8_t index, int16_t step_delta)
{
	if (!begin_stepper_service(input, &now_ms)) return;
	stepper_move(input, output, now_ms, node, index, step_delta);
	nodebus_service_scope_leave(&input->service_scope);
}

void kiki_runtime_spike2_stepper_move_ramp(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms,
	uint8_t node, uint8_t index, int16_t step_delta,
	uint32_t speed, uint32_t accel, uint32_t decel)
{
	if (!begin_stepper_service(input, &now_ms)) return;
	stepper_move_ramp(input, output, now_ms, node, index, step_delta, speed, accel, decel);
	nodebus_service_scope_leave(&input->service_scope);
}

void kiki_runtime_spike2_stepper_stop(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms, uint8_t node, uint8_t index)
{
	if (!begin_stepper_service(input, &now_ms)) return;
	stepper_stop(input, output, now_ms, node, index);
	nodebus_service_scope_leave(&input->service_scope);
}

int kiki_runtime_spike2_stepper_status(spike2_input_t *input,
	uint64_t now_ms, uint8_t node, uint8_t index, uint8_t body[5])
{
	if (!begin_stepper_service(input, &now_ms)) return 0;
	int result = stepper_status(input, now_ms, node, index, body);
	nodebus_service_scope_leave(&input->service_scope);
	return result;
}

void kiki_runtime_spike2_stepper_publish(spike2_input_t *input,
	nodebus_output_sink_t *output, uint64_t now_ms)
{
	if (!begin_stepper_service(input, &now_ms)) return;
	if (input && output && input->profile &&
	    (input->profile->stepper_position_count || input->profile->stepper_status_count))
		stepper_publish(input, output, now_ms);
	nodebus_service_scope_leave(&input->service_scope);
}

const kiki_runtime_spike2_launch_contract_t *
kiki_runtime_spike2_launch_contract(void)
{
	return &spike2_launch_contract;
}

static const uint8_t *guest_bytes(
	const guest_mem_t *memory, uint64_t address, size_t length)
{
	if (!memory || !memory->host || length == 0)
		return NULL;
	uint64_t base = memory->base;
	if (address < base)
		return NULL;
	uint64_t offset = address - base;
	if (offset > memory->size || length > memory->size - (size_t)offset)
		return NULL;
	return (const uint8_t *)memory->host + (size_t)offset;
}

static int guest_u32(
	const guest_mem_t *memory, uint64_t address, uint32_t *value)
{
	const uint8_t *bytes = guest_bytes(memory, address, sizeof(uint32_t));
	if (!bytes || !value)
		return 0;
	*value = (uint32_t)bytes[0] |
	         ((uint32_t)bytes[1] << 8) |
	         ((uint32_t)bytes[2] << 16) |
	         ((uint32_t)bytes[3] << 24);
	return 1;
}

static const machine_nodebus_slot_t *profile_slot_for_node(
	const machine_nodebus_profile_t *nodebus, uint8_t node)
{
	if (!nodebus || !nodebus->populated_slots)
		return NULL;
	for (size_t index = 0; index < nodebus->populated_slot_count; index++)
		if (nodebus->populated_slots[index].slot == node)
			return &nodebus->populated_slots[index];
	return NULL;
}

uint32_t kiki_runtime_spike2_read_send_counter(
	const machine_profile_t *profile, uint32_t image_base,
	const guest_mem_t *game_memory,
	uint8_t node)
{
	const machine_nodebus_profile_t *nodebus = profile ? profile->nodebus : NULL;
	if (!nodebus || !nodebus->node_send_counter_va ||
	    node >= SPIKE2_SEND_COUNTER_COUNT)
		return 0;
	uint32_t counter_base;
	if (kiki_arm32_profile_rva_resolve(
	        image_base, nodebus->node_send_counter_va,
	        &counter_base) != 0)
		return 0;
	uint64_t node_offset = (uint64_t)node * sizeof(uint32_t);
	uint64_t address = counter_base;
	if (address > UINT32_MAX - node_offset)
		return 0;
	const uint8_t *bytes = guest_bytes(
		game_memory, address + node_offset, sizeof(uint32_t));
	if (!bytes)
		return 0;
	return (uint32_t)bytes[0] |
	       ((uint32_t)bytes[1] << 8) |
	       ((uint32_t)bytes[2] << 16) |
	       ((uint32_t)bytes[3] << 24);
}

int kiki_runtime_spike2_probe_firmware_version(
	const machine_profile_t *profile, uint32_t image_base,
	const guest_mem_t *game_memory,
	uint8_t node,
	kiki_runtime_spike2_firmware_probe_t *probe)
{
	const machine_nodebus_profile_t *nodebus = profile ? profile->nodebus : NULL;
	if (!probe)
		return 0;
	memset(probe, 0, sizeof(*probe));
	probe->node = node;
	if (!nodebus ||
	    node >= SPIKE2_NODE_RECORD_COUNT || !nodebus->node_record_base_va ||
	    !nodebus->node_record_stride || !nodebus->firmware_list_head_va ||
	    !nodebus->lpc_chip_vtable_va || !nodebus->lpc_chip_vtable_count ||
	    !nodebus->lpc_chip_vtable_stride ||
	    nodebus->lpc_chip_vtable_count > SPIKE2_FIRMWARE_RECORD_LIMIT ||
	    nodebus->lpc_chip_vtable_chip_id_off >
		UINT64_MAX - sizeof(uint32_t) ||
	    nodebus->lpc_chip_vtable_key2_off >
		UINT64_MAX - sizeof(uint32_t) ||
	    (nodebus->node_record_active_off &&
	     (nodebus->node_record_active_off >
		UINT64_MAX - sizeof(uint32_t) ||
	      nodebus->node_record_stride <
		nodebus->node_record_active_off + sizeof(uint32_t))) ||
	    nodebus->lpc_chip_vtable_stride <
		nodebus->lpc_chip_vtable_chip_id_off + sizeof(uint32_t) ||
	    nodebus->lpc_chip_vtable_stride <
		nodebus->lpc_chip_vtable_key2_off + sizeof(uint32_t))
		return 0;
	uint32_t node_record_base;
	uint32_t firmware_list_head;
	uint32_t lpc_chip_vtable;
	if (kiki_arm32_profile_rva_resolve(
	        image_base, nodebus->node_record_base_va,
	        &node_record_base) != 0 ||
	    kiki_arm32_profile_rva_resolve(
	        image_base, nodebus->firmware_list_head_va,
	        &firmware_list_head) != 0 ||
	    kiki_arm32_profile_rva_resolve(
	        image_base, nodebus->lpc_chip_vtable_va,
	        &lpc_chip_vtable) != 0)
		return 0;
	probe->reader_stage = 1;

	const machine_nodebus_slot_t *slot = profile_slot_for_node(nodebus, node);
	if (!slot)
		return 0;
	if (node && nodebus->node_record_stride > UINT64_MAX / node)
		return 0;
	uint64_t node_offset = (uint64_t)node * nodebus->node_record_stride;
	if ((uint64_t)node_record_base > UINT32_MAX - node_offset)
		return 0;
	uint64_t node_record = (uint64_t)node_record_base + node_offset;
	probe->node_record_va = (uint32_t)node_record;
	probe->chip_id = slot->chip_id;
	if (nodebus->node_record_active_off) {
		uint8_t candidate_node = node;
		uint64_t candidate_record = node_record;
		uint32_t active = 0;
		for (;;) {
			if (candidate_record >
			        UINT64_MAX - nodebus->node_record_active_off ||
			    !guest_u32(game_memory,
			               candidate_record + nodebus->node_record_active_off,
			               &active))
				return 0;
			if (active) {
				node_record = candidate_record;
				probe->node_record_va = (uint32_t)node_record;
				break;
			}
			if (++candidate_node >= SPIKE2_NODE_RECORD_COUNT ||
			    candidate_record > UINT64_MAX - nodebus->node_record_stride)
				return 0;
			candidate_record += nodebus->node_record_stride;
		}
	}
	uint32_t key1 = 0;
	uint32_t classifier_status = 0;
	if (node_record > UINT64_MAX - SPIKE2_NODE_RECORD_KEY1_OFFSET ||
	    !guest_u32(game_memory, node_record + SPIKE2_NODE_RECORD_KEY1_OFFSET,
	               &key1) || !key1 ||
	    !guest_u32(game_memory, node_record + 0x18u, &classifier_status))
		return 0;
	probe->classifier_status = classifier_status;
	probe->key1 = key1;
	probe->reader_stage = 2;

	uint32_t key2 = 0;
	int vtable_match = 0;
	for (size_t index = 0; index < nodebus->lpc_chip_vtable_count; index++) {
		if (index && nodebus->lpc_chip_vtable_stride > UINT64_MAX / index)
			return 0;
		uint64_t entry_offset = index * nodebus->lpc_chip_vtable_stride;
		if ((uint64_t)lpc_chip_vtable >
		    UINT64_MAX - entry_offset)
			return 0;
		uint64_t entry = (uint64_t)lpc_chip_vtable +
		                 entry_offset;
		uint32_t chip_id = 0;
		if (entry > UINT64_MAX - nodebus->lpc_chip_vtable_chip_id_off ||
		    !guest_u32(game_memory,
		               entry + nodebus->lpc_chip_vtable_chip_id_off, &chip_id))
			return 0;
		if (chip_id != slot->chip_id)
			continue;
		if (!guest_u32(game_memory,
		               entry + nodebus->lpc_chip_vtable_key2_off, &key2))
			return 0;
		vtable_match = 1;
		break;
	}
	if (!vtable_match)
		return 0;
	probe->key2 = key2;
	probe->reader_stage = 3;

	uint32_t record = 0;
	if (!guest_u32(game_memory, firmware_list_head, &record))
		return 0;
	probe->firmware_list_head_va = firmware_list_head;
	probe->reader_stage = 4;
	for (size_t count = 0; record && count < SPIKE2_FIRMWARE_RECORD_LIMIT;
	     count++) {
		uint32_t record_key1 = 0;
		uint32_t record_key2 = 0;
		if (!guest_u32(game_memory, record, &record_key1) ||
		    !guest_u32(game_memory, (uint64_t)record + 4u, &record_key2))
			return 0;
		if (record_key1 == key1 && record_key2 == key2) {
			uint32_t valid_gate = 0;
			uint32_t simple_gate = 0;
			probe->firmware_record_va = record;
			probe->reader_stage = 5;
			if (!guest_u32(game_memory, (uint64_t)record + 0x28u,
			               &valid_gate) ||
			    !guest_u32(game_memory, (uint64_t)record + 0x20u,
			               &simple_gate))
				return 0;
			probe->valid_gate = valid_gate;
			probe->simple_gate = simple_gate;
			if (valid_gate != 1)
				return 0;
			probe->reader_stage = 6;
			if (simple_gate) {
				const uint8_t *bytes = guest_bytes(
					game_memory, (uint64_t)record + 0x10u, 0x0bu);
				if (!bytes)
					return 0;
				probe->firmware_v1 = bytes[0];
				probe->firmware_v2 = bytes[2];
				probe->firmware_v3 = bytes[4];
				probe->firmware_v0 = bytes[10];
				probe->reader_stage = 7;
				return 1;
			}
			uint32_t data_length = 0;
			uint32_t buffer = 0;
			uint32_t offset = 0;
			if (!guest_u32(game_memory, (uint64_t)record + 0x30u,
			               &data_length) || data_length <= 0x0bu ||
				    !guest_u32(game_memory, (uint64_t)record + 0x1cu, &buffer) ||
			    !guest_u32(game_memory, (uint64_t)record + 0x2cu, &offset))
				return 0;
			if ((uint64_t)buffer > UINT64_MAX - offset ||
			    (uint64_t)buffer + offset > UINT64_MAX - 8u)
				return 0;
			uint64_t version_offset = (uint64_t)buffer + offset + 8u;
			const uint8_t *bytes = guest_bytes(game_memory, version_offset, 4u);
			if (!bytes)
				return 0;
			probe->firmware_v0 = bytes[0];
			probe->firmware_v1 = bytes[1];
			probe->firmware_v2 = bytes[2];
			probe->firmware_v3 = bytes[3];
			probe->reader_stage = 7;
			return 1;
		}
		if (!guest_u32(game_memory, (uint64_t)record +
		               SPIKE2_FIRMWARE_NEXT_OFFSET, &record))
			return 0;
	}
	return 0;
}

int kiki_runtime_spike2_read_firmware_version(
	const machine_profile_t *profile, uint32_t image_base,
	const guest_mem_t *game_memory,
	uint8_t node,
	uint8_t *v1,
	uint8_t *v2,
	uint8_t *v3,
	uint8_t *v0)
{
	if (!v1 || !v2 || !v3 || !v0)
		return 0;
	kiki_runtime_spike2_firmware_probe_t probe;
	if (!kiki_runtime_spike2_probe_firmware_version(
		profile, image_base, game_memory, node, &probe))
		return 0;
	*v1 = probe.firmware_v1;
	*v2 = probe.firmware_v2;
	*v3 = probe.firmware_v3;
	*v0 = probe.firmware_v0;
	return 1;
}
