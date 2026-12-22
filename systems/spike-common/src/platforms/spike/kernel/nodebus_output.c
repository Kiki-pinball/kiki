#include "platforms/spike/kernel/nodebus_output.h"
#include "host/diagnostic_env.h"
#include "platforms/spike/kernel/nodebus_provider.h"
#include "platforms/spike/kernel/nodebus_pin_output.h"
#include "platforms/spike/kernel/nodebus_lighting_profile.h"
#include "platforms/spike/kernel/nodebus_driver_row.h"
#include "platforms/spike/kernel/nodebus_lamp_command.h"
#include "platforms/spike/kernel/nodebus_timebase.h"
#include "platforms/spike/kernel/spike_switch.h"
#include "host/led_record.h"
#include "host/host_thread.h"
#include "host/host_spin.h"

#include "host/run_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NODEBUS_LED_MAX_INDEX 95
#define NODEBUS_DEFAULT_DRIVER_PULSE_MS 120u

static const machine_lamp_t *find_lamp(
	const machine_profile_t *profile, uint8_t slot, uint16_t index)
{
	if (!profile || !profile->lamps)
		return NULL;
	for (size_t item = 0; item < profile->lamp_count; item++) {
		const machine_lamp_t *lamp = &profile->lamps[item];
		if (lamp->slot == slot && lamp->lp_idx == index)
			return lamp;
	}
	return NULL;
}

static const machine_driver_t *find_driver(
	const machine_profile_t *profile, uint8_t slot, uint8_t index)
{
	if (!profile || !profile->drivers)
		return NULL;
	for (size_t item = 0; item < profile->driver_count; item++) {
		const machine_driver_t *driver = &profile->drivers[item];
		if (driver->slot == slot && driver->dr_idx == index)
			return driver;
	}
	return NULL;
}

static const machine_nodebus_optional_slot_t *find_optional_slot(
	const machine_profile_t *profile, uint8_t slot)
{
	if (!profile || !profile->nodebus || !profile->nodebus->optional_slots)
		return NULL;
	for (size_t item = 0; item < profile->nodebus->optional_slot_count; item++) {
		const machine_nodebus_optional_slot_t *optional =
			&profile->nodebus->optional_slots[item];
		if (optional->slot.slot == slot)
			return optional;
	}
	return NULL;
}

static int program_output(uint8_t slot, uint8_t index, uint8_t level, void *user)
{
	nodebus_output_sink_t *sink = user;
	if (sink->driver_observer)
		return sink->driver_observer(slot, index, find_driver(sink->profile, slot, index),
			level, 0, level ? "node_program_drive" : "node_program_stop",
			sink->driver_observer_user);
	return 1;
}

static void program_notification(uint8_t slot, uint8_t bit, int closed, void *user)
{
	nodebus_output_sink_t *sink = user;
	if (sink->reflex_switch_observer)
		sink->reflex_switch_observer(slot, bit, closed, sink->reflex_switch_user);
}

static nodebus_program_observers_t program_observers(nodebus_output_sink_t *sink)
{
	return (nodebus_program_observers_t){program_notification, sink};
}

static int optional_slot_enabled(const machine_nodebus_optional_slot_t *optional,
	uint8_t mask_valid, uint64_t mask)
{
	if (!optional)
		return 0;
	uint32_t feature = (uint32_t)optional->feature;
	if (feature == NODEBUS_OPTIONAL_FEATURE_NONE)
		return optional->enabled_by_default != 0;
	if (!mask_valid)
		return optional->enabled_by_default != 0;
	if (feature > 64u)
		return 0;
	return (mask &
		(UINT64_C(1) << (feature - 1u))) != 0;
}

static int output_optional_slot_enabled(const nodebus_output_sink_t *sink,
	const machine_nodebus_optional_slot_t *optional)
{
	return optional_slot_enabled(optional, sink ? sink->optional_feature_mask_valid : 0,
		sink ? sink->optional_feature_mask : 0);
}

static machine_nodebus_slot_role_t slot_role_with_context(
	const nodebus_output_sink_t *sink, uint8_t slot, uint8_t mask_valid, uint64_t mask)
{
	const machine_profile_t *profile = sink ? sink->profile : NULL;
	if (profile && profile->nodebus && profile->nodebus->populated_slots)
		for (size_t item = 0;
		     item < profile->nodebus->populated_slot_count; item++)
			if (profile->nodebus->populated_slots[item].slot == slot)
				return profile->nodebus->populated_slots[item].role;
	const machine_nodebus_optional_slot_t *optional =
		find_optional_slot(profile, slot);
	return optional_slot_enabled(optional, mask_valid, mask)
		? optional->slot.role : NODEBUS_SLOT_ROLE_UNKNOWN;
}

static machine_nodebus_slot_role_t output_slot_role(const nodebus_output_sink_t *sink, uint8_t slot)
{
	return slot_role_with_context(sink, slot, sink ? sink->optional_feature_mask_valid : 0,
		sink ? sink->optional_feature_mask : 0);
}

int nodebus_output_slot_enabled(const nodebus_output_sink_t *sink, uint8_t slot)
{
	return output_slot_role(sink, slot) != NODEBUS_SLOT_ROLE_UNKNOWN;
}

static uint16_t servo_output_mask(
	const machine_profile_t *profile, uint8_t slot)
{
	const machine_nodebus_optional_slot_t *optional =
		find_optional_slot(profile, slot);
	if (optional && optional->output_index_mask)
		return optional->output_index_mask;
	return (uint16_t)((1u << 6) | (1u << 7));
}

/* The session's platform registered its own board catalog. */
static int provider_owns_slots(const nodebus_output_sink_t *sink)
{
	return sink->boards && sink->boards->platform;
}

static int short_reflex_clear_supported(
	const nodebus_output_sink_t *sink, uint8_t slot)
{
	const machine_profile_t *profile = sink->profile;
	if (!profile || !profile->platform ||
	    (strcmp(profile->platform, "spike2") && !provider_owns_slots(sink)) ||
	    !profile->nodebus || output_slot_role(sink, slot) != NODEBUS_SLOT_ROLE_PINNODE)
		return 0;
	const machine_nodebus_profile_t *nodebus = profile->nodebus;
	const nodebus_lighting_application_t *application =
		nodebus_lighting_application_for_slot(sink->boards, nodebus, slot);
	if (application && application->driver_layout)
		return nodebus_driver_config_extended(application->driver_layout);
	uint8_t v1 = nodebus->firmware_v1, v2 = nodebus->firmware_v2;
	uint8_t v3 = nodebus->firmware_v3, v0 = nodebus->firmware_v0;
	for (size_t i = 0; nodebus->slot_versions && i < nodebus->slot_version_count; ++i) {
		const machine_nodebus_slot_version_t *version = &nodebus->slot_versions[i];
		if (version->slot != slot)
			continue;
		v1 = version->firmware_v1; v2 = version->firmware_v2;
		v3 = version->firmware_v3; v0 = version->firmware_v0;
		break;
	}
	/* Verified on the D&D LE 1.10.0 pin-node 1.37.0 image.
	 * Other firmware revisions require independent verification. */
	return v1 == 1 && v2 == 37 && v3 == 0 && v0 == 0;
}

static void log_filtered_coil_once(
	uint8_t slot, uint8_t command, machine_nodebus_slot_role_t role,
	uint8_t inner_length)
{
	static uint32_t logged_slots;
	if (command != 0x40 && command != 0x45 && command != 0x4d)
		return;
	uint32_t bit = (uint32_t)1u << (slot & 0x1fu);
	if (logged_slots & bit)
		return;
	logged_slots |= bit;
	kiki_run_log_fprintf(
		stderr, "nodebus_bridge.log",
		"[coil_filter] silenced coil-fire emit: slot=%u "
		"inner_cmd=0x%02x inner_len=%u role=%d "
		"(first occurrence; subsequent silenced)\n",
		slot, command, inner_length, (int)role);
}

static int sink_log_nodebus_enabled(const nodebus_output_sink_t *sink)
{
	if (sink && sink->log_nodebus_cached >= 0)
		return sink->log_nodebus_cached != 0;
	const char *value = getenv("KIKI_LOG_NODEBUS");
	return value && value[0] && strcmp(value, "0") != 0;
}

static void log_ignored_led_command(
	const nodebus_output_sink_t *sink,
	uint8_t slot, uint8_t command, const uint8_t *inner, uint8_t inner_length)
{
	if (!sink_log_nodebus_enabled(sink))
		return;
	char hex[1024];
	size_t used = 0;
	hex[0] = '\0';
	for (uint8_t item = 0; item < inner_length && used < sizeof(hex) - 1;
	     item++) {
		int written = snprintf(
			hex + used, sizeof(hex) - used, "%s%02x",
			item ? " " : "", inner[item]);
		if (written < 0)
			break;
		if ((size_t)written >= sizeof(hex) - used) {
			used = sizeof(hex) - 1;
			break;
		}
		used += (size_t)written;
	}
	kiki_run_log_fprintf(
		stderr, "nodebus_bridge.log",
		"[shim] [led_decode] ignored slot=%u inner_cmd=0x%02x "
		"inner_len=%u bytes=[%s]\n",
		slot, command, inner_length, hex);
}

/* KIKI_TRACE_LAMP=<slot>:<index> logs every write to one LP line together with
 * the decode path that produced it. Scoped to a single line because this sits on
 * the funnel the whole lamp stream passes through, and because the question it
 * answers is about one shared index: when a Motor Reference line and ordinary
 * lamp traffic occupy the same address, the decode source is what tells the two
 * writers apart. The switch side already has switch-trace; this is its lamp
 * counterpart. */
static void log_traced_lamp(
	uint8_t slot, uint16_t index, uint8_t active, uint8_t level,
	const char *source)
{
	static int parsed;
	static long trace_slot = -1;
	static long trace_index = -1;
	if (!parsed) {
		parsed = 1;
		const char *value = kiki_diagnostic_getenv("KIKI_TRACE_LAMP");
		if (value && value[0]) {
			char *end = NULL;
			long parsed_slot = strtol(value, &end, 10);
			if (end && *end == ':') {
				trace_slot = parsed_slot;
				trace_index = strtol(end + 1, NULL, 10);
			}
		}
	}
	if (trace_slot < 0 || (long)slot != trace_slot ||
	    (long)index != trace_index)
		return;
	kiki_run_log_fprintf(
		stderr, "nodebus_bridge.log",
		"[lamp_trace] %u-LP-%u active=%u level=%u source=%s\n",
		slot, index, active, active ? level : 0,
		source ? source : "(null)");
}

static int lamp_processing_disabled(void)
{
	static int cached = -1;
	if (cached < 0) {
		const char *value = kiki_diagnostic_getenv("KIKI_DISABLE_LAMP_PROCESSING");
		cached = value && value[0] && value[0] != '0';
	}
	return cached;
}

static void log_lamp_processing_disabled_once(
	const nodebus_output_sink_t *sink)
{
	static int logged;
	if (!logged && sink_log_nodebus_enabled(sink)) {
		logged = 1;
		kiki_run_log_fprintf(
			stderr, "nodebus_bridge.log",
			"[nodebus] output decode: KIKI_DISABLE_LAMP_PROCESSING active\n");
	}
}

static int parse_manual_id(const char *text, uint32_t *manual_id)
{
	if (!text || !text[0] || !manual_id)
		return -1;
	char *end = NULL;
	unsigned long value = strtoul(text, &end, 10);
	if (!end || *end != '\0' || value > UINT32_MAX)
		return -1;
	*manual_id = (uint32_t)value;
	return 0;
}

static void note_topper_letter(
	nodebus_output_sink_t *sink, uint8_t slot, uint16_t index, uint8_t level,
	const char *source)
{
	if (sink && sink->board_mapped && slot == sink->board_slot &&
	    sink->boards->note_letter)
		sink->boards->note_letter(sink, slot, index, level, source);
}

#define NODEBUS_REFLEX_CONFIG_ENABLED UINT64_C(1)
#define NODEBUS_REFLEX_CONFIG_HELD UINT64_C(2)
#define NODEBUS_REFLEX_CONFIG_SECONDARY UINT64_C(4)
#define NODEBUS_REFLEX_CONFIG_PRIMARY_CLOSED UINT64_C(8)
#define NODEBUS_REFLEX_CONFIG_SECONDARY_REACHED_CLOSED UINT64_C(16)
#define NODEBUS_REFLEX_PRIMARY_SHIFT 5u
#define NODEBUS_REFLEX_SECONDARY_SHIFT 11u
#define NODEBUS_REFLEX_PULSE_LEVEL_SHIFT 17u
#define NODEBUS_REFLEX_PULSE_DURATION_SHIFT 25u
#define NODEBUS_REFLEX_HOLD_LEVEL_SHIFT 41u
#define NODEBUS_REFLEX_CONFIG_SOFTWARE_RELEASE (UINT64_C(1) << 49u)

#define NODEBUS_REFLEX_STATE_OFF 0u
#define NODEBUS_REFLEX_STATE_PULSE 1u
#define NODEBUS_REFLEX_STATE_HOLD 2u

#define NODEBUS_REFLEX_RECONCILE_CONFIG UINT32_C(1)
#define NODEBUS_REFLEX_RECONCILE_RETRY UINT32_C(2)

static uint64_t reflex_configuration(
	uint8_t primary_reference, uint8_t secondary_reference,
	uint8_t pulse_level, uint16_t pulse_duration_ms, uint8_t hold_level,
	int secondary_reached_closed)
{
	return NODEBUS_REFLEX_CONFIG_ENABLED |
	       (hold_level ? NODEBUS_REFLEX_CONFIG_HELD : 0) |
	       (secondary_reference ? NODEBUS_REFLEX_CONFIG_SECONDARY : 0) |
	       ((primary_reference & 0x40u)
		? NODEBUS_REFLEX_CONFIG_PRIMARY_CLOSED : 0) |
	       (secondary_reached_closed
		? NODEBUS_REFLEX_CONFIG_SECONDARY_REACHED_CLOSED : 0) |
	       ((uint64_t)(primary_reference & 0x3fu)
		<< NODEBUS_REFLEX_PRIMARY_SHIFT) |
	       ((uint64_t)(secondary_reference & 0x3fu)
		<< NODEBUS_REFLEX_SECONDARY_SHIFT) |
	       ((uint64_t)pulse_level << NODEBUS_REFLEX_PULSE_LEVEL_SHIFT) |
	       ((uint64_t)pulse_duration_ms
		<< NODEBUS_REFLEX_PULSE_DURATION_SHIFT) |
	       ((uint64_t)hold_level << NODEBUS_REFLEX_HOLD_LEVEL_SHIFT);
}

static uint8_t reflex_primary(uint64_t configuration)
{
	return (uint8_t)((configuration >> NODEBUS_REFLEX_PRIMARY_SHIFT) & 0x3fu);
}

static uint8_t reflex_secondary(uint64_t configuration)
{
	return (uint8_t)((configuration >> NODEBUS_REFLEX_SECONDARY_SHIFT) & 0x3fu);
}

static uint8_t reflex_pulse_level(uint64_t configuration)
{
	return (uint8_t)(configuration >> NODEBUS_REFLEX_PULSE_LEVEL_SHIFT);
}

static uint16_t reflex_pulse_duration(uint64_t configuration)
{
	return (uint16_t)(configuration >> NODEBUS_REFLEX_PULSE_DURATION_SHIFT);
}

static uint8_t reflex_hold_level(uint64_t configuration)
{
	return (uint8_t)(configuration >> NODEBUS_REFLEX_HOLD_LEVEL_SHIFT);
}

static int reflex_is_controlled(uint64_t configuration)
{
	return (configuration & (NODEBUS_REFLEX_CONFIG_HELD |
	                         NODEBUS_REFLEX_CONFIG_SECONDARY)) != 0;
}

static int reflex_switch_closed(
	const nodebus_output_sink_t *sink, uint8_t node, uint8_t bit_index)
{
	if (!sink || node >= NODEBUS_REFLEX_NODE_CAPACITY || bit_index >= 64)
		return 0;
	uint32_t word = bit_index >> 5;
	uint32_t mask = UINT32_C(1) << (bit_index & 31u);
	return (atomic_load_explicit(
		&((nodebus_output_sink_t *)sink)->reflex.switch_closed[node][word],
		memory_order_acquire) & mask) != 0;
}

static int reflex_primary_active(
	const nodebus_output_sink_t *sink, uint8_t node, uint64_t configuration)
{
	if ((configuration & NODEBUS_REFLEX_CONFIG_ENABLED) == 0)
		return 0;
	int closed = reflex_switch_closed(
		sink, node, reflex_primary(configuration));
	return closed ==
		((configuration & NODEBUS_REFLEX_CONFIG_PRIMARY_CLOSED) != 0);
}

static int reflex_secondary_reached(
	const nodebus_output_sink_t *sink, uint8_t node, uint64_t configuration)
{
	if ((configuration & NODEBUS_REFLEX_CONFIG_SECONDARY) == 0)
		return 0;
	int closed = reflex_switch_closed(
		sink, node, reflex_secondary(configuration));
	return closed == ((configuration &
		NODEBUS_REFLEX_CONFIG_SECONDARY_REACHED_CLOSED) != 0);
}

static uint64_t reflex_transition_due(
	uint64_t now_ms, uint16_t duration_ms)
{
	return now_ms + (duration_ms ? duration_ms : 1u);
}

static int mark_reflex_configuration_applied(
	nodebus_reflex_driver_t *driver, uint64_t configuration)
{
	if (atomic_load_explicit(
		&driver->configuration, memory_order_acquire) != configuration) {
		atomic_fetch_or_explicit(&driver->reconcile,
			NODEBUS_REFLEX_RECONCILE_CONFIG, memory_order_release);
		return 0;
	}
	atomic_store_explicit(
		&driver->applied_configuration, configuration, memory_order_release);
	if (atomic_load_explicit(
		&driver->configuration, memory_order_acquire) != configuration) {
		atomic_fetch_or_explicit(&driver->reconcile,
			NODEBUS_REFLEX_RECONCILE_CONFIG, memory_order_release);
		return 0;
	}
	return 1;
}

static int set_reflex_switch_level(
	nodebus_output_sink_t *sink, uint8_t node, uint8_t bit_index, int closed)
{
	if (!sink || node >= NODEBUS_REFLEX_NODE_CAPACITY || bit_index >= 64)
		return 0;
	uint32_t word = bit_index >> 5;
	uint32_t mask = UINT32_C(1) << (bit_index & 31u);
	if (closed) {
		uint_least32_t previous = atomic_fetch_or_explicit(
			&sink->reflex.switch_closed[node][word], mask,
			memory_order_acq_rel);
		return (previous & mask) == 0;
	}
	uint_least32_t previous = atomic_fetch_and_explicit(
			&sink->reflex.switch_closed[node][word], ~mask,
			memory_order_acq_rel);
	return (previous & mask) != 0;
}

static void reset_reflex_switch_levels(nodebus_output_sink_t *sink)
{
	for (uint32_t node = 0; node < NODEBUS_REFLEX_NODE_CAPACITY; ++node)
		for (uint32_t word = 0; word < NODEBUS_REFLEX_SWITCH_WORDS; ++word)
			atomic_store_explicit(
				&sink->reflex.switch_closed[node][word], 0,
				memory_order_relaxed);
	if (sink->initial_inputs) {
		for (uint8_t node = 0; node < NODEBUS_REFLEX_NODE_CAPACITY; ++node) {
			uint8_t raw[8];
			memset(raw, 0xff, sizeof(raw));
			sink->initial_inputs(sink->initial_inputs_user, node, raw);
			for (unsigned word = 0; word < 2; ++word) {
				uint32_t closed = 0;
				for (unsigned byte = 0; byte < 4; ++byte)
					closed |= (uint32_t)(uint8_t)~raw[word * 4 + byte] << (byte * 8);
				atomic_store_explicit(&sink->reflex.switch_closed[node][word],
					closed, memory_order_relaxed);
			}
		}
		return;
	}
	if (!sink->profile || !sink->profile->switches)
		return;
	for (size_t item_index = 0;
	     item_index < sink->profile->switch_count; ++item_index) {
		const machine_switch_t *item = &sink->profile->switches[item_index];
		if (item->channel >= NODEBUS_REFLEX_NODE_CAPACITY ||
		    item->bit_idx >= 64 ||
		    !spike_switch_closed_at_rest(sink->profile, item))
			continue;
		(void)set_reflex_switch_level(
			sink, item->channel, item->bit_idx, 1);
	}
}

static int secondary_reached_is_closed(
	const nodebus_output_sink_t *sink, uint8_t slot, uint8_t bit_index)
{
	if (!sink || !sink->profile || !sink->profile->switches)
		return 1;
	for (size_t item_index = 0;
	     item_index < sink->profile->switch_count; ++item_index) {
		const machine_switch_t *item = &sink->profile->switches[item_index];
		if (item->channel == slot && item->bit_idx == bit_index)
			return !spike_switch_closed_at_rest(
				sink->profile, item);
	}
	return 1;
}

static nodebus_reflex_driver_t *find_reflex_driver(
	nodebus_output_sink_t *sink, uint8_t slot, uint8_t index)
{
	if (!sink)
		return NULL;
	for (size_t item = 0; item < sink->reflex.driver_count; ++item) {
		nodebus_reflex_driver_t *driver = &sink->reflex.drivers[item];
		if (driver->slot == slot && driver->index == index)
			return driver;
	}
	return NULL;
}

/* Qualified LPC1313 edge rule: PWM bytes, two 1280-Hz counters, trigger
 * index, notification index, enable/polarity/notification flags. Keeping the
 * entire rule in one atomic avoids torn configuration across UART/host threads. */
#define TIMED_RULE_ENABLED (UINT64_C(1) << 60)
#define TIMED_RULE_CLOSED (UINT64_C(1) << 61)
#define TIMED_RULE_NOTIFY (UINT64_C(1) << 62)

static uint64_t timed_ticks_ms(uint32_t ticks)
{
	return ((uint64_t)ticks * 25u + 31u) / 32u;
}

static void timed_reflex_lock(nodebus_reflex_driver_t *driver)
{
	host_fast_lock(&driver->timed_lock);
}

static void timed_reflex_unlock(nodebus_reflex_driver_t *driver)
{
	host_fast_unlock(&driver->timed_lock);
}

/* The caller holds timed_lock for qualified short-clear drivers. */
static kiki_coil_ring_result_t queue_reflex_event(nodebus_output_sink_t *sink,
	nodebus_reflex_driver_t *driver, uint32_t value, uint32_t duration_ms)
{
	kiki_coil_ring_result_t result = kiki_coil_ring_push(
		&sink->reflex.events, driver->manual_id, value, duration_ms);
	if (!driver->software_release) {
		/* A controlled level has no host expiry. Keep a lost transition
		 * pending until the host can observe the current state; a newer
		 * successful edge already carries that state in queue order. */
		if (result == KIKI_COIL_RING_FULL && duration_ms == 0)
			atomic_fetch_or_explicit(&driver->reconcile,
				NODEBUS_REFLEX_RECONCILE_RETRY, memory_order_release);
		else if (result == KIKI_COIL_RING_PUSHED)
			atomic_fetch_and_explicit(&driver->reconcile,
				~NODEBUS_REFLEX_RECONCILE_RETRY, memory_order_release);
	}
	if (driver->short_clear_supported && value && result == KIKI_COIL_RING_PUSHED)
		driver->cpu_owned = 0;
	return result;
}

static int clear_reflex_driver(nodebus_output_sink_t *sink, uint8_t slot, uint8_t index)
{
	nodebus_reflex_driver_t *driver = find_reflex_driver(sink, slot, index);
	if (!driver || !driver->short_clear_supported)
		return 0;
	timed_reflex_lock(driver);
	uint64_t previous = atomic_exchange_explicit(&driver->configuration, 0,
		memory_order_acq_rel);
	uint32_t state = atomic_exchange_explicit(&driver->state,
		NODEBUS_REFLEX_STATE_OFF, memory_order_acq_rel);
	atomic_store_explicit(&driver->applied_configuration, 0, memory_order_release);
	atomic_store_explicit(&driver->transition_due_ms, 0, memory_order_release);
	atomic_store_explicit(&driver->reconcile, 0, memory_order_release);
	driver->local_event_floor = atomic_load_explicit(
		&sink->reflex.events.next_sequence, memory_order_acquire);
	if ((previous || state) && !driver->cpu_owned)
		driver->clear_pending = 1;
	timed_reflex_unlock(driver);
	return 1;
}

static uint64_t reflex_rebase_deadline(
	uint64_t due, uint64_t captured_ms, uint64_t restored_ms)
{
	uint64_t remaining = due > captured_ms ? due - captured_ms : 1;
	return restored_ms <= UINT64_MAX - remaining
		? restored_ms + remaining : UINT64_MAX;
}

void nodebus_reflex_rebase_clock(nodebus_reflex_driver_t *driver,
	uint64_t captured_ms, uint64_t restored_ms)
{
	if (!driver)
		return;
	/* The software-released kick/hold deadline and the renewed kick deadline
	 * move together, so a renewal still matches its kick after a restore. */
	uint64_t due = atomic_load_explicit(
		&driver->transition_due_ms, memory_order_relaxed);
	if (due)
		atomic_store_explicit(&driver->transition_due_ms,
			reflex_rebase_deadline(due, captured_ms, restored_ms),
			memory_order_relaxed);
	if (driver->software_renewed_due_ms)
		driver->software_renewed_due_ms = reflex_rebase_deadline(
			driver->software_renewed_due_ms, captured_ms, restored_ms);
	if (!driver->timed_phase)
		return;
	uint64_t *deadlines[] = {&driver->timed_kick_due, &driver->timed_end_due};
	for (size_t i = 0; i < 2; ++i) {
		uint64_t remaining = *deadlines[i] > captured_ms ? *deadlines[i] - captured_ms : 0;
		*deadlines[i] = restored_ms <= UINT64_MAX - remaining
			? restored_ms + remaining : UINT64_MAX;
	}
}

static int timed_reflex_supported(const uint8_t *payload, int length)
{
	if (length != 47 || (payload[23] & 0xc0u) != 0x40u ||
	    (payload[33] & 0xc0u) != 0x40u || !(payload[1] || payload[4]))
		return 0;
	/* Only the qualified two-phase rule, primary edge and notification.
	 * Extra stages, secondary/stop references and flags are not guessed. */
	for (int i = 7; i < length; ++i)
		if (i != 23 && i != 33 && payload[i])
			return 0;
	return 1;
}

static void timed_reflex_service(nodebus_output_sink_t *sink,
	nodebus_reflex_driver_t *driver, uint64_t now_ms)
{
	uint32_t cancel = atomic_load_explicit(&driver->timed_cancel, memory_order_acquire);
	if (cancel != driver->timed_seen_cancel) {
		/* A direct command owns the output from here. Its event and expiry
		 * travel through the ordinary coil queue; do not insert another OFF. */
		driver->timed_seen_cancel = cancel;
		driver->timed_phase = 0;
	}
	if (!driver->timed_phase)
		return;
	uint64_t rule = atomic_load_explicit(&driver->timed_configuration, memory_order_acquire);
	if (!rule || now_ms >= driver->timed_end_due) {
		if (kiki_coil_ring_push(&sink->reflex.events, driver->manual_id, 0, 0) == KIKI_COIL_RING_PUSHED)
			driver->timed_phase = 0;
	} else if (driver->timed_phase == 1 && now_ms >= driver->timed_kick_due) {
		uint8_t hold = (uint8_t)(driver->timed_active_rule >> 8);
		if (kiki_coil_ring_push(&sink->reflex.events, driver->manual_id, hold, 0) == KIKI_COIL_RING_PUSHED)
			driver->timed_phase = 2;
	}
}

static void timed_reflex_switch(nodebus_output_sink_t *sink,
	nodebus_reflex_driver_t *driver, uint8_t bit, int closed, uint64_t now_ms)
{
	timed_reflex_service(sink, driver, now_ms);
	uint64_t rule = atomic_load_explicit(&driver->timed_configuration, memory_order_acquire);
	if (!(rule & TIMED_RULE_ENABLED) || bit != ((rule >> 48) & 63u) ||
	    !!closed != !!(rule & TIMED_RULE_CLOSED))
		return;
	uint32_t kick = (uint16_t)(rule >> 16);
	uint32_t hold = (uint16_t)(rule >> 32);
	uint8_t level = kick ? (uint8_t)rule : (uint8_t)(rule >> 8);
	if (!kick && !hold)
		return;
	if (kiki_coil_ring_push(&sink->reflex.events, driver->manual_id, level, 0) != KIKI_COIL_RING_PUSHED)
		return;
	driver->timed_active_rule = rule;
	driver->timed_kick_due = now_ms + timed_ticks_ms(kick);
	driver->timed_end_due = now_ms + timed_ticks_ms(kick + hold);
	driver->timed_phase = kick ? 1 : 2;
}

int nodebus_output_note_coil_delivery(nodebus_output_sink_t *sink,
	const kiki_coil_event_t *event)
{
	if (!sink || !event)
		return 1;
	for (size_t i = 0; sink->profile && i < sink->profile->driver_count; ++i) {
		const machine_driver_t *driver = &sink->profile->drivers[i];
		uint32_t id;
		if (nodebus_pin_output_owned(sink, driver->slot) && !parse_manual_id(driver->manual_id, &id) && id == event->manual_id) {
			/* Native semantic feedback already ran at production. Preserve the
			 * host-delivery observation without acknowledging the drive twice. */
			if (sink->service_scope.native_frames && sink->driver_observer)
				return sink->driver_observer(driver->slot, driver->dr_idx, driver,
					(uint8_t)event->value, 0, event->value ? "node_pin_drive" : "node_pin_stop",
					sink->driver_observer_user);
			return program_output(driver->slot, driver->dr_idx, (uint8_t)event->value, sink);
		}
	}
	/* Reuse the ordered host-delivery boundary. Mechanism observers can
	 * feed switches back into this decoder, so never call them under the
	 * program's state lock. Qualified channels exclusively own their coils. */
	for (size_t i = 0; i < sink->coil_program.count; ++i) {
		const nodebus_coil_program_driver_t *driver = &sink->coil_program.drivers[i];
		if (driver->manual_id == event->manual_id) {
			return program_output(driver->slot, driver->index, (uint8_t)event->value, sink);
		}
	}
	if (!sink->reflex_switch_observer)
		return 1;
	for (size_t i = 0; i < sink->reflex.driver_count; ++i) {
		nodebus_reflex_driver_t *driver = &sink->reflex.drivers[i];
		if (!driver->timed_mode || driver->manual_id != event->manual_id)
			continue;
		uint64_t rule = atomic_load_explicit(&driver->timed_configuration, memory_order_acquire);
		uint8_t reference = event->value && (rule & TIMED_RULE_NOTIFY)
			? (uint8_t)(0x40u | ((rule >> 54) & 63u)) : 0;
		if (reference == driver->timed_reported_reference)
			return 1;
		if (driver->timed_reported_reference)
			sink->reflex_switch_observer(driver->slot,
				driver->timed_reported_reference & 63u, 0, sink->reflex_switch_user);
		driver->timed_reported_reference = reference;
		if (reference)
			sink->reflex_switch_observer(driver->slot, reference & 63u, 1,
				sink->reflex_switch_user);
		return 1;
	}
	return 1;
}

static uint16_t driver_ticks_ms(const nodebus_output_sink_t *sink,
	uint8_t slot, uint32_t ticks)
{
	uint32_t rate = slot < NODEBUS_REFLEX_NODE_CAPACITY
		? sink->node_tick_hz[slot] : 1000;
	if (!rate) rate = 1000;
	uint64_t ms = ((uint64_t)ticks * 1000u + rate - 1u) / rate;
	return ms > UINT16_MAX ? UINT16_MAX : (uint16_t)ms;
}

static void configure_reflex_driver(
	nodebus_output_sink_t *sink, uint8_t slot,
	const uint8_t *payload, int payload_length)
{
	/* The 47/48-byte CoilConfig payloads embed two local switch references.
	 * Exact production traffic puts the primary reflex at request byte 26
	 * (payload[23]) and the EOS/secondary contact at byte 29 (payload[26]).
	 * The low six bits are the switch index; bit 0x40 selects the primary's
	 * closed/active polarity. EOS reach is derived from the modeled physical
	 * rest state so normally-closed contacts transition on opening. */
	if (!sink || !payload || payload_length < 27)
		return;
	nodebus_reflex_driver_t *driver = find_reflex_driver(
		sink, slot, payload[0]);
	if (!driver)
		return;
	if (driver->timed_mode) {
		uint64_t rule = 0;
		/* This qualified variant has no secondary/EOS or stop reference.
		 * Empty configuration cancels the drive. Unknown variants fail closed. */
		if (timed_reflex_supported(payload, payload_length)) {
			rule = TIMED_RULE_ENABLED | (uint64_t)payload[1] |
				((uint64_t)payload[4] << 8) |
				((uint64_t)payload[2] << 16) | ((uint64_t)payload[3] << 24) |
				((uint64_t)payload[5] << 32) | ((uint64_t)payload[6] << 40) |
				((uint64_t)(payload[23] & 63u) << 48) |
				((uint64_t)(payload[33] & 63u) << 54) |
				(!(payload[23] & 0x80u) ? TIMED_RULE_CLOSED : 0) |
				((payload[33] & 0x40u) ? TIMED_RULE_NOTIFY : 0);
		}
		atomic_store_explicit(&driver->timed_configuration, rule, memory_order_release);
		return;
	}
	uint8_t primary_reference = payload[23];
	uint8_t secondary_reference = payload[26];
	uint8_t pulse_level = payload[1];
	uint16_t pulse_duration_ms = driver_ticks_ms(sink, slot,
		(uint16_t)payload[2] | ((uint16_t)payload[3] << 8));
	uint8_t hold_level = payload[4];
	if (!hold_level && !secondary_reference &&
	    (pulse_duration_ms == 0 || pulse_duration_ms > 1000))
		pulse_duration_ms = NODEBUS_DEFAULT_DRIVER_PULSE_MS;
	uint64_t configuration =
		primary_reference != 0 && pulse_level != 0
			? reflex_configuration(
				primary_reference, secondary_reference, pulse_level,
				pulse_duration_ms, hold_level,
				secondary_reference != 0 && secondary_reached_is_closed(
					sink, slot, secondary_reference & 0x3fu))
			: 0;
	if (configuration && hold_level && !secondary_reference &&
	    driver->software_release)
		configuration |= NODEBUS_REFLEX_CONFIG_SOFTWARE_RELEASE;
	if (driver->software_release || driver->short_clear_supported)
		timed_reflex_lock(driver);
	if (driver->software_release) {
		/* [5..6] is the hold length in the 1280-Hz ticks of the 0x40 long
		 * form (Spike 2 only; other timing is unverified, so no cap). */
		uint32_t hold_ticks =
			(uint32_t)payload[5] | ((uint32_t)payload[6] << 8);
		driver->software_hold_ms =
			(configuration & NODEBUS_REFLEX_CONFIG_SOFTWARE_RELEASE) &&
			sink->profile->platform &&
			strcmp(sink->profile->platform, "spike2") == 0
				? (hold_ticks * 25u + 31u) / 32u : 0;
	}
	uint64_t previous = atomic_exchange_explicit(
		&driver->configuration, configuration, memory_order_acq_rel);
	/* Always hand a changed rule to the host poller. Conditional gating can lose
	 * a simultaneous activation when the guest and host each observe the other
	 * atomic before its update. Inactive rules reconcile without emitting. */
	if (previous != configuration)
		atomic_fetch_or_explicit(&driver->reconcile,
			NODEBUS_REFLEX_RECONCILE_CONFIG, memory_order_release);
	if (driver->software_release || driver->short_clear_supported)
		timed_reflex_unlock(driver);
}

void nodebus_output_set_node_tick_hz(nodebus_output_sink_t *sink,
	uint8_t node, uint16_t ticks_per_second)
{
	if (!sink || !sink->profile || !sink->profile->platform ||
	    node >= NODEBUS_REFLEX_NODE_CAPACITY || !ticks_per_second)
		return;
	const nodebus_lighting_application_t *application =
		nodebus_lighting_application_for_slot(sink->boards, sink->profile->nodebus, node);
	if (!application) application = nodebus_ws_pin_application_for_slot(sink->boards, sink->profile->nodebus, node);
	if (application)
		sink->node_tick_hz[node] = application->tick_hz;
	else if (!strcmp(sink->profile->platform, "spike2"))
		sink->node_tick_hz[node] = ticks_per_second;
}

static void reset_node_timebases(nodebus_output_sink_t *sink)
{
	for (size_t i = 0; i < NODEBUS_REFLEX_NODE_CAPACITY; ++i)
		sink->node_tick_hz[i] = 1000;
	const machine_profile_t *profile = sink->profile;
	if (!profile || !profile->platform || !profile->nodebus) return;
	int spike2 = !strcmp(profile->platform, "spike2");
	if (!spike2 && !provider_owns_slots(sink)) return;
	const machine_nodebus_profile_t *nb = profile->nodebus;
	for (size_t i = 0; i < nb->populated_slot_count + nb->optional_slot_count; ++i) {
		const machine_nodebus_slot_t *slot = i < nb->populated_slot_count
			? &nb->populated_slots[i]
			: &nb->optional_slots[i - nb->populated_slot_count].slot;
		const nodebus_lighting_application_t *application =
			nodebus_lighting_application_for_slot(sink->boards, nb, slot->slot);
		if (!application) application = nodebus_ws_pin_application_for_slot(sink->boards, nb, slot->slot);
		if (application) {
			nodebus_output_set_node_tick_hz(sink, slot->slot, application->tick_hz);
			continue;
		}
		if (!spike2) continue;
		if (nodebus_ws_lighting_for_slot(sink->boards, nb, slot->slot)) {
			nodebus_output_set_node_tick_hz(sink, slot->slot, 60);
			continue;
		}
		uint8_t v1 = nb->firmware_v1, v2 = nb->firmware_v2;
		uint8_t v3 = nb->firmware_v3, id = nb->firmware_v0;
		for (size_t j = 0; j < nb->slot_version_count; ++j) {
			const machine_nodebus_slot_version_t *v = &nb->slot_versions[j];
			if (v->slot != slot->slot) continue;
			v1 = v->firmware_v1; v2 = v->firmware_v2;
			v3 = v->firmware_v3; id = v->firmware_v0;
			break;
		}
		uint16_t rate = nodebus_verified_node_tick_hz(v1, v2, v3, id, slot->role);
		if (rate) nodebus_output_set_node_tick_hz(sink, slot->slot, rate);
	}
}

static inline uint64_t pin_lamp_revision_load(const nodebus_output_sink_t *sink)
{
	return (uint64_t)atomic_load_explicit(
		&((nodebus_output_sink_t *)sink)->pin_lamp_revision, memory_order_acquire);
}

static inline void pin_lamp_revision_bump(nodebus_output_sink_t *sink)
{
	uint64_t next = (uint64_t)atomic_load_explicit(
		&sink->pin_lamp_revision, memory_order_relaxed) + 1u;
	atomic_store_explicit(&sink->pin_lamp_revision, next, memory_order_release);
}

static inline uint16_t pin_notification_count_load(const nodebus_output_sink_t *sink)
{
	return (uint16_t)atomic_load_explicit(
		&((nodebus_output_sink_t *)sink)->pin_notification_count, memory_order_acquire);
}

static inline void pin_notification_count_store(nodebus_output_sink_t *sink, uint16_t count)
{
	atomic_store_explicit(&sink->pin_notification_count, count, memory_order_release);
}

static inline unsigned pop_lowest_slot(uint32_t *mask)
{
	uint32_t m = *mask;
	uint32_t lsb = m & (0u - m);
	*mask = m ^ lsb;
	unsigned slot = 0;
	if (lsb & 0xffff0000u) { slot += 16; lsb >>= 16; }
	if (lsb & 0x0000ff00u) { slot += 8; lsb >>= 8; }
	if (lsb & 0x000000f0u) { slot += 4; lsb >>= 4; }
	if (lsb & 0x0000000cu) { slot += 2; lsb >>= 2; }
	if (lsb & 0x00000002u) { slot += 1; }
	return slot;
}

static void init_resolved_lamps(nodebus_output_sink_t *sink)
{
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot)
		sink->slot_lamp_head[slot] = UINT16_MAX;
	sink->resolved_lamp_count = 0;
	sink->resolved_lamp_overflow = 0;
	sink->resolved_overflow_start = 0;
	if (!sink->profile || !sink->profile->lamps || !sink->profile->lamp_count)
		return;
	uint16_t slot_tail[NODEBUS_LED_SHADOW_SLOTS];
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot)
		slot_tail[slot] = UINT16_MAX;
	for (size_t i = 0; i < sink->profile->lamp_count; ++i) {
		const machine_lamp_t *lamp = &sink->profile->lamps[i];
		if (lamp->kind == MACHINE_LAMP_MOTOR || lamp->slot >= NODEBUS_LED_SHADOW_SLOTS)
			continue;
		uint32_t id = 0;
		if (parse_manual_id(lamp->manual_id, &id))
			continue;
		uint8_t is_gi = lamp->kind == MACHINE_LAMP_GI ? 1u : 0u;
		if (id >= (is_gi ? KIKI_OUTPUT_LEVEL_GI : KIKI_OUTPUT_LEVEL_LAMPS))
			continue;
		if (sink->resolved_lamp_count >= NODEBUS_RESOLVED_LAMP_CAPACITY) {
			sink->resolved_lamp_overflow = 1;
			sink->resolved_overflow_start = i;
			break;
		}
		uint16_t idx = sink->resolved_lamp_count++;
		nodebus_resolved_lamp_t *entry = &sink->resolved_lamps[idx];
		entry->lp_idx = lamp->lp_idx;
		entry->manual_id = (uint16_t)id;
		entry->next_in_slot = UINT16_MAX;
		entry->slot = lamp->slot;
		entry->is_gi = is_gi;
		if (slot_tail[lamp->slot] == UINT16_MAX)
			sink->slot_lamp_head[lamp->slot] = idx;
		else
			sink->resolved_lamps[slot_tail[lamp->slot]].next_in_slot = idx;
		slot_tail[lamp->slot] = idx;
	}
}

static void reset_lamp_banks(nodebus_output_sink_t *sink)
{
	memset(sink->pin_lamps, 0, sizeof(sink->pin_lamps));
	memset(sink->pin_nodes, 0, sizeof(sink->pin_nodes));
	memset(sink->ws_pin_nodes, 0, sizeof(sink->ws_pin_nodes));
	memset(sink->pin_published, 0, sizeof(sink->pin_published));
	memset(sink->pin_feedback_levels, 0, sizeof(sink->pin_feedback_levels));
	kiki_coil_ring_init(&sink->pin_events);
	sink->pin_notification_head = 0;
	atomic_init(&sink->pin_notification_count, 0);
	atomic_init(&sink->pin_notification_drops, 0);
	memset(sink->ws_lamps, 0, sizeof(sink->ws_lamps));
	atomic_init(&sink->pin_lamp_revision, 0);
	sink->pin_sample_valid = 0;
	sink->ws_pin_sample_valid = 0;
	sink->accept_time_valid = 0;
	memset(sink->ws_revision, 0, sizeof(sink->ws_revision));
	sink->ws_sample_valid = 0;
	sink->pin_output_owned_mask = 0;
	uint64_t now = sink->clock_fn ? sink->clock_fn(sink->clock_user) : 0;
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		const nodebus_lighting_application_t *app = nodebus_lighting_application_for_slot(sink->boards, 
			sink->profile ? sink->profile->nodebus : NULL, (uint8_t)slot);
		const nodebus_lighting_application_t *combined = nodebus_ws_pin_application_for_slot(sink->boards, 
			sink->profile ? sink->profile->nodebus : NULL, (uint8_t)slot);
		if (combined) {
			(void)nodebus_ws_pin_clock_init(&sink->ws_pin_nodes[slot], combined->driver_layout, now);
			if (sink->ws_pin_nodes[slot].driver.state.layout)
				sink->pin_output_owned_mask |= UINT32_C(1) << slot;
		}
		if (nodebus_ws_lighting_for_slot(sink->boards, sink->profile ? sink->profile->nodebus : NULL, (uint8_t)slot))
		{
			nodebus_ws_lighting_init(&sink->ws_lamps[slot], now);
			sink->ws_lamps[slot].lamp_grammar = (uint8_t)nodebus_ws_lamp_grammar_for_slot(sink->boards, 
				sink->profile ? sink->profile->nodebus : NULL, (uint8_t)slot);
		}
		if (!app) continue;
		nodebus_pin_lamp_clock_t *bank = &sink->pin_lamps[slot];
		(void)nodebus_pin_lighting_init(&bank->lighting, (nodebus_lamp_grammar_t)app->lamp_grammar);
		bank->clock_ms = now;
		if (app->driver_layout) {
			(void)nodebus_pin_clock_init(&sink->pin_nodes[slot], app->driver_layout, now);
			if (sink->pin_nodes[slot].node.driver.layout)
				sink->pin_output_owned_mask |= UINT32_C(1) << slot;
		}
	}
}

void nodebus_output_sink_copy(nodebus_output_sink_t *destination, const nodebus_output_sink_t *source)
{
	memcpy(destination, source, offsetof(nodebus_output_sink_t, pin_lamp_lock));
	destination->ws_sample_valid = 0;
	destination->pin_sample_valid = 0;
	destination->ws_pin_sample_valid = 0;
	destination->accept_time_valid = 0;
}

static void pin_lamps_lock(nodebus_output_sink_t *sink)
{
	host_fast_lock(&sink->pin_lamp_lock);
}

static void pin_lamps_unlock(nodebus_output_sink_t *sink)
{
	host_fast_unlock(&sink->pin_lamp_lock);
}

int nodebus_output_switch_rule(nodebus_output_sink_t *sink, uint8_t slot,
	uint8_t bit, uint8_t driver, uint64_t now_ms)
{
	if (!sink || slot >= NODEBUS_LED_SHADOW_SLOTS || bit >= 64 || driver >= 9)
		return -1;
	/* An input latency optimization must never wait behind device work. */
	if (!host_fast_trylock(&sink->pin_lamp_lock)) return -1;
	const nodebus_pin_clock_t *clock = &sink->pin_nodes[slot];
	nodebus_pin_node_t node = clock->node;
	int valid = node.driver.layout && !clock->pending_frames &&
		now_ms >= clock->target_ms && now_ms - clock->target_ms <= 100;
	pin_lamps_unlock(sink);
	if (!valid) return -1;
	const nodebus_pin_driver_t *state = &node.driver;
	const nodebus_driver_row_t *row = &state->rows[driver];
	/* Missing or replaced rules, inhibit masks, startup and receive expiry
	 * disarm prediction immediately. Never infer permission from coil level. */
	if (state->startup_ticks || state->recovery_ticks || !node.lighting.receive_ticks ||
		!(state->enabled & (1u << driver))) return 0;
	if (!(row->flags & 1) && (row->active.kick_ticks || row->active.hold_ticks)) return 2;
	unsigned matched = 0;
	for (unsigned i = 0; i < 5; ++i) {
		uint8_t ref = row->rule.trigger_references[i];
		if (!(ref & 0x40)) continue;
		if (ref != (uint8_t)(0x40 | bit)) return -1;
		/* Conditional, staged and multi-input programs keep native ownership. */
		if (row->rule.trigger_conditions[i] & 0x0e) return -1;
		++matched;
	}
	if (!matched || (!row->saved_kick_level && !row->saved_hold_level)) return 0;
	if (row->rule.window_skip || row->rule.disable_after_triggers ||
		row->rule.activation_limit != 255 || row->saved_delay_ticks ||
		!row->rule.cutoff_kick_ticks || state->fades[driver].owns_output ||
		(state->pattern.playback.remaining && state->pattern.playback.index == driver)) return -1;
	return 1;
}

static int next_pin_frame_locked(nodebus_output_sink_t *sink, uint64_t now,
	unsigned *slot, nodebus_frame_time_t *time)
{
	int found = 0;
	uint32_t mask = sink->pin_output_owned_mask;
	while (mask) {
		unsigned i = pop_lowest_slot(&mask);
		if (!nodebus_pin_output_active(sink, i)) continue;
		if (!nodebus_pin_output_pending(sink, i) &&
		    (nodebus_pin_output_target(sink, i) > now || !nodebus_pin_output_prepare(sink, i, now))) {
			return -1;
		}
		if (!nodebus_pin_output_pending(sink, i)) continue;
		nodebus_frame_time_t next;
		if (!nodebus_pin_output_next(sink, i, &next)) return -1;
		if (nodebus_frame_time_compare(next, (nodebus_frame_time_t){now, 0}) > 0) continue;
		if (!found || nodebus_frame_time_compare(next, *time) < 0) {
			*slot = i;
			*time = next;
			found = 1;
		}
	}
	return found;
}

int nodebus_output_next_pin_frame(nodebus_output_sink_t *sink, uint64_t now,
	unsigned *slot, nodebus_frame_time_t *time)
{
	if (!sink || !slot || !time) return -1;
	if (!sink->pin_output_owned_mask) return 0;
	pin_lamps_lock(sink);
	int found = next_pin_frame_locked(sink, now, slot, time);
	pin_lamps_unlock(sink);
	return found;
}

int nodebus_output_step_pin_frame(nodebus_output_sink_t *sink, unsigned slot,
	nodebus_frame_time_t time, nodebus_pin_output_changes_t *changes)
{
	uint64_t budget = 65536;
	return nodebus_output_step_pin_frame_budget(sink, slot, time, changes, &budget);
}

int nodebus_output_step_pin_frame_budget(nodebus_output_sink_t *sink, unsigned slot,
	nodebus_frame_time_t time, nodebus_pin_output_changes_t *changes, uint64_t *budget)
{
	if (!sink || !changes || !nodebus_pin_output_active(sink, slot)) return 0;
	pin_lamps_lock(sink);
	nodebus_frame_time_t next;
	int result = nodebus_pin_output_next(sink, slot, &next) &&
		nodebus_frame_time_compare(next, time) == 0 &&
		nodebus_pin_output_step_budget(sink, slot, changes, budget);
	pin_lamps_unlock(sink);
	return result;
}

int nodebus_output_step_and_next_pin_frame(nodebus_output_sink_t *sink, uint64_t now,
	unsigned slot, nodebus_frame_time_t time, nodebus_pin_output_changes_t *changes,
	uint64_t *budget, int *next_status, unsigned *next_slot, nodebus_frame_time_t *next_time)
{
	if (!sink || !changes || !next_status || !next_slot || !next_time ||
	    !nodebus_pin_output_active(sink, slot)) return 0;
	pin_lamps_lock(sink);
	nodebus_frame_time_t next;
	int result = nodebus_pin_output_next(sink, slot, &next) &&
		nodebus_frame_time_compare(next, time) == 0 &&
		nodebus_pin_output_step_budget(sink, slot, changes, budget);
	if (result)
		*next_status = next_pin_frame_locked(sink, now, next_slot, next_time);
	pin_lamps_unlock(sink);
	return result;
}

void nodebus_output_rebase_lamps(nodebus_output_sink_t *sink, uint64_t captured_ms, uint64_t restored_ms)
{
	sink->ws_sample_valid = 0;
	sink->pin_sample_valid = 0;
	sink->ws_pin_sample_valid = 0;
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		if (nodebus_pin_output_owned(sink, slot)) {
			(void)nodebus_pin_output_rebase(sink, slot, restored_ms);
			nodebus_pin_output_sync(sink, slot);
		} else nodebus_pin_lamp_clock_rebase(&sink->pin_lamps[slot], captured_ms, restored_ms);
		nodebus_ws_lighting_rebase(&sink->ws_lamps[slot], captured_ms, restored_ms);
	}
}

void nodebus_output_sink_init(
	nodebus_output_sink_t *sink,
	const machine_profile_t *profile,
	kiki_output_ring_t *output_ring,
	kiki_coil_ring_t *coil_ring)
{
	if (!sink)
		return;
	memset(sink, 0, sizeof(*sink));
	sink->profile = profile;
	sink->boards = nodebus_provider_for_platform(profile ? profile->platform : NULL);
	sink->log_nodebus_cached = -1;
	host_fast_lock_init(&sink->pin_lamp_lock);
	init_resolved_lamps(sink);
	reset_lamp_banks(sink);
	reset_node_timebases(sink);
	sink->output_ring = output_ring;
	sink->coil_ring = coil_ring;
	nodebus_coil_program_init(&sink->coil_program, profile);
	kiki_coil_ring_init(&sink->reflex.events);
	if (provider_owns_slots(sink) && sink->boards->init_letters)
		sink->boards->init_letters(sink);
	if (sink->board_mapped && sink->boards->reset_letters)
		sink->boards->reset_letters(sink);
	for (uint32_t node = 0; node < NODEBUS_REFLEX_NODE_CAPACITY; ++node)
		for (uint32_t word = 0; word < NODEBUS_REFLEX_SWITCH_WORDS; ++word)
			atomic_init(&sink->reflex.switch_closed[node][word], 0);
	reset_reflex_switch_levels(sink);
	nodebus_pin_output_inputs(sink);
	if (!profile || !profile->drivers)
		return;
	for (size_t item = 0;
	     item < profile->driver_count &&
	     sink->reflex.driver_count < NODEBUS_REFLEX_DRIVER_CAPACITY;
	     ++item) {
		const machine_driver_t *profile_driver = &profile->drivers[item];
		uint32_t manual_id = 0;
		if (nodebus_pin_output_owned(sink, profile_driver->slot) || profile_driver->kind == MACHINE_DRIVER_SERVO ||
		    parse_manual_id(profile_driver->manual_id, &manual_id) != 0)
			continue;
		nodebus_reflex_driver_t *driver =
			&sink->reflex.drivers[sink->reflex.driver_count++];
		driver->manual_id = manual_id;
		driver->slot = profile_driver->slot;
		driver->index = profile_driver->dr_idx;
		atomic_init(&driver->configuration, 0);
		atomic_init(&driver->applied_configuration, 0);
		atomic_init(&driver->state, NODEBUS_REFLEX_STATE_OFF);
		atomic_init(&driver->transition_due_ms, 0);
		atomic_init(&driver->reconcile, 0);
		atomic_init(&driver->timed_configuration, 0);
		host_fast_lock_init(&driver->timed_lock);
		atomic_init(&driver->timed_cancel, 0);
		for (size_t i = 0; profile->timed_reflex_drivers &&
		     i < profile->timed_reflex_driver_count; ++i)
			if (profile->timed_reflex_drivers[i] ==
			    (((uint16_t)driver->slot << 8) | driver->index))
				driver->timed_mode = 1;
		for (size_t i = 0; !driver->timed_mode &&
		     profile->software_released_reflex_drivers &&
		     i < profile->software_released_reflex_driver_count; ++i)
			if (profile->software_released_reflex_drivers[i] ==
			    (((uint16_t)driver->slot << 8) | driver->index))
				driver->software_release = 1;
		driver->short_clear_supported = !driver->timed_mode &&
			!driver->software_release && short_reflex_clear_supported(sink, driver->slot);
		if (driver->timed_mode) sink->reflex.has_timed_mode = 1;
		if (driver->software_release) sink->reflex.has_software_release = 1;
		if (driver->short_clear_supported) sink->reflex.has_short_clear = 1;
	}
}

static void commit_optional_context(nodebus_output_sink_t *sink, uint8_t valid, uint64_t mask)
{
	if (sink->optional_feature_mask_valid == valid && sink->optional_feature_mask == mask) return;
	sink->optional_feature_mask = mask;
	sink->optional_feature_mask_valid = valid;
	/* A cached future projection belongs to the old presence interval. Also
	 * publish a revision when disabling a steady lamp with no active fade. */
	sink->ws_pin_sample_valid = 0;
	pin_lamp_revision_bump(sink);
}

static int queued_combined_output(const nodebus_output_sink_t *sink, uint32_t slots)
{
	uint32_t tail = atomic_load_explicit(&sink->pin_events.tail, memory_order_acquire);
	uint32_t head = atomic_load_explicit(&sink->pin_events.head, memory_order_acquire);
	/* Both native ring producer and consumer hold pin_lamp_lock. Unrelated
	 * slots must not prevent a quiescent optional board changing context. */
	for (uint32_t offset = 0; offset < head - tail; ++offset) {
		const kiki_coil_event_t *event = &sink->pin_events.events[(tail + offset) % KIKI_COIL_RING_CAPACITY];
		for (size_t i = 0; sink->profile && i < sink->profile->driver_count; ++i) {
			const machine_driver_t *driver = &sink->profile->drivers[i];
			uint32_t id;
			if (driver->slot < 32 && (slots & (UINT32_C(1) << driver->slot)) &&
			    !parse_manual_id(driver->manual_id, &id) && id == event->manual_id) return 1;
		}
	}
	return 0;
}

int nodebus_output_sink_set_optional_context(nodebus_output_sink_t *sink, uint8_t valid, uint64_t mask)
{
	if (!sink || valid > 1) return 0;
	/* Packet-only decoding has neither a service clock nor actuator ownership. */
	if (sink->lamp_observer_only) {
		commit_optional_context(sink, valid, mask);
		return 1;
	}
	uint64_t now = sink->clock_fn ? sink->clock_fn(sink->clock_user) : 0;
	int ready = nodebus_service_scope_enter(&sink->service_scope, &now, 1);
	if (!ready || nodebus_service_scope_pending_feedback(&sink->service_scope)) {
		nodebus_service_scope_leave(&sink->service_scope);
		return 0;
	}
	pin_lamps_lock(sink);
	if (sink->accept_time_valid) { ready = 0; goto done; }
	uint32_t changed = 0;
	uint64_t budget = 4096;
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		if (!nodebus_pin_output_combined(sink, slot)) continue;
		int active = nodebus_output_slot_enabled(sink, (uint8_t)slot);
		int next_active = slot_role_with_context(sink, (uint8_t)slot, valid, mask) != NODEBUS_SLOT_ROLE_UNKNOWN;
		if (active == next_active) continue;
		changed |= UINT32_C(1) << slot;
		nodebus_ws_pin_clock_t *clock = &sink->ws_pin_nodes[slot];
		if (clock->target_ms > now ||
		    (active && !nodebus_pin_output_advance_budget(sink, slot, now, &budget)) ||
		    !nodebus_ws_pin_clock_valid(clock) || clock->pending_frames || clock->scan_cursor ||
		    (active && clock->target_ms != now)) { ready = 0; goto done; }
		for (unsigned row = 0; row < 9; ++row)
			if (sink->pin_feedback_levels[slot][row] || sink->pin_published[slot][row]) {
				ready = 0; goto done;
			}
	}
	if (queued_combined_output(sink, changed)) { ready = 0; goto done; }
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot)
		if (changed & (UINT32_C(1) << slot))
			(void)nodebus_ws_pin_clock_rebase(&sink->ws_pin_nodes[slot], now);
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		nodebus_ws_lighting_t *ws = &sink->ws_lamps[slot];
		if (!ws->qualified) continue;
		int active = nodebus_output_slot_enabled(sink, (uint8_t)slot);
		int next_active = slot_role_with_context(sink, (uint8_t)slot, valid, mask) != NODEBUS_SLOT_ROLE_UNKNOWN;
		if (active == next_active) continue;
		/* A detached board loses its lamp state and any sampled projection. */
		uint8_t grammar = ws->lamp_grammar;
		nodebus_ws_lighting_init(ws, now);
		ws->lamp_grammar = grammar;
		sink->ws_sample_valid &= ~(UINT32_C(1) << slot);
		++sink->ws_revision[slot];
	}
	commit_optional_context(sink, valid, mask);
done:
	pin_lamps_unlock(sink);
	nodebus_service_scope_leave(&sink->service_scope);
	return ready;
}

int nodebus_output_sink_set_optional_features(nodebus_output_sink_t *sink, uint64_t optional_feature_mask)
{
	return nodebus_output_sink_set_optional_context(sink, 1, optional_feature_mask);
}

void nodebus_output_sink_set_input_source(nodebus_output_sink_t *sink,
	void (*read_initial)(void *user, uint8_t slot, uint8_t raw[8]), void *user)
{
	if (!sink) return;
	sink->initial_inputs = read_initial;
	sink->initial_inputs_user = user;
	reset_reflex_switch_levels(sink);
	nodebus_pin_output_inputs(sink);
}

void nodebus_output_sink_reset(nodebus_output_sink_t *sink)
{
	if (!sink)
		return;
	reset_lamp_banks(sink);
	reset_node_timebases(sink);
	nodebus_coil_program_init(&sink->coil_program, sink->profile);
	kiki_coil_ring_init(&sink->reflex.events);
	if (sink->board_mapped && sink->boards->reset_letters)
		sink->boards->reset_letters(sink);
	memset(sink->driver_shadow, 0, sizeof(sink->driver_shadow));
	memset(sink->led_pwm_valid, 0, sizeof(sink->led_pwm_valid));
	memset(sink->led_pwm_level, 0, sizeof(sink->led_pwm_level));
	memset(sink->led_masked, 0, sizeof(sink->led_masked));
	reset_reflex_switch_levels(sink);
	nodebus_pin_output_inputs(sink);
	for (size_t item = 0; item < sink->reflex.driver_count; ++item) {
		nodebus_reflex_driver_t *driver = &sink->reflex.drivers[item];
		if (driver->software_release || driver->short_clear_supported)
			timed_reflex_lock(driver);
		driver->clear_pending = 0;
		driver->cpu_owned = 0;
		driver->local_event_floor = 0;
		driver->software_hold_ms = 0;
		driver->software_renewed_due_ms = 0;
		atomic_store_explicit(
			&driver->configuration, 0, memory_order_relaxed);
		atomic_store_explicit(
			&driver->applied_configuration, 0, memory_order_relaxed);
		atomic_store_explicit(
			&driver->state, NODEBUS_REFLEX_STATE_OFF, memory_order_relaxed);
		atomic_store_explicit(
			&driver->transition_due_ms, 0, memory_order_relaxed);
		atomic_store_explicit(
			&driver->reconcile, 0, memory_order_relaxed);
		atomic_store_explicit(&driver->timed_configuration, 0, memory_order_relaxed);
		atomic_store_explicit(&driver->timed_cancel, 0, memory_order_relaxed);
		driver->timed_seen_cancel = 0;
		driver->timed_active_rule = 0;
		driver->timed_phase = 0;
		driver->timed_reported_reference = 0;
		if (driver->software_release || driver->short_clear_supported)
			timed_reflex_unlock(driver);
	}
}

/* One non-timed reflex driver's response to a switch edge. Callers hold
 * timed_lock for a software-released driver. */
static void reflex_switch(nodebus_output_sink_t *sink,
	nodebus_reflex_driver_t *driver, uint8_t node, uint8_t bit_index,
	int closed, uint64_t now_ms)
{
	uint64_t configuration = atomic_load_explicit(
		&driver->configuration, memory_order_acquire);
	if ((configuration & NODEBUS_REFLEX_CONFIG_ENABLED) == 0 ||
	    driver->slot != node)
		return;
	if (reflex_primary(configuration) == bit_index) {
		int active = (closed != 0) == ((configuration &
			NODEBUS_REFLEX_CONFIG_PRIMARY_CLOSED) != 0);
		if (!reflex_is_controlled(configuration)) {
			if (active && mark_reflex_configuration_applied(
				driver, configuration))
				(void)queue_reflex_event(sink, driver,
					reflex_pulse_level(configuration),
					reflex_pulse_duration(configuration));
		} else if (active) {
			driver->software_renewed_due_ms = 0;
			atomic_store_explicit(
				&driver->state, NODEBUS_REFLEX_STATE_PULSE,
				memory_order_release);
			atomic_store_explicit(
				&driver->transition_due_ms,
				reflex_transition_due(
					now_ms, reflex_pulse_duration(configuration)),
				memory_order_release);
			if (!mark_reflex_configuration_applied(
				driver, configuration))
				return;
			(void)queue_reflex_event(sink, driver,
				reflex_pulse_level(configuration), 0);
		} else if (!(configuration & NODEBUS_REFLEX_CONFIG_SOFTWARE_RELEASE)) {
			uint_least32_t previous = atomic_exchange_explicit(
				&driver->state, NODEBUS_REFLEX_STATE_OFF,
				memory_order_acq_rel);
			atomic_store_explicit(
				&driver->transition_due_ms, 0,
				memory_order_release);
			if (previous != NODEBUS_REFLEX_STATE_OFF)
				(void)queue_reflex_event(sink, driver, 0, 0);
			(void)mark_reflex_configuration_applied(
				driver, configuration);
		}
	}
	if ((configuration & NODEBUS_REFLEX_CONFIG_SECONDARY) == 0 ||
	    reflex_secondary(configuration) != bit_index ||
	    !reflex_primary_active(sink, node, configuration))
		return;
	int reached = (closed != 0) == ((configuration &
		NODEBUS_REFLEX_CONFIG_SECONDARY_REACHED_CLOSED) != 0);
	if (reached) {
		uint_least32_t expected = NODEBUS_REFLEX_STATE_PULSE;
		uint_least32_t replacement =
			(configuration & NODEBUS_REFLEX_CONFIG_HELD)
				? NODEBUS_REFLEX_STATE_HOLD : NODEBUS_REFLEX_STATE_OFF;
		if (!atomic_compare_exchange_strong_explicit(
			&driver->state, &expected, replacement,
			memory_order_acq_rel, memory_order_acquire))
			return;
		atomic_store_explicit(
			&driver->transition_due_ms, 0, memory_order_release);
		if (!mark_reflex_configuration_applied(driver, configuration))
			return;
		(void)queue_reflex_event(sink, driver,
			(configuration & NODEBUS_REFLEX_CONFIG_HELD)
				? reflex_hold_level(configuration) : 0, 0);
	} else {
		uint_least32_t previous = atomic_exchange_explicit(
			&driver->state, NODEBUS_REFLEX_STATE_PULSE,
			memory_order_acq_rel);
		if (previous == NODEBUS_REFLEX_STATE_PULSE)
			return;
		atomic_store_explicit(
			&driver->transition_due_ms,
			reflex_transition_due(
				now_ms, reflex_pulse_duration(configuration)),
			memory_order_release);
		if (!mark_reflex_configuration_applied(driver, configuration))
			return;
		(void)queue_reflex_event(sink, driver,
			reflex_pulse_level(configuration), 0);
	}
}

int nodebus_output_admit_switches(nodebus_output_sink_t *sink, uint8_t node,
	uint64_t mask, uint64_t levels, uint64_t now_ms)
{
	if (!sink || !nodebus_pin_output_active(sink, node) || !mask) return 1;
	int frontier = sink->service_scope.native_frames && sink->service_scope.input_at_frontier &&
		sink->service_scope.input_at_frontier(sink->service_scope.user);
	int scoped = sink->service_scope.native_frames && !frontier;
	if (scoped && !nodebus_service_scope_enter(&sink->service_scope, &now_ms, 0)) {
		nodebus_service_scope_leave(&sink->service_scope);
		return 0;
	}
	pin_lamps_lock(sink);
	/* An accepted coalesced UART write retains a single admission time.
	 * A later input must wait until its last command has committed. */
	if (!frontier && ((sink->accept_time_valid && now_ms > sink->accept_time_ms) ||
	    (!sink->service_scope.native_frames && nodebus_pin_output_target(sink, node) > now_ms) ||
	    !nodebus_pin_output_advance(sink, node, now_ms, 4096))) {
		pin_lamps_unlock(sink);
		if (scoped) nodebus_service_scope_leave(&sink->service_scope);
		return 0;
	}
	if (nodebus_pin_output_combined(sink, node)) {
		nodebus_ws_pin_driver_t *driver = &sink->ws_pin_nodes[node].driver;
		uint16_t admitted = (uint16_t)mask;
		uint16_t *physical = &driver->input_words[NODEBUS_WS_PIN_INPUT_PHYSICAL];
		*physical = (uint16_t)((*physical & ~admitted) | (~levels & admitted));
		/* Accepted logical contacts enter after debounce. Preserve registered
		 * controller bits using the original complete-pass transformation. */
		uint16_t scanned = (uint16_t)((1u << sink->ws_pin_nodes[node].lighting.input_count) - 1u);
		uint16_t physical_mask = admitted & scanned & (uint16_t)~driver->input_words[NODEBUS_WS_PIN_INPUT_REGISTERED];
		uint16_t *logical = &driver->input_words[NODEBUS_WS_PIN_INPUT_LOGICAL];
		uint16_t next = (uint16_t)((*logical & ~physical_mask) | (*physical & physical_mask));
		uint16_t changed = *logical ^ next;
		driver->input_words[NODEBUS_WS_PIN_INPUT_CHANGES] |= changed;
		if (changed & driver->input_words[NODEBUS_WS_PIN_INPUT_SIGNAL]) nodebus_ws_pin_driver_request_service(driver);
		*logical = next;
	} else {
		nodebus_pin_driver_t *driver = &sink->pin_nodes[node].node.driver;
		driver->physical_levels = (driver->physical_levels & ~mask) | (~levels & mask);
		/* Normal input service visits configured, unregistered wires only.
		 * This boundary supplies already accepted logical contact edges;
		 * electrical sampling and the original per-pin debounce clock remain open. */
		unsigned count = sink->pin_nodes[node].node.lighting.input_count;
		uint64_t scanned = count >= 64 ? UINT64_MAX : (UINT64_C(1) << count) - 1;
		uint64_t physical_mask = mask & scanned & ~driver->registered;
		uint64_t next = (driver->levels & ~physical_mask) | (~levels & physical_mask);
		driver->pending_changes |= next ^ driver->levels;
		if ((next ^ driver->levels) & driver->signal_mask) nodebus_pin_driver_request_service(driver);
		driver->levels = next;
	}
	for (unsigned bit = 0; bit < 64; ++bit)
		if (mask & (UINT64_C(1) << bit))
			(void)set_reflex_switch_level(sink, node, (uint8_t)bit,
				(levels & (UINT64_C(1) << bit)) != 0);
	pin_lamp_revision_bump(sink);
	pin_lamps_unlock(sink);
	if (scoped) nodebus_service_scope_leave(&sink->service_scope);
	return 1;
}

int nodebus_output_read_pin_inputs(nodebus_output_sink_t *sink, uint8_t node,
	uint8_t command, uint8_t raw[8], int consume, uint64_t *pending, uint16_t *age)
{
	if (!sink || !raw || !nodebus_pin_output_active(sink, node)) return 0;
	pin_lamps_lock(sink);
	if (nodebus_pin_output_combined(sink, node)) {
		nodebus_ws_pin_driver_t *owner = &sink->ws_pin_nodes[node].driver;
		nodebus_ws_pin_driver_t preview = *owner;
		uint16_t previous_age = nodebus_pin_driver_input_age(&owner->state, owner->pending_irq_flags & 1u);
		int handled = nodebus_ws_pin_driver_read_inputs(consume ? owner : &preview, command, raw);
		if (handled && age) *age = previous_age;
		if (pending) *pending = owner->input_words[NODEBUS_WS_PIN_INPUT_CHANGES] & owner->input_words[NODEBUS_WS_PIN_INPUT_SIGNAL];
		pin_lamps_unlock(sink);
		return handled;
	}
	nodebus_pin_driver_t *owner = &sink->pin_nodes[node].node.driver;
	nodebus_pin_driver_t preview;
	nodebus_pin_driver_t *state = owner;
	if (!consume) { preview = *owner; state = &preview; }
	uint16_t previous_age = nodebus_pin_driver_input_age(owner, owner->service_requested);
	int handled = nodebus_pin_driver_read_inputs(state, command, raw);
	if (handled && age) *age = previous_age;
	if (pending) *pending = owner->pending_changes & owner->signal_mask;
	pin_lamps_unlock(sink);
	return handled;
}

int nodebus_output_pin_service_requested(nodebus_output_sink_t *sink, uint8_t node, uint8_t *requested)
{
	if (!sink || !requested || !nodebus_pin_output_owned(sink, node)) return 0;
	pin_lamps_lock(sink);
	*requested = !nodebus_pin_output_active(sink, node) ? 0 : nodebus_pin_output_combined(sink, node)
		? (uint8_t)(sink->ws_pin_nodes[node].driver.pending_irq_flags & 1u)
		: sink->pin_nodes[node].node.driver.service_requested;
	pin_lamps_unlock(sink);
	return 1;
}

void nodebus_output_observe_admitted_switch(nodebus_output_sink_t *sink,
	uint8_t node, uint8_t bit_index, int closed, uint64_t now_ms)
{
	if (!sink || nodebus_pin_output_owned(sink, node)) return;
	(void)nodebus_output_set_switch(sink, node, bit_index, closed, now_ms);
}

int nodebus_output_set_switch(
	nodebus_output_sink_t *sink, uint8_t node, uint8_t bit_index, int closed,
	uint64_t now_ms)
{
	if (!sink || node >= NODEBUS_REFLEX_NODE_CAPACITY || bit_index >= 64)
		return 1;
	if (nodebus_pin_output_owned(sink, node))
		return nodebus_output_admit_switches(sink, node, UINT64_C(1) << bit_index,
			closed ? UINT64_C(1) << bit_index : 0, now_ms);
	if (!set_reflex_switch_level(sink, node, bit_index, closed != 0))
		return 1;
	nodebus_program_observers_t observers = program_observers(sink);
	nodebus_coil_program_switch(&sink->coil_program, node, bit_index, closed,
		now_ms, &observers);
	for (size_t item = 0; item < sink->reflex.driver_count; ++item) {
		nodebus_reflex_driver_t *driver = &sink->reflex.drivers[item];
		if (driver->timed_mode) {
			timed_reflex_lock(driver);
			if (driver->slot == node)
				timed_reflex_switch(sink, driver, bit_index, closed, now_ms);
			timed_reflex_unlock(driver);
			continue;
		}
		/* Software-released drivers serialize every state, deadline and
		 * renewal change with the poll and emit_driver_event. */
		if (driver->software_release || driver->short_clear_supported)
			timed_reflex_lock(driver);
		reflex_switch(sink, driver, node, bit_index, closed, now_ms);
		if (driver->software_release || driver->short_clear_supported)
			timed_reflex_unlock(driver);
	}
	return 1;
}

static void write_reflex_event(
	kiki_coil_event_t *event, uint32_t manual_id, uint32_t value,
	uint32_t duration_ms)
{
	event->struct_size = (uint32_t)sizeof(*event);
	event->manual_id = manual_id;
	event->value = value;
	event->duration_ms = value ? duration_ms : 0;
	event->sequence = 0;
}

/* Software-released kick and hold deadlines; the caller holds timed_lock.
 * The kick ends at its deadline. The hold then ends at that deadline + the
 * rule's hold length unless the game renewed this kick after it ended (the
 * game drive's own duration ends it) or stopped it first (0x4d, rule clear). */
static size_t software_reflex_due(nodebus_reflex_driver_t *driver,
	uint64_t configuration, kiki_coil_event_t *event, uint64_t now_ms)
{
	uint_least32_t state = atomic_load_explicit(
		&driver->state, memory_order_acquire);
	uint64_t due_ms = atomic_load_explicit(
		&driver->transition_due_ms, memory_order_acquire);
	if (state == NODEBUS_REFLEX_STATE_OFF || !due_ms || now_ms < due_ms)
		return 0;
	uint64_t cap_ms = 0;
	if (state == NODEBUS_REFLEX_STATE_PULSE && driver->software_hold_ms &&
	    driver->software_renewed_due_ms != due_ms)
		cap_ms = due_ms + driver->software_hold_ms;
	int hold = state == NODEBUS_REFLEX_STATE_PULSE &&
		(!cap_ms || now_ms < cap_ms);
	atomic_store_explicit(&driver->state,
		hold ? NODEBUS_REFLEX_STATE_HOLD : NODEBUS_REFLEX_STATE_OFF,
		memory_order_release);
	atomic_store_explicit(&driver->transition_due_ms,
		hold ? cap_ms : 0, memory_order_release);
	if (!hold) {
		/* Release even when a rule change is pending: its reconcile sees
		 * OFF and would not emit this zero. */
		driver->software_renewed_due_ms = 0;
		(void)mark_reflex_configuration_applied(driver, configuration);
		write_reflex_event(event, driver->manual_id, 0, 0);
		return 1;
	}
	if (!mark_reflex_configuration_applied(driver, configuration))
		return 0;
	write_reflex_event(
		event, driver->manual_id, reflex_hold_level(configuration), 0);
	return 1;
}

/* One non-timed reflex driver's reconcile or deadline. Callers hold
 * timed_lock for a software-released driver. */
static size_t reflex_poll_driver(nodebus_output_sink_t *sink,
	nodebus_reflex_driver_t *driver, kiki_coil_event_t *event,
	uint64_t now_ms)
{
	uint_least32_t reconcile = atomic_exchange_explicit(
		&driver->reconcile, 0, memory_order_acq_rel);
	if (reconcile != 0) {
		uint64_t configuration = atomic_load_explicit(
			&driver->configuration, memory_order_acquire);
		int retry = (reconcile & NODEBUS_REFLEX_RECONCILE_RETRY) != 0;
		if (atomic_load_explicit(
			&driver->applied_configuration, memory_order_acquire) ==
		    configuration) {
			if (!retry)
				return 0;
			/* Resynchronize a dropped level without reinstalling the rule
			 * or restarting its kick deadline. Older queued events have
			 * drained before this path gets host-buffer capacity. */
			uint_least32_t state = atomic_load_explicit(
				&driver->state, memory_order_acquire);
			uint64_t due_ms = atomic_load_explicit(
				&driver->transition_due_ms, memory_order_acquire);
			if (state == NODEBUS_REFLEX_STATE_PULSE && due_ms && now_ms >= due_ms) {
				state = (configuration & NODEBUS_REFLEX_CONFIG_HELD)
					? NODEBUS_REFLEX_STATE_HOLD : NODEBUS_REFLEX_STATE_OFF;
				atomic_store_explicit(&driver->state, state, memory_order_release);
				atomic_store_explicit(&driver->transition_due_ms, 0, memory_order_release);
			}
			if (!mark_reflex_configuration_applied(driver, configuration)) {
				atomic_fetch_or_explicit(&driver->reconcile,
					NODEBUS_REFLEX_RECONCILE_RETRY, memory_order_release);
				return 0;
			}
			write_reflex_event(event, driver->manual_id,
				state == NODEBUS_REFLEX_STATE_PULSE ? reflex_pulse_level(configuration) :
				state == NODEBUS_REFLEX_STATE_HOLD ? reflex_hold_level(configuration) : 0, 0);
			return 1;
		}
		uint_least32_t previous = atomic_load_explicit(
			&driver->state, memory_order_acquire);
		int primary_active = reflex_primary_active(
			sink, driver->slot, configuration);
		/* A replacement rule may change power while a software-held post
		 * is above an already-open lane switch. A cleared rule never latches. */
		if ((configuration & NODEBUS_REFLEX_CONFIG_SOFTWARE_RELEASE) &&
		    previous != NODEBUS_REFLEX_STATE_OFF)
			primary_active = 1;
		uint32_t value = 0;
		int emit = 0;
		if (!primary_active) {
			atomic_store_explicit(
				&driver->state, NODEBUS_REFLEX_STATE_OFF,
				memory_order_release);
			atomic_store_explicit(
				&driver->transition_due_ms, 0,
				memory_order_release);
			emit = previous != NODEBUS_REFLEX_STATE_OFF || retry;
		} else if (!reflex_is_controlled(configuration)) {
			atomic_store_explicit(
				&driver->state, NODEBUS_REFLEX_STATE_OFF,
				memory_order_release);
			atomic_store_explicit(
				&driver->transition_due_ms, 0,
				memory_order_release);
			value = reflex_pulse_level(configuration);
			emit = 1;
		} else if (reflex_secondary_reached(
			sink, driver->slot, configuration)) {
			uint_least32_t replacement =
				(configuration & NODEBUS_REFLEX_CONFIG_HELD)
					? NODEBUS_REFLEX_STATE_HOLD : NODEBUS_REFLEX_STATE_OFF;
			atomic_store_explicit(
				&driver->state, replacement, memory_order_release);
			atomic_store_explicit(
				&driver->transition_due_ms, 0,
				memory_order_release);
			value = (configuration & NODEBUS_REFLEX_CONFIG_HELD)
				? reflex_hold_level(configuration) : 0;
			emit = value != 0 || previous != NODEBUS_REFLEX_STATE_OFF || retry;
		} else {
			driver->software_renewed_due_ms = 0;
			atomic_store_explicit(
				&driver->state, NODEBUS_REFLEX_STATE_PULSE,
				memory_order_release);
			atomic_store_explicit(
				&driver->transition_due_ms,
				reflex_transition_due(
					now_ms, reflex_pulse_duration(configuration)),
				memory_order_release);
			value = reflex_pulse_level(configuration);
			emit = 1;
		}
		if (!mark_reflex_configuration_applied(driver, configuration)) {
			if (retry)
				atomic_fetch_or_explicit(&driver->reconcile,
					NODEBUS_REFLEX_RECONCILE_RETRY, memory_order_release);
			return 0;
		}
		if (!emit)
			return 0;
		write_reflex_event(
			event, driver->manual_id, value,
			!reflex_is_controlled(configuration)
				? reflex_pulse_duration(configuration) : 0);
		return 1;
	}
	uint64_t configuration = atomic_load_explicit(
		&driver->configuration, memory_order_acquire);
	if (configuration & NODEBUS_REFLEX_CONFIG_SOFTWARE_RELEASE)
		return software_reflex_due(driver, configuration, event, now_ms);
	if (!reflex_is_controlled(configuration) ||
	    atomic_load_explicit(&driver->state, memory_order_acquire) !=
		NODEBUS_REFLEX_STATE_PULSE)
		return 0;
	uint64_t due_ms = atomic_load_explicit(
		&driver->transition_due_ms, memory_order_acquire);
	if (!due_ms || now_ms < due_ms)
		return 0;
	uint_least32_t expected = NODEBUS_REFLEX_STATE_PULSE;
	uint_least32_t replacement =
		(configuration & NODEBUS_REFLEX_CONFIG_HELD)
			? NODEBUS_REFLEX_STATE_HOLD : NODEBUS_REFLEX_STATE_OFF;
	if (!atomic_compare_exchange_strong_explicit(
		&driver->state, &expected, replacement,
		memory_order_acq_rel, memory_order_acquire))
		return 0;
	atomic_store_explicit(
		&driver->transition_due_ms, 0, memory_order_release);
	if (!mark_reflex_configuration_applied(driver, configuration))
		return 0;
	write_reflex_event(
		event, driver->manual_id,
		(configuration & NODEBUS_REFLEX_CONFIG_HELD)
			? reflex_hold_level(configuration) : 0, 0);
	return 1;

}

int nodebus_output_has_pin_notifications(const nodebus_output_sink_t *sink)
{
	return sink && pin_notification_count_load(sink) != 0;
}

void nodebus_output_drain_pin_notifications(nodebus_output_sink_t *sink)
{
	if (!sink || !pin_notification_count_load(sink))
		return;
	/* Pop before releasing the lock: a callback may feed inputs back. */
	for (unsigned i = 0; i < 1024; ++i) {
		if (!pin_notification_count_load(sink)) break;
		pin_lamps_lock(sink);
		uint16_t count = pin_notification_count_load(sink);
		if (!count) { pin_lamps_unlock(sink); break; }
		unsigned at = sink->pin_notification_head;
		uint8_t slot = sink->pin_notifications[at].slot;
		uint8_t bit = sink->pin_notifications[at].bit;
		uint8_t value = sink->pin_notifications[at].value;
		sink->pin_notification_head = (uint16_t)((at + 1) % 1024);
		pin_notification_count_store(sink, (uint16_t)(count - 1u));
		pin_lamps_unlock(sink);
		/* Native notification values use the same active-low raw input image.
		 * The observer contract uses closed contacts like ordinary host input. */
		program_notification(slot, bit, !value, sink);
	}
}

size_t nodebus_output_poll_reflex(
	nodebus_output_sink_t *sink,
	kiki_coil_event_t *events,
	size_t capacity,
	uint64_t now_ms)
{
	if (!sink || !events || capacity == 0)
		return 0;
	int service_ready = nodebus_service_scope_enter(&sink->service_scope, &now_ms, 1);
	size_t pin_count = 0;
	int need_pin_advance = service_ready && !sink->service_scope.native_frames &&
		sink->pin_output_owned_mask != 0;
	if (need_pin_advance || kiki_coil_ring_pending(&sink->pin_events) != 0) {
		pin_lamps_lock(sink);
		pin_count = kiki_coil_ring_poll(&sink->pin_events, events, capacity);
		if (need_pin_advance) {
			uint64_t service_time = sink->accept_time_valid && now_ms > sink->accept_time_ms
				? sink->accept_time_ms : now_ms;
			uint64_t pin_budget = 4096;
			uint32_t mask = sink->pin_output_owned_mask;
			while (mask) {
				unsigned slot = pop_lowest_slot(&mask);
				(void)nodebus_pin_output_advance_budget(sink, slot, service_time, &pin_budget);
			}
			pin_count += kiki_coil_ring_poll(&sink->pin_events,
				events + pin_count, capacity - pin_count);
		}
		pin_lamps_unlock(sink);
	}
	nodebus_output_drain_pin_notifications(sink);
	if (!service_ready) {
		nodebus_service_scope_leave(&sink->service_scope);
		return pin_count;
	}
	events += pin_count;
	capacity -= pin_count;
	nodebus_program_observers_t observers = program_observers(sink);
	size_t program_count = nodebus_coil_program_poll(&sink->coil_program,
		events, capacity, now_ms, &observers);
	events += program_count;
	capacity -= program_count;
	/* A clear and a host batch have a single ordering: no clear can land
	 * between collecting its OFF and a newly re-armed queued event. Host
	 * setters share this simulation thread; UART operations take one driver
	 * lock and never invoke observers while holding it. */
	size_t qualified = 0;
	if (sink->reflex.has_short_clear) {
		for (size_t i = 0; i < sink->reflex.driver_count; ++i)
			if (sink->reflex.drivers[i].short_clear_supported) {
				timed_reflex_lock(&sink->reflex.drivers[i]);
				++qualified;
			}
	}
	if (sink->reflex.has_timed_mode) {
		for (size_t i = 0; i < sink->reflex.driver_count; ++i)
			if (sink->reflex.drivers[i].timed_mode) {
				timed_reflex_lock(&sink->reflex.drivers[i]);
				timed_reflex_service(sink, &sink->reflex.drivers[i], now_ms);
				timed_reflex_unlock(&sink->reflex.drivers[i]);
			}
	}
	/* Deliver the explicit clear before any subsequently re-armed rule.
	 * Keeping this separate from configuration reconciliation also survives
	 * clear -> identical configuration between two host polls. */
	size_t count = 0;
	if (qualified) {
		for (size_t i = 0; i < sink->reflex.driver_count && count < capacity; ++i) {
			nodebus_reflex_driver_t *driver = &sink->reflex.drivers[i];
			if (!driver->short_clear_supported)
				continue;
			if (driver->clear_pending) {
				write_reflex_event(&events[count++], driver->manual_id, 0, 0);
				driver->clear_pending = 0;
			}
		}
	}
	if (!qualified)
		count = kiki_coil_ring_poll(&sink->reflex.events, events, capacity);
	for (size_t read = 0; qualified && read < KIKI_COIL_RING_CAPACITY && count < capacity; ++read) {
		kiki_coil_event_t event;
		if (!kiki_coil_ring_poll(&sink->reflex.events, &event, 1))
			break;
		int stale = 0;
		for (size_t i = 0; i < sink->reflex.driver_count; ++i) {
			nodebus_reflex_driver_t *driver = &sink->reflex.drivers[i];
			if (!driver->short_clear_supported || driver->manual_id != event.manual_id)
				continue;
			stale = event.sequence < driver->local_event_floor;
			break;
		}
		if (!stale)
			events[count++] = event;
	}
	for (size_t item = 0;
	     item < sink->reflex.driver_count && count < capacity;
	     ++item) {
		nodebus_reflex_driver_t *driver = &sink->reflex.drivers[item];
		if (driver->software_release)
			timed_reflex_lock(driver);
		size_t emitted = reflex_poll_driver(sink, driver, &events[count], now_ms);
		if (emitted && events[count].value && driver->short_clear_supported)
			driver->cpu_owned = 0;
		count += emitted;
		if (driver->software_release)
			timed_reflex_unlock(driver);
	}
	if (qualified) {
		for (size_t i = 0; i < sink->reflex.driver_count; ++i)
			if (sink->reflex.drivers[i].short_clear_supported)
				timed_reflex_unlock(&sink->reflex.drivers[i]);
	}
	nodebus_service_scope_leave(&sink->service_scope);
	return count + program_count + pin_count;
}

size_t nodebus_output_pending_reflex(const nodebus_output_sink_t *sink)
{
	if (!sink)
		return 0;
	nodebus_reflex_t *reflex = (nodebus_reflex_t *)&sink->reflex;
	size_t pending = kiki_coil_ring_pending(&((nodebus_output_sink_t *)sink)->pin_events) +
		kiki_coil_ring_pending(&reflex->events) +
		nodebus_coil_program_pending(&((nodebus_output_sink_t *)sink)->coil_program);
	for (size_t item = 0; item < reflex->driver_count; ++item) {
		if (reflex->drivers[item].short_clear_supported) {
			timed_reflex_lock(&reflex->drivers[item]);
			pending += reflex->drivers[item].clear_pending != 0;
			timed_reflex_unlock(&reflex->drivers[item]);
		}
		if (reflex->drivers[item].timed_mode) {
			timed_reflex_lock(&reflex->drivers[item]);
			pending += reflex->drivers[item].timed_phase != 0;
			timed_reflex_unlock(&reflex->drivers[item]);
		}
		pending += atomic_load_explicit(
			&reflex->drivers[item].reconcile, memory_order_acquire) != 0;
		pending += atomic_load_explicit(
			&reflex->drivers[item].transition_due_ms,
			memory_order_acquire) != 0;
	}
	return pending;
}

uint64_t nodebus_output_dropped_reflex(const nodebus_output_sink_t *sink)
{
	if (!sink)
		return 0;
	return kiki_coil_ring_dropped(&((nodebus_output_sink_t *)sink)->pin_events) +
		atomic_load_explicit(&sink->pin_notification_drops, memory_order_relaxed) + kiki_coil_ring_dropped(
		&((nodebus_reflex_t *)&sink->reflex)->events) +
		kiki_coil_ring_dropped(&((nodebus_output_sink_t *)sink)->coil_program.events);
}

/* SetLEDMask (0x72) source literal. Shared so emit_lamp_source can recognise a
 * mask write by pointer identity (the file's per-source convention) and apply
 * the enable-layer gating rather than treating it as a brightness write. */
static const char kNodebusMaskSource[] = "nodebus_72";

void nodebus_output_sink_set_clock(
	nodebus_output_sink_t *sink,
	uint64_t (*clock_fn)(void *),
	void *clock_user)
{
	if (!sink)
		return;
	sink->clock_fn = clock_fn;
	sink->clock_user = clock_user;
	sink->ws_sample_valid = 0;
	sink->pin_sample_valid = 0;
	sink->ws_pin_sample_valid = 0;
	uint64_t now = clock_fn ? clock_fn(clock_user) : 0;
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		sink->pin_lamps[slot].clock_ms = now;
		if (nodebus_pin_output_owned(sink, slot)) (void)nodebus_pin_output_rebase(sink, slot, now);
		sink->ws_lamps[slot].clock_ms = now;
	}
}

static uint64_t sink_now_ms(const nodebus_output_sink_t *sink)
{
	return sink->clock_fn ? sink->clock_fn(sink->clock_user) : 0u;
}

static int ws_projection_newer(const nodebus_ws_lighting_t *next,
	const nodebus_ws_lighting_t *previous)
{
	uint64_t next_time = nodebus_ws_lighting_progress_time(next);
	uint64_t previous_time = nodebus_ws_lighting_progress_time(previous);
	if (next_time != previous_time) return next_time > previous_time;
	/* A completed pass supersedes its partial projection. An earlier read
	 * cannot discard progress within that pass even if clock_ms is later. */
	if (!next->service_cursor) return 1;
	return previous->service_cursor && next->service_cursor >= previous->service_cursor;
}

static void receive_lighting(nodebus_output_sink_t *sink, uint32_t receiving_slots)
{
	if (!sink || sink->lamp_observer_only || !receiving_slots) return;
	uint64_t now = sink->accept_time_valid ? sink->accept_time_ms : sink_now_ms(sink);
	uint32_t reloaded = 0;
	pin_lamps_lock(sink);
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		if (!(receiving_slots & (UINT32_C(1) << slot))) continue;
		machine_nodebus_slot_role_t role = output_slot_role(sink, (uint8_t)slot);
		if (nodebus_pin_output_combined(sink, slot)) {
			if (!nodebus_pin_output_active(sink, slot)) continue;
			(void)nodebus_pin_output_advance(sink, slot, now, UINT64_MAX);
			nodebus_ws_lighting_receive(&sink->ws_pin_nodes[slot].lighting);
		} else if (role == NODEBUS_SLOT_ROLE_WS2812NODE && sink->ws_lamps[slot].qualified) {
			nodebus_ws_lighting_t next = sink->ws_lamps[slot];
			if (sink->ws_sample_revision[slot] == sink->ws_revision[slot] &&
			    (sink->ws_sample_valid & (UINT32_C(1) << slot)) &&
			    nodebus_ws_lighting_progress_time(&sink->ws_sample_cache[slot]) <= now &&
			    ws_projection_newer(&sink->ws_sample_cache[slot], &next))
				next = sink->ws_sample_cache[slot];
			if (next.clock_ms == now && next.receive_ticks == 300) continue;
			nodebus_ws_lighting_advance(&next, now);
			nodebus_ws_lighting_receive(&next);
			sink->ws_lamps[slot] = next;
			++sink->ws_revision[slot];
			sink->ws_sample_valid &= ~(UINT32_C(1) << slot);
		} else {
			if (role != NODEBUS_SLOT_ROLE_PINNODE) continue;
			nodebus_pin_lamp_clock_t *bank = &sink->pin_lamps[slot];
			if (!bank->lighting.capacity) continue;
			if (bank->clock_ms == now && bank->lighting.receive_ticks == NODEBUS_PIN_LIGHTING_RECEIVE_TICKS)
				continue;
			if (nodebus_pin_output_owned(sink, slot)) {
				(void)nodebus_pin_output_advance(sink, slot, now, UINT64_MAX);
				nodebus_pin_lighting_receive(&sink->pin_nodes[slot].node.lighting);
				nodebus_pin_output_sync(sink, slot);
			} else {
				nodebus_pin_lamp_clock_advance(bank, now);
				nodebus_pin_lighting_receive(&bank->lighting);
			}
		}
		reloaded |= UINT32_C(1) << slot;
		pin_lamp_revision_bump(sink);
	}
	pin_lamps_unlock(sink);
	if (reloaded && !sink->offline_replay && sink_log_nodebus_enabled(sink) && sink->profile) {
		uint8_t mask[] = {(uint8_t)reloaded, (uint8_t)(reloaded >> 8),
			(uint8_t)(reloaded >> 16), (uint8_t)(reloaded >> 24)};
		kiki_nodebus_record_always(sink->profile->platform, sink->profile->profile_id,
			"node", "receive", -1, -1, mask, sizeof(mask));
	}
}

int nodebus_output_receive_lighting(nodebus_output_sink_t *sink, uint32_t receiving_slots)
{
	if (!sink || sink->lamp_observer_only || !receiving_slots) return 1;
	int scoped = !sink->accept_time_valid;
	if (scoped && !nodebus_output_begin_write(sink)) return 0;
	receive_lighting(sink, receiving_slots);
	if (scoped) nodebus_output_end_write(sink);
	return 1;
}

static int accept_lighting(nodebus_output_sink_t *sink, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length, nodebus_pin_driver_event_t *result)
{
	if (!sink || sink->lamp_observer_only || slot >= NODEBUS_LED_SHADOW_SLOTS ||
	    (length && !payload) || (command != 0x14 && command != 0x72 &&
	    !(nodebus_pin_output_owned(sink, slot) && nodebus_pin_output_command(command)) &&
	    !(command >= 0x80 && command <= 0xcf))) return 1;
	const nodebus_lighting_application_t *app = nodebus_lighting_application_for_slot(sink->boards, 
		sink->profile ? sink->profile->nodebus : NULL, slot);
	if (!app) app = nodebus_ws_pin_application_for_slot(sink->boards, sink->profile ? sink->profile->nodebus : NULL, slot);
	int ws = nodebus_ws_lighting_for_slot(sink->boards, sink->profile ? sink->profile->nodebus : NULL, slot);
	if (!app && !ws) return 1;
	int disabled = sink->offline_replay ? sink->replay_processing_disabled : lamp_processing_disabled();
	/* Record authoritative ingress before deferred presentation can discard or
	 * retime it. This recorder does not touch the worker's scoped observer. */
	if (!sink->offline_replay && sink_log_nodebus_enabled(sink))
		kiki_nodebus_input_record_always(sink->profile->platform, sink->profile->profile_id,
			slot, command, payload, length, sink->optional_feature_mask_valid,
			sink->optional_feature_mask, disabled);
	size_t capacity = app ? app->receive_payload_capacity : ws
		? nodebus_ws_receive_payload_capacity_for_slot(sink->boards,
			sink->profile ? sink->profile->nodebus : NULL, slot)
		: NODEBUS_LAMP_COMMAND_MAX_EVENTS;
	if ((disabled && command != 0x14 && !nodebus_pin_output_command(command)) || length > capacity) return 1;
	const machine_nodebus_optional_slot_t *optional = find_optional_slot(sink->profile, slot);
	if (optional && !output_optional_slot_enabled(sink, optional)) return 1;
	uint64_t now = sink->accept_time_valid ? sink->accept_time_ms : sink_now_ms(sink);
	int motor_command = 0;
	pin_lamps_lock(sink);
	if (nodebus_pin_output_owned(sink, slot)) {
		if (!nodebus_pin_output_advance(sink, slot, now, 4096) ||
		    pin_notification_count_load(sink) == 1024) {
			pin_lamps_unlock(sink);
			return 0;
		}
		if (nodebus_pin_output_combined(sink, slot)) {
			nodebus_ws_pin_clock_t *node = &sink->ws_pin_nodes[slot];
			if (nodebus_pin_output_command(command)) {
				nodebus_pin_driver_event_t event;
				if (nodebus_ws_pin_driver_command(&node->driver, command, payload, length, &event) > 0) {
					if (result) *result = event;
					pin_lamp_revision_bump(sink);
				}
			} else if (nodebus_ws_lighting_command(&node->lighting, command, payload, length) == NODEBUS_LAMP_PARSE_OK)
				pin_lamp_revision_bump(sink);
		} else if (nodebus_pin_output_command(command)) {
			nodebus_pin_driver_event_t event;
			if (nodebus_pin_driver_command(&sink->pin_nodes[slot].node.driver, command, payload, length, &event) > 0) {
				if (result) *result = event;
				motor_command = 1;
				nodebus_pin_output_notify(sink, slot, &event);
				pin_lamp_revision_bump(sink);
			}
		} else if (nodebus_pin_lighting_command(&sink->pin_nodes[slot].node.lighting, command, payload, length) == NODEBUS_LAMP_PARSE_OK)
			pin_lamp_revision_bump(sink);
		nodebus_pin_output_sync(sink, slot);
	} else if (ws) {
		nodebus_ws_lighting_t next = sink->ws_lamps[slot];
		if (sink->ws_sample_revision[slot] == sink->ws_revision[slot] &&
		    (sink->ws_sample_valid & (UINT32_C(1) << slot)) &&
		    nodebus_ws_lighting_progress_time(&sink->ws_sample_cache[slot]) <= now &&
		    ws_projection_newer(&sink->ws_sample_cache[slot], &next))
			next = sink->ws_sample_cache[slot];
		nodebus_ws_lighting_advance(&next, now);
		if (nodebus_ws_lighting_command(&next, command, payload, length) == NODEBUS_LAMP_PARSE_OK) {
			sink->ws_lamps[slot] = next;
			pin_lamp_revision_bump(sink);
			++sink->ws_revision[slot];
			sink->ws_sample_valid &= ~(UINT32_C(1) << slot);
		}
	} else {
		nodebus_pin_lamp_clock_t next = sink->pin_lamps[slot];
		nodebus_pin_lamp_clock_advance(&next, now);
		if (nodebus_pin_lighting_command(&next.lighting, command, payload, length) == NODEBUS_LAMP_PARSE_OK) {
			sink->pin_lamps[slot] = next;
			pin_lamp_revision_bump(sink);
		}
	}
	pin_lamps_unlock(sink);
	if (motor_command && sink->motor_command_observer && !sink->service_scope.native_frames)
		sink->motor_command_observer(slot, command, payload, length, sink->motor_command_user);
	return 1;
}

int nodebus_output_accept_lighting(nodebus_output_sink_t *sink, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length)
{
	return nodebus_output_accept_command_result(sink, slot, command, payload, length, NULL);
}

int nodebus_output_accept_command_result(nodebus_output_sink_t *sink, uint8_t slot,
	uint8_t command, const uint8_t *payload, size_t length, nodebus_pin_driver_event_t *event)
{
	if (event) *event = (nodebus_pin_driver_event_t){0};
	if (!sink || sink->lamp_observer_only) return 1;
	int scoped = !sink->accept_time_valid;
	if (scoped && !nodebus_output_begin_write(sink)) return 0;
	int result = accept_lighting(sink, slot, command, payload, length, event);
	if (scoped) nodebus_output_end_write(sink);
	return result;
}

static int ws_project_until(nodebus_ws_lighting_t *state, uint64_t now_ms,
	uint64_t *budget, uint64_t started_ns)
{
	if (!state->qualified || (!state->service_cursor && state->clock_ms == now_ms)) return 1;
	/* A slice may expand a densely spaced pattern into hundreds of RGB
	 * writes. Bound both total slices and host occupancy, checking between
	 * small batches without making host time part of the emulated state. */
	while (*budget && host_now_ns() - started_ns < UINT64_C(5000000)) {
		uint64_t batch = *budget < 256 ? *budget : 256;
		uint64_t remaining = batch;
		int ready = nodebus_ws_lighting_service(state, now_ms, &remaining);
		*budget -= batch - remaining;
		if (ready) return 1;
		if (remaining == batch) return 0;
	}
	return 0;
}

static int combined_projection_newer(const nodebus_ws_pin_clock_t *next,
	const nodebus_ws_pin_clock_t *previous)
{
	if (next->target_ms != previous->target_ms) return next->target_ms > previous->target_ms;
	if (next->pending_frames != previous->pending_frames) return next->pending_frames < previous->pending_frames;
	return next->scan_cursor >= previous->scan_cursor;
}

static int combined_project_until(nodebus_ws_pin_clock_t *state, uint64_t now_ms,
	uint64_t *budget, uint64_t started_ns)
{
	if (!state->driver.state.layout) return 1;
	if (state->target_ms == now_ms && !state->pending_frames && !state->scan_cursor) return 1;
	while (*budget && host_now_ns() - started_ns < UINT64_C(5000000)) {
		uint64_t batch = *budget < 256 ? *budget : 256;
		uint64_t remaining = batch;
		int ready = nodebus_pin_output_project_combined(state, now_ms, &remaining);
		*budget -= batch - remaining;
		if (ready) return 1;
		if (remaining == batch) return 0;
	}
	return 0;
}

static uint32_t active_ws_owners(const nodebus_output_sink_t *sink)
{
	uint32_t active = 0;
	for (uint8_t slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		if (!sink->ws_lamps[slot].qualified) continue;
		const machine_nodebus_optional_slot_t *optional = find_optional_slot(sink->profile, slot);
		if (!optional || output_optional_slot_enabled(sink, optional))
			active |= UINT32_C(1) << slot;
	}
	return active;
}

static uint32_t active_combined_owners(const nodebus_output_sink_t *sink)
{
	uint32_t active = 0;
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		if (nodebus_pin_output_combined(sink, slot) && nodebus_pin_output_active(sink, slot))
			active |= UINT32_C(1) << slot;
	}
	return active;
}

typedef struct {
	uint8_t lamp_values[KIKI_OUTPUT_LEVEL_LAMPS];
	uint8_t gi_values[KIKI_OUTPUT_LEVEL_GI];
	uint32_t lamp_order[KIKI_OUTPUT_LEVEL_LAMPS];
	uint32_t gi_order[KIKI_OUTPUT_LEVEL_GI];
} nodebus_overflow_stage_t;

static void eval_slot_ws_lamps(
	const nodebus_output_sink_t *sink, unsigned slot,
	const nodebus_ws_lighting_t *ws, int present, int want_values,
	uint8_t *proj_values, uint64_t *proj_valid,
	nodebus_overflow_stage_t *overflow, uint32_t *fading)
{
	for (uint16_t idx = sink->slot_lamp_head[slot]; idx != UINT16_MAX;
	     idx = sink->resolved_lamps[idx].next_in_slot) {
		const nodebus_resolved_lamp_t *lamp = &sink->resolved_lamps[idx];
		if (lamp->lp_idx >= NODEBUS_LAMP_WS_MAX_EVENTS) continue;
		if (want_values) {
			proj_values[idx] = present ? ws->serialized[lamp->lp_idx] : 0;
			proj_valid[idx >> 6] |= UINT64_C(1) << (idx & 63u);
		}
		if (present && nodebus_ws_lighting_pending(ws, lamp->lp_idx))
			++(*fading);
	}
	if (!sink->resolved_lamp_overflow || !sink->profile || !sink->profile->lamps)
		return;
	for (size_t i = sink->resolved_overflow_start; i < sink->profile->lamp_count; ++i) {
		const machine_lamp_t *lamp = &sink->profile->lamps[i];
		if (lamp->kind == MACHINE_LAMP_MOTOR || lamp->slot != slot ||
		    lamp->lp_idx >= NODEBUS_LAMP_WS_MAX_EVENTS) continue;
		uint32_t id = 0;
		if (parse_manual_id(lamp->manual_id, &id)) continue;
		int is_gi = lamp->kind == MACHINE_LAMP_GI;
		if (id >= (is_gi ? KIKI_OUTPUT_LEVEL_GI : KIKI_OUTPUT_LEVEL_LAMPS)) continue;
		if (want_values && overflow) {
			uint32_t order = (uint32_t)(i + 1u);
			uint8_t val = present ? ws->serialized[lamp->lp_idx] : 0;
			if (is_gi) {
				if (order > overflow->gi_order[id]) {
					overflow->gi_order[id] = order;
					overflow->gi_values[id] = val;
				}
			} else if (order > overflow->lamp_order[id]) {
				overflow->lamp_order[id] = order;
				overflow->lamp_values[id] = val;
			}
		}
		if (present && nodebus_ws_lighting_pending(ws, lamp->lp_idx))
			++(*fading);
	}
}

static void eval_slot_pin_lamps(
	const nodebus_output_sink_t *sink, unsigned slot,
	const nodebus_pin_lamp_clock_t *bank, int want_values,
	uint8_t *proj_values, uint64_t *proj_valid,
	nodebus_overflow_stage_t *overflow, uint32_t *fading)
{
	for (uint16_t idx = sink->slot_lamp_head[slot]; idx != UINT16_MAX;
	     idx = sink->resolved_lamps[idx].next_in_slot) {
		const nodebus_resolved_lamp_t *lamp = &sink->resolved_lamps[idx];
		if (lamp->lp_idx >= bank->lighting.capacity) continue;
		if (want_values) {
			proj_values[idx] = nodebus_pin_lamp_clock_level(bank, lamp->lp_idx);
			proj_valid[idx >> 6] |= UINT64_C(1) << (idx & 63u);
		}
		if (lamp->lp_idx < bank->lighting.led_count && bank->lighting.lamps[lamp->lp_idx].step)
			++(*fading);
		if (bank->lighting.receive_ticks || bank->expiry_pending)
			++(*fading);
	}
	if (!sink->resolved_lamp_overflow || !sink->profile || !sink->profile->lamps)
		return;
	for (size_t i = sink->resolved_overflow_start; i < sink->profile->lamp_count; ++i) {
		const machine_lamp_t *lamp = &sink->profile->lamps[i];
		if (lamp->kind == MACHINE_LAMP_MOTOR || lamp->slot != slot ||
		    lamp->lp_idx >= bank->lighting.capacity) continue;
		uint32_t id = 0;
		if (parse_manual_id(lamp->manual_id, &id)) continue;
		int is_gi = lamp->kind == MACHINE_LAMP_GI;
		if (id >= (is_gi ? KIKI_OUTPUT_LEVEL_GI : KIKI_OUTPUT_LEVEL_LAMPS)) continue;
		if (want_values && overflow) {
			uint32_t order = (uint32_t)(i + 1u);
			uint8_t val = nodebus_pin_lamp_clock_level(bank, lamp->lp_idx);
			if (is_gi) {
				if (order > overflow->gi_order[id]) {
					overflow->gi_order[id] = order;
					overflow->gi_values[id] = val;
				}
			} else if (order > overflow->lamp_order[id]) {
				overflow->lamp_order[id] = order;
				overflow->lamp_values[id] = val;
			}
		}
		if (lamp->lp_idx < bank->lighting.led_count && bank->lighting.lamps[lamp->lp_idx].step)
			++(*fading);
		if (bank->lighting.receive_ticks || bank->expiry_pending)
			++(*fading);
	}
}

static const nodebus_ws_lighting_t *select_ws_source(
	const nodebus_output_sink_t *sink, unsigned slot, uint64_t now_ms)
{
	const nodebus_ws_lighting_t *src = &sink->ws_lamps[slot];
	if (sink->ws_sample_revision[slot] == sink->ws_revision[slot] &&
	    (sink->ws_sample_valid & (UINT32_C(1) << slot)) &&
	    nodebus_ws_lighting_progress_time(&sink->ws_sample_cache[slot]) <= now_ms &&
	    ws_projection_newer(&sink->ws_sample_cache[slot], src))
		src = &sink->ws_sample_cache[slot];
	return src;
}

static const nodebus_ws_pin_clock_t *select_combined_source(
	const nodebus_output_sink_t *sink, unsigned slot, uint64_t revision, uint64_t now_ms)
{
	const nodebus_ws_pin_clock_t *src = &sink->ws_pin_nodes[slot];
	if (sink->ws_pin_sample_revision == revision &&
	    (sink->ws_pin_sample_valid & (UINT32_C(1) << slot)) &&
	    sink->ws_pin_sample_cache[slot].target_ms <= now_ms &&
	    combined_projection_newer(&sink->ws_pin_sample_cache[slot], src))
		src = &sink->ws_pin_sample_cache[slot];
	return src;
}

static void select_pin_node_source(
	const nodebus_output_sink_t *sink, unsigned slot, uint64_t revision, uint64_t now_ms,
	const nodebus_pin_clock_t **pin_out, const nodebus_pin_lamp_clock_t **bank_out)
{
	if (sink->pin_sample_revision == revision &&
	    (sink->pin_sample_valid & (UINT32_C(1) << slot)) &&
	    sink->pin_sample_cache[slot].target_ms <= now_ms) {
		*pin_out = &sink->pin_sample_cache[slot];
		*bank_out = &sink->pin_projection_cache[slot];
	} else {
		*pin_out = &sink->pin_nodes[slot];
		*bank_out = &sink->pin_lamps[slot];
	}
}

static const nodebus_pin_lamp_clock_t *select_plain_pin_source(
	const nodebus_output_sink_t *sink, unsigned slot, uint64_t revision, uint64_t now_ms)
{
	if (sink->pin_sample_revision == revision &&
	    (sink->pin_sample_valid & (UINT32_C(1) << slot)) &&
	    sink->pin_projection_cache[slot].clock_ms <= now_ms)
		return &sink->pin_projection_cache[slot];
	return &sink->pin_lamps[slot];
}

static int read_levels_impl(nodebus_output_sink_t *sink, uint64_t now_ms,
	uint8_t *lamps, size_t lamp_capacity, uint8_t *gi, size_t gi_capacity,
	uint64_t *sequence, uint32_t *active_fades, nodebus_overflow_stage_t *overflow)
{
	int want_values = (lamps && lamp_capacity) || (gi && gi_capacity);
	union {
		nodebus_ws_pin_clock_t combined;
		nodebus_ws_lighting_t ws;
		struct {
			nodebus_pin_clock_t pin;
			nodebus_pin_lamp_clock_t bank;
		} pin_node;
		nodebus_pin_lamp_clock_t plain;
	} work;
	uint8_t proj_values[NODEBUS_RESOLVED_LAMP_CAPACITY];
	uint64_t proj_valid[(NODEBUS_RESOLVED_LAMP_CAPACITY + 63u) / 64u];

	uint64_t revision = 0;
	uint32_t fading = 0;
	int ready = 1;
	int raced = 0;

	for (unsigned attempt = 0; attempt < 8; ++attempt) {
		fading = 0;
		ready = 1;
		raced = 0;
		if (want_values) {
			memset(proj_valid, 0, sizeof(proj_valid));
			if (overflow) {
				memset(overflow->lamp_order, 0, sizeof(overflow->lamp_order));
				memset(overflow->gi_order, 0, sizeof(overflow->gi_order));
			}
		}

		uint32_t pin_lamp_mask = 0;
		uint32_t pin_node_mask = 0;
		uint32_t ws_lamp_mask = 0;
		uint32_t combined_node_mask = 0;
		uint32_t ws_pending = 0;
		uint32_t combined_pending = 0;
		uint32_t pin_node_pending = 0;
		uint32_t plain_pin_pending = 0;
		uint32_t ws_active = 0;
		uint32_t combined_active = 0;
		uint32_t lamp_done_mask = 0;

		/* Fast path under a single lock: scan live bank ownership and evaluate
		 * every active slot already projected at now_ms without bulk copies. */
		pin_lamps_lock(sink);
		revision = pin_lamp_revision_load(sink);
		for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
			uint32_t bit = UINT32_C(1) << slot;
			if (sink->pin_lamps[slot].lighting.capacity) pin_lamp_mask |= bit;
			if (sink->pin_nodes[slot].node.driver.layout) pin_node_mask |= bit;
			if (sink->ws_lamps[slot].qualified) ws_lamp_mask |= bit;
			if (sink->ws_pin_nodes[slot].driver.state.layout) combined_node_mask |= bit;
		}
		if (!(pin_lamp_mask | pin_node_mask | ws_lamp_mask | combined_node_mask)) {
			pin_lamps_unlock(sink);
			uint64_t ring_sequence = 0;
			uint32_t ring_fading = 0;
			kiki_output_ring_read_levels(sink->output_ring, now_ms, lamps, lamp_capacity,
				gi, gi_capacity, &ring_sequence, &ring_fading);
			if (sequence) *sequence = ring_sequence + revision;
			if (active_fades) *active_fades = ring_fading;
			return 1;
		}
		if (ws_lamp_mask) ws_active = active_ws_owners(sink);
		if (combined_node_mask) combined_active = active_combined_owners(sink);

		uint32_t mask = combined_node_mask;
		while (mask) {
			unsigned slot = pop_lowest_slot(&mask);
			uint32_t bit = UINT32_C(1) << slot;
			if (!(combined_active & bit)) {
				const nodebus_ws_pin_clock_t *src = select_combined_source(sink, slot, revision, now_ms);
				if (src->lighting.qualified) {
					eval_slot_ws_lamps(sink, slot, &src->lighting, 0,
						want_values, proj_values, proj_valid, overflow, &fading);
					lamp_done_mask |= bit;
				}
				continue;
			}
			const nodebus_ws_pin_clock_t *src = select_combined_source(sink, slot, revision, now_ms);
			if (src->target_ms == now_ms && !src->pending_frames && !src->scan_cursor) {
				if (src->lighting.receive_ticks || nodebus_ws_lighting_patterns_active(&src->lighting))
					++fading;
				if (src->lighting.qualified) {
					eval_slot_ws_lamps(sink, slot, &src->lighting, 1,
						want_values, proj_values, proj_valid, overflow, &fading);
					lamp_done_mask |= bit;
				}
			} else {
				combined_pending |= bit;
			}
		}

		mask = ws_lamp_mask;
		while (mask) {
			unsigned slot = pop_lowest_slot(&mask);
			uint32_t bit = UINT32_C(1) << slot;
			int owns_lamps = !(combined_node_mask & bit);
			if (!(ws_active & bit)) {
				if (owns_lamps && sink->ws_lamps[slot].qualified) {
					eval_slot_ws_lamps(sink, slot, &sink->ws_lamps[slot], 0,
						want_values, proj_values, proj_valid, overflow, &fading);
					lamp_done_mask |= bit;
				}
				continue;
			}
			const nodebus_ws_lighting_t *src = select_ws_source(sink, slot, now_ms);
			if (!src->service_cursor && src->clock_ms == now_ms) {
				if (src->receive_ticks || nodebus_ws_lighting_patterns_active(src))
					++fading;
				if (owns_lamps && src->qualified) {
					eval_slot_ws_lamps(sink, slot, src, 1,
						want_values, proj_values, proj_valid, overflow, &fading);
					lamp_done_mask |= bit;
				}
			} else {
				ws_pending |= bit;
			}
		}

		mask = pin_node_mask;
		while (mask) {
			unsigned slot = pop_lowest_slot(&mask);
			uint32_t bit = UINT32_C(1) << slot;
			const nodebus_pin_clock_t *src_pin = NULL;
			const nodebus_pin_lamp_clock_t *src_bank = NULL;
			select_pin_node_source(sink, slot, revision, now_ms, &src_pin, &src_bank);
			if (!src_pin->pending_frames && now_ms <= src_pin->target_ms) {
				int owns_lamps = !(lamp_done_mask & bit) &&
					!(combined_pending & bit) && !(ws_pending & bit);
				if (owns_lamps) {
					eval_slot_pin_lamps(sink, slot, src_bank,
						want_values, proj_values, proj_valid, overflow, &fading);
					lamp_done_mask |= bit;
				}
			} else {
				pin_node_pending |= bit;
			}
		}

		mask = pin_lamp_mask & ~pin_node_mask & ~lamp_done_mask &
			~combined_pending & ~ws_pending;
		while (mask) {
			unsigned slot = pop_lowest_slot(&mask);
			uint32_t bit = UINT32_C(1) << slot;
			const nodebus_pin_lamp_clock_t *src_bank =
				select_plain_pin_source(sink, slot, revision, now_ms);
			if (now_ms <= src_bank->clock_ms) {
				eval_slot_pin_lamps(sink, slot, src_bank,
					want_values, proj_values, proj_valid, overflow, &fading);
				lamp_done_mask |= bit;
			} else {
				plain_pin_pending |= bit;
			}
		}
		pin_lamps_unlock(sink);

		if (!combined_pending && !ws_pending && !pin_node_pending && !plain_pin_pending)
			break;

		/* Slow path: project only the slots that need time advancement, one slot
		 * at a time in the stack union so lock hold time stays sub-microsecond. */
		uint64_t ws_budget = 65536;
		uint64_t started_ns = (ws_pending || combined_pending) ? host_now_ns() : 0;

		uint32_t ws_or_combined = ws_pending | combined_pending;
		while (ws_or_combined && !raced) {
			unsigned slot = pop_lowest_slot(&ws_or_combined);
			uint32_t bit = UINT32_C(1) << slot;
			if (ws_pending & bit) {
				uint64_t slot_ws_rev = 0;
				pin_lamps_lock(sink);
				if (pin_lamp_revision_load(sink) != revision) {
					pin_lamps_unlock(sink);
					raced = 1;
					break;
				}
				slot_ws_rev = sink->ws_revision[slot];
				work.ws = *select_ws_source(sink, slot, now_ms);
				pin_lamps_unlock(sink);

				if (!ws_project_until(&work.ws, now_ms, &ws_budget, started_ns))
					ready = 0;
				if (work.ws.receive_ticks || nodebus_ws_lighting_patterns_active(&work.ws))
					++fading;

				pin_lamps_lock(sink);
				if (sink->ws_revision[slot] == slot_ws_rev &&
				    (!(sink->ws_sample_valid & bit) ||
				     ws_projection_newer(&work.ws, &sink->ws_sample_cache[slot]))) {
					sink->ws_sample_cache[slot] = work.ws;
					sink->ws_sample_revision[slot] = slot_ws_rev;
					sink->ws_sample_valid |= bit;
				}
				if (pin_lamp_revision_load(sink) != revision)
					raced = 1;
				pin_lamps_unlock(sink);

				if (!raced && ready && !(combined_node_mask & bit) && work.ws.qualified) {
					eval_slot_ws_lamps(sink, slot, &work.ws, 1,
						want_values, proj_values, proj_valid, overflow, &fading);
					lamp_done_mask |= bit;
				}
			}
			if (!raced && (combined_pending & bit)) {
				pin_lamps_lock(sink);
				if (pin_lamp_revision_load(sink) != revision) {
					pin_lamps_unlock(sink);
					raced = 1;
					break;
				}
				work.combined = *select_combined_source(sink, slot, revision, now_ms);
				pin_lamps_unlock(sink);

				if (!combined_project_until(&work.combined, now_ms, &ws_budget, started_ns))
					ready = 0;
				if (work.combined.lighting.receive_ticks ||
				    nodebus_ws_lighting_patterns_active(&work.combined.lighting))
					++fading;

				pin_lamps_lock(sink);
				if (pin_lamp_revision_load(sink) == revision) {
					if (sink->ws_pin_sample_revision != revision)
						sink->ws_pin_sample_valid = 0;
					sink->ws_pin_sample_revision = revision;
					if (!(sink->ws_pin_sample_valid & bit) ||
					    combined_projection_newer(&work.combined, &sink->ws_pin_sample_cache[slot])) {
						sink->ws_pin_sample_cache[slot] = work.combined;
						sink->ws_pin_sample_valid |= bit;
					}
				} else {
					raced = 1;
				}
				pin_lamps_unlock(sink);

				if (!raced && ready && work.combined.lighting.qualified) {
					eval_slot_ws_lamps(sink, slot, &work.combined.lighting, 1,
						want_values, proj_values, proj_valid, overflow, &fading);
					lamp_done_mask |= bit;
				}
			}
		}

		uint64_t pin_budget = 4096;
		while (pin_node_pending && !raced) {
			unsigned slot = pop_lowest_slot(&pin_node_pending);
			uint32_t bit = UINT32_C(1) << slot;
			pin_lamps_lock(sink);
			if (pin_lamp_revision_load(sink) != revision) {
				pin_lamps_unlock(sink);
				raced = 1;
				break;
			}
			const nodebus_pin_clock_t *src_pin = NULL;
			const nodebus_pin_lamp_clock_t *src_bank = NULL;
			select_pin_node_source(sink, slot, revision, now_ms, &src_pin, &src_bank);
			work.pin_node.pin = *src_pin;
			work.pin_node.bank = *src_bank;
			pin_lamps_unlock(sink);

			if (!nodebus_pin_output_project(&work.pin_node.pin, &work.pin_node.bank, now_ms, &pin_budget))
				ready = 0;

			pin_lamps_lock(sink);
			if (pin_lamp_revision_load(sink) == revision) {
				if (sink->pin_sample_revision != revision)
					sink->pin_sample_valid = 0;
				sink->pin_sample_revision = revision;
				if (work.pin_node.pin.node.driver.layout &&
				    (!(sink->pin_sample_valid & bit) ||
				     work.pin_node.pin.target_ms > sink->pin_sample_cache[slot].target_ms ||
				     (work.pin_node.pin.target_ms == sink->pin_sample_cache[slot].target_ms &&
				      work.pin_node.pin.pending_frames <= sink->pin_sample_cache[slot].pending_frames))) {
					sink->pin_sample_cache[slot] = work.pin_node.pin;
					sink->pin_projection_cache[slot] = work.pin_node.bank;
					sink->pin_sample_valid |= bit;
				}
			} else {
				raced = 1;
			}
			pin_lamps_unlock(sink);

			if (!raced && ready && !(lamp_done_mask & bit)) {
				eval_slot_pin_lamps(sink, slot, &work.pin_node.bank,
					want_values, proj_values, proj_valid, overflow, &fading);
				lamp_done_mask |= bit;
			}
		}

		while (plain_pin_pending && !raced && ready) {
			unsigned slot = pop_lowest_slot(&plain_pin_pending);
			uint32_t bit = UINT32_C(1) << slot;
			pin_lamps_lock(sink);
			if (pin_lamp_revision_load(sink) != revision) {
				pin_lamps_unlock(sink);
				raced = 1;
				break;
			}
			work.plain = *select_plain_pin_source(sink, slot, revision, now_ms);
			pin_lamps_unlock(sink);

			nodebus_pin_lamp_clock_advance(&work.plain, now_ms);

			pin_lamps_lock(sink);
			if (pin_lamp_revision_load(sink) == revision) {
				if (sink->pin_sample_revision != revision)
					sink->pin_sample_valid = 0;
				sink->pin_sample_revision = revision;
				if (!(sink->pin_sample_valid & bit) ||
				    work.plain.clock_ms >= sink->pin_projection_cache[slot].clock_ms) {
					sink->pin_projection_cache[slot] = work.plain;
					sink->pin_sample_valid |= bit;
				}
			} else {
				raced = 1;
			}
			pin_lamps_unlock(sink);

			if (!raced && !(lamp_done_mask & bit)) {
				eval_slot_pin_lamps(sink, slot, &work.plain,
					want_values, proj_values, proj_valid, overflow, &fading);
				lamp_done_mask |= bit;
			}
		}

		if (!raced)
			break;
	}

	if (!ready || raced)
		return 0;

	uint64_t ring_sequence = 0;
	uint32_t ring_fading = 0;
	kiki_output_ring_read_levels(sink->output_ring, now_ms, lamps, lamp_capacity,
		gi, gi_capacity, &ring_sequence, &ring_fading);
	fading += ring_fading;

	if (want_values) {
		size_t words = (sink->resolved_lamp_count + 63u) / 64u;
		for (size_t w = 0; w < words; ++w) {
			uint64_t bits = proj_valid[w];
			while (bits) {
				uint64_t lsb = bits & (0ULL - bits);
				bits ^= lsb;
				unsigned bit_idx = 0;
				if (lsb & UINT64_C(0xffffffff00000000)) { bit_idx += 32; lsb >>= 32; }
				if (lsb & UINT64_C(0x00000000ffff0000)) { bit_idx += 16; lsb >>= 16; }
				if (lsb & UINT64_C(0x000000000000ff00)) { bit_idx += 8; lsb >>= 8; }
				if (lsb & UINT64_C(0x00000000000000f0)) { bit_idx += 4; lsb >>= 4; }
				if (lsb & UINT64_C(0x000000000000000c)) { bit_idx += 2; lsb >>= 2; }
				if (lsb & UINT64_C(0x0000000000000002)) { bit_idx += 1; }
				size_t idx = (w << 6) + bit_idx;
				const nodebus_resolved_lamp_t *lamp = &sink->resolved_lamps[idx];
				if (lamp->is_gi) {
					if (gi && lamp->manual_id < gi_capacity)
						gi[lamp->manual_id] = proj_values[idx];
				} else {
					if (lamps && lamp->manual_id < lamp_capacity)
						lamps[lamp->manual_id] = proj_values[idx];
				}
			}
		}
		if (overflow && sink->profile && sink->profile->lamps) {
			for (size_t i = sink->resolved_overflow_start; i < sink->profile->lamp_count; ++i) {
				const machine_lamp_t *lamp = &sink->profile->lamps[i];
				if (lamp->kind == MACHINE_LAMP_MOTOR) continue;
				uint32_t id = 0;
				if (parse_manual_id(lamp->manual_id, &id)) continue;
				uint32_t order = (uint32_t)(i + 1u);
				if (lamp->kind == MACHINE_LAMP_GI) {
					if (gi && id < gi_capacity && id < KIKI_OUTPUT_LEVEL_GI &&
					    overflow->gi_order[id] == order)
						gi[id] = overflow->gi_values[id];
				} else if (lamps && id < lamp_capacity && id < KIKI_OUTPUT_LEVEL_LAMPS &&
				           overflow->lamp_order[id] == order) {
					lamps[id] = overflow->lamp_values[id];
				}
			}
		}
	}

	if (sequence) *sequence = ring_sequence + revision;
	if (active_fades) *active_fades = fading;
	return 1;
}

static int read_levels_with_overflow(nodebus_output_sink_t *sink, uint64_t now_ms,
	uint8_t *lamps, size_t lamp_capacity, uint8_t *gi, size_t gi_capacity,
	uint64_t *sequence, uint32_t *active_fades)
{
	nodebus_overflow_stage_t overflow;
	return read_levels_impl(sink, now_ms, lamps, lamp_capacity, gi, gi_capacity,
		sequence, active_fades, &overflow);
}

int nodebus_output_read_levels(void *source, uint64_t now_ms,
	uint8_t *lamps, size_t lamp_capacity, uint8_t *gi, size_t gi_capacity,
	uint64_t *sequence, uint32_t *active_fades)
{
	nodebus_output_sink_t *sink = source;
	if (sink->resolved_lamp_overflow &&
	    ((lamps && lamp_capacity) || (gi && gi_capacity)))
		return read_levels_with_overflow(sink, now_ms, lamps, lamp_capacity,
			gi, gi_capacity, sequence, active_fades);
	return read_levels_impl(sink, now_ms, lamps, lamp_capacity, gi, gi_capacity,
		sequence, active_fades, NULL);
}

int nodebus_output_begin_write(nodebus_output_sink_t *sink)
{
	return nodebus_output_begin_write_reserved(sink, 1);
}

static int begin_write_reserved(nodebus_output_sink_t *sink, size_t notifications, uint64_t now)
{
	if (!sink || sink->lamp_observer_only) return 1;
	if (notifications > 1024) return 0;
	pin_lamps_lock(sink);
	int busy = sink->accept_time_valid;
	uint32_t ws_active = busy ? 0 : active_ws_owners(sink);
	pin_lamps_unlock(sink);
	if (busy) return 0;
	/* Skip the projection when no qualified board is present. Qualification
	 * survives an optional board being disabled. Project one active WS slot
	 * at a time on the stack to avoid heap allocation and bulk copies. */
	int ready = 1;
	if (ws_active) {
		nodebus_ws_lighting_t ws_work;
		uint64_t ws_projection_budget = 65536;
		uint64_t projection_started_ns = host_now_ns();
		uint32_t mask = ws_active;
		while (mask) {
			unsigned slot_index = pop_lowest_slot(&mask);
			pin_lamps_lock(sink);
			if (sink->accept_time_valid) {
				pin_lamps_unlock(sink);
				return 0;
			}
			const nodebus_ws_lighting_t *src = select_ws_source(sink, slot_index, now);
			int needs_advance = src->service_cursor || src->clock_ms != now;
			if (!needs_advance && src == &sink->ws_lamps[slot_index]) {
				pin_lamps_unlock(sink);
				continue;
			}
			ws_work = *src;
			pin_lamps_unlock(sink);

			if (needs_advance &&
			    !ws_project_until(&ws_work, now, &ws_projection_budget, projection_started_ns))
				ready = 0;

			pin_lamps_lock(sink);
			if (sink->accept_time_valid) {
				pin_lamps_unlock(sink);
				return 0;
			}
			/* This is producer clock service, not command acceptance. The trajectory
			 * and generation remain unchanged, so matching observer caches stay valid.
			 * Keep the completed anchor here even if an observer projects further. */
			sink->ws_lamps[slot_index] = ws_work;
			pin_lamps_unlock(sink);
		}
	}
	pin_lamps_lock(sink);
	if (sink->accept_time_valid) {
		pin_lamps_unlock(sink);
		return 0;
	}
	uint64_t pin_budget = 4096;
	uint32_t owned_mask = sink->pin_output_owned_mask;
	while (owned_mask) {
		unsigned slot = pop_lowest_slot(&owned_mask);
		if ((!sink->service_scope.native_frames && nodebus_pin_output_target(sink, slot) > now) ||
		    !nodebus_pin_output_advance_budget(sink, slot, now, &pin_budget)) ready = 0;
	}
	if (notifications > 1024u - pin_notification_count_load(sink)) ready = 0;
	if (ready) {
		/* Keep the pin lock through publication of the write horizon. A host
		 * input cannot advance beyond this timestamp between service and admission. */
		sink->accept_time_ms = now;
		sink->accept_time_valid = 1;
	}
	pin_lamps_unlock(sink);
	return ready;
}

int nodebus_output_begin_write_reserved(nodebus_output_sink_t *sink, size_t notifications)
{
	if (!sink || sink->lamp_observer_only) return 1;
	uint64_t now = sink_now_ms(sink);
	int ready = nodebus_service_scope_enter(&sink->service_scope, &now, 1);
	/* One normalized request can broadcast at most one driver callback per
	 * logical slot. Keep its complete callback batch ahead of parser mutation. */
	if (ready) ready = notifications <= SIZE_MAX / NODEBUS_DRIVER_SHADOW_SLOTS &&
		nodebus_service_scope_reserve_feedback(&sink->service_scope, notifications * NODEBUS_DRIVER_SHADOW_SLOTS);
	if (ready) ready = begin_write_reserved(sink, notifications, now);
	if (!ready) nodebus_service_scope_leave(&sink->service_scope);
	return ready;
}

void nodebus_output_end_write(nodebus_output_sink_t *sink)
{
	if (sink) {
		pin_lamps_lock(sink);
		int scoped = sink->accept_time_valid;
		sink->accept_time_valid = 0;
		pin_lamps_unlock(sink);
		if (scoped) nodebus_service_scope_leave(&sink->service_scope);
	}
}

static int capture_lamps(nodebus_output_sink_t *destination,
	nodebus_output_sink_t *source, uint64_t captured_ms)
{
	if (!destination || !source || destination == source || source->accept_time_valid) return 0;
	nodebus_ws_lighting_t projected[NODEBUS_LED_SHADOW_SLOTS];
	memcpy(projected, source->ws_lamps, sizeof(projected));
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot)
		if ((source->ws_sample_valid & (UINT32_C(1) << slot)) &&
		    source->ws_sample_revision[slot] == source->ws_revision[slot] &&
		    nodebus_ws_lighting_progress_time(&source->ws_sample_cache[slot]) <= captured_ms &&
		    ws_projection_newer(&source->ws_sample_cache[slot], &projected[slot]))
			projected[slot] = source->ws_sample_cache[slot];
	uint64_t budget = 65536, started_ns = host_now_ns();
	int ready = 1;
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		if (!ws_project_until(&projected[slot], captured_ms, &budget, started_ns)) ready = 0;
		if (projected[slot].qualified &&
		    (!(source->ws_sample_valid & (UINT32_C(1) << slot)) ||
		    source->ws_sample_revision[slot] != source->ws_revision[slot] ||
		    ws_projection_newer(&projected[slot], &source->ws_sample_cache[slot]))) {
			source->ws_sample_cache[slot] = projected[slot];
			source->ws_sample_revision[slot] = source->ws_revision[slot];
			source->ws_sample_valid |= UINT32_C(1) << slot;
		}
	}
	uint64_t pin_budget = 4096;
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		if (nodebus_pin_output_owned(source, slot) && !nodebus_pin_output_active(source, slot)) {
			if (nodebus_pin_output_pending(source, slot) || !nodebus_pin_output_rebase(source, slot, captured_ms)) ready = 0;
			continue;
		}
		if ((!source->service_scope.native_frames && nodebus_pin_output_target(source, slot) > captured_ms) ||
		    !nodebus_pin_output_advance_budget(source, slot, captured_ms, &pin_budget)) ready = 0;
	}
	/* A partial earlier catch-up may have prepared a later horizon. Such a
	 * suffix is not normalized capture state, even if its next frame is future. */
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot)
		if (nodebus_pin_output_owned(source, slot) &&
		    (nodebus_pin_output_pending(source, slot) || nodebus_pin_output_target(source, slot) != captured_ms)) ready = 0;
	if (!ready) return 0;
	nodebus_output_sink_copy(destination, source);
	memcpy(destination->ws_lamps, projected, sizeof(projected));
	return 1;
}

int nodebus_output_capture_lamps(nodebus_output_sink_t *destination,
	nodebus_output_sink_t *source, uint64_t captured_ms)
{
	if (!source) return 0;
	int ready = nodebus_service_scope_enter(&source->service_scope, &captured_ms, 0);
	if (ready && nodebus_service_scope_pending_feedback(&source->service_scope)) ready = 0;
	if (ready) ready = capture_lamps(destination, source, captured_ms);
	nodebus_service_scope_leave(&source->service_scope);
	return ready;
}

int nodebus_output_prepare_replay_context(nodebus_output_sink_t *sink, uint64_t now_ms,
	uint8_t mask_valid, uint64_t mask)
{
	if (!sink || !sink->offline_replay || mask_valid > 1 || sink->accept_time_valid) return 0;
	nodebus_ws_lighting_t projected[NODEBUS_LED_SHADOW_SLOTS];
	nodebus_pin_clock_t pin_projected[NODEBUS_LED_SHADOW_SLOTS];
	nodebus_pin_lamp_clock_t pin_levels[NODEBUS_LED_SHADOW_SLOTS];
	nodebus_ws_pin_clock_t *combined = malloc(sizeof(sink->ws_pin_nodes));
	if (!combined) return 0;
	memcpy(combined, sink->ws_pin_nodes, sizeof(sink->ws_pin_nodes));
	memcpy(pin_projected, sink->pin_nodes, sizeof(pin_projected));
	memcpy(pin_levels, sink->pin_lamps, sizeof(pin_levels));
	uint64_t budget = UINT64_C(1000000);
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		if (!nodebus_pin_output_combined(sink, slot)) continue;
		if (combined[slot].target_ms > now_ms) goto refused;
		if (nodebus_pin_output_active(sink, slot)) {
			if (!nodebus_pin_output_project_combined(&combined[slot], now_ms, &budget)) goto refused;
		} else if (!nodebus_ws_pin_clock_rebase(&combined[slot], now_ms)) goto refused;
	}
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot) {
		projected[slot] = sink->ws_lamps[slot];
		if (sink->ws_sample_revision[slot] == sink->ws_revision[slot] &&
		    (sink->ws_sample_valid & (UINT32_C(1) << slot)) &&
		    nodebus_ws_lighting_progress_time(&sink->ws_sample_cache[slot]) <= now_ms &&
		    ws_projection_newer(&sink->ws_sample_cache[slot], &projected[slot]))
			projected[slot] = sink->ws_sample_cache[slot];
		if (!nodebus_ws_lighting_advance_bounded(&projected[slot], now_ms, &budget)) goto refused;
	}
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot)
		if (sink->pin_nodes[slot].node.driver.layout &&
		    (pin_projected[slot].target_ms > now_ms ||
		     !nodebus_pin_output_project(&pin_projected[slot], &pin_levels[slot], now_ms, &budget))) goto refused;
	for (unsigned slot = 0; slot < NODEBUS_LED_SHADOW_SLOTS; ++slot)
		if (projected[slot].qualified) {
			sink->ws_sample_cache[slot] = projected[slot];
			sink->ws_sample_revision[slot] = sink->ws_revision[slot];
			sink->ws_sample_valid |= UINT32_C(1) << slot;
		}
	/* Lighting replay has no actuator/input consumer. Preserve exact pin state
	 * while intentionally discarding its non-light effects; live service must
	 * instead retain those effects under queue pressure. Commit only after the
	 * entire replay interval fits the work budget. */
	memcpy(sink->pin_nodes, pin_projected, sizeof(pin_projected));
	memcpy(sink->pin_lamps, pin_levels, sizeof(pin_levels));
	memcpy(sink->ws_pin_nodes, combined, sizeof(sink->ws_pin_nodes));
	free(combined);
	commit_optional_context(sink, mask_valid, mask);
	kiki_coil_event_t discarded[32];
	while (kiki_coil_ring_poll(&sink->pin_events, discarded, 32)) {}
	sink->pin_notification_head = 0;
	pin_notification_count_store(sink, 0);
	return 1;
refused:
	free(combined);
	return 0;
}

int nodebus_output_prepare_replay_lamps(nodebus_output_sink_t *sink, uint64_t now_ms)
{
	return sink && nodebus_output_prepare_replay_context(sink, now_ms,
		sink->optional_feature_mask_valid, sink->optional_feature_mask);
}

static int emit_lamp_source(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint16_t index,
	uint8_t active,
	uint8_t level,
	uint8_t fade,
	uint8_t fade_time,
	const char *source)
{
	if (!sink)
		return -1;
	const machine_lamp_t *lamp = find_lamp(sink->profile, slot, index);
	uint8_t requested_level = active ? level : 0;
	uint8_t requested_fade = fade;
	int mask_only = 0, gated = 0, qualified_pin = 0;
	if (slot < NODEBUS_LED_SHADOW_SLOTS && index < NODEBUS_LED_SHADOW_INDEXES) {
		const nodebus_lighting_application_t *application =
			nodebus_lighting_application_for_slot(sink->boards, sink->profile ? sink->profile->nodebus : NULL, slot);
		qualified_pin = application &&
			(application->model == NODEBUS_LIGHTING_PIN1112 || application->model == NODEBUS_LIGHTING_PIN1313);
		/* Qualified plain pin applications inhibit pulses without changing
		 * brightness. Other profiles retain their Spike 2 compatibility gate. */
		int compatibility_gate = sink->profile && sink->profile->platform &&
			strcmp(sink->profile->platform, "spike2") == 0 &&
			output_slot_role(sink, slot) == NODEBUS_SLOT_ROLE_PINNODE &&
			!nodebus_ws_protocol_for_slot(sink->boards, sink->profile->nodebus, slot);
		gated = (qualified_pin || compatibility_gate) &&
			(!lamp || lamp->kind != MACHINE_LAMP_MOTOR);
		if (source == kNodebusMaskSource) {
			sink->led_masked[slot][index] = active != 0;
			/* An LP-driven motor's host value is its commanded drive level, not
			 * this pin-node's PWM enable bit. In particular, the boot mask sweep
			 * arrives before LP-27 has received an LED target; letting that fall
			 * through used to fabricate a 255 motor event (then a 0 event) for
			 * Deadpool's disco ball. Retain the mask shadow for diagnostics, but
			 * never publish it as mechanical actuation. Observer-only decoding
			 * retains this physical index even when its host mapping is a motor. */
			if (lamp && lamp->kind == MACHINE_LAMP_MOTOR && !sink->lamp_observer_only)
				return 0;
			if (qualified_pin || sink->led_pwm_valid[slot][index]) {
				if (!gated && !qualified_pin)
					return 0;
				mask_only = 1;
				level = sink->led_pwm_valid[slot][index] ? sink->led_pwm_level[slot][index] : 0;
				active = !sink->led_masked[slot][index] && level != 0;
			} else {
				/* Keep mask-only legacy outputs until brightness is known. */
				gated = 0;
			}
		} else {
			sink->led_pwm_valid[slot][index] = 1u;
			sink->led_pwm_level[slot][index] = requested_level;
			if (gated && sink->led_masked[slot][index]) {
				active = 0;
				fade = 0;
			}
		}
	}
	if (!sink->offline_replay) log_traced_lamp(slot, index, active, level, source);
	if (sink->lamp_observer)
		sink->lamp_observer(
			slot, index, active, active ? level : 0, fade, fade_time,
			source, sink->lamp_observer_user);
	if (sink->lamp_observer_only)
		return 0;
	if (!lamp)
		return 0;
	if (!sink->output_ring)
		return -1;
	uint32_t manual_id = 0;
	if (parse_manual_id(lamp->manual_id, &manual_id) != 0)
		return 0;
	/* A MOTOR row is an LP-driven mech, not a light: it publishes into the
	 * motor ID space so its Motor Reference manual_id cannot be confused with
	 * the Light Reference row that shares the number. See machine_lamp_kind_t. */
	uint32_t kind = lamp->kind == MACHINE_LAMP_GI ? KIKI_OUTPUT_GI
		: lamp->kind == MACHINE_LAMP_MOTOR ? KIKI_OUTPUT_MOTOR
		: KIKI_OUTPUT_LAMP;
	if (gated) {
		kiki_output_ring_result_t mask_result = kiki_output_ring_set_lamp_mask(
			sink->output_ring, kind, manual_id, sink->led_masked[slot][index]);
		if (mask_only)
			return mask_result;
	}
	uint32_t value = gated ? requested_level : (active ? level : 0);
	if ((qualified_pin || nodebus_ws_protocol_for_slot(sink->boards, 
	        sink->profile ? sink->profile->nodebus : NULL, slot)) && kind != KIKI_OUTPUT_MOTOR) {
		requested_fade = 0;
		fade = 0;
	}
	kiki_output_ring_result_t result =
		kiki_output_ring_push(sink->output_ring, kind, manual_id, value,
			gated ? requested_fade : fade, fade_time, sink_now_ms(sink));
	return result == KIKI_OUTPUT_RING_INVALID ? -1 :
		(result == KIKI_OUTPUT_RING_FULL ? -2 : result);
}

int nodebus_output_emit_lamp(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint16_t index,
	uint8_t active,
	uint8_t level)
{
	return emit_lamp_source(
		sink, slot, index, active, level, 0u, 0u, "nodebus_lamp");
}

/* Sources are decode-site literals, so pointer identity distinguishes sources.
 * An energizing write always counts as changed because this shadow does not
 * track pulse expiry (see nodebus_driver_shadow_t).
 *
 * Checking and committing are separate calls on purpose: the caller must not
 * commit until it knows the coil ring actually accepted the event. Committing
 * unconditionally here previously recorded a dropped ("full ring") de-energize
 * as delivered, so the real de-energize was never retried and the driver
 * stayed stuck at its last-published level under bursty output (e.g. a
 * flasher stuck on) â€” see PR review on kiki-vpx-plugin#30. */
static int driver_shadow_changed(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	uint8_t level,
	uint16_t duration_ms,
	const char *source)
{
	if (slot >= NODEBUS_DRIVER_SHADOW_SLOTS ||
	    index >= NODEBUS_DRIVER_SHADOW_INDEXES)
		return 1;
	const nodebus_driver_shadow_t *shadow = &sink->driver_shadow[slot][index];
	return !shadow->valid || level != 0 || shadow->level != level ||
		shadow->duration_ms != duration_ms || shadow->source != source;
}

static void driver_shadow_commit(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	uint8_t level,
	uint16_t duration_ms,
	const char *source)
{
	if (slot >= NODEBUS_DRIVER_SHADOW_SLOTS ||
	    index >= NODEBUS_DRIVER_SHADOW_INDEXES)
		return;
	nodebus_driver_shadow_t *shadow = &sink->driver_shadow[slot][index];
	shadow->valid = 1;
	shadow->level = level;
	shadow->duration_ms = duration_ms;
	shadow->source = source;
}

/* `actuate` separates the two things one decoded frame can mean. The observer
 * is the devbus note -- the observational record the reference shim produced
 * for every frame, and what traces and the debugger read. The coil ring is
 * physical drive: a host actuates whatever lands there. Frames that describe a
 * driver rather than energize it keep their note and stay out of the ring. */
static int emit_driver_event(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	uint8_t level,
	uint16_t duration_ms,
	const char *source,
	int actuate)
{
	if (!sink || !sink->coil_ring)
		return -1;
	const machine_driver_t *driver = find_driver(sink->profile, slot, index);
	if (driver && driver->kind == MACHINE_DRIVER_SERVO)
		return 0;
	uint16_t effective_duration = level ? duration_ms : 0;
	nodebus_reflex_driver_t *timed = find_reflex_driver(sink, slot, index);
	if (timed && !timed->timed_mode)
		timed = NULL;
	int stopped_reflex = actuate && timed;
	nodebus_reflex_driver_t *reflex = actuate
		? find_reflex_driver(sink, slot, index) : NULL;
	if (reflex && reflex->software_release) {
		timed_reflex_lock(reflex);
		if (atomic_load_explicit(&reflex->configuration,
		        memory_order_acquire) & NODEBUS_REFLEX_CONFIG_SOFTWARE_RELEASE) {
			uint_least32_t state = atomic_load_explicit(
				&reflex->state, memory_order_acquire);
			uint64_t due = atomic_load_explicit(
				&reflex->transition_due_ms, memory_order_acquire);
			if (!level) {
				stopped_reflex = state != NODEBUS_REFLEX_STATE_OFF;
				atomic_store_explicit(&reflex->state,
					NODEBUS_REFLEX_STATE_OFF, memory_order_release);
				atomic_store_explicit(&reflex->transition_due_ms, 0,
					memory_order_release);
				reflex->software_renewed_due_ms = 0;
			} else if (state == NODEBUS_REFLEX_STATE_HOLD) {
				/* A game drive after the kick carries its own duration;
				 * the rule's hold cap must not cut it short. */
				atomic_store_explicit(&reflex->transition_due_ms, 0,
					memory_order_release);
			} else if (state == NODEBUS_REFLEX_STATE_PULSE && due &&
			           due <= sink_now_ms(sink)) {
				/* The same, when the kick has ended but the host poll has
				 * not yet moved it to HOLD. A drive inside the kick (JP's
				 * 0x40 18 ms after #58) leaves the cap armed. */
				reflex->software_renewed_due_ms = due;
			}
		}
		timed_reflex_unlock(reflex);
	}
	if (!stopped_reflex && !driver_shadow_changed(
		sink, slot, index, level, effective_duration, source))
		return 0;
	if (sink->driver_observer &&
	    !sink->driver_observer(
			slot, index, driver, level, effective_duration, source,
			sink->driver_observer_user)) return -2;
	uint32_t manual_id = 0;
	if (!driver || parse_manual_id(driver->manual_id, &manual_id) != 0) {
		driver_shadow_commit(
			sink, slot, index, level, effective_duration, source);
		return 0;
	}
	if (!actuate) {
		driver_shadow_commit(
			sink, slot, index, level, effective_duration, source);
		return 1;
	}
	if (reflex && reflex->short_clear_supported)
		timed_reflex_lock(reflex);
	kiki_coil_ring_result_t result = kiki_coil_ring_push(
		sink->coil_ring, manual_id, level, effective_duration);
	if (reflex && reflex->short_clear_supported) {
		if (result == KIKI_COIL_RING_PUSHED) {
			reflex->cpu_owned = level != 0;
			reflex->clear_pending = 0;
			/* The explicit drive replaces the running local waveform. Its
			 * old kick deadline must not publish HOLD over the CPU pulse. */
			atomic_store_explicit(&reflex->state, NODEBUS_REFLEX_STATE_OFF,
				memory_order_release);
			atomic_store_explicit(&reflex->transition_due_ms, 0, memory_order_release);
			atomic_store_explicit(&reflex->applied_configuration,
				atomic_load_explicit(&reflex->configuration, memory_order_acquire),
				memory_order_release);
			atomic_store_explicit(&reflex->reconcile, 0, memory_order_release);
			reflex->local_event_floor = atomic_load_explicit(
				&sink->reflex.events.next_sequence, memory_order_acquire);
		}
		timed_reflex_unlock(reflex);
	}
	if (timed && result == KIKI_COIL_RING_PUSHED)
		atomic_fetch_add_explicit(&timed->timed_cancel, 1, memory_order_release);
	/* A dropped push must stay uncommitted: committing it here would record a
	 * lost de-energize as delivered, and the next identical command would be
	 * suppressed as a no-op repeat instead of retried once the ring drains. */
	if (result != KIKI_COIL_RING_FULL)
		driver_shadow_commit(
			sink, slot, index, level, effective_duration, source);
	/* Actuations are rare; keep the host-delivery half of every drive in the
	 * run log so a fired-but-never-delivered coil is diagnosable from one
	 * KIKI_RUN_DIR session for the trough eject. */
	if (!sink->offline_replay && sink_log_nodebus_enabled(sink)) kiki_run_log_fprintf(stderr, "shim_game.log",
		"[coil_ring] push manual=%u level=%u duration=%u result=%d\n",
		manual_id, level, effective_duration, (int)result);
	return result == KIKI_COIL_RING_INVALID ? -1 :
		(result == KIKI_COIL_RING_FULL ? -2 : result);
}

static int emit_driver_source(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	uint8_t level,
	uint16_t duration_ms,
	const char *source)
{
	return emit_driver_event(
		sink, slot, index, level, duration_ms, source, 1);
}

int nodebus_output_emit_motor_feedback(nodebus_output_sink_t *sink,
	uint8_t slot, uint8_t index, uint8_t level, uint16_t duration_ms)
{
	return emit_driver_source(sink, slot, index, level, duration_ms,
		level ? "node_motor_refresh" : "node_motor_stop");
}

/* A stepper mech's host identity: the profile driver row at its slot and
 * channel. A stepper channel can share its (slot, index) with a coil and with a
 * node-bus motor-block motor: Jurassic Park LE 1.16.0's pin node 9 drives the
 * T-Rex jaw coil (9-DR-0), the vertical motor (motor block motor 0) and the
 * horizontal stepper (stepper channel 0). The kind identifies the mech, so a
 * SERVO row wins, then the first MOTOR row; a coil never resolves. Returns 0
 * when the mech is unprofiled. */
static int stepper_manual_id(
	const machine_profile_t *profile, uint8_t slot, uint8_t index,
	uint32_t *manual_id)
{
	const machine_driver_t *mech = NULL;
	if (!profile || !profile->drivers)
		return 0;
	for (size_t item = 0; item < profile->driver_count; item++) {
		const machine_driver_t *driver = &profile->drivers[item];
		if (driver->slot != slot || driver->dr_idx != index)
			continue;
		if (driver->kind == MACHINE_DRIVER_SERVO) {
			mech = driver;
			break;
		}
		if (driver->kind == MACHINE_DRIVER_MOTOR && !mech)
			mech = driver;
	}
	return mech && parse_manual_id(mech->manual_id, manual_id) == 0;
}

static int emit_stepper_position(
	nodebus_output_sink_t *sink, uint8_t slot, uint8_t index)
{
	uint32_t manual_id = 0;
	if (!stepper_manual_id(sink->profile, slot, index, &manual_id))
		return 0;
	if (!sink->output_ring)
		return -1;
	int32_t position = sink->stepper_position[slot][index];
	kiki_output_ring_result_t result = kiki_output_ring_push(
		sink->output_ring, KIKI_OUTPUT_MOTOR, manual_id,
		(uint32_t)position, 0, 0, sink_now_ms(sink));
	return result == KIKI_OUTPUT_RING_INVALID ? -1 :
		(result == KIKI_OUTPUT_RING_FULL ? -2 : result);
}

int nodebus_output_emit_stepper_target(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	int32_t target)
{
	if (!sink || slot >= NODEBUS_STEPPER_SLOTS ||
	    index >= NODEBUS_STEPPER_CHANNELS)
		return -1;
	sink->stepper_position[slot][index] = target;
	return emit_stepper_position(sink, slot, index);
}

int nodebus_output_emit_stepper_move(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	int16_t step_delta)
{
	if (!sink || slot >= NODEBUS_STEPPER_SLOTS ||
	    index >= NODEBUS_STEPPER_CHANNELS)
		return -1;
	/* The 0x31 movement word is accumulated rather than published raw, for two
	 * reasons and with one caveat.
	 *
	 * The output ring deduplicates on value, so a mech told to step +5 three
	 * times would surface once and a host would follow a third of the travel.
	 * A position changes every step and survives that. KIKI_OUTPUT_MOTOR is
	 * also defined as a position, so hosts receive the same quantity from each
	 * motor model.
	 *
	 * D&D LE 1.10.0 confirms relative semantics: its Dragon target handlers
	 * subtract actual status position from desired position. Its TMC5041
	 * 1.37.0 firmware adds the wire word to the actual position register.
	 * A profiled position axis instead publishes its resolved absolute target
	 * through nodebus_output_emit_stepper_target; other mechanisms retain this
	 * accumulator behavior. */
	sink->stepper_position[slot][index] += step_delta;
	return emit_stepper_position(sink, slot, index);
}

int nodebus_output_emit_stepper_home(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index)
{
	return nodebus_output_emit_stepper_target(sink, slot, index, 0);
}

int nodebus_output_emit_driver(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	uint8_t level,
	uint16_t duration_ms)
{
	int scoped = sink && !sink->lamp_observer_only && !sink->accept_time_valid;
	if (scoped && !nodebus_output_begin_write(sink)) return -2;
	int result = emit_driver_source(
		sink, slot, index, level, duration_ms, "nodebus_driver");
	if (scoped) nodebus_output_end_write(sink);
	return result;
}

/* Parse every required field before any observer or output mutation. The raw
 * tuples are also usable by the physical state owner without presentation
 * masks, profile mapping or a second invocation of the output decoder. */
static int decode_lamp_command(
	nodebus_output_sink_t *sink, uint8_t slot, uint8_t command,
	const uint8_t *payload, size_t length,
	const nodebus_lighting_application_t *application)
{
	nodebus_lamp_grammar_t grammar = nodebus_ws_lamp_grammar_for_slot(sink->boards, 
		sink->profile ? sink->profile->nodebus : NULL, slot);
	if (application) {
		if (application->model == NODEBUS_LIGHTING_PIN1112 || application->model == NODEBUS_LIGHTING_PIN1313)
			grammar = (nodebus_lamp_grammar_t)application->lamp_grammar;
		else return 0;
	}
	nodebus_lamp_command_t events[NODEBUS_LAMP_WS_MAX_EVENTS];
	size_t count;
	if (nodebus_lamp_command_parse(grammar, command, payload, length,
		events, NODEBUS_LAMP_WS_MAX_EVENTS, &count) != NODEBUS_LAMP_PARSE_OK)
		return 0;
	const char *source = command == 0xc1 &&
		nodebus_lamp_grammar_base(grammar) == NODEBUS_LAMP_GRAMMAR_WS1313
		? "nodebus_led_rgb_range" : command >= 0xc0 ? "nodebus_led_contiguous" : "nodebus_led_multiple2";
	int emitted = 0;
	for (size_t item = 0; item < count; ++item) {
		const nodebus_lamp_command_t *event = &events[item];
		int result = emit_lamp_source(sink, slot, event->channel,
			event->level != 0, event->level, event->time != 0, event->time, source);
		note_topper_letter(sink, slot, event->channel, event->level, source);
		if (result < 0) return result;
		if (result > 0) ++emitted;
	}
	return emitted;
}

static uint8_t driver_level_from_pwm(
	uint16_t kick_pwm, uint8_t hold_level, uint16_t hold_pwm)
{
	uint16_t pwm = kick_pwm ? kick_pwm : hold_pwm;
	return pwm ? (pwm > UINT8_MAX ? UINT8_MAX : (uint8_t)pwm) : hold_level;
}

/* shim_nodebus.c:1832-1848 nodebus_driver_fire_duration_ms â€” profile-listed
 * game-held coils (trap door, top gate) stay energized until the game's
 * explicit 0x4D release, so their fire duration is 0 (no auto-expiry).
 * Everything else keeps the default pulse. */
static uint16_t driver_fire_duration_ms(
	const machine_profile_t *profile, uint8_t slot, uint8_t index, int active)
{
	const machine_driver_t *driver = find_driver(profile, slot, index);
	if (active && driver && driver->address &&
	    profile->game_held_driver_addresses) {
		for (const char *const *addr = profile->game_held_driver_addresses;
		     *addr; addr++)
			if (strcmp(*addr, driver->address) == 0)
				return 0;
	}
	return NODEBUS_DEFAULT_DRIVER_PULSE_MS;
}

static int is_startup_driver_template(const uint8_t *payload, int payload_length)
{
	if (!payload || payload_length < 9 || payload[1] != 0xff ||
	    payload[2] != 0x01)
		return 0;
	for (int index = 3; index < payload_length; ++index)
		if (payload[index] != 0)
			return 0;
	return 1;
}

void nodebus_output_set_servo_observer(
	nodebus_output_sink_t *sink,
	nodebus_servo_observer_t observer,
	void *user)
{
	if (!sink)
		return;
	sink->servo_observer = observer;
	sink->servo_observer_user = user;
}

void nodebus_output_set_topper_letter_observer(
	nodebus_output_sink_t *sink,
	nodebus_topper_letter_observer_t observer,
	void *user)
{
	if (!sink)
		return;
	sink->topper_observer = observer;
	sink->topper_observer_user = user;
}

void nodebus_output_set_lamp_observer(
	nodebus_output_sink_t *sink,
	nodebus_lamp_observer_t observer,
	void *user)
{
	if (!sink)
		return;
	sink->lamp_observer = observer;
	sink->lamp_observer_user = user;
}

void nodebus_output_set_driver_observer(
	nodebus_output_sink_t *sink,
	nodebus_driver_observer_t observer,
	void *user)
{
	if (!sink)
		return;
	sink->driver_observer = observer;
	sink->driver_observer_user = user;
}

static void emit_servo(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t index,
	uint8_t active,
	uint16_t position,
	uint16_t duration_ms,
	const char *source)
{
	if (sink && sink->servo_observer)
		sink->servo_observer(
			slot, index, active, position, duration_ms, source,
			sink->servo_observer_user);
}

/* Only the verified long 0x40 raw target is host-visible. A servo node can
 * also carry a MOTOR row (the topper Wave Motor), while a SERVO driver row
 * on another node may describe a stepper with a different command protocol. */
static void emit_spi_servo_target(
	nodebus_output_sink_t *sink, uint8_t slot, uint8_t index, uint8_t target)
{
	if (!sink || !sink->output_ring)
		return;
	machine_nodebus_slot_role_t role = output_slot_role(sink, slot);
	if (role != NODEBUS_SLOT_ROLE_SPI_SERVO &&
	    role != NODEBUS_SLOT_ROLE_TOPPER_SERVO)
		return;
	const machine_driver_t *driver = find_driver(sink->profile, slot, index);
	if (!driver || driver->kind != MACHINE_DRIVER_SERVO ||
	    !driver->manual_id || !driver->manual_id[0])
		return;
	/* Reject malformed and overflowing IDs without host-width-dependent
	 * strtoul saturation. The profile's numeric identity is never an array index. */
	uint32_t manual_id = 0;
	for (const char *digit = driver->manual_id; *digit; ++digit) {
		uint32_t value = (uint32_t)(unsigned char)*digit - (uint32_t)'0';
		if (value > 9u || manual_id > (UINT32_MAX - value) / 10u)
			return;
		manual_id = manual_id * 10u + value;
	}
	(void)kiki_output_ring_push(sink->output_ring, KIKI_OUTPUT_MOTOR,
		manual_id, target, 0, 0, sink_now_ms(sink));
}

/* shim_nodebus.c:2763-2831 â€” for servo-kind slots the oracle intercepts inner
 * cmds 0x40 / 0x45 / 0x4D before the generic coil switch and reports position /
 * park events; everything else is noise-suppressed. Byte mapping: spike2
 * payload = &request[3] = oracle inner+1, so payload[0]=inner[1] (index),
 * payload[1]=inner[2] (setpoint), payload[1..2]=inner[2..3] (period),
 * payload[3]=inner[4] (duty); the oracle's inner_len>=10 gate becomes
 * payload_length>=8. The 0x45 length gate follows this file's own 0x45 branch
 * (payload_length>=4) rather than the oracle's inner_len>=5, which would read
 * the inner checksum byte as duty. */
static int decode_servo_driver(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t command,
	const uint8_t *payload,
	int payload_length)
{
	if (payload_length < 1)
		return 0;
	uint8_t index = payload[0];
	switch (command) {
	case 0x40:
		if (payload_length >= 8) {
			uint8_t setpoint = payload[1];
			if (setpoint == 0xffu)
				emit_servo(sink, slot, index, 0, 0,
					NODEBUS_DEFAULT_DRIVER_PULSE_MS,
					"nodebus_servo_40_release");
			else {
				emit_servo(sink, slot, index, 1, setpoint,
					NODEBUS_DEFAULT_DRIVER_PULSE_MS,
					"nodebus_servo_40_long");
				emit_spi_servo_target(sink, slot, index, setpoint);
			}
		} else {
			emit_servo(sink, slot, index, 1, 0xffffu,
				NODEBUS_DEFAULT_DRIVER_PULSE_MS,
				"nodebus_servo_40_short");
		}
		return 0;
	case 0x45: {
		if (payload_length < 4)
			return 0;
		uint16_t period =
			(uint16_t)payload[1] | ((uint16_t)payload[2] << 8);
		uint8_t duty = payload[3];
		uint16_t duration_ms = period;
		if (duration_ms == 0 || duration_ms > 1000)
			duration_ms = NODEBUS_DEFAULT_DRIVER_PULSE_MS;
		emit_servo(sink, slot, index, duty != 0, duty, duration_ms,
			"nodebus_servo_45");
		return 0;
	}
	case 0x4d:
		emit_servo(sink, slot, index, 0, 0, 0, "nodebus_servo_4d");
		return 0;
	default:
		return 0;
	}
}

/* Legacy LP fallback from the retired shim. Qualified LPC1313 receivers use
 * 4C for driver PWM fading; see docs/platforms/spike/lighting-firmware.md.
 * This fallback does not implement that physical output ownership. */
static int decode_led_single(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	const uint8_t *payload,
	int payload_length)
{
	if (payload_length < 2)
		return 0;
	uint8_t index = payload[0];
	uint8_t level = payload[1];
	uint8_t extra = payload_length >= 3 ? payload[2] : 0;
	uint8_t active = (level != 0 || extra != 0) ? 1 : 0;
	int result = emit_lamp_source(
		sink, slot, index, active, level, 0u, 0u, "nodebus_4c");
	note_topper_letter(
		sink, slot, index, level ? level : (active ? 0xffu : 0u),
		"nodebus_4c");
	return result;
}

/* Unqualified contiguous-level compatibility fallback. Selected applications
 * use the pure qualified grammar instead; this is not firmware timing. */
static int decode_led_effect(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	const uint8_t *payload,
	int payload_length)
{
	if (payload_length < 3)
		return 0;
	uint8_t start_index = payload[0];
	int count = payload_length - 3;
	if (count <= 0 || start_index > NODEBUS_LED_MAX_INDEX ||
	    start_index + count - 1 > NODEBUS_LED_MAX_INDEX)
		return 0;
	int emitted = 0;
	for (int item = 0; item < count; item++) {
		uint8_t index = (uint8_t)(start_index + item);
		uint8_t level = payload[3 + item];
		int result = emit_lamp_source(
			sink, slot, index, level != 0, level, 0u, 0u, "nodebus_c0");
		note_topper_letter(sink, slot, index, level, "nodebus_c0");
		if (result < 0)
			return result;
		if (result > 0)
			emitted++;
	}
	return emitted;
}

/* KIKI_TRACE_DRIVER_FRAMES=1 dumps every decoded driver-block frame with its
 * raw payload. The decoded event stream alone cannot tell a periodic coil
 * configuration refresh from a real actuation -- both reach decode_driver as
 * 0x41 -- so the discriminating bytes have to be visible. Gated because this
 * sits on the driver hot path, and separate from KIKI_LOG_NODEBUS so a frame
 * dump does not require the whole node-bus log. */
static void log_traced_driver_frame(
	uint8_t slot, uint8_t command, const uint8_t *payload, int payload_length)
{
	static int enabled = -1;
	if (enabled < 0) {
		const char *value = kiki_diagnostic_getenv("KIKI_TRACE_DRIVER_FRAMES");
		enabled = value && value[0] && value[0] != '0';
	}
	if (!enabled || !payload || payload_length < 1)
		return;
	char hex[512];
	size_t used = 0;
	hex[0] = '\0';
	for (int item = 0; item < payload_length && used < sizeof(hex) - 1; item++) {
		int written = snprintf(
			hex + used, sizeof(hex) - used, "%s%02x",
			item ? " " : "", payload[item]);
		if (written < 0 || (size_t)written >= sizeof(hex) - used)
			break;
		used += (size_t)written;
	}
	kiki_run_log_fprintf(
		stderr, "nodebus_bridge.log",
		"[driver_frame] %u-DR-%u cmd=0x%02x len=%d payload=[%s]\n",
		slot, payload[0], command, payload_length, hex);
}

static int decode_driver(
	nodebus_output_sink_t *sink,
	uint8_t slot,
	uint8_t command,
	const uint8_t *payload,
	int payload_length)
{
	if (!sink->offline_replay) log_traced_driver_frame(slot, command, payload, payload_length);
	int config_length = payload_length;
	if (command == 0x41) {
		const nodebus_lighting_application_t *application =
			nodebus_lighting_application_for_slot(sink->boards, 
				sink->profile ? sink->profile->nodebus : NULL, slot);
		if (application && application->driver_layout) {
			/* Reject malformed configurations before program service or any
			 * mechanism callback. Keep raw bytes for diagnostics, but give
			 * compatibility rule parsers only the qualified handler's prefix. */
			config_length = (int)nodebus_driver_config_payload_size(
				(nodebus_driver_config_layout_t)application->driver_layout,
				payload, (size_t)payload_length);
			if (!config_length) return 0;
		}
	}
	if (sink->profile && slot < 32 && payload_length > 0 &&
	    sink->profile->coil_program_driver_masks[slot]) {
		/* Retain the host's startup-test suppression for qualified coils:
		 * a one-tick board check must not become an instantaneous host kick. */
		if (command == 0x40 && payload[0] < 9 &&
		    (sink->profile->coil_program_driver_masks[slot] & (1u << payload[0])) &&
		    is_startup_driver_template(payload, payload_length))
			return 0;
		nodebus_program_observers_t observers = program_observers(sink);
		int result = nodebus_coil_program_command(&sink->coil_program,
			slot, command, payload, (size_t)config_length,
			sink_now_ms(sink), &observers);
		if (result >= 0) {
			if (command == 0x41 && result && payload_length >= 7)
				(void)emit_driver_event(sink, slot, payload[0], payload[1],
					0, "nodebus_41_config", 0);
			if (!result && !sink->offline_replay)
				kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
					"[coil_program] unsupported node=%u cmd=0x%02x length=%d\n",
					slot, command, payload_length);
			return result;
		}
	}
	const machine_driver_t *target = payload_length >= 1
		? find_driver(sink ? sink->profile : NULL, slot, payload[0]) : NULL;
	if (target && target->kind == MACHINE_DRIVER_SERVO)
		return decode_servo_driver(
			sink, slot, command, payload, payload_length);
	int spike2 = sink->profile && sink->profile->platform &&
		strcmp(sink->profile->platform, "spike2") == 0;
	if (target && target->kind == MACHINE_DRIVER_MOTOR &&
	    provider_owns_slots(sink) && sink->boards->configured_motor) {
		const char *source = sink->boards->configured_motor(
			sink, slot, command, payload, payload_length);
		if (source)
			return emit_driver_source(sink, slot, payload[0], sink->board_motor_level,
				sink->board_motor_duration_ms, source);
	}
	if (spike2 && sink->motor_command_observer && payload_length > 0 &&
	    !(command == 0x40 && payload_length >= 9 &&
	      is_startup_driver_template(payload, payload_length)))
		if (sink->motor_command_observer(slot, command, payload,
			(size_t)payload_length, sink->motor_command_user) == 2)
			return 1;
	switch (command) {
	case 0x40:
		if (payload_length == 1) {
			return emit_driver_source(
				sink, slot, payload[0], 0xff,
				NODEBUS_DEFAULT_DRIVER_PULSE_MS, "nodebus_40_short");
		}
		if (payload_length >= 9) {
			if (is_startup_driver_template(payload, payload_length))
				return 0;
			/* LPC1112/101 and LPC1313 1.33: [1] kick level, [2..3]
			 * kick ticks, [4] hold level, [5..6] hold ticks, at 1280 Hz.
			 * Round up only at the millisecond host boundary. Preserve
			 * the existing pulse floor/held-coil policy outside motors/magnets
			 * and the compatibility clock of unqualified applications. */
			uint8_t kick_level = payload[1];
			uint16_t kick_count =
				(uint16_t)payload[2] | ((uint16_t)payload[3] << 8);
			uint8_t hold_level = payload[4];
			uint16_t hold_count =
				(uint16_t)payload[5] | ((uint16_t)payload[6] << 8);
			uint8_t level = kick_level ? kick_level : hold_level;
			uint16_t duration = driver_fire_duration_ms(
				sink->profile, slot, payload[0], level != 0);
			uint32_t total = (uint32_t)kick_count + hold_count;
			if (nodebus_lighting_application_for_slot(sink->boards, 
			        sink->profile ? sink->profile->nodebus : NULL, slot))
				total = driver_ticks_ms(sink, slot, total);
			else if (spike2)
				total = (total * 25u + 31u) / 32u;
			int cam_motor = 0;
			if (spike2 && sink->profile->motor_position_feedback)
				for (size_t i = 0; i < sink->profile->motor_position_feedback_count; ++i) {
					const machine_motor_position_feedback_t *row =
						&sink->profile->motor_position_feedback[i];
					if (row->driver_slot == slot && row->driver_index == payload[0]) {
						cam_motor = 1;
						break;
					}
				}
			if (cam_motor || (spike2 && target && target->kind == MACHINE_DRIVER_MAGNET)) {
				level = kick_count ? kick_level :
					(hold_count ? hold_level : 0);
				duration = total > UINT16_MAX ? UINT16_MAX : (uint16_t)total;
			}
			if (level != 0 && duration != 0) {
				if (total > duration)
					duration = total > UINT16_MAX
						? UINT16_MAX : (uint16_t)total;
			}
			return emit_driver_source(
				sink, slot, payload[0], level, duration,
				"nodebus_40_long");
		}
		if (payload_length >= 2) {
			uint8_t level = payload[1];
			uint16_t duration = NODEBUS_DEFAULT_DRIVER_PULSE_MS;
			if (payload_length >= 4) {
				uint16_t ticks =
					(uint16_t)payload[2] | ((uint16_t)payload[3] << 8);
				uint16_t ms = driver_ticks_ms(sink, slot, ticks);
				if (ms > 0 && ms < 1000)
					duration = ms;
			}
			return emit_driver_source(
				sink, slot, payload[0], level, duration,
				"nodebus_40");
		}
		return 0;
	case 0x41: {
		/* D&D LE 1.10.0's flipper-disable service uses this one-byte
		 * form. The qualified node clears its local rule, not CPU drive. */
		if (payload_length == 1)
			return clear_reflex_driver(sink, slot, payload[0]);
		/* The 47/48-byte CoilConfig prefixes program the node's local reflex model
		 * and must not actuate. Its kick/hold/ramp bytes are the driver's
		 * CONFIGURED parameters, not a live drive level, so running them
		 * through the shared drive decode below re-fires every configured
		 * coil each time the game refreshes its configuration. The earlier
		 * note here assumed a config frame carries all-zero drive fields and
		 * therefore decodes to an inactive level=0 event; a real machine
		 * configures kick and hold to non-zero values, and MUNSTERS_PRO/1.28.0
		 * refreshes them about every 0.6 s -- which fired both flippers, both
		 * slingshots and all three pop bumpers on that cadence for the whole
		 * game, the machine appearing to play itself.
		 *
		 * These drivers are still actuated the two ways the node actually
		 * drives them: a local switch edge through nodebus_output_set_switch
		 * (the reflex pulse the button or sling switch starts) and an explicit
		 * 0x40 drive from the CPU. The config frame is still decoded and still
		 * observed -- its devbus note keeps the decoded level, so traces and
		 * the debugger see the frame exactly as the reference reported it --
		 * it simply does not reach the ring hosts drive from.
		 *
		 * Reconfiguring a driver the node is already actuating still applies:
		 * the reflex poller reasserts the replacement kick and hold from the
		 * new rule without needing a fresh switch edge, so nothing is lost by
		 * keeping the configuration frame itself inert. */
		int config_actuates = 1;
		/* D&D LE 1.10.0 sends the same fields with an additional ff byte
		 * at payload[47]. Its button/EOS references remain at 23/26. */
		if (config_length == 47 || config_length == 48) {
			config_actuates = 0;
			configure_reflex_driver(sink, slot, payload, config_length);
		}
		if (payload_length < 9)
			return 0;
		uint16_t kick =
			(uint16_t)payload[2] | ((uint16_t)payload[3] << 8);
		uint8_t hold_level = payload[4];
		uint16_t hold =
			(uint16_t)payload[5] | ((uint16_t)payload[6] << 8);
		int ramp_active = 0;
		for (int index = 9;
		     index <= 21 && index + 1 < payload_length;
		     index += 2) {
			if (((uint16_t)payload[index] |
			     ((uint16_t)payload[index + 1] << 8)) != 0) {
				ramp_active = 1;
				break;
			}
		}
		uint8_t level = (kick || hold_level || hold || ramp_active)
			? driver_level_from_pwm(kick, hold_level, hold) : 0;
		if (level == 0 && ramp_active)
			level = 0xff;
		/* The CoilConfig forms describe a driver; they do not
		 * energize one, and the game broadcasts it on a periodic refresh
		 * that sweeps every configured coil. It keeps its devbus note (the
		 * reference shim recorded every frame) but must not be labelled a
		 * fire: read as one, the refresh draws a phantom pulse train on
		 * every coil in the driver scope and drives mech-feedback switches
		 * that nothing actuated. */
		return emit_driver_event(
			sink, slot, payload[0], level,
			driver_fire_duration_ms(
				sink->profile, slot, payload[0], level != 0),
			config_actuates ? "nodebus_41" : "nodebus_41_config",
			config_actuates);
	}
	case 0x45: {
		if (payload_length < 4)
			return 0;
		uint16_t period =
			(uint16_t)payload[1] | ((uint16_t)payload[2] << 8);
		if (period == 0 || period > 1000)
			period = NODEBUS_DEFAULT_DRIVER_PULSE_MS;
		return emit_driver_source(
			sink, slot, payload[0], payload[3], period,
			"nodebus_45");
	}
	case 0x46:
		/* Mask/inhibit configuration is not physical actuation. */
		return 0;
	case 0x4d:
		return payload_length >= 1
			? emit_driver_source(
				sink, slot, payload[0], 0, 0, "nodebus_4d") : 0;
	default:
		return 0;
	}
}

/* LPC1313 1.33 supplied with Beatles Diamond 1.29.0: 0x50 enables a
 * fixed alternating waveform, not an H-bridge direction or PWM speed. Hosts
 * consume the drive envelope (both phase channels enabled), just as LP motor
 * targets omit PWM switching. See protocol.md, "Spike 2 paired AC motors".
 * Limit this to profile-declared adjacent motor lines on verified Spike 2. */
static int decode_motor_pair(nodebus_output_sink_t *sink, uint8_t slot,
	const uint8_t *payload, int length)
{
	if (length != 3 || !sink->profile || !sink->profile->platform ||
	    strcmp(sink->profile->platform, "spike2") != 0 ||
	    (unsigned)payload[0] + 1u != payload[1])
		return 0;
	const machine_lamp_t *a = find_lamp(sink->profile, slot, payload[0]);
	const machine_lamp_t *b = find_lamp(sink->profile, slot, payload[1]);
	if (!a || !b || a->kind != MACHINE_LAMP_MOTOR || b->kind != MACHINE_LAMP_MOTOR)
		return 0;
	uint8_t level = payload[2] ? 255u : 0u;
	int first = emit_lamp_source(sink, slot, payload[0], level != 0,
		level, 0, 0, "nodebus_50_ac_enable");
	int second = emit_lamp_source(sink, slot, payload[1], level != 0,
		level, 0, 0, "nodebus_50_ac_enable");
	return first < 0 ? first : second < 0 ? second : first + second;
}

static int decode_request(
	nodebus_output_sink_t *sink,
	const uint8_t *request,
	size_t request_length)
{
	if (!sink || !request || request_length < 5 || (request[0] & 0x80u) == 0)
		return -1;
	uint8_t slot = request[0] & 0x7fu;
	uint8_t inner_length = request[1];
	/* Two header bytes, len bytes (cmd/payload/checksum), one response-size. */
	if (inner_length < 2 || request_length < (size_t)inner_length + 3u)
		return -1;
	uint8_t command = request[2];
	if (!sink->lamp_observer_only &&
	    (sink->offline_replay ? sink->replay_processing_disabled : lamp_processing_disabled()) &&
	    (command == 0x72 ||
	     (command >= 0x80 && command <= 0xbf) ||
	     (command >= 0xc0 && command <= 0xcf))) {
		if (!sink->offline_replay) log_lamp_processing_disabled_once(sink);
		return 0;
	}
	/* Some transports multiplex by role. Direct wire-slot aliases must
	 * continue to route driver traffic even across role boundaries. */
	int filter_roles = provider_owns_slots(sink);
	const machine_nodebus_optional_slot_t *optional =
		find_optional_slot(sink->profile, slot);
	if (optional && !output_optional_slot_enabled(sink, optional))
		return 0;
	machine_nodebus_slot_role_t role = filter_roles
		? output_slot_role(sink, slot)
		: NODEBUS_SLOT_ROLE_UNKNOWN;
	if (role == NODEBUS_SLOT_ROLE_QR_READER ||
	    role == NODEBUS_SLOT_ROLE_CPU_BRIDGE) {
		if (!sink->offline_replay) log_filtered_coil_once(slot, command, role, inner_length);
		return 0;
	}
	if (role == NODEBUS_SLOT_ROLE_SPI_SERVO ||
	    role == NODEBUS_SLOT_ROLE_TOPPER_SERVO) {
		if (command != 0x40 && command != 0x45 && command != 0x4d)
			return 0;
		int payload_length = (int)inner_length - 2;
		if (payload_length < 1)
			return 0;
		uint8_t index = request[3];
		uint16_t output_mask = servo_output_mask(sink->profile, slot);
		if (index >= 16 ||
		    (output_mask & (uint16_t)(1u << index)) == 0)
			return 0;
		return decode_servo_driver(
			sink, slot, command, &request[3], payload_length);
	}
	if (!sink->lamp_observer_only && nodebus_pin_output_owned(sink, slot) && nodebus_pin_output_command(command)) return 0;
	if (command == 0x40 || command == 0x41 || command == 0x45 ||
	    command == 0x46 || command == 0x4d) {
		return decode_driver(
			sink, slot, command, &request[3], (int)inner_length - 2);
	}
	int ws = nodebus_ws_protocol_for_slot(sink->boards, sink->profile ? sink->profile->nodebus : NULL, slot);
	if (ws && (command == 0x4c || command == 0x72)) return 0;
	if (command == 0x4c) {
		return decode_led_single(
			sink, slot, &request[3], (int)inner_length - 2);
	}
	if (command == 0x50)
		return decode_motor_pair(sink, slot, &request[3], (int)inner_length - 2);
	const nodebus_lighting_application_t *application =
		nodebus_lighting_application_for_slot(sink->boards, sink->profile ? sink->profile->nodebus : NULL, slot);
	if ((command >= 0x80 && command <= 0xbf) ||
	    ((application || ws) && command >= 0xc0 && command <= 0xcf)) {
		return decode_lamp_command(sink, slot, command, &request[3],
			(size_t)inner_length - 2u, application);
	}
	if (command == 0xc0) {
		return decode_led_effect(
			sink, slot, &request[3], (int)inner_length - 2);
	}
	if (command >= 0xc1 && command <= 0xcf) {
		if (!sink->offline_replay && sink_log_nodebus_enabled(sink)) log_ignored_led_command(
			sink, slot, command, &request[2], inner_length);
		return 0;
	}
	if (command != 0x72)
		return 0;

	int emitted = 0;
	size_t mask_bytes = (size_t)inner_length - 2u;
	if (application) {
		/* Validate the whole qualified mask before changing shadows or observers.
		 * LPC1112 reads four words; plain LPC1313 retains omitted complete words. */
		if (application->model == NODEBUS_LIGHTING_PIN1112) {
			if (mask_bytes < 8u) return 0;
			mask_bytes = 8u;
		} else if (application->model == NODEBUS_LIGHTING_PIN1313) {
			if (mask_bytes & 1u) return 0;
			if (mask_bytes > 12u) mask_bytes = 12u;
		} else return 0;
	}
	for (size_t byte_index = 0; byte_index < mask_bytes; byte_index++) {
		uint8_t mask = request[3u + byte_index];
		for (uint8_t bit = 0; bit < 8; bit++) {
			uint16_t index = (uint16_t)(byte_index * 8u + bit);
			uint8_t active = (mask & (uint8_t)(1u << bit)) != 0;
			int result = emit_lamp_source(
				sink, slot, index, active, active ? 0xffu : 0u, 0u, 0u,
				kNodebusMaskSource);
			if (!application)
				note_topper_letter(
					sink, slot, index, active ? 0xffu : 0u, "nodebus_72");
			if (result < -1)
				return result;
			if (result > 0)
				emitted++;
		}
	}
	return emitted;
}

/* Presentation decoding is serialized per sink (an output worker
 * owns that pass). This scoped observer preserves the existing callback and captures that same pass,
 * including stateful mask suppression, without another decoder invocation. */
typedef struct {
	kiki_led_record_t *record;
	nodebus_lamp_observer_t observer;
	void *user;
} led_record_observer_t;

static void record_lamp(uint8_t slot, uint16_t index, uint8_t active,
	uint8_t level, uint8_t fade, uint8_t fade_time,
	const char *source, void *user)
{
	led_record_observer_t *context = user;
	kiki_led_record_item(context->record, index, active ? level : 0,
		fade, fade_time);
	if (context->observer)
		context->observer(slot, index, active, level, fade, fade_time,
			source, context->user);
}

int nodebus_output_decode_accepted_request(nodebus_output_sink_t *sink,
	const uint8_t *request, size_t request_length)
{
	if (!sink || !request || request_length < 5 ||
	    !(request[0] & 0x80u) || request[1] < 2 ||
	    request_length < (size_t)request[1] + 3u || sink->lamp_observer_only || sink->offline_replay)
		return decode_request(sink, request, request_length);
	uint8_t command = request[2];
	int accepted_lp = (nodebus_pin_output_owned(sink, request[0] & 0x7fu) && nodebus_pin_output_command(command)) ||
		(command == 0x14 || command == 0x72 || (command >= 0x80 && command <= 0xcf)) &&
		(nodebus_lighting_application_for_slot(sink->boards, sink->profile ? sink->profile->nodebus : NULL, request[0] & 0x7fu) ||
		 nodebus_ws_protocol_for_slot(sink->boards, sink->profile ? sink->profile->nodebus : NULL, request[0] & 0x7fu));
	if (!sink_log_nodebus_enabled(sink))
		return decode_request(sink, request, request_length);
	if (!accepted_lp)
		kiki_nodebus_input_record_always(sink->profile ? sink->profile->platform : NULL,
			sink->profile ? sink->profile->profile_id : NULL,
			request[0] & 0x7fu, command, request + 3, (size_t)request[1] - 2u,
			sink->optional_feature_mask_valid, sink->optional_feature_mask,
			lamp_processing_disabled());
	if (command != 0x4c && command != 0x72 &&
	    !(command >= 0x80 && command <= 0xcf))
		return decode_request(sink, request, request_length);
	kiki_led_record_t *record = kiki_led_record_begin_always();
	if (!record)
		return decode_request(sink, request, request_length);
	kiki_led_record_context(record, sink->optional_feature_mask_valid,
		sink->optional_feature_mask, lamp_processing_disabled());
	led_record_observer_t context = {
		record, sink->lamp_observer, sink->lamp_observer_user};
	sink->lamp_observer = record_lamp;
	sink->lamp_observer_user = &context;
	int result = decode_request(sink, request, request_length);
	sink->lamp_observer = context.observer;
	sink->lamp_observer_user = context.user;
	kiki_led_record_complete(record,
		sink->profile ? sink->profile->platform : NULL,
		sink->profile ? sink->profile->profile_id : NULL,
		request[0] & 0x7fu, command, request + 3,
		(size_t)request[1] - 2u, 0, result);
	return result;
}

int nodebus_output_decode_request(nodebus_output_sink_t *sink,
	const uint8_t *request, size_t request_length)
{
	int scoped = sink && !sink->lamp_observer_only && !sink->accept_time_valid;
	if (scoped && !nodebus_output_begin_write(sink)) return -2;
	int result = 0;
	if (request && request_length >= 5 && (request[0] & 0x80u) && request[1] >= 2 &&
	    request_length >= (size_t)request[1] + 3u)
		if (!nodebus_output_accept_lighting(sink, request[0] & 0x7fu, request[2],
			request + 3, (size_t)request[1] - 2u)) result = -2;
	if (result != -2) result = nodebus_output_decode_accepted_request(sink, request, request_length);
	if (scoped) nodebus_output_end_write(sink);
	return result;
}
