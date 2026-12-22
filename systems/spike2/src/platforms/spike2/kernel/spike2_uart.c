#include "platforms/spike2/kernel/spike2_uart.h"
#include "host/diagnostic_env.h"
#include "platforms/spike/kernel/nodebus_lighting_profile.h"
#include "platforms/spike/kernel/nodebus_provider.h"
#include "platforms/spike/kernel/nodebus_pin_output.h"
#include "platforms/spike/kernel/nodebus_timebase.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _MSC_VER
#include <sys/time.h>
#endif

#include "host/run_log.h"
#include "host/led_record.h"

static const machine_nodebus_profile_t *nodebus_profile(
	const spike2_uart_t *uart)
{
	return uart && uart->config.profile ? uart->config.profile->nodebus : NULL;
}

static uint8_t wire_slot(
	const spike2_uart_t *uart, const machine_nodebus_slot_t *slot)
{
	if (!slot)
		return 0;
	const machine_nodebus_profile_t *nodebus = nodebus_profile(uart);
	if (nodebus && nodebus->slot_aliases) {
		for (size_t index = 0; index < nodebus->slot_alias_count; index++)
			if (nodebus->slot_aliases[index].logical_slot == slot->slot)
				return nodebus->slot_aliases[index].wire_slot;
	}
	return slot->slot;
}

static int qr_slot_is_disconnected(
	const spike2_uart_t *uart, const machine_nodebus_slot_t *slot)
{
	return uart && uart->config.qr_reader_disconnected && slot &&
	       slot->role == NODEBUS_SLOT_ROLE_QR_READER;
}

static int optional_slot_enabled(
	const spike2_uart_t *uart,
	const machine_nodebus_optional_slot_t *optional)
{
	if (!optional)
		return 0;
	if (optional->feature == NODEBUS_OPTIONAL_FEATURE_NONE ||
	    !uart->config.optional_feature_mask_valid)
		return optional->enabled_by_default != 0;
	if (optional->feature > 64)
		return 0;
	return (uart->config.optional_feature_mask &
		(UINT64_C(1) << (optional->feature - 1))) != 0;
}

static int is_disconnected_qr_node(
	const spike2_uart_t *uart, uint8_t node)
{
	const machine_nodebus_profile_t *nodebus = nodebus_profile(uart);
	if (!uart || !uart->config.qr_reader_disconnected || !nodebus)
		return 0;
	if (nodebus->populated_slots)
		for (size_t index = 0; index < nodebus->populated_slot_count; index++) {
			const machine_nodebus_slot_t *slot =
				&nodebus->populated_slots[index];
			if (slot->role == NODEBUS_SLOT_ROLE_QR_READER &&
			    wire_slot(uart, slot) == node)
				return 1;
		}
	if (nodebus->optional_slots)
		for (size_t index = 0; index < nodebus->optional_slot_count; index++) {
			const machine_nodebus_optional_slot_t *optional =
				&nodebus->optional_slots[index];
			if (optional_slot_enabled(uart, optional) &&
			    optional->slot.role == NODEBUS_SLOT_ROLE_QR_READER &&
			    wire_slot(uart, &optional->slot) == node)
				return 1;
		}
	return 0;
}

static const machine_nodebus_slot_t *find_wire_slot(
	const spike2_uart_t *uart, uint8_t node)
{
	const machine_nodebus_profile_t *nodebus = nodebus_profile(uart);
	if (!nodebus)
		return NULL;
	if (nodebus->populated_slots)
		for (size_t index = 0; index < nodebus->populated_slot_count; index++) {
			if (!qr_slot_is_disconnected(
			        uart, &nodebus->populated_slots[index]) &&
			    wire_slot(uart, &nodebus->populated_slots[index]) == node)
				return &nodebus->populated_slots[index];
		}
	if (nodebus->optional_slots)
		for (size_t index = 0; index < nodebus->optional_slot_count; index++) {
			const machine_nodebus_optional_slot_t *optional =
				&nodebus->optional_slots[index];
			if (optional_slot_enabled(uart, optional) &&
			    !qr_slot_is_disconnected(uart, &optional->slot) &&
			    wire_slot(uart, &optional->slot) == node)
				return &optional->slot;
		}
	return NULL;
}

static uint32_t serial_for_slot(
	const spike2_uart_t *uart, const machine_nodebus_slot_t *slot,
	uint8_t node)
{
	const machine_nodebus_profile_t *nodebus = nodebus_profile(uart);
	uint8_t logical_node = slot ? slot->slot : node;
	if (!nodebus || !nodebus->slot_serials)
		return 0;
	for (size_t index = 0; index < nodebus->slot_serial_count; index++) {
		if (nodebus->slot_serials[index].slot == logical_node)
			return nodebus->slot_serials[index].synthetic_serial;
	}
	return 0;
}

static void firmware_version_for_slot(
	const spike2_uart_t *uart,
	const machine_nodebus_slot_t *slot,
	uint8_t node,
	uint8_t *v1,
	uint8_t *v2,
	uint8_t *v3,
	uint8_t *v0)
{
	const machine_nodebus_profile_t *nodebus = nodebus_profile(uart);
	uint8_t logical_node = slot ? slot->slot : node;
	const nodebus_lighting_application_t *application =
		nodebus_lighting_application_for_slot(uart->boards, nodebus, logical_node);
	if (!application) application = nodebus_ws_pin_application_for_slot(uart->boards, nodebus, logical_node);
	if (application) {
		*v1 = application->firmware_v1;
		*v2 = application->firmware_v2;
		*v3 = application->firmware_v3;
		*v0 = application->firmware_v0;
		return;
	}
	*v1 = nodebus ? nodebus->firmware_v1 : 0x01;
	*v2 = nodebus ? nodebus->firmware_v2 : 0x1f;
	*v3 = nodebus ? nodebus->firmware_v3 : 0x00;
	*v0 = nodebus ? nodebus->firmware_v0 : 0x00;
	if (uart && uart->config.read_firmware_version) {
		uint8_t runtime_v1 = *v1;
		uint8_t runtime_v2 = *v2;
		uint8_t runtime_v3 = *v3;
		uint8_t runtime_v0 = *v0;
		if (uart->config.read_firmware_version(
			uart->config.callback_user, logical_node,
			&runtime_v1, &runtime_v2,
			&runtime_v3, &runtime_v0)) {
			*v1 = runtime_v1;
			*v2 = runtime_v2;
			*v3 = runtime_v3;
			*v0 = runtime_v0;
		}
	}
	if (!nodebus || !nodebus->slot_versions)
		return;
	for (size_t index = 0; index < nodebus->slot_version_count; index++) {
		const machine_nodebus_slot_version_t *version =
			&nodebus->slot_versions[index];
		if (version->slot != logical_node)
			continue;
		*v1 = version->firmware_v1;
		*v2 = version->firmware_v2;
		*v3 = version->firmware_v3;
		*v0 = version->firmware_v0;
		return;
	}
}

static uint16_t node_tick_rate(
	spike2_uart_t *uart, const machine_nodebus_slot_t *slot, uint8_t node,
	uint8_t v1, uint8_t v2, uint8_t v3, uint8_t v0)
{
	uint8_t logical = slot ? slot->slot : node;
	const nodebus_lighting_application_t *app =
		nodebus_lighting_application_for_slot(uart->boards, nodebus_profile(uart), logical);
	if (!app) app = nodebus_ws_pin_application_for_slot(uart->boards, nodebus_profile(uart), logical);
	if (nodebus_ws_lighting_for_slot(uart->boards, nodebus_profile(uart), logical)) return 60;
	/* Exact 1.42 FE replies: LPC1313 coil4 0x28a8 and LPC812
	 * magsensornode 0x21b8. Keep other MCUs on their own clocks. */
	if (slot && v1 == 1 && v2 == 42 && !v3) {
		if (v0 == 4 && slot->chip_id == 0x2c40102bu) return 1280;
		if (v0 == 15 && slot->chip_id == 0x00008120u) return 2000;
	}
	uint16_t rate = app ? app->tick_hz : nodebus_verified_node_tick_hz(
		v1, v2, v3, v0, slot ? slot->role : NODEBUS_SLOT_ROLE_UNKNOWN);
	return rate ? rate : 1000;
}

static int spike2_uart_log_nodebus_enabled(const spike2_uart_t *uart)
{
	if (uart && uart->log_nodebus_cached >= 0)
		return uart->log_nodebus_cached != 0;
	const char *value = getenv("KIKI_LOG_NODEBUS");
	return value && value[0] && strcmp(value, "0") != 0;
}

static int queue_bytes_with_sequence_and_source(
	spike2_uart_t *uart, const uint8_t *bytes, size_t length,
	uint64_t response_sequence, uint32_t source_identity)
{
	if (!uart || !bytes || length == 0)
		return 0;
	if (spike2_uart_log_nodebus_enabled(uart))
		kiki_nodebus_record_always("spike2", uart->config.profile ? uart->config.profile->profile_id : NULL,
			"wire", length > SPIKE2_UART_RESPONSE_CAPACITY - uart->response_length ? "response-dropped" : "response",
			source_identity ? (int)(source_identity >> 8) : -1,
			source_identity ? (int)(source_identity & 255) : -1, bytes, length);
	if (length > SPIKE2_UART_RESPONSE_CAPACITY - uart->response_length) {
		uart->dropped_responses++;
		return -1;
	}
	for (size_t index = 0; index < length; index++) {
		size_t tail =
			(uart->response_head + uart->response_length) %
			SPIKE2_UART_RESPONSE_CAPACITY;
		uart->responses[tail] = bytes[index];
		uart->response_sequences[tail] = response_sequence;
		uart->response_source_identities[tail] = source_identity;
		uart->response_length++;
	}
	return 0;
}

static int queue_bytes_with_sequence(
	spike2_uart_t *uart, const uint8_t *bytes, size_t length,
	uint64_t response_sequence)
{
	return queue_bytes_with_sequence_and_source(
		uart, bytes, length, response_sequence, 0);
}

static int queue_bytes(
	spike2_uart_t *uart, const uint8_t *bytes, size_t length)
{
	return queue_bytes_with_sequence(uart, bytes, length, 0);
}

static uint8_t response_checksum(const uint8_t *bytes, size_t length)
{
	unsigned sum = 0;
	for (size_t index = 0; index < length; index++)
		sum += bytes[index];
	return (uint8_t)((256u - (sum & 0xffu)) & 0xffu);
}

static uint64_t request_hash(const uint8_t *bytes, size_t length)
{
	uint64_t hash = UINT64_C(14695981039346656037);
	for (size_t index = 0; index < length; index++) {
		hash ^= bytes[index];
		hash *= UINT64_C(1099511628211);
	}
	return hash;
}

static int is_driver_command(uint8_t command)
{
	return command == 0x40 || command == 0x41 || command == 0x45 ||
	       command == 0x46 || command == 0x4d;
}

static int is_stepper_command(uint8_t command)
{
	return command == 0x31 || command == 0x32 || command == 0x34 ||
	       command == 0x36 || command == 0x33;
}

/* Stepper commands normally go to an SPI stepper board (role SPI_SERVO), but a
 * pin node can run a stepper itself: Jurassic Park LE 1.16.0 sends its T-Rex
 * horizontal stepper's 0x32/0x34/0x38 frames to pin node 9, whose firmware
 * drives PH0/PH1/Enable on its own LP-5/6/7 (manual Motor Reference 1-3). An
 * SPI servo board takes every channel. Any other slot takes only the channels
 * its profile declares stepper feedback, status or position for: the channel
 * is payload[0] for 0x31..0x36 and the opcode for the 0x38..0x3d status
 * reads. Undeclared channels keep the slot's default path. */
static int profile_declares_stepper_channel(
	const machine_profile_t *profile, uint8_t logical_node, uint8_t channel)
{
	if (!profile)
		return 0;
	for (size_t i = 0; profile->stepper_feedback &&
	     i < profile->stepper_feedback_count; i++)
		if (profile->stepper_feedback[i].slot == logical_node &&
		    profile->stepper_feedback[i].stepper_index == channel)
			return 1;
	for (size_t i = 0; profile->stepper_status &&
	     i < profile->stepper_status_count; i++)
		if (profile->stepper_status[i].slot == logical_node &&
		    profile->stepper_status[i].stepper_index == channel)
			return 1;
	for (size_t i = 0; profile->stepper_positions &&
	     i < profile->stepper_position_count; i++)
		if (profile->stepper_positions[i].slot == logical_node &&
		    profile->stepper_positions[i].stepper_index == channel)
			return 1;
	return 0;
}

static int is_stepper_slot(const spike2_uart_t *uart,
	const machine_nodebus_slot_t *slot, uint8_t logical_node,
	const uint8_t *request, size_t request_length)
{
	if (!slot)
		return 0;
	if (slot->role == NODEBUS_SLOT_ROLE_SPI_SERVO)
		return 1;
	uint8_t command = request[2];
	uint8_t channel;
	if (command >= 0x38 && command <= 0x3d)
		channel = (uint8_t)(command - 0x38u);
	else if (request_length > 3)
		channel = request[3];
	else
		return 0;
	return profile_declares_stepper_channel(
		uart->config.profile, logical_node, channel);
}

static int is_motor_command(uint8_t command)
{
	return command >= SPIKE2_OP_MOTOR_CONFIGURE &&
	       command <= SPIKE2_OP_MOTOR_TIMED;
}

static const char *motor_command_name(uint8_t command)
{
	switch (command) {
	case SPIKE2_OP_MOTOR_CONFIGURE:
		return "configure";
	case SPIKE2_OP_MOTOR_STATUS:
		return "status";
	case SPIKE2_OP_MOTOR_HOME:
		return "home";
	case SPIKE2_OP_MOTOR_AWAY:
		return "away";
	case SPIKE2_OP_MOTOR_GO:
		return "go";
	case SPIKE2_OP_MOTOR_STOP:
		return "stop";
	case SPIKE2_OP_MOTOR_UPDATE:
		return "update";
	case SPIKE2_OP_MOTOR_TIMED:
		return "timed drive";
	case 0x31:
		return "stepper move";
	case 0x32:
		return "stepper configure";
	case 0x33:
		return "stepper stop";
	case 0x34:
		return "stepper home";
	case 0x36:
		return "stepper status read";
	default:
		return "unknown";
	}
}

/* Per-slot request census.
 *
 * The devbus tables show what a frame decoded *into*, which makes two very
 * different situations look identical: a board the guest never addresses, and a
 * board whose frames reach the decoder and produce nothing. This separates them.
 * It sits on the one point every addressed frame passes through, ahead of every
 * dispatch gate, and names each (node, command) pair the first time it is seen —
 * so a board that is never named here was never addressed at all.
 *
 * Observe-only, and gated on KIKI_LOG_NODEBUS because this is the UART hot path.
 * First-sight rather than periodic totals, matching log_motor_command_once and
 * log_filtered_coil_once: the question is which frames exist, not how many. */
#define SPIKE2_UART_CENSUS_NODES 128u

static int nodebus_census_enabled(void)
{
	static int cached = -1;
	if (cached < 0) {
		const char *value = getenv("KIKI_LOG_NODEBUS");
		cached = value && value[0] && value[0] != '0';
	}
	return cached;
}

static int summary_should_emit(uint32_t count)
{
	return count == 1 || count == 2 || count == 3 ||
	       count == 5 || count == 10 || count == 20 ||
	       count == 50 || count == 100 || (count % 1000u) == 0;
}

static void summary_timestamp(char destination[32])
{
	time_t seconds;
	long millis;
#ifdef _MSC_VER
	struct timespec now;
	if (timespec_get(&now, TIME_UTC) != TIME_UTC) {
		(void)snprintf(destination, 32, "time?");
		return;
	}
	seconds = (time_t)now.tv_sec;
	millis = (long)(now.tv_nsec / 1000000L);
#else
	struct timeval now;
	if (gettimeofday(&now, NULL) != 0) {
		(void)snprintf(destination, 32, "time?");
		return;
	}
	seconds = (time_t)now.tv_sec;
	millis = (long)(now.tv_usec / 1000L);
#endif
	struct tm local;
#if defined(_WIN32)
	if (localtime_s(&local, &seconds) != 0) {
#else
	if (!localtime_r(&seconds, &local)) {
#endif
		(void)snprintf(destination, 32, "time?");
		return;
	}
	(void)snprintf(
		destination, 32, "%02d:%02d:%02d.%03ld",
		local.tm_hour, local.tm_min, local.tm_sec, millis);
}

#define NODEBUS_SUMMARY_KIND_COUNT 5u

static void nodebus_summary_count(
	unsigned kind_index, const char *kind, uint8_t node,
	uint8_t command, uint8_t inner_length, const char *detail)
{
	if (!nodebus_census_enabled() || node >= 32u ||
	    kind_index >= NODEBUS_SUMMARY_KIND_COUNT)
		return;
	static uint32_t counts[NODEBUS_SUMMARY_KIND_COUNT][32][256];
	uint32_t count = ++counts[kind_index][node][command];
	if (!summary_should_emit(count))
		return;
	char timestamp[32];
	summary_timestamp(timestamp);
	char line[256];
	int written = snprintf(
		line, sizeof(line),
		"%s %s slot=%u inner=0x%02x ilen=%u count=%u%s%s\n",
		timestamp, kind, node, command, inner_length, count,
		detail && detail[0] ? " " : "",
		detail && detail[0] ? detail : "");
	if (written > 0)
		(void)kiki_run_log_write(
			"nodebus_summary.log", line,
			(size_t)written < sizeof(line)
				? (size_t)written : sizeof(line) - 1u);
}

static void log_node_request_census(
	uint8_t node, uint8_t command, uint8_t inner_length)
{
	static uint8_t seen_node[SPIKE2_UART_CENSUS_NODES];
	static uint32_t seen_command[SPIKE2_UART_CENSUS_NODES][8];
	if (!nodebus_census_enabled() || node >= SPIKE2_UART_CENSUS_NODES)
		return;
	uint32_t *word = &seen_command[node][command >> 5];
	uint32_t bit = (uint32_t)1u << (command & 0x1fu);
	if (*word & bit)
		return;
	*word |= bit;
	const int first_for_node = !seen_node[node];
	seen_node[node] = 1;
	kiki_run_log_fprintf(
		stderr, "nodebus_bridge.log",
		"[nodebus] [census] node=%u cmd=0x%02x inner_len=%u%s\n",
		node, command, inner_length,
		first_for_node ? "  <-- first frame ever addressed to this node" : "");
}

/* Log the first of each motor opcode unconditionally so a title's supported or
 * still-unverified traffic cannot be missed on a run nobody instrumented, and
 * keep the rest to the counters. */
static void log_motor_command_once(
	const spike2_uart_motor_command_entry_t *entry, uint8_t command)
{
	char hex[3u * SPIKE2_UART_DRIVER_REQUEST_CAPTURE + 1u];
	size_t used = 0;
	hex[0] = '\0';
	for (uint32_t item = 0; item < entry->captured_length &&
	     used + 3u < sizeof(hex); item++) {
		int written = snprintf(
			hex + used, sizeof(hex) - used, "%s%02x",
			item ? " " : "", entry->raw[item]);
		if (written < 0)
			break;
		used += (size_t)written;
	}
	kiki_run_log_fprintf(
		stderr, "nodebus_bridge.log",
		"[nodebus] [motor] observed motor-block frame on Spike 2: "
		"cmd=0x%02x (%s) node=%u logical_node=%u inner_len=%u "
		"motor?=%u target?=%u decoded=%u bytes=[%s] "
		"(first of this opcode; further frames counted only)\n",
		command, motor_command_name(command), entry->node,
		entry->logical_node, entry->inner_length, entry->motor_index,
		entry->target, entry->decoded, hex);
}

/* KIKI_TRACE_MOTOR=1 logs every motor-block frame except Status polls
 * (=2 includes them), with its motor selector and raw bytes. The always-on
 * observation keeps only the first frame per opcode, which cannot tell a
 * title's two motors apart (Batman 66: turntable and crane share node 9).
 * Stepper frames on a stepper slot use the same switch, with the stepper
 * channel as the selector. */
static void log_motor_command_traced(
	const uint8_t *request, size_t request_length, uint8_t node,
	uint8_t logical_node, uint8_t command)
{
	static int level = -1;
	if (level < 0) {
		const char *value = kiki_diagnostic_getenv("KIKI_TRACE_MOTOR");
		level = value && value[0] ? atoi(value) : 0;
	}
	if (level <= 0 || (command == SPIKE2_OP_MOTOR_STATUS && level < 2))
		return;
	char hex[3u * 32u + 1u];
	size_t used = 0;
	hex[0] = '\0';
	for (size_t item = 0; item < request_length && item < 32u &&
	     used + 3u < sizeof(hex); item++) {
		int written = snprintf(
			hex + used, sizeof(hex) - used, "%s%02x",
			item ? " " : "", request[item]);
		if (written < 0)
			break;
		used += (size_t)written;
	}
	kiki_run_log_fprintf(
		stderr, "nodebus_bridge.log",
		"[motor_trace] cmd=0x%02x (%s) node=%u logical_node=%u motor=%u "
		"bytes=[%s]\n",
		command, motor_command_name(command), node, logical_node,
		request_length > 3u ? request[3] : 0xffu, hex);
}

/* Records count and first-frame diagnostics only. The stricter decoder below
 * separately owns replies and actuation for the verified opcode subset. */
static void handle_motor_command(
	spike2_uart_t *uart,
	const uint8_t *request,
	size_t request_length,
	uint8_t node,
	uint8_t logical_node,
	uint8_t inner_length,
	uint8_t command,
	uint64_t write_sequence)
{
	uart->motor_command_total++;
	log_motor_command_traced(
		request, request_length, node, logical_node, command);
	/* len counts command + payload + checksum, so a frame carrying a motor
	 * selector needs at least three. Anything shorter is recorded as malformed
	 * rather than read, since the layout is unconfirmed to begin with. */
	int decoded = inner_length >= 3u &&
		(size_t)inner_length + 2u <= request_length;
	if (!decoded)
		uart->motor_malformed_commands++;

	spike2_uart_motor_command_entry_t *entry =
		&uart->motor_commands[command - SPIKE2_OP_MOTOR_CONFIGURE];
	if (entry->count++ != 0)
		return;

	entry->first_write_sequence = write_sequence;
	entry->request_length = request_length > UINT32_MAX
		? UINT32_MAX : (uint32_t)request_length;
	entry->captured_length = request_length < sizeof(entry->raw)
		? (uint32_t)request_length : (uint32_t)sizeof(entry->raw);
	entry->node = node;
	entry->logical_node = logical_node;
	entry->inner_length = inner_length;
	entry->decoded = (uint8_t)decoded;
	if (decoded) {
		entry->motor_index = request[3];
		if (inner_length >= 5u)
			entry->target = (uint16_t)((uint16_t)request[4] |
				((uint16_t)request[5] << 8));
	}
	memcpy(entry->raw, request, entry->captured_length);
	log_motor_command_once(entry, command);
}

static void handle_stepper_command(
	spike2_uart_t *uart,
	const uint8_t *request,
	size_t request_length,
	uint8_t node,
	uint8_t inner_length,
	uint8_t command)
{
	/* len counts command + payload + checksum. Motion/stop/home commands
	 * carry the stepper channel in payload[0]; move carries a signed 16-bit LE
	 * delta in payload[1..2]. Configuration and enable remain no-ops. */
	if (inner_length < 3 || (size_t)inner_length + 3u > request_length)
		return;
	uint8_t stepper_index = request[3];
	if (command == 0x33) {
		if (uart->config.stepper_stop)
			uart->config.stepper_stop(
				uart->config.callback_user, node, stepper_index);
		return;
	}
	if (command == 0x34) {
		if (uart->config.stepper_home)
			uart->config.stepper_home(
				uart->config.callback_user, node, stepper_index);
		return;
	}
	if (command != 0x31 || inner_length < 5)
		return;

	const machine_nodebus_slot_t *slot =
		find_wire_slot(uart, request[0] & 0x3fu);
	uint8_t v1, v2, v3, image_id;
	firmware_version_for_slot(
		uart, slot, node, &v1, &v2, &v3, &image_id);
	/* TMC5041 1.37.0 (D&D LE 1.10.0), handler 0x19d0: exactly
	 * [ch][s16 delta][u32 speed][u32 accel][u32 decel][u16 unused].
	 * Pinnode's shorter form is verified by Jurassic Park LE 1.16.0,
	 * builder 0x59b680: the three rates and decel-start are all u16.
	 * Older profiles lack an image id; for those, discriminate only these
	 * two complete layouts by length without claiming a board identity. */
	int wide_rates = inner_length == 0x13u;
	int known_layout = image_id == 13u || image_id == 1u || image_id == 0u;
	if ((image_id == 13u && !wide_rates) ||
	    (image_id == 1u && inner_length != 0x0du) ||
	    (image_id == 0u && !wide_rates && inner_length != 0x0du))
		return;
	int16_t step_delta = (int16_t)(
		(uint16_t)request[4] | ((uint16_t)request[5] << 8));
	if (known_layout && uart->config.stepper_move_ramp) {
		uint32_t rates[3];
		size_t width = wide_rates ? 4u : 2u;
		for (size_t index = 0; index < 3u; index++) {
			const uint8_t *bytes = request + 6u + index * width;
			rates[index] = (uint32_t)bytes[0] |
				((uint32_t)bytes[1] << 8);
			if (wide_rates)
				rates[index] |= ((uint32_t)bytes[2] << 16) |
					((uint32_t)bytes[3] << 24);
		}
		uart->config.stepper_move_ramp(
			uart->config.callback_user, node, stepper_index, step_delta,
			rates[0], rates[1], rates[2]);
		return;
	}
	/* Other identified families retain their existing qualified delta path;
	 * their rate layout and scaling have not been established here. */
	if (uart->config.stepper_move)
		uart->config.stepper_move(
			uart->config.callback_user, node, stepper_index, step_delta);
}

static void record_driver_command(
	spike2_uart_t *uart,
	const uint8_t *request,
	size_t request_length,
	uint8_t node,
	uint8_t command,
	uint64_t write_sequence,
	const spike2_uart_write_context_t *context,
	int decode_result)
{
	uint64_t sequence = ++uart->driver_command_sequence;
	spike2_uart_driver_command_entry_t *entry =
		&uart->driver_commands[uart->driver_command_write_index];
	memset(entry, 0, sizeof(*entry));
	entry->sequence = sequence;
	entry->write_sequence = write_sequence;
	entry->request_hash = request_hash(request, request_length);
	entry->request_length = request_length > UINT32_MAX
		? UINT32_MAX : (uint32_t)request_length;
	entry->captured_length = request_length < sizeof(entry->request)
		? (uint32_t)request_length : (uint32_t)sizeof(entry->request);
	entry->decode_result = decode_result;
	entry->node = node;
	entry->command = command;
	if (context) {
		entry->syscall_sequence = context->syscall_sequence;
		entry->tid = context->tid;
		entry->syscall_number = context->syscall_number;
		entry->pc = context->pc;
	}
	memcpy(entry->request, request, entry->captured_length);
	uart->driver_command_write_index =
		(uart->driver_command_write_index + 1u) %
		SPIKE2_UART_DRIVER_COMMAND_CAPACITY;
	if (uart->driver_command_count < SPIKE2_UART_DRIVER_COMMAND_CAPACITY)
		uart->driver_command_count++;
}

static size_t build_node_reply(
	uint8_t response[SPIKE2_UART_NODE_WIRE_RESPONSE_CAPACITY],
	const uint8_t *body,
	size_t body_length,
	uint8_t response_size)
{
	/* Original D&D LE 1.10.0 exchange and netbridge 0.5.0 both use the
	 * requested count INCLUDING one board checksum and one bridge status. */
	if (response_size < 2 ||
	    response_size > SPIKE2_UART_NODE_LOGICAL_RESPONSE_CAPACITY)
		return 0;
	size_t wire_length = response_size;
	size_t payload_length = wire_length - 2u;
	memset(response, 0, wire_length);
	if (body && body_length) {
		size_t copy_length =
			body_length < payload_length ? body_length : payload_length;
		memcpy(response, body, copy_length);
	}
	response[payload_length] = response_checksum(response, payload_length);
	return wire_length;
}

static int should_track_reply(
	const spike2_uart_t *uart, uint8_t node, uint8_t command)
{
	if (uart && uart->config.reply_trace_enabled)
		return uart->config.reply_trace_node == node &&
		       uart->config.reply_trace_command == command;
	return command == 0x11;
}

static uint32_t response_source_identity(uint8_t node, uint8_t command)
{
	return ((uint32_t)node << 8u) | command;
}

static void queue_tracked_reply(
	spike2_uart_t *uart,
	const uint8_t *response,
	size_t length,
	uint8_t node,
	uint8_t command,
	uint64_t input_scan_sequence)
{
	if (!uart || !response || length == 0)
		return;
	if (!should_track_reply(uart, node, command)) {
		/* A filtered run must retain the selected reply through high-rate input
		 * scans. Tag other addressed replies as deliberately ignored so reads
		 * and flushes do not become false untracked-consumption failures. */
		if (uart->config.reply_trace_enabled)
			(void)queue_bytes_with_sequence_and_source(
				uart, response, length,
				SPIKE2_UART_RESPONSE_SEQUENCE_IGNORED,
				response_source_identity(node, command));
		else
			(void)queue_bytes(uart, response, length);
		return;
	}
	uint64_t sequence = ++uart->input_response_sequence;
	spike2_uart_input_response_entry_t *entry =
		&uart->input_responses[uart->input_response_write_index];
	memset(entry, 0, sizeof(*entry));
	entry->sequence = sequence;
	entry->write_sequence = uart->active_write_sequence;
	entry->input_scan_sequence = input_scan_sequence;
	entry->request_hash = uart->active_request_hash;
	entry->request_length = uart->active_request_length;
	entry->pending_before = uart->response_length > UINT32_MAX
		? UINT32_MAX : (uint32_t)uart->response_length;
	entry->node = node;
	entry->command = command;
	if (uart->active_write_context_valid) {
		entry->write_syscall_sequence =
			uart->active_write_context.syscall_sequence;
		entry->write_tid = uart->active_write_context.tid;
		entry->write_syscall_number = uart->active_write_context.syscall_number;
		entry->write_pc = uart->active_write_context.pc;
	}
	entry->response_length = length > UINT32_MAX
		? UINT32_MAX : (uint32_t)length;
	entry->captured_length = length < sizeof(entry->response)
		? (uint32_t)length : (uint32_t)sizeof(entry->response);
	memcpy(entry->response, response, entry->captured_length);
	entry->queue_result = queue_bytes_with_sequence_and_source(
		uart, response, length, sequence,
		response_source_identity(node, command));
	entry->pending_after = uart->response_length > UINT32_MAX
		? UINT32_MAX : (uint32_t)uart->response_length;
	uart->input_response_write_index =
		(uart->input_response_write_index + 1u) %
		SPIKE2_UART_INPUT_RESPONSE_CAPACITY;
	if (uart->input_response_count < SPIKE2_UART_INPUT_RESPONSE_CAPACITY)
		uart->input_response_count++;
}

/* netbridge 0.5.0, 0x546: report the low byte, suppress unsolicited-data
 * bit 3, summarize upper faults in bit 1, then clear only timeout bit 2. */
static uint8_t take_bridge_status(spike2_uart_t *uart)
{
	uart->bridge_status &= ~UINT32_C(8);
	if (uart->bridge_status & ~UINT32_C(255))
		uart->bridge_status |= 2u;
	uint8_t status = (uint8_t)uart->bridge_status;
	uart->bridge_status &= ~UINT32_C(4);
	return status;
}

static void queue_node_reply(
	spike2_uart_t *uart,
	const uint8_t *body,
	size_t body_length,
	uint8_t response_size,
	uint8_t node,
	uint8_t command,
	uint64_t input_scan_sequence)
{
	uint8_t response[SPIKE2_UART_NODE_WIRE_RESPONSE_CAPACITY];
	size_t length = build_node_reply(
		response, body, body_length, response_size);
	if (length != 0) {
		response[length - 1u] = take_bridge_status(uart);
		queue_tracked_reply(
			uart, response, length, node, command, input_scan_sequence);
	}
	if (length != 0)
		nodebus_summary_count(
			1, "resp", node, command, uart->active_inner_length,
			"spike2_synth");
}

#define SPIKE2_MOTOR_STATUS_MOVING 0x0001u
#define SPIKE2_MOTOR_STATUS_READY 0x0008u

static spike2_uart_motor_slot_t *spike2_motor_slot(
	spike2_uart_t *uart, uint8_t node, uint8_t motor, int allocate)
{
	spike2_uart_motor_slot_t *unused = NULL;
	for (uint32_t index = 0; index < SPIKE2_UART_MOTOR_SLOT_COUNT; index++) {
		spike2_uart_motor_slot_t *slot = &uart->motor_slots[index];
		if (slot->used && slot->node == node && slot->motor == motor)
			return slot;
		if (!slot->used && !unused)
			unused = slot;
	}
	if (!allocate || !unused)
		return NULL;
	memset(unused, 0, sizeof(*unused));
	unused->used = 1u;
	unused->node = node;
	unused->motor = motor;
	return unused;
}

/* Home/Away's first payload byte is a real motor-speed value, not an
 * unverified "arg": the decrypted pinnode node-firmware (see
 * docs/platforms/spike2/hardware/custom-node-boards.md's firmware-decode
 * note) stores it verbatim into the per-motor state record it names "speed".
 * SPIKE2_MOTOR_SPEED_MAX anchors the pre-existing 64-tick baseline to the
 * highest speed value seen on real Black Knight: Sword of Rage LE wire
 * captures (0x5a/90, the Flail Hurry-up's fast Home). What is NOT verified is
 * the exact speed-to-time conversion: Kiki's motor pacing is already a
 * synthetic abstraction of real-world timing, not a calibrated millisecond
 * model, so SPIKE2_MOTOR_NOMINAL_TICK_MS (a reasonable approximation of the
 * ~50ms Status-poll cadence observed across every real capture this session)
 * is a monotonic approximation, not a measured constant. Without a measured
 * pacing row Go is paced at SPIKE2_MOTOR_SPEED_MAX. A profile that has one
 * (machine_profile_t.motor_block_pacing) replaces this synthetic rate with
 * the motor's rated speed; see spike2_motor_full_range_ms(). */
#define SPIKE2_MOTOR_SPEED_MAX 90u
#define SPIKE2_MOTOR_POLLS_AT_MAX_SPEED 64u
#define SPIKE2_MOTOR_NOMINAL_TICK_MS 50u
/* A measured pacing row (machine_profile_t.motor_block_pacing) reads the
 * speed byte as power out of 255. */
#define SPIKE2_MOTOR_POWER_FULL 255u
#define SPIKE2_MOTOR_PACED_RANGE_MS_MAX 60000u
/* Position is interpolated from real elapsed time (spike2_uart_t.now_ms), not
 * from how many times this is called: a real Black Knight: Sword of Rage LE
 * capture (2026-09-04) showed the game send Home/Away and poll Status exactly
 * once, then never again -- a real DC motor needs no further commands to
 * keep running. spike2_uart_motor_tick() calls this from a host-driven tick
 * so position keeps advancing (and motor_event keeps firing) even without
 * further wire traffic; the Status case below also calls it so a wire reply
 * reflects the same interpolated value. Only acts once AWAIT_COMPLETE -- the
 * first Status poll still just opens that gate without moving, preserving the
 * "reports MOVING before COMPLETE" wire contract other titles' captures
 * already pin. Returns nonzero if current_position changed.
 *
 * slot->continuous (Away's "keep spinning" mode) wraps the result into
 * [0, 100) instead of counting up toward a fixed target forever: an
 * unbounded raw position was tried first, but it meant Home -- which always
 * targets absolute 0 -- had to cross however far Away had climbed, taking
 * proportionally longer (minutes, not seconds) the longer Away had been
 * running, observed live (2026-09-04). Wrapping keeps every command's
 * distance-to-travel bounded to at most 100, matching the pacing this whole
 * model was calibrated around, while Away still spins for as long as nothing
 * stops it -- it just never reports a raw position outside 0-99, the same
 * range Home/Go/Status always assumed.
 *
 * starts_at_command (a motor with a measured pacing row) also moves while the
 * move still awaits its first Status poll: a real motor starts when the frame
 * arrives. Black Knight: Sword of Rage Pro 1.19.0 sends its slow Away/Home
 * (speed 0x20, ticks 0) and then polls nothing for ~0.55 s until Stop + Go
 * (cab trace, 2026-11-27), so the gate froze the spinning flail. Such a move
 * that arrives keeps AWAIT_MOVING, so the first Status still reports MOVING
 * once before COMPLETE. */
static int spike2_motor_interpolate(
	spike2_uart_motor_slot_t *slot, uint64_t now_ms, int starts_at_command)
{
	int awaiting_first_poll = slot->phase == SPIKE2_MOTOR_PHASE_AWAIT_MOVING;
	if (slot->phase != SPIKE2_MOTOR_PHASE_AWAIT_COMPLETE &&
	    !(awaiting_first_poll && starts_at_command))
		return 0;
	int16_t position_before = slot->current_position;
	uint64_t elapsed_ms = now_ms > slot->move_started_ms
		? now_ms - slot->move_started_ms : 0u;
	uint32_t full_range_ms =
		slot->full_range_ms ? slot->full_range_ms : 1u;
	/* velocity is a function of commanded speed alone (full_range_ms), not
	 * of this move's distance -- matching a real motor's constant speed. */
	int64_t traveled = ((int64_t)elapsed_ms * 100) / (int64_t)full_range_ms;
	if (slot->continuous) {
		int64_t wrapped = ((int64_t)slot->move_started_position + traveled) % 100;
		if (wrapped < 0)
			wrapped += 100;
		slot->current_position = (int16_t)wrapped;
		return slot->current_position != position_before;
	}
	int32_t target = slot->target_position;
	int32_t start = slot->move_started_position;
	int32_t total_distance = target - start;
	if (total_distance == 0) {
		if (!awaiting_first_poll)
			slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
		return slot->current_position != position_before;
	}
	int32_t abs_distance =
		total_distance < 0 ? -total_distance : total_distance;
	if (traveled >= abs_distance) {
		slot->current_position = (int16_t)target;
		if (!awaiting_first_poll)
			slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
	} else {
		int32_t signed_traveled = total_distance < 0
			? -(int32_t)traveled : (int32_t)traveled;
		slot->current_position = (int16_t)(start + signed_traveled);
	}
	return slot->current_position != position_before;
}

/* The profile's measured pacing row for this motor, if it has one
 * (machine_profile_t.motor_block_pacing). */
static const machine_motor_block_pacing_t *spike2_motor_pacing(
	const spike2_uart_t *uart, const spike2_uart_motor_slot_t *slot)
{
	const machine_profile_t *profile = uart->config.profile;
	if (!profile || !profile->motor_block_pacing)
		return NULL;
	for (size_t index = 0; index < profile->motor_block_pacing_count; index++) {
		const machine_motor_block_pacing_t *row =
			&profile->motor_block_pacing[index];
		if (row->slot == slot->node && row->motor == slot->motor &&
		    row->full_power_range_ms >= 1u &&
		    row->full_power_range_ms <= SPIKE2_MOTOR_PACED_RANGE_MS_MAX)
			return row;
	}
	return NULL;
}

/* Milliseconds to cross the 100-unit position range at this frame's speed
 * (power) byte. A measured row scales the motor's rated full-power time by
 * 255 / power. Without one, the synthetic model keeps its historical pacing,
 * capped at SPIKE2_MOTOR_SPEED_MAX. 0 means full speed in both. */
static uint32_t spike2_motor_full_range_ms(
	const spike2_uart_t *uart, const spike2_uart_motor_slot_t *slot,
	uint8_t speed)
{
	const machine_motor_block_pacing_t *pacing = spike2_motor_pacing(uart, slot);
	if (pacing) {
		uint32_t power = speed == 0u ? SPIKE2_MOTOR_POWER_FULL : speed;
		return ((uint32_t)pacing->full_power_range_ms *
			SPIKE2_MOTOR_POWER_FULL + power - 1u) / power;
	}
	uint32_t effective_speed = speed == 0u ? SPIKE2_MOTOR_SPEED_MAX : speed;
	if (effective_speed > SPIKE2_MOTOR_SPEED_MAX)
		effective_speed = SPIKE2_MOTOR_SPEED_MAX;
	uint32_t polls = (SPIKE2_MOTOR_POLLS_AT_MAX_SPEED * SPIKE2_MOTOR_SPEED_MAX +
		effective_speed - 1u) / effective_speed;
	return polls * SPIKE2_MOTOR_NOMINAL_TICK_MS;
}

static void spike2_motor_schedule(
	spike2_uart_motor_slot_t *slot, int16_t target, int force_motion,
	uint32_t full_range_ms, uint64_t now_ms, int continuous)
{
	slot->target_position = target;
	slot->move_started_position = slot->current_position;
	slot->move_started_ms = now_ms;
	slot->full_range_ms = full_range_ms;
	slot->continuous = (uint8_t)continuous;
	slot->phase = (force_motion || continuous || target != slot->current_position)
		? SPIKE2_MOTOR_PHASE_AWAIT_MOVING : SPIKE2_MOTOR_PHASE_IDLE;
}

/* A Configure switch byte names a switch only with 0x40 set (firmware 0x40e0
 * returns "no reference" otherwise). */
#define SPIKE2_MOTOR_SWITCH_NAMED(ref) (((ref) & 0x40u) != 0u)

/* Spinner model: a free-spinning motor-block motor whose position optos the
 * runtime owns (machine_motor_block_pacing_t with opto_count > 0). It follows
 * the pinnode 1.33.0 motor handlers as run under emulation from the Black
 * Knight: Sword of Rage Pro 1.19.0 image (pinnode-LPC1313-1_33_0, decoded
 * sha256 37890e32...aecae; Configure 0x516c, Home 0x5238, Away 0x5304, Go
 * 0x5578, Stop 0x5784, Status 0x61e4, service 0x57ac):
 * - Configure stops the motor and clears the status word. Its byte 6 names
 *   a watchdog switch: each closing of it reloads the move countdown.
 * - Home / Away spin at constant power until Stop, Configure or the next
 *   move; ticks (node clock) is the countdown, 0 = none.
 * - Go to 0x40 | bit spins in byte 9's direction (bit 2 = Home side) until
 *   that switch closes (0x0020), or until its ticks budget runs out (0x0040).
 *   A Go whose switch is already closed reports 0x0020 without moving; a
 *   target without 0x40 is rejected (0x0100).
 * - Status reports the last switch a Go reached, then the status bits:
 *   0x0001 driving, 0x0002 on the Home side. The firmware never sets
 *   0x0008 for this motor.
 * The flag's angles are a profile declaration, not firmware data. */
#define SPIKE2_SPINNER_DRIVING 0x0001u
#define SPIKE2_SPINNER_HOME_SIDE 0x0002u
#define SPIKE2_SPINNER_REACHED 0x0020u
#define SPIKE2_SPINNER_EXPIRED 0x0040u
#define SPIKE2_SPINNER_REJECTED 0x0100u
#define SPIKE2_SPINNER_STOP_KEEPS 0xfe3fu
#define SPIKE2_PINNODE_TICK_HZ 1280u

static const machine_motor_block_pacing_t *spike2_spinner_row(
	const spike2_uart_t *uart, const spike2_uart_motor_slot_t *slot)
{
	const machine_motor_block_pacing_t *row = spike2_motor_pacing(uart, slot);
	if (!row || row->opto_count == 0u ||
	    row->opto_count > MACHINE_MOTOR_PACED_OPTO_MAX ||
	    row->flag_tabs == 0u || row->flag_tabs > 4u ||
	    row->flag_half_width == 0u || row->flag_half_width > 10u)
		return NULL;
	for (uint8_t opto = 0; opto < row->opto_count; opto++)
		if (row->opto_centres[opto] >= 100u)
			return NULL;
	return row;
}

static int32_t spike2_spinner_wrap(int32_t position)
{
	position %= 100;
	return position < 0 ? position + 100 : position;
}

/* Whether opto reads closed with the flag at position; centre receives the
 * tab centre it sees. */
static int spike2_spinner_opto_closed(
	const machine_motor_block_pacing_t *row, uint8_t opto, int32_t position,
	int16_t *centre)
{
	int32_t spacing = 100 / (int32_t)row->flag_tabs;
	for (int32_t tab = 0; tab < (int32_t)row->flag_tabs; tab++) {
		int32_t tab_centre =
			spike2_spinner_wrap((int32_t)row->opto_centres[opto] + tab * spacing);
		int32_t distance = position - tab_centre;
		if (distance < 0)
			distance = -distance;
		if (distance > 50)
			distance = 100 - distance;
		if (distance <= (int32_t)row->flag_half_width) {
			if (centre)
				*centre = (int16_t)tab_centre;
			return 1;
		}
	}
	return 0;
}

static int spike2_spinner_opto_for_ref(
	const machine_motor_block_pacing_t *row, uint8_t ref)
{
	if (!SPIKE2_MOTOR_SWITCH_NAMED(ref))
		return -1;
	for (uint8_t opto = 0; opto < row->opto_count; opto++)
		if (row->opto_bits[opto] == (ref & 0x3fu))
			return opto;
	return -1;
}

static uint32_t spike2_spinner_ticks_to_ms(uint16_t ticks)
{
	return ((uint32_t)ticks * 1000u + SPIKE2_PINNODE_TICK_HZ - 1u) /
		SPIKE2_PINNODE_TICK_HZ;
}

/* Turns the flag to now_ms one unit at a time, so a Go stops on the first unit
 * where its opto closes and the watchdog sees every closing. An arriving Go
 * leaves the flag on that tab's centre. Returns nonzero if the position moved. */
static int spike2_spinner_advance(
	spike2_uart_motor_slot_t *slot, const machine_motor_block_pacing_t *row,
	uint64_t now_ms)
{
	if (slot->phase == SPIKE2_MOTOR_PHASE_IDLE)
		return 0;
	int16_t position_before = slot->current_position;
	uint32_t range_ms = slot->full_range_ms ? slot->full_range_ms : 1u;
	uint64_t elapsed_ms = now_ms > slot->move_started_ms
		? now_ms - slot->move_started_ms : 0u;
	uint64_t due_units = elapsed_ms * 100u / range_ms;
	int target_opto = spike2_spinner_opto_for_ref(row, slot->sw_target_ref);
	int watchdog_opto = spike2_spinner_opto_for_ref(row, slot->watchdog_ref);
	while (slot->spin_units < due_units) {
		int32_t previous = slot->current_position;
		slot->spin_units++;
		int32_t position = spike2_spinner_wrap(slot->move_started_position +
			(int32_t)slot->move_drive * (int32_t)slot->spin_units);
		slot->current_position = (int16_t)position;
		if (watchdog_opto >= 0 && slot->watchdog_reload_ms &&
		    spike2_spinner_opto_closed(row, (uint8_t)watchdog_opto, position, NULL) &&
		    !spike2_spinner_opto_closed(row, (uint8_t)watchdog_opto, previous, NULL))
			slot->watchdog_ms = slot->move_started_ms +
				(uint64_t)slot->spin_units * range_ms / 100u +
				slot->watchdog_reload_ms;
		int16_t centre = 0;
		if (target_opto >= 0 &&
		    spike2_spinner_opto_closed(row, (uint8_t)target_opto, position, &centre)) {
			slot->current_position = centre;
			slot->sw_last = row->opto_bits[target_opto];
			slot->result |= SPIKE2_SPINNER_REACHED;
			slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
			break;
		}
	}
	if (slot->phase != SPIKE2_MOTOR_PHASE_IDLE && slot->watchdog_ms &&
	    now_ms >= slot->watchdog_ms) {
		slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
		slot->result |= SPIKE2_SPINNER_EXPIRED;
	}
	return slot->current_position != position_before;
}

static void spike2_spinner_halt(
	spike2_uart_motor_slot_t *slot, const machine_motor_block_pacing_t *row,
	uint64_t now_ms)
{
	(void)spike2_spinner_advance(slot, row, now_ms);
	slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
	slot->watchdog_ms = 0u;
	slot->watchdog_reload_ms = 0u;
}

/* drive: +1 Away side (counts up), -1 Home side. target_ref 0 spins until
 * stopped. ticks: the countdown in node-clock ticks, 0 = none. */
static void spike2_spinner_start(
	spike2_uart_t *uart, spike2_uart_motor_slot_t *slot,
	const machine_motor_block_pacing_t *row, int8_t drive, uint8_t power,
	uint16_t ticks, uint8_t target_ref)
{
	spike2_spinner_halt(slot, row, uart->now_ms);
	slot->result &= (uint16_t)~(SPIKE2_SPINNER_REACHED | SPIKE2_SPINNER_EXPIRED |
		SPIKE2_SPINNER_REJECTED);
	slot->move_drive = drive;
	slot->move_started_position = slot->current_position;
	slot->move_started_ms = uart->now_ms;
	slot->spin_units = 0u;
	slot->full_range_ms = spike2_motor_full_range_ms(uart, slot, power);
	slot->sw_target_ref = target_ref;
	/* Armed by the next host tick, never from the stale now_ms a command
	 * finds (see spike2_motor_switch_service()). */
	slot->watchdog_reload_ms = ticks ? spike2_spinner_ticks_to_ms(ticks) : 0u;
	slot->watchdog_ms = 0u;
	slot->phase = SPIKE2_MOTOR_PHASE_AWAIT_COMPLETE;
}

static uint16_t spike2_spinner_status(const spike2_uart_motor_slot_t *slot)
{
	uint16_t status = slot->result;
	if (slot->phase != SPIKE2_MOTOR_PHASE_IDLE) {
		status |= SPIKE2_SPINNER_DRIVING;
		if (slot->move_drive < 0)
			status |= SPIKE2_SPINNER_HOME_SIDE;
	}
	return status;
}

/* Host tick: arm the countdown, turn the flag, publish its angle to the host
 * and its opto levels to the game's switch inputs. */
static void spike2_spinner_service(
	spike2_uart_t *uart, spike2_uart_motor_slot_t *slot)
{
	const machine_motor_block_pacing_t *row = spike2_spinner_row(uart, slot);
	if (!row)
		return;
	if (slot->phase != SPIKE2_MOTOR_PHASE_IDLE && slot->watchdog_reload_ms &&
	    !slot->watchdog_ms)
		slot->watchdog_ms = uart->now_ms + slot->watchdog_reload_ms;
	if (spike2_spinner_advance(slot, row, uart->now_ms) &&
	    uart->config.motor_event)
		uart->config.motor_event(uart->config.callback_user, slot->node,
			slot->motor, slot->current_position);
	if (!uart->config.set_switch)
		return;
	uint8_t levels = 0u;
	for (uint8_t opto = 0; opto < row->opto_count; opto++)
		if (spike2_spinner_opto_closed(row, opto, slot->current_position, NULL))
			levels |= (uint8_t)(1u << opto);
	int all_applied = 1;
	for (uint8_t opto = 0; opto < row->opto_count; opto++) {
		uint8_t mask = (uint8_t)(1u << opto);
		if (slot->opto_published_valid &&
		    (slot->opto_published & mask) == (levels & mask))
			continue;
		int applied = uart->config.set_switch(uart->config.callback_user,
			slot->node, row->opto_bits[opto], (levels & mask) != 0);
		if (applied > 0) {
			all_applied = 0;
			continue;
		}
		/* Applied, or never applicable: either way stop re-sending it. */
		slot->opto_published = (uint8_t)((slot->opto_published & ~mask) |
			(levels & mask));
	}
	if (all_applied)
		slot->opto_published_valid = 1u;
}

/* Result bits a switch-targeted slot latches into its Status word (see
 * spike2_uart_motor_slot_t.result for how a game reads them). */
#define SPIKE2_MOTOR_SWITCH_RESULT_HOME 0x0008u
#define SPIKE2_MOTOR_SWITCH_RESULT_AWAY 0x0010u
#define SPIKE2_MOTOR_SWITCH_RESULT_TARGET 0x0020u
#define SPIKE2_MOTOR_SWITCH_RESULT_FAILED 0x0040u

/* Switch-targeted motors (machine_profile_t.motor_block_switch_targets). The
 * node board runs the H-bridge toward a target switch and stops when it
 * reaches the reference's arrival level. The host models the mech and owns
 * those switches, so the runtime tracks the board's drive and publishes that
 * direction (+1 toward the away switch, -1 toward home, 0 stopped) as the
 * motor output. The motor's position switches are the node-local bits from
 * home to away inclusive (Batman 66: crane 9-SW-13..9-SW-8, turntable
 * 9-SW-2..9-SW-4), unless the profile declares the motor's own set in
 * machine_profile_t.motor_block_positions (Elvira's House of Horrors LE
 * 1.13.0 crypt: 9-SW-9, 9-SW-10, 9-SW-3). */
static const machine_motor_block_positions_t *spike2_motor_declared_positions(
	const spike2_uart_t *uart, const spike2_uart_motor_slot_t *slot)
{
	const machine_profile_t *profile = uart->config.profile;
	if (!profile || !profile->motor_block_positions)
		return NULL;
	for (size_t index = 0; index < profile->motor_block_position_count; index++) {
		const machine_motor_block_positions_t *row =
			&profile->motor_block_positions[index];
		if (row->slot == slot->node && row->motor == slot->motor &&
		    row->position_count >= 2u &&
		    row->position_count <= MACHINE_MOTOR_POSITION_MAX)
			return row;
	}
	return NULL;
}

static int spike2_motor_switch_in_run(
	const spike2_uart_t *uart, const spike2_uart_motor_slot_t *slot, uint8_t bit)
{
	const machine_motor_block_positions_t *declared =
		spike2_motor_declared_positions(uart, slot);
	if (declared) {
		for (uint8_t index = 0; index < declared->position_count; index++)
			if (declared->position_bits[index] == bit)
				return 1;
		return 0;
	}
	if (!SPIKE2_MOTOR_SWITCH_NAMED(slot->sw_home_ref) ||
	    !SPIKE2_MOTOR_SWITCH_NAMED(slot->sw_away_ref))
		return (SPIKE2_MOTOR_SWITCH_NAMED(slot->sw_home_ref) &&
				bit == slot->sw_home) ||
			(SPIKE2_MOTOR_SWITCH_NAMED(slot->sw_away_ref) &&
				bit == slot->sw_away);
	uint8_t low = slot->sw_home < slot->sw_away ? slot->sw_home : slot->sw_away;
	uint8_t high = slot->sw_home < slot->sw_away ? slot->sw_away : slot->sw_home;
	return bit >= low && bit <= high;
}

static int spike2_motor_switch_closed(
	spike2_uart_t *uart, const spike2_uart_motor_slot_t *slot, uint8_t bit)
{
	return uart->config.switch_closed &&
		uart->config.switch_closed(
			uart->config.callback_user, slot->node, bit) > 0;
}

/* Whether a switch reference's arrival condition holds: bit 7 clear arrives
 * when the switch closes, set when it opens (raw level 1). An unreadable
 * switch never satisfies either. */
static int spike2_motor_switch_at(
	spike2_uart_t *uart, const spike2_uart_motor_slot_t *slot, uint8_t ref)
{
	if (!SPIKE2_MOTOR_SWITCH_NAMED(ref) || !uart->config.switch_closed)
		return 0;
	int closed = uart->config.switch_closed(
		uart->config.callback_user, slot->node, (uint8_t)(ref & 0x3fu));
	if (closed < 0)
		return 0;
	return (ref & 0x80u) ? closed == 0 : closed > 0;
}

static void spike2_motor_publish_drive(
	spike2_uart_t *uart, spike2_uart_motor_slot_t *slot, int8_t drive)
{
	if (slot->drive == drive)
		return;
	slot->drive = drive;
	if (uart->config.motor_event)
		uart->config.motor_event(
			uart->config.callback_user, slot->node, slot->motor, drive);
}

/* Remembers the last position switch the host shows at its arrival level; the
 * Status reply reports it as the position. A motor with both a home and an
 * away switch tracks the contiguous run between them (or its declared set);
 * a single-switch cam motor tracks the switch it names. */
static void spike2_motor_switch_track(
	spike2_uart_t *uart, spike2_uart_motor_slot_t *slot)
{
	const machine_motor_block_positions_t *declared =
		spike2_motor_declared_positions(uart, slot);
	if (declared) {
		for (uint8_t index = 0; index < declared->position_count; index++) {
			uint8_t bit = declared->position_bits[index];
			if (spike2_motor_switch_closed(uart, slot, bit)) {
				slot->sw_last = bit;
				break;
			}
		}
	} else if (!SPIKE2_MOTOR_SWITCH_NAMED(slot->sw_home_ref) ||
		   !SPIKE2_MOTOR_SWITCH_NAMED(slot->sw_away_ref)) {
		if (spike2_motor_switch_at(uart, slot, slot->sw_home_ref))
			slot->sw_last = slot->sw_home;
		else if (spike2_motor_switch_at(uart, slot, slot->sw_away_ref))
			slot->sw_last = slot->sw_away;
	} else {
		uint8_t low = slot->sw_home < slot->sw_away ? slot->sw_home : slot->sw_away;
		uint8_t high = slot->sw_home < slot->sw_away ? slot->sw_away : slot->sw_home;
		for (uint32_t bit = low; bit <= high; bit++) {
			if (spike2_motor_switch_closed(uart, slot, (uint8_t)bit)) {
				slot->sw_last = (uint8_t)bit;
				break;
			}
		}
	}
	slot->current_position = (int16_t)(0x40u | slot->sw_last);
}

/* Finishes the move once the target reaches its arrival level, as the node
 * board does, or gives up when the budget is spent. from_tick is nonzero only
 * for the host tick, whose now_ms was just read: the budget is armed there, on
 * the first tick after the Go, never from the now_ms a Go or Status finds. That
 * value is the previous tick's, stale by however long the host went without
 * polling (0 after a reset), and a deadline anchored to it could expire before
 * the host animated a single frame of the move. */
static void spike2_motor_switch_service(
	spike2_uart_t *uart, spike2_uart_motor_slot_t *slot, int from_tick, int publish)
{
	spike2_motor_switch_track(uart, slot);
	if (slot->phase != SPIKE2_MOTOR_PHASE_IDLE) {
		if (from_tick && slot->budget_ms && !slot->deadline_ms)
			slot->deadline_ms = uart->now_ms + slot->budget_ms;
		if (spike2_motor_switch_at(uart, slot, slot->sw_target_ref)) {
			slot->sw_last = slot->sw_target;
			slot->current_position = (int16_t)(0x40u | slot->sw_last);
			slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
			slot->result = slot->arrive_bits;
		} else if (slot->deadline_ms && uart->now_ms >= slot->deadline_ms) {
			slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
			slot->result = SPIKE2_MOTOR_SWITCH_RESULT_FAILED;
		}
	}
	/* Guest commands and host ticks share the kernel's UART lock, including
	 * the output publication. An idle slot stops; a moving slot keeps its
	 * commanded direction. */
	if (publish)
		spike2_motor_publish_drive(uart, slot,
			slot->phase == SPIKE2_MOTOR_PHASE_IDLE ? 0 : slot->move_drive);
}

/* target_ref: a switch reference (0x40 | bit, bit 7 = arrive when open).
 * drive: +1 toward away, -1 toward home. arrive_bits: the result latched on
 * arrival. A target the motor does not own (outside the home..away run, its
 * declared set, or a single-switch motor's named switch) or an unnamed one is
 * ignored, leaving the previous result latched: inventing a board failure for
 * it would be a guess. Elvira's crypt Go to 9-SW-10 is outside its 9-SW-3..9
 * run, which is why that motor declares its set. Its Go 0xc9 (9-SW-9, bit 7)
 * runs until home 9-SW-9 opens. */
static void spike2_motor_switch_go(
	spike2_uart_t *uart, spike2_uart_motor_slot_t *slot, uint8_t target_ref,
	uint16_t budget_ms, int8_t drive, uint16_t arrive_bits)
{
	uint8_t target = (uint8_t)(target_ref & 0x3fu);
	if (!SPIKE2_MOTOR_SWITCH_NAMED(target_ref) ||
	    !spike2_motor_switch_in_run(uart, slot, target))
		return;
	slot->sw_target = target;
	slot->sw_target_ref = target_ref;
	slot->budget_ms = budget_ms;
	slot->deadline_ms = 0u;
	slot->moving_owed = 1u;
	slot->arrive_bits = arrive_bits;
	spike2_motor_switch_track(uart, slot);
	if (spike2_motor_switch_at(uart, slot, target_ref)) {
		slot->sw_last = target;
		slot->current_position = (int16_t)(0x40u | target);
		slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
		slot->result = arrive_bits;
		spike2_motor_publish_drive(uart, slot, 0);
		return;
	}
	slot->move_drive = drive;
	slot->phase = SPIKE2_MOTOR_PHASE_AWAIT_COMPLETE;
	slot->result = 0u;
	spike2_motor_publish_drive(uart, slot, drive);
}

/* Nominal coil4node 1.41 service, limited to its two-LP, no-encoder
 * configuration. Phase/status and fade ordering are from that image's
 * 0x54a4, 0x5528 and 0x46c0. Host output is signed drive demand, not PWM
 * current or physical inertia; contacts remain exclusively host-owned. */
static void spike2_motor_timed_outputs(spike2_uart_motor_slot_t *slot,
	uint8_t power, uint8_t fade, unsigned reverse)
{
	nodebus_pinnode_lamp_set(&slot->timed_outputs[reverse], power, fade);
	nodebus_pinnode_lamp_set(&slot->timed_outputs[!reverse], 0, 0);
	slot->result = (slot->result & ~3u) | (reverse ? 2u : 0u) | (power ? 1u : 0u);
}

static void spike2_motor_timed_step(spike2_uart_motor_slot_t *slot)
{
	switch (slot->timed_phase) {
	case 7: /* Requested timed drive. N decrements, then expiry. */
		if (slot->timed_ticks) {
			--slot->timed_ticks;
			break;
		}
		slot->result |= 0x0800u;
		if (slot->timed_brake) {
			spike2_motor_timed_outputs(slot, 0, slot->timed_brake,
				(slot->result & 2u) != 0);
			slot->result |= 0x0200u;
		}
		slot->timed_ticks = slot->timed_stop_delay;
		slot->timed_phase = 9;
		break;
	case 9: /* Finish braking, or the configured no-brake delay. */
		if (slot->timed_brake) {
			if (slot->timed_outputs[0].step || slot->timed_outputs[1].step)
				break;
		} else if (slot->timed_ticks) {
			--slot->timed_ticks;
			break;
		}
		slot->result = (slot->result & ~0x0200u) | 0x0400u;
		slot->timed_ticks = slot->timed_disable_delay;
		slot->timed_phase = 10;
		break;
	case 10:
		slot->timed_phase = slot->timed_ticks && slot->timed_enable_lp ? 11 : 0;
		break;
	case 11:
		if (slot->timed_ticks) --slot->timed_ticks;
		else slot->timed_phase = 0;
		break;
	case 0: /* Stop / return to idle clears direction on the next service. */
		spike2_motor_timed_outputs(slot, 0, 0, 0);
		slot->result &= ~4u;
		slot->timed_phase = 1;
		break;
	case 1:
		slot->result &= ~0x0600u;
		break;
	}
	nodebus_pinnode_lamp_tick(&slot->timed_outputs[0], 1);
	nodebus_pinnode_lamp_tick(&slot->timed_outputs[1], 1);
}

static void spike2_motor_timed_service(
	spike2_uart_t *uart, spike2_uart_motor_slot_t *slot, int from_tick, int publish)
{
	if (!slot->timed_clock_valid) {
		if (from_tick) {
			slot->timed_clock_ms = uart->now_ms;
			slot->timed_clock_valid = 1;
		}
	} else if (uart->now_ms >= slot->timed_clock_ms) {
		uint64_t elapsed = uart->now_ms - slot->timed_clock_ms;
		/* Quotient/remainder avoid overflowing at a distant host timestamp. */
		uint64_t partial = (elapsed % 1000u) * slot->timed_rate + slot->timed_fraction;
		uint64_t ticks = elapsed / 1000u > UINT64_MAX / slot->timed_rate
			? UINT64_MAX : (elapsed / 1000u) * slot->timed_rate;
		ticks = ticks > UINT64_MAX - partial / 1000u ? UINT64_MAX : ticks + partial / 1000u;
		slot->timed_fraction = (uint32_t)(partial % 1000u);
		slot->timed_clock_ms = uart->now_ms;
		/* Each finite drive/delay is u16; fades settle within 65536 ticks.
		 * Once idle, the remaining stable tail requires one service only. */
		while (ticks--) {
			spike2_motor_timed_step(slot);
			if (slot->timed_phase == 1 && !(slot->result & 0x0600u)) break;
		}
	}
	if (publish)
		spike2_motor_publish_drive(uart, slot,
			(slot->timed_phase != 0 && (slot->result & 1u))
				? ((slot->result & 2u) ? -1 : 1) : 0);
}

/* LPC812 magsensornode 1.42 (15f4d796...), command 0x2dbe.
 * The host contact supplies a digital sampler result, not an ADC voltage.
 * Raw bits 0/1 are detected/grabbed and bits 2/3 encode the handler. */
static void magnet_mode(spike2_uart_magnet_t *m, unsigned mode)
{
	m->raw = (uint8_t)((m->raw & 3) | (mode << 2));
	m->starting = 1;
	m->elapsed = 0;
	m->clock_valid = 0;
}

static void magnet_command(spike2_uart_magnet_t *m, const uint8_t *p)
{
	m->automatic = p[0] == 3;
	m->limit = p[3];
	m->detect_skip = p[4];
	m->grab_skip = p[5];
	if (p[0] > 3) return;
	if (p[0] >= 2) {
		unsigned ms = p[1] | ((unsigned)p[2] << 8);
		m->delay = (uint16_t)(ms > 2000 ? 4000 : ms * 2);
	}
	magnet_mode(m, m->automatic ? 1 : p[0]);
}

static void magnet_service(spike2_uart_t *uart, unsigned node, uint64_t now_ms)
{
	spike2_uart_magnet_t *m = &uart->nodes[node].magnet;
	unsigned mode = m->raw >> 2;
	if (m->starting) {
		m->starting = 0;
		if (!mode || (mode == 2 && !m->delay)) {
			m->raw = 0;
			return;
		}
		if (mode == 1) {
			m->raw &= (uint8_t)~2u;
			/* 0x149c: settle 40 ticks, average eight two-tick conversions
			 * per group. Only the first groups are discarded. */
			m->next_sample = 40 + 16 * (1u + m->detect_skip);
		} else {
			m->remaining = m->limit;
			m->captured = 0;
			/* 0x15ac: each capture waits 1, 8, 40 ticks, then two
			 * per conversion. Assume ready data at the digital boundary. */
			m->next_sample = m->delay + 49 + 2 * (1u + m->grab_skip);
		}
	}
	if (!mode) return;
	uint32_t ticks = 0;
	if (m->clock_valid && now_ms >= uart->now_ms) {
		uint64_t delta = now_ms - uart->now_ms;
		/* Only the watchdog saturates. A pending grab can keep sampling
		 * past its 24,000-tick ceiling until the first successful capture. */
		ticks = delta >= 12000 ? 24000 : (uint32_t)delta * 2;
		m->elapsed += ticks;
		if (m->elapsed > 24000u) m->elapsed = 24000u;
	}
	m->clock_valid = 1;
	if (mode == 2 && m->captured && m->elapsed >= m->delay + 20000u) {
		m->raw = 0; /* 0x1844: timeout is unconditional, even in auto. */
		return;
	}
	if (ticks < m->next_sample) {
		m->next_sample -= ticks;
		return;
	}
	if (!uart->config.observe_inputs) return;
	/* Include pending contact changes without consuming a guest scan.
	 * Waiting for the last committed scan would deadlock a service request. */
	uint8_t inputs[16];
	memset(inputs, 0xff, sizeof(inputs));
	uart->config.observe_inputs(uart->config.callback_user, m->slot, inputs);
	int detected = !(inputs[0] & 1);
	/* Consume one current result. Never replay an unobserved sensor history
	 * after a host stall or infer new samples from guest polling frequency. */
	m->raw = (uint8_t)((m->raw & ~1u) | !!detected);
	if (mode == 1) {
		if (detected && m->automatic) magnet_mode(m, 2);
		else m->next_sample = 16 - (ticks - m->next_sample) % 16;
		return;
	}
	m->next_sample = 49 + 2 * (1u + m->grab_skip);
	if (detected) {
		m->raw |= 2;
		m->captured = 1;
		m->remaining = m->limit;
	} else if (m->remaining > 1) {
		--m->remaining;
	} else {
		m->raw &= (uint8_t)~2u;
		magnet_mode(m, m->automatic ? 1 : 0);
	}
}

static void magnet_inputs(const spike2_uart_t *uart, uint8_t node, uint8_t *bytes)
{
	const spike2_uart_magnet_t *m = &uart->nodes[node].magnet;
	if (m->enabled) bytes[0] = (bytes[0] & 0xf0u) | m->raw;
}

/* LPC812 0x339c timestamps the first unacknowledged request. Retain
 * enabled transitions even when a short-lived status changes before polling. */
static void magnet_changed(spike2_uart_t *uart, unsigned node, uint8_t previous)
{
	spike2_uart_magnet_t *m = &uart->nodes[node].magnet;
	if ((previous ^ m->raw) & uart->nodes[node].service_mask[0]) {
		if (!(uart->nodes[node].traffic_flags & 1)) m->request_age = 0;
		uart->nodes[node].traffic_flags |= 1;
	}
}

static void spike2_uart_note_periodic_tick(spike2_uart_t *uart, uint32_t bit)
{
	if (!uart)
		return;
	uint32_t mask = (uint32_t)atomic_load_explicit(
		&uart->periodic_tick_mask, memory_order_relaxed);
	if ((mask & bit) != bit)
		atomic_store_explicit(
			&uart->periodic_tick_mask, mask | bit, memory_order_release);
}

static void spike2_uart_refresh_periodic_tick(spike2_uart_t *uart)
{
	if (!uart)
		return;
	uint32_t mask = 0;
	for (uint32_t i = 0; i < SPIKE2_UART_MOTOR_SLOT_COUNT; ++i)
		if (uart->motor_slots[i].used && uart->motor_slots[i].configured) {
			mask |= SPIKE2_UART_TICK_MOTOR;
			break;
		}
	/* The LPC812 sampler runs in motor_tick before any motor is configured. */
	for (unsigned node = 1; node < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++node)
		if (uart->nodes[node].magnet.enabled) {
			mask |= SPIKE2_UART_TICK_MOTOR;
			break;
		}
	for (size_t i = 0; i < 32; ++i)
		if (uart->sensors[i].used) {
			mask |= SPIKE2_UART_TICK_SENSOR;
			break;
		}
	for (unsigned i = 0; i < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++i)
		if (uart->lcd_used[i]) {
			mask |= SPIKE2_UART_TICK_LCD;
			break;
		}
	if (uart->config.stepper_service &&
	    (!uart->config.profile ||
	     uart->config.profile->stepper_position_count ||
	     uart->config.profile->stepper_status_count))
		mask |= SPIKE2_UART_TICK_STEPPER;
	atomic_store_explicit(&uart->periodic_tick_mask, mask, memory_order_release);
}

void spike2_uart_motor_tick(spike2_uart_t *uart, uint64_t now_ms)
{
	if (!uart)
		return;
	for (unsigned node = 1; node < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++node) {
		spike2_uart_magnet_t *m = &uart->nodes[node].magnet;
		if (!m->enabled) continue;
		if (m->clock_valid && now_ms >= uart->now_ms) {
			uint64_t delta = now_ms - uart->now_ms;
			m->request_age = delta > (0x7fffu - m->request_age) / 2
				? 0x7fff : (uint16_t)(m->request_age + delta * 2);
		}
		uint8_t previous = m->raw;
		magnet_service(uart, node, now_ms);
		magnet_changed(uart, node, previous);
	}
	uart->now_ms = now_ms;
	for (uint32_t index = 0; index < SPIKE2_UART_MOTOR_SLOT_COUNT; index++) {
		spike2_uart_motor_slot_t *slot = &uart->motor_slots[index];
		if (!slot->used || !slot->configured)
			continue;
		if (slot->spinner) {
			spike2_spinner_service(uart, slot);
			continue;
		}
		if (slot->timed_drive) {
			spike2_motor_timed_service(uart, slot, 1, 1);
			continue;
		}
		if (slot->switch_targeted) {
			spike2_motor_switch_service(uart, slot, 1, 1);
			continue;
		}
		if (spike2_motor_interpolate(slot, now_ms,
			spike2_motor_pacing(uart, slot) != NULL) &&
		    uart->config.motor_event)
			uart->config.motor_event(
				uart->config.callback_user, slot->node, slot->motor,
				slot->current_position);
	}
	if (uart->config.stepper_service)
		uart->config.stepper_service(uart->config.callback_user, now_ms);
}

void spike2_uart_motor_resync(
	spike2_uart_t *uart, const spike2_uart_motor_slot_t *previous_slots)
{
	if (!uart)
		return;
	for (unsigned node = 1; node < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++node)
		uart->nodes[node].magnet.clock_valid = 0;
	/* A checkpoint can predate Configure. Replacing the UART then removes
	 * the slot, but the host still holds the drive published after capture. */
	for (uint32_t index = 0; previous_slots &&
	     index < SPIKE2_UART_MOTOR_SLOT_COUNT; index++) {
		const spike2_uart_motor_slot_t *previous = &previous_slots[index];
		if (!previous->used || (!previous->switch_targeted && !previous->timed_drive))
			continue;
		int restored = 0;
		for (uint32_t other = 0; other < SPIKE2_UART_MOTOR_SLOT_COUNT; other++) {
			const spike2_uart_motor_slot_t *slot = &uart->motor_slots[other];
			if (slot->used && (slot->switch_targeted || slot->timed_drive) &&
			    slot->node == previous->node && slot->motor == previous->motor) {
				restored = 1;
				break;
			}
		}
		if (!restored && uart->config.motor_event)
			uart->config.motor_event(uart->config.callback_user,
				previous->node, previous->motor, 0);
	}
	for (uint32_t index = 0; index < SPIKE2_UART_MOTOR_SLOT_COUNT; index++) {
		spike2_uart_motor_slot_t *slot = &uart->motor_slots[index];
		if (!slot->used || (!slot->switch_targeted && !slot->timed_drive))
			continue;
		/* Preserve timed service progress across clock relocation. */
		if (slot->timed_drive) slot->timed_clock_valid = 0;
		/* The restored now_ms is the capture's; the next tick re-arms. */
		if (slot->phase != SPIKE2_MOTOR_PHASE_IDLE)
			slot->deadline_ms = 0u;
		if (uart->config.motor_event)
			uart->config.motor_event(
				uart->config.callback_user, slot->node, slot->motor,
				slot->drive);
	}
	spike2_uart_refresh_periodic_tick(uart);
}

/* Decodes and actuates one motor-block frame, independent of
 * handle_motor_command()'s always-on count/first-exemplar observation above.
 * Frame shapes are Spike 2's own verified lengths (spike2_uart.h's motor-block
 * note): Configure carries inner_length 0x15 (Spike 1's 0x13 plus two unread
 * bytes); Status/Stop 0x03; Home/Away 0x07; Go 0x09. Update (0x57) has no
 * Spike 2 capture yet, so it is not decoded here and stays observe-only.
 * Only Status replies. A selector not previously configured gets no reply at
 * all: Spike 2's absent-node NAK shape has never been observed for this block,
 * so inventing one here would assert a fact nobody has verified. Returns
 * nonzero for a recognized, length-valid frame. */
static int spike2_decode_motor_command(
	spike2_uart_t *uart, const uint8_t *request, size_t request_length,
	uint8_t node, uint8_t logical_node, uint8_t command,
	uint8_t response_size, int apply_effects)
{
	uint8_t expected_length;
	size_t expected_bytes;
	uint8_t expected_response_size;
	switch (command) {
	case SPIKE2_OP_MOTOR_CONFIGURE:
		expected_length = 0x15u;
		expected_bytes = 24u;
		expected_response_size = 0u;
		break;
	case SPIKE2_OP_MOTOR_STATUS:
		expected_length = 0x03u;
		expected_bytes = 6u;
		expected_response_size = 0x06u;
		break;
	case SPIKE2_OP_MOTOR_STOP:
		expected_length = 0x03u;
		expected_bytes = 6u;
		expected_response_size = 0u;
		break;
	case SPIKE2_OP_MOTOR_HOME:
	case SPIKE2_OP_MOTOR_AWAY:
	case SPIKE2_OP_MOTOR_TIMED:
		expected_length = 0x07u;
		expected_bytes = 10u;
		expected_response_size = 0u;
		break;
	case SPIKE2_OP_MOTOR_GO:
		expected_length = 0x09u;
		expected_bytes = 12u;
		expected_response_size = 0u;
		break;
	default:
		return 0;
	}
	if (request_length != expected_bytes || request[1] != expected_length ||
	    request[expected_bytes - 1u] != expected_response_size)
		return 0;

	if (!apply_effects && command != SPIKE2_OP_MOTOR_STATUS) return 1;
	if (apply_effects) {
		uint64_t host_ms = uart->config.monotonic_ns
			? uart->config.monotonic_ns(uart->config.callback_user) / UINT64_C(1000000)
			: (uint64_t)atomic_load_explicit(
				&uart->host_now_ms, memory_order_acquire);
		if (host_ms > uart->now_ms)
			uart->now_ms = host_ms;
	}
	uint8_t motor = request[3];
	spike2_uart_motor_slot_t *slot = spike2_motor_slot(
		uart, logical_node, motor, command == SPIKE2_OP_MOTOR_CONFIGURE);
	if (command == SPIKE2_OP_MOTOR_CONFIGURE) {
		if (slot) {
			slot->configured = 1u;
			spike2_uart_note_periodic_tick(uart, SPIKE2_UART_TICK_MOTOR);
			if (slot->timed_drive) spike2_motor_publish_drive(uart, slot, 0);
			slot->timed_drive = 0u;
			/* Exact 1.41 coil4 application, two LP controls and no encoder.
			 * Other configurations retain observation-only 0x58 handling. */
			const machine_nodebus_slot_t *identity = find_wire_slot(uart, node);
			uint8_t v1, v2, v3, v0;
			firmware_version_for_slot(uart, identity, node, &v1, &v2, &v3, &v0);
			slot->timed_supported = v1 == 1 && v2 == 41 && v3 == 0 && v0 == 4 &&
				request[6] == 0 && request[7] == 0 && request[8] == 0 && request[11] < 96 && request[12] < 96 &&
				request[11] != request[12];
			slot->timed_accel = request[13];
			slot->timed_brake = request[14];
			slot->timed_enable_lp = (request[10] & 0x80u) != 0;
			slot->timed_stop_delay = (uint16_t)(request[18] | (request[19] << 8));
			slot->timed_disable_delay = (uint16_t)(request[20] | (request[21] << 8));
		}
		/* A switch-targeted Configure carries [home][away] as switch
		 * references (0x40 | node-local bit, bit 7 = arrive when open). A
		 * Configure naming at least one switch puts the motor in switch-
		 * targeted mode under the profile flag. An explicitly declared run
		 * can also take its switch target solely from Go. Seed the first named
		 * switch until the host's switches say otherwise. Like the pinnode
		 * firmware's Configure handler (0x516c, Elvira 1.13.0 image), every
		 * Configure replaces both references: Elvira's single-switch cam
		 * motors retarget this way between moves (house diverter 9-SW-12 ->
		 * 9-SW-13, house ramp inverted 9-SW-0 -> 9-SW-5, turret 9-SW-24 ->
		 * 9-SW-27, each followed by Away). Batman 66 re-sends identical ones. */
		/* A spinner's Configure stops the motor and clears its status word
		 * (pinnode 0x516c); byte 6 names the watchdog switch. */
		const machine_motor_block_pacing_t *spinner_row =
			slot ? spike2_spinner_row(uart, slot) : NULL;
		if (spinner_row) {
			if (slot->spinner)
				spike2_spinner_halt(slot, spinner_row, uart->now_ms);
			slot->spinner = 1u;
			slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
			slot->result = 0u;
			slot->watchdog_ref = request[6];
			return 1;
		}
		const machine_motor_block_positions_t *positions =
			slot ? spike2_motor_declared_positions(uart, slot) : NULL;
		const int named_home = SPIKE2_MOTOR_SWITCH_NAMED(request[4]);
		const int named_away = SPIKE2_MOTOR_SWITCH_NAMED(request[5]);
		if (slot && uart->config.profile &&
		    uart->config.profile->motor_block_switch_targets &&
		    (named_home || named_away || (positions && positions->go_without_ends))) {
			slot->sw_home_ref = request[4];
			slot->sw_away_ref = request[5];
			slot->sw_home = request[4] & 0x3fu;
			slot->sw_away = request[5] & 0x3fu;
			if (!slot->switch_targeted) {
				slot->switch_targeted = 1u;
				slot->sw_last = named_home ? slot->sw_home :
					named_away ? slot->sw_away : positions->position_bits[0];
				slot->sw_target = slot->sw_last;
				slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
				slot->current_position = (int16_t)(0x40u | slot->sw_last);
			}
		}
		return 1;
	}
	if (!slot || !slot->configured)
		return 0;
	spike2_uart_motor_slot_t preview;
	if (!apply_effects) {
		preview = *slot;
		slot = &preview;
	}

	/* D&D 1.11.0 emits [selector][ticks LE16][power][flags] in 0x58.
	 * Exact coil4node 1.41 handler 0x54a4 selects phase 7, bit 2 reverses
	 * direction, and service 0x5528 latches 0x0800 when ticks expire.
	 * No target contact is synthesized; the guest observes its host-owned
	 * switches and sends 0x56 on arrival. Use the same rate as its FE reply. */
	if (command == SPIKE2_OP_MOTOR_TIMED) {
		if (!slot->timed_supported) return 1;
		if (slot->timed_drive) spike2_motor_timed_service(uart, slot, 0, 0);
		uint32_t ticks = (uint32_t)request[4] | ((uint32_t)request[5] << 8);
		slot->timed_drive = 1u;
		slot->timed_ticks = (uint16_t)ticks;
		slot->timed_rate = 1280;
		slot->timed_clock_valid = 0;
		slot->timed_fraction = 0;
		slot->timed_phase = 7;
		slot->move_drive = request[6] ? ((request[7] & 4u) ? -1 : 1) : 0;
		slot->phase = SPIKE2_MOTOR_PHASE_AWAIT_COMPLETE;
		slot->result &= 0xf607u;
		spike2_motor_timed_outputs(slot, request[6], slot->timed_accel, (request[7] & 4u) != 0);
		spike2_motor_publish_drive(uart, slot, slot->move_drive);
		return 1;
	}
	if (slot->timed_drive) {
		if (command == SPIKE2_OP_MOTOR_STATUS) {
			spike2_motor_timed_service(uart, slot, 0, apply_effects);
			uint16_t status = slot->result;

			uint8_t body[4] = {0, 0, (uint8_t)status, (uint8_t)(status >> 8)};
			queue_node_reply(uart, body, sizeof(body), response_size, node, command, 0);
			return 1;
		}
		if (command == SPIKE2_OP_MOTOR_STOP) {
			spike2_motor_timed_service(uart, slot, 0, 0);
			slot->timed_phase = 0;
			slot->result &= 0xfe3fu;
			slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
			spike2_motor_publish_drive(uart, slot, 0);
			return 1;
		}
		if (command != SPIKE2_OP_MOTOR_UPDATE)
			slot->timed_drive = 0;
	}

	const machine_motor_block_pacing_t *spinner_row =
		slot->spinner ? spike2_spinner_row(uart, slot) : NULL;
	if (spinner_row) {
		switch (command) {
		case SPIKE2_OP_MOTOR_STATUS: {
			/* The host tick publishes the angle; a preview never moves. */
			if (apply_effects)
				(void)spike2_spinner_advance(slot, spinner_row, uart->now_ms);
			uint16_t position = slot->sw_last;
			uint16_t status = spike2_spinner_status(slot);
			uint8_t body[4] = {
				(uint8_t)position, (uint8_t)(position >> 8),
				(uint8_t)status, (uint8_t)(status >> 8),
			};
			queue_node_reply(
				uart, body, sizeof(body), response_size, node, command, 0);
			break;
		}
		case SPIKE2_OP_MOTOR_HOME:
		case SPIKE2_OP_MOTOR_AWAY:
			/* [speed][fade][ticks u16]: open-ended spin. */
			spike2_spinner_start(uart, slot, spinner_row,
				command == SPIKE2_OP_MOTOR_HOME ? -1 : 1, request[4],
				(uint16_t)request[6] | ((uint16_t)request[7] << 8), 0u);
			break;
		case SPIKE2_OP_MOTOR_STOP:
			spike2_spinner_halt(slot, spinner_row, uart->now_ms);
			slot->result &= SPIKE2_SPINNER_STOP_KEEPS;
			break;
		case SPIKE2_OP_MOTOR_GO: {
			/* [target u16][power][ticks u16][opt]. */
			uint8_t target_ref = request[4];
			spike2_spinner_halt(slot, spinner_row, uart->now_ms);
			if (!SPIKE2_MOTOR_SWITCH_NAMED(target_ref)) {
				slot->result = (uint16_t)((slot->result &
					~(SPIKE2_SPINNER_REACHED | SPIKE2_SPINNER_EXPIRED)) |
					SPIKE2_SPINNER_REJECTED);
				break;
			}
			int target_opto = spike2_spinner_opto_for_ref(spinner_row, target_ref);
			if (target_opto >= 0 && spike2_spinner_opto_closed(spinner_row,
			    (uint8_t)target_opto, slot->current_position, NULL)) {
				slot->result = (uint16_t)((slot->result &
					~(SPIKE2_SPINNER_EXPIRED | SPIKE2_SPINNER_REJECTED)) |
					SPIKE2_SPINNER_REACHED);
				slot->sw_last = spinner_row->opto_bits[target_opto];
				break;
			}
			spike2_spinner_start(uart, slot, spinner_row,
				(request[9] & 0x04u) ? -1 : 1, request[6],
				(uint16_t)request[7] | ((uint16_t)request[8] << 8), target_ref);
			break;
		}
		default:
			break;
		}
		return 1;
	}

	if (slot->switch_targeted) {
		switch (command) {
		case SPIKE2_OP_MOTOR_STATUS:
			spike2_motor_switch_service(uart, slot, 0, apply_effects);
			if (response_size >= 2u) {
				/* No READY here: a switch-targeted game reads 0x0008 as
				 * "ended at HOME" and would fail every Go toward another
				 * switch. */
				uint16_t position = (uint16_t)slot->current_position;
				uint16_t status = slot->result;
				if (slot->phase != SPIKE2_MOTOR_PHASE_IDLE ||
				    slot->moving_owed)
					status |= SPIKE2_MOTOR_STATUS_MOVING;
				slot->moving_owed = 0u;
				uint8_t body[4] = {
					(uint8_t)position, (uint8_t)(position >> 8),
					(uint8_t)status, (uint8_t)(status >> 8),
				};
				queue_node_reply(
					uart, body, sizeof(body), response_size, node, command,
					0);
			}
			break;
		case SPIKE2_OP_MOTOR_HOME:
		case SPIKE2_OP_MOTOR_AWAY:
			/* Drive to the configured home or away switch (Elvira's cam
			 * motors use Away after a retargeting Configure; Batman 66 uses
			 * Go only). A Home or Away whose reference names no switch is
			 * ignored. The frame's [ticks u16] is a ramp parameter of
			 * unknown unit rather than Go's millisecond budget, so these
			 * moves carry no budget. */
			spike2_motor_switch_go(uart, slot,
				command == SPIKE2_OP_MOTOR_HOME
					? slot->sw_home_ref : slot->sw_away_ref,
				0u,
				command == SPIKE2_OP_MOTOR_HOME ? -1 : 1,
				command == SPIKE2_OP_MOTOR_HOME
					? SPIKE2_MOTOR_SWITCH_RESULT_HOME
					: SPIKE2_MOTOR_SWITCH_RESULT_AWAY);
			break;
		case SPIKE2_OP_MOTOR_STOP:
			/* Batman 66 sends Stop only when idle after a completed move; the
			 * latched result and position stay for the game to read. */
			slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
			spike2_motor_publish_drive(uart, slot, 0);
			break;
		case SPIKE2_OP_MOTOR_GO: {
			uint16_t target_bits = (uint16_t)request[4] |
				((uint16_t)request[5] << 8);
			/* [target u16][power][budget ms u16][opt]; opt 2 = toward away,
			 * 6 = toward home (bit 0x04 reverses). The target is a switch
			 * reference like Configure's: bit 7 set arrives when the switch
			 * opens. The pinnode 1.33.0 Go handler in the Elvira's House of
			 * Horrors LE 1.13.0 image (Thumb 0x5578) passes the target's low
			 * byte, bit 7 included, to the reference evaluator 0x40e0 for its
			 * immediate-arrival test (0x56aa-0x56e6). Go stores the target at
			 * motor record +0x26 (0x5606), and the motor service evaluates that
			 * byte the same way while the move runs (0x5ad6-0x5b2e). */
			if ((target_bits & ~0xbfu) == 0x40u)
				spike2_motor_switch_go(
					uart, slot, (uint8_t)target_bits,
					(uint16_t)request[7] | ((uint16_t)request[8] << 8),
					(request[9] & 0x04u) ? -1 : 1,
					SPIKE2_MOTOR_SWITCH_RESULT_TARGET);
			break;
		}
		default:
			break;
		}
		return 1;
	}

	switch (command) {
	case SPIKE2_OP_MOTOR_STATUS: {
		int16_t position_before = slot->current_position;
		if (slot->phase == SPIKE2_MOTOR_PHASE_AWAIT_MOVING) {
			/* Opens the gate without moving yet -- matches the wire
			 * contract that MOVING is reported at least once before
			 * COMPLETE. Re-anchor the interpolation clock to this exact
			 * poll so a title that never polls again (2026-09-04 BKSOR
			 * capture) still gets a correct starting point for the
			 * host-driven ticks in spike2_uart_motor_tick(). A motor
			 * that starts at the command first catches up to this poll,
			 * so the re-anchor continues from where it already is. */
			if (spike2_motor_pacing(uart, slot))
				spike2_motor_interpolate(slot, uart->now_ms, 1);
			slot->phase = SPIKE2_MOTOR_PHASE_AWAIT_COMPLETE;
			slot->move_started_ms = uart->now_ms;
			slot->move_started_position = slot->current_position;
		} else if (slot->phase == SPIKE2_MOTOR_PHASE_AWAIT_COMPLETE) {
			spike2_motor_interpolate(
				slot, uart->now_ms, spike2_motor_pacing(uart, slot) != NULL);
		}
		if (response_size >= 2u) {
			uint16_t position = (uint16_t)slot->current_position;
			uint16_t status = SPIKE2_MOTOR_STATUS_READY;
			if (slot->phase == SPIKE2_MOTOR_PHASE_AWAIT_COMPLETE)
				status |= SPIKE2_MOTOR_STATUS_MOVING;
			uint8_t body[4] = {
				(uint8_t)position, (uint8_t)(position >> 8),
				(uint8_t)status, (uint8_t)(status >> 8),
			};
			queue_node_reply(
				uart, body, sizeof(body), response_size, node, command,
				0);
		}
		/* Position may have just been interpolated above from real elapsed
		 * time; spike2_uart_motor_tick() fires this same event between
		 * polls too, so a host learns the mech is travelling continuously,
		 * not only when the game happens to poll Status again. */
		if (apply_effects && uart->config.motor_event &&
		    slot->current_position != position_before)
			uart->config.motor_event(
				uart->config.callback_user, logical_node, motor,
				slot->current_position);
		break;
	}
	case SPIKE2_OP_MOTOR_HOME:
		/* Black Knight: Sword of Rage LE opens its Flail Hurry-up with Home
		 * before any Stop or Go (spike2_uart.h's captured frames), so an inert
		 * Home leaves that phase of the mech motionless. Travelling to the
		 * home switch is what gives the board an absolute position: model it
		 * as forced travel to 0, preserving the historical motor model. request[4] is the
		 * firmware-confirmed speed byte (spike2_motor_schedule()'s own
		 * comment); the second [ticks u16] field is still not read -- travel
		 * is paced by real elapsed time (spike2_uart_motor_tick()), not by
		 * counting Status polls: a live capture (2026-09-04) showed some
		 * titles poll Status only once per Home/Away. */
		spike2_motor_schedule(slot, 0, 1,
			spike2_motor_full_range_ms(uart, slot, request[4]),
			uart->now_ms, 0);
		break;
	case SPIKE2_OP_MOTOR_AWAY:
		/* Sent by the service menu's "Spinning Away" test; wire-captured on
		 * Black Knight: Sword of Rage LE as bytes=[89 07 54 00 7d 00 fa 00
		 * a5 00] -- structurally identical to Home (same expected_length/
		 * response shape), with request[4] sitting in the exact byte
		 * position Home's firmware-confirmed speed field occupies. Live
		 * observation of a real BKSOR run (2026-09-04) confirmed the flail
		 * is meant to spin continuously in the away direction, not travel
		 * to a bounded position -- a flail head genuinely can spin full
		 * circles around its mount, unlike Home's seek-to-the-home-switch
		 * semantics. An unbounded target was tried first (grow forever until
		 * Stop), but that meant Home -- always an absolute seek to 0 -- took
		 * proportionally longer the longer Away had been running, also
		 * observed live the same day. spike2_motor_schedule()'s continuous
		 * flag instead wraps the interpolated position into [0, 100), so
		 * Away spins for as long as nothing stops it while every other
		 * command's distance-to-travel stays bounded, same as before Away
		 * could ever push it out of that range. */
		spike2_motor_schedule(slot, 0, 1,
			spike2_motor_full_range_ms(uart, slot, request[4]),
			uart->now_ms, 1);
		break;
	case SPIKE2_OP_MOTOR_STOP:
		slot->target_position = slot->current_position;
		slot->continuous = 0u;
		slot->phase = SPIKE2_MOTOR_PHASE_IDLE;
		break;
	case SPIKE2_OP_MOTOR_GO: {
		uint16_t target_bits = (uint16_t)request[4] |
			((uint16_t)request[5] << 8);
		/* Go's remaining payload bytes reach the same motion routine Home
		 * and Away use (decrypted pinnode firmware). Byte 6 is the frame's
		 * power ([target s16][power][ticks u16][opt], spike2_uart.h), so a
		 * measured pacing row reads it as Go's power. Its ticks pair with
		 * it as Home/Away's do (the park Go's 0x28 carries 781 at a 1000 Hz
		 * node clock and 999 at 1280 Hz, both 780 ms = 31250 / 40). Without
		 * a row Go keeps the synthetic full-speed pacing it always had. */
		uint8_t go_speed = spike2_motor_pacing(uart, slot)
			? request[6] : (uint8_t)SPIKE2_MOTOR_SPEED_MAX;
		spike2_motor_schedule(
			slot, (int16_t)target_bits, 0,
			spike2_motor_full_range_ms(uart, slot, go_speed),
			uart->now_ms, 0);
		break;
	}
	default:
		break;
	}
	return 1;
}

static void handle_stepper_status(
	spike2_uart_t *uart, uint8_t node, uint8_t command,
	uint8_t response_size, uint8_t logical_node, int apply_effects)
{
	/* Stepper channels 0..5 are read with opcodes 0x38..0x3d. The five-byte
	 * status body is copied by the Spike-2 game into two counters and a flags
	 * byte; flags bit 2 is the reset/home-detected input that gates mech
	 * commissioning. Measured-position profiles supply the full body; other
	 * profiles retain their legacy reset-only reply. */
	uint8_t body[5] = {0};
	uint8_t stepper_index = (uint8_t)(command - 0x38u);
	spike2_uart_stepper_status_fn status = apply_effects
		? uart->config.stepper_status : uart->config.observe_stepper_status;
	if (status && status(
		    uart->config.callback_user, logical_node, stepper_index, body)) {
		queue_node_reply(uart, body, sizeof(body), response_size,
			node, command, 0);
		return;
	}
	if (uart->config.stepper_home_active &&
	    uart->config.stepper_home_active(
		uart->config.callback_user, logical_node, stepper_index))
		body[4] = 0x04;
	queue_node_reply(
		uart, body, sizeof(body), response_size, node, command, 0);
}

static void queue_absent_node(
	spike2_uart_t *uart, uint8_t response_size, uint8_t node, uint8_t command)
{
	/* Status-only completion belongs to the bridge, after dispatch. */
	if (response_size < 2)
		return;
	uint8_t response[SPIKE2_UART_NODE_WIRE_RESPONSE_CAPACITY];
	/* The bridge forwards a timeout marker, pads every remaining board byte,
	 * and appends its status. There is no manufactured valid board checksum. */
	memset(response, 0x55, response_size);
	if (response_size > 1) {
		response[0] = 0xee;
		uart->bridge_status |= 4u;
	}
	response[response_size - 1u] = take_bridge_status(uart);
	queue_tracked_reply(uart, response, response_size, node, command, 0);
	nodebus_summary_count(
		2, "resp_err", node, command, uart->active_inner_length,
		"absent_node");
}

static void reset_node_protocol(spike2_uart_t *uart, unsigned node, uint32_t cause)
{
	memset(&uart->nodes[node], 0, sizeof(uart->nodes[node]));
	uart->nodes[node].traffic_flags = 2; /* allowed to answer service probes */
	uart->nodes[node].faults = cause;
	memset(uart->nodes[node].service_mask, 0xff, 8);
	memset(uart->nodes[node].sampled_inputs, 0xff, 16);
	const machine_nodebus_slot_t *slot = find_wire_slot(uart, (uint8_t)node);
	/* Reset only consults the immutable descriptor, never guest callbacks. */
	const machine_nodebus_profile_t *bus = nodebus_profile(uart);
	if (slot && slot->chip_id == 0x2c40102bu && nodebus_pin_input_for_slot(uart->boards, bus, slot->slot))
		nodebus_pin_input_init_1313(&uart->nodes[node].input_filter);
	else
		nodebus_pin_input_init(&uart->nodes[node].input_filter);
	if (!slot || slot->chip_id != 0x00008120u) return;
	for (size_t i = 0; i < bus->slot_version_count; ++i) {
		const machine_nodebus_slot_version_t *v = &bus->slot_versions[i];
		if (v->slot != slot->slot || v->firmware_v0 != 15 ||
		    v->firmware_v1 != 1 || v->firmware_v2 != 42 || v->firmware_v3)
			continue;
		uart->nodes[node].magnet.enabled = 1;
		uart->nodes[node].magnet.slot = slot->slot;
		uart->nodes[node].sampled_inputs[0] &= 0xf0u;
		break;
	}
}

static void reset_node_protocols(spike2_uart_t *uart)
{
	for (unsigned node = 0; node < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++node)
		reset_node_protocol(uart, node, 1u); /* power-on reset */
	/* netbridge 0.5.0 startup: restarted + power-on cause. */
	uart->bridge_status = 0x110u;
	uart->bridge_control_flags = 0; /* Both active-low outputs start high. */
	nodebus_bridge_lamp_init(&uart->bridge_lamp);
	if (uart->config.monotonic_ns)
		spike2_uart_lighting_tick(uart,
			uart->config.monotonic_ns(uart->config.callback_user));
}

static void sample_sensors(
	spike2_uart_t *uart, uint8_t node, uint8_t bytes[16], int report_inputs);

static void qr_input_bits(spike2_uart_t *uart,
	const machine_nodebus_slot_t *slot, uint8_t bytes[16], int apply_effects)
{
	if (!slot || slot->role != NODEBUS_SLOT_ROLE_QR_READER) return;
	uint16_t length = 0;
	uint8_t status = 0;
	spike2_uart_qr_pending_fn pending_fn = apply_effects
		? uart->config.qr_pending : uart->config.observe_qr_pending;
	int pending = pending_fn && pending_fn(
		uart->config.callback_user, &length, &status) && length;
	uint8_t node = wire_slot(uart, slot);
	if (apply_effects && node < SPIKE2_UART_BLOCKED_SLOT_COUNT)
		uart->nodes[node].qr_length = pending ? length : 0;
	bytes[0] = pending ? 3u : 1u;
	bytes[1] = 0;
}

static void note_input_sample(spike2_uart_t *uart, uint8_t node,
	const uint8_t bytes[16], uint64_t changes)
{
	uint8_t mask[8];
	memcpy(mask, uart->nodes[node].service_mask, sizeof(mask));
	const machine_nodebus_slot_t *slot = find_wire_slot(uart, node);
	uint8_t logical_node = slot ? slot->slot : node;
	/* Sensor base+11 is the threshold notification in digital scans, not
	 * the raw serial sensor's invalid bit. Its retained edge is checked below. */
	for (unsigned i = 0; i < 32; ++i) {
		unsigned bit = uart->sensors[i].base + 11u;
		if (uart->sensors[i].used && uart->sensors[i].node == logical_node && bit < 64)
			mask[bit / 8] &= (uint8_t)~(1u << (bit % 8));
	}
	for (unsigned i = 0; i < 8; ++i)
		if (((uart->nodes[node].sampled_inputs[i] ^ bytes[i]) |
		     (uint8_t)(changes >> (8u * i))) & mask[i]) {
			if (uart->nodes[node].magnet.enabled && !(uart->nodes[node].traffic_flags & 1u))
				uart->nodes[node].magnet.request_age = 0;
			uart->nodes[node].traffic_flags |= 1u;
		}
	memcpy(uart->nodes[node].sampled_inputs, bytes, 16);
}

static void refresh_node_service(spike2_uart_t *uart, uint8_t node,
	const machine_nodebus_slot_t *slot)
{
	uint8_t bytes[16];
	memcpy(bytes, uart->nodes[node].sampled_inputs, sizeof(bytes));
	uint64_t changes = 0;
	if (uart->config.peek_inputs) {
		memset(bytes, 0xff, sizeof(bytes));
		changes = uart->config.peek_inputs(uart->config.callback_user, slot->slot, bytes);
	}
	uint64_t native_pending;
	if (nodebus_output_read_pin_inputs(uart->config.output_sink, slot->slot,
		0x11, bytes, 0, &native_pending, NULL)) changes = native_pending;
	qr_input_bits(uart, slot, bytes, 1);
	if (uart->nodes[node].magnet.enabled) {
		magnet_inputs(uart, node, bytes);
		changes &= ~UINT64_C(15);
	}
	uint8_t native_request;
	if (nodebus_output_pin_service_requested(uart->config.output_sink, slot->slot, &native_request)) {
		memcpy(uart->nodes[node].sampled_inputs, bytes, sizeof(bytes));
		/* F0 can request enumeration without an input edge. Observation must
		 * retain that request until F0 or an accepted input read clears it.
		 * Native owners qualify their own input edges; comparing their reply
		 * bytes to the legacy all-ones cache would invent a startup edge. */
		if (native_request) uart->nodes[node].traffic_flags |= 1u;
	} else note_input_sample(uart, node, bytes, changes);
	/* Sensor threshold notifications have their own retained-edge state.
	 * Inspect it without consuming it; only 0x11 reports an edge. */
	sample_sensors(uart, slot->slot, bytes, 0);
	for (unsigned i = 0; i < 32; ++i) {
		unsigned bit = uart->sensors[i].base + 11u;
		if (uart->sensors[i].used && uart->sensors[i].node == slot->slot &&
		    uart->sensors[i].threshold_changed && bit < 64 &&
		    (uart->nodes[node].service_mask[bit / 8] & (1u << (bit % 8))))
			uart->nodes[node].traffic_flags |= 1u;
	}
}

static uint8_t next_node(spike2_uart_t *uart)
{
	/* The real bridge returns the lowest requesting address, repeatedly until
	 * serviced or disabled. Enumeration is built by the guest with F0 flags. */
	for (uint8_t node = 1; node < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++node) {
		const machine_nodebus_slot_t *slot = find_wire_slot(uart, node);
		if (!slot) continue;
		refresh_node_service(uart, node, slot);
		if ((uart->nodes[node].traffic_flags & 3u) == 3u)
			return node;
	}
	return 0;
}

static void handle_node_version(
	spike2_uart_t *uart, const machine_nodebus_slot_t *slot,
	uint8_t node, uint8_t response_size, int apply_effects)
{
	uint32_t chip_id = slot ? slot->chip_id : 0;
	uint8_t v1, v2, v3, v0;
	firmware_version_for_slot(uart, slot, node, &v1, &v2, &v3, &v0);
	uint8_t body[11] = {0};
	body[0] = 0x00;
	body[1] = v1;
	body[2] = v2;
	body[3] = v3;
	body[4] = (uint8_t)chip_id;
	body[5] = (uint8_t)(chip_id >> 8);
	body[6] = (uint8_t)(chip_id >> 16);
	body[7] = (uint8_t)(chip_id >> 24);
	uint16_t rate = node_tick_rate(uart, slot, node, v1, v2, v3, v0);
	body[8] = (uint8_t)rate;
	body[9] = (uint8_t)(rate >> 8);
	body[10] = v0;
	if (apply_effects && uart->config.output_sink)
		nodebus_output_set_node_tick_hz(uart->config.output_sink,
			slot ? slot->slot : node, rate);
	queue_node_reply(uart, body, sizeof(body), response_size, node, 0xfe, 0);
}

static void handle_node_status(
	spike2_uart_t *uart, uint8_t node, uint8_t response_size,
	uint8_t logical_node, int apply_effects)
{
	uint8_t body[8] = {0};
	(void)logical_node;
	uint32_t counter = uart->nodes[node].message_count;
	uint32_t faults = uart->nodes[node].faults;
	body[0] = (uint8_t)counter;
	body[1] = (uint8_t)(counter >> 8);
	body[2] = (uint8_t)(counter >> 16);
	body[3] = (uint8_t)(counter >> 24);
	for (unsigned i = 0; i < 4; ++i)
		body[4 + i] = (uint8_t)(faults >> (8u * i));
	if (apply_effects) {
		uart->nodes[node].message_count = 0;
		uart->nodes[node].faults = 0;
	}
	queue_node_reply(uart, body, sizeof(body), response_size, node, 0xff, 0);
}

/* LPC1313 1.33.0 (Bond 60th 1.11.0), verified by original-handler execution:
 * 0x61 reads a 12-bit serial sensor and signed displacement per 16 controller
 * ticks (80 Hz). Bit 10 is weak field; bit 11 invalidates the sample. The
 * digital input at base+11 is a separate latched threshold notification.
 * See docs/platforms/spike2/hardware/magnetic-angle-sensor.md. */
static int sensor_delta(unsigned value, unsigned previous)
{
	int delta = (int)value - (int)previous;
	if (delta > 512) delta -= 1024;
	if (delta < -512) delta += 1024;
	return delta;
}

static uint64_t sensor_window(const spike2_uart_t *uart)
{
	/* Windows GetTickCount64 has ~15.6 ms granularity, coarser than this
	 * 12.5 ms window. The runtime supplies its high-resolution host clock. */
	if (uart->config.monotonic_ns)
		return uart->config.monotonic_ns(uart->config.callback_user) / 12500000u;
	return uart->now_ms / 25 * 2 + (uart->now_ms % 25) * 2 / 25;
}

static void sample_sensor_state(
	const spike2_uart_t *uart, spike2_uart_sensor_t sensors[32],
	spike2_uart_sample_sensor_fn sample, uint8_t node, uint8_t bytes[16],
	int report_inputs)
{
	uint8_t raw[16];
	if (bytes) memcpy(raw, bytes, sizeof(raw));
	else memset(raw, 0xff, sizeof(raw));
	for (size_t i = 0; i < 32; ++i) {
		if (!sensors[i].used || sensors[i].node != node)
			continue;
		unsigned base = sensors[i].base;
		unsigned word = ((unsigned)raw[base / 8] |
			((unsigned)raw[base / 8 + 1] << 8)) >> (base % 8);
		if (sample)
			word = sample(uart->config.callback_user, node, base);
		word &= 0xfff;
		uint64_t window = sensor_window(uart);
		if (!(word & 0x800) && window > sensors[i].window) {
			sensors[i].velocity = window == sensors[i].window + 1
				? (int16_t)(uint16_t)sensors[i].motion : 0;
			sensors[i].motion = 0;
			sensors[i].window = window;
		}
		if (!(word & 0x800)) {
			unsigned angle = word & 0x3ff;
			sensors[i].motion = (int16_t)(uint16_t)(
				sensors[i].motion + sensor_delta(
					angle, sensors[i].previous));
			sensors[i].previous = (uint16_t)angle;
			sensors[i].word = (uint16_t)word;
			int delta = sensor_delta(angle, sensors[i].reference);
			if (delta < 0) delta = -delta;
			if (!(word & 0x400) && sensors[i].threshold &&
			    (unsigned)delta >= sensors[i].threshold &&
			    !sensors[i].threshold_latched) {
				sensors[i].threshold_latched = 1;
				sensors[i].threshold_changed = 1;
			}
		}
		if (report_inputs) {
			/* LPC1313 0x3960 preserves an intervening transition even when
			 * the level has already returned to its last reported value.
			 * A clear/reassert between polls must appear as low, then high. */
			if (sensors[i].threshold_changed) {
				sensors[i].threshold_reported ^= 1;
				sensors[i].threshold_changed =
					sensors[i].threshold_reported != sensors[i].threshold_latched;
			}
			word = (word & 0x7ff) | (sensors[i].threshold_reported << 11);
			for (unsigned offset = 0; offset < 12; ++offset) {
				unsigned bit = base + offset;
				bytes[bit / 8] &= (uint8_t)~(1u << (bit % 8));
				bytes[bit / 8] |= (uint8_t)(((word >> offset) & 1u) << (bit % 8));
			}
		}
	}
}


static void sample_sensors(
	spike2_uart_t *uart, uint8_t node, uint8_t bytes[16], int report_inputs)
{
	sample_sensor_state(uart, uart->sensors, uart->config.sample_sensor,
		node, bytes, report_inputs);
}

void spike2_uart_sensor_tick(spike2_uart_t *uart)
{
	if (!uart || !uart->config.sample_sensor) return;
	uint8_t visited[256] = {0};
	for (size_t i = 0; i < 32; ++i) {
		uint8_t node = uart->sensors[i].node;
		if (uart->sensors[i].used && !visited[node]) {
			visited[node] = 1;
			sample_sensors(uart, node, NULL, 0);
		}
	}
}

static void handle_sensor(
	spike2_uart_t *uart, const uint8_t *request, size_t request_length,
	uint8_t inner_length,
	uint8_t node, uint8_t logical_node, uint8_t response_size, int apply_effects)
{
	uint8_t reply[4] = {0, 8, 0, 0}; /* invalid sample on malformed input */
	if (request_length < 7 || inner_length != 5 ||
	    request[3] > 52 || (request[3] & 3)) {
		queue_node_reply(uart, reply, sizeof(reply), response_size, node, 0x61, 0);
		return;
	}
	spike2_uart_sensor_t preview[32];
	spike2_uart_sensor_t *sensors = uart->sensors;
	if (!apply_effects) {
		memcpy(preview, sensors, sizeof(preview));
		sensors = preview;
	}
	spike2_uart_sample_sensor_fn sample = apply_effects
		? uart->config.sample_sensor : uart->config.observe_sensor;
	size_t index = 32, unused = 32;
	for (size_t i = 0; i < 32; ++i) {
		if (!sensors[i].used) { if (unused == 32) unused = i; }
		else if (sensors[i].node == logical_node &&
		         sensors[i].base == request[3]) { index = i; break; }
	}
	if (index == 32 && unused != 32) {
		index = unused;
		sensors[index].used = 1;
		if (apply_effects)
			spike2_uart_note_periodic_tick(uart, SPIKE2_UART_TICK_SENSOR);
		sensors[index].node = logical_node;
		sensors[index].base = request[3];
		sensors[index].word = 0x800;
		sensors[index].window = sensor_window(uart);
	}
	if (index != 32) {
		uint8_t inputs[16];
		memset(inputs, 0xff, sizeof(inputs));
		if (!sample) {
			if (apply_effects && uart->config.fill_inputs)
				uart->config.fill_inputs(uart->config.callback_user, logical_node, inputs);
			else if (!apply_effects && uart->config.observe_inputs)
				uart->config.observe_inputs(uart->config.callback_user, logical_node, inputs);
		}
		sample_sensor_state(uart, sensors, sample, logical_node, inputs, 0);
		uint16_t word = sensors[index].word;
		uint16_t velocity = (uint16_t)sensors[index].velocity;
		reply[0] = (uint8_t)word; reply[1] = (uint8_t)(word >> 8);
		reply[2] = (uint8_t)velocity; reply[3] = (uint8_t)(velocity >> 8);
		sensors[index].reference = word & 0x3ff;
		sensors[index].threshold = request[4] | ((uint16_t)request[5] << 8);
		if (sensors[index].threshold_latched) {
			sensors[index].threshold_latched = 0;
			sensors[index].threshold_changed = 1;
		}
	}
	queue_node_reply(uart, reply, sizeof(reply), response_size, node, 0x61, 0);
}

static uint16_t magnet_request_age(const spike2_uart_t *uart, uint8_t node)
{
	return (uint16_t)(uart->nodes[node].magnet.request_age |
		((uart->nodes[node].traffic_flags & 1u) ? 0 : 0x8000u));
}

static void handle_inputs(
	spike2_uart_t *uart,
	uint8_t node, uint8_t logical_node,
	uint8_t response_size, int apply_effects, uint8_t cipher_byte)
{
	const machine_nodebus_slot_t *slot = find_wire_slot(uart, node);
	uint8_t body[16];
	uint64_t input_scan_sequence = 0;
	int native = 0;
	uint64_t native_pending = 0;
	uint16_t native_age = 0;
	int magnet = uart->nodes[node].magnet.enabled;
	if (apply_effects) {
		if (slot) refresh_node_service(uart, node, slot);
		memset(body, 0xff, sizeof(body));
		if (uart->config.fill_inputs)
			input_scan_sequence = uart->config.fill_inputs(
				uart->config.callback_user, logical_node, body);
		native = nodebus_output_read_pin_inputs(uart->config.output_sink,
			logical_node, 0x11, body, 1, &native_pending, &native_age);
		qr_input_bits(uart, slot, body, 1);
		magnet_inputs(uart, node, body);
		/* Cache raw inputs, before the sensor threshold overlay. */
		note_input_sample(uart, node, body, 0);
		sample_sensors(uart, logical_node, body, 1);
		if (magnet) native_age = magnet_request_age(uart, node);
		uart->nodes[node].traffic_flags &= (uint8_t)~1u;
		uint8_t native_request;
		if (nodebus_output_pin_service_requested(uart->config.output_sink, logical_node, &native_request)
		    ? native_request : native_pending != 0) uart->nodes[node].traffic_flags |= 1u;
	} else {
		/* The ordinary peek and sample callbacks consume notification/level
		 * queues. Preview only the reply; never temporarily replace live state. */
		spike2_uart_sensor_t sensors[32];
		memcpy(sensors, uart->sensors, sizeof(sensors));
		memcpy(body, uart->nodes[node].sampled_inputs, sizeof(body));
		if (uart->config.observe_inputs) {
			memset(body, 0xff, sizeof(body));
			uart->config.observe_inputs(uart->config.callback_user, logical_node, body);
		}
		native = nodebus_output_read_pin_inputs(uart->config.output_sink,
			logical_node, 0x11, body, 0, NULL, &native_age);
		qr_input_bits(uart, slot, body, 0);
		magnet_inputs(uart, node, body);
		if (magnet) native_age = magnet_request_age(uart, node);
		sample_sensor_state(uart, sensors, uart->config.observe_sensor,
			logical_node, body, 1);
	}
	/* LPC812 0x2ba0 rotates the optional challenge across eight bytes. */
	if (native || magnet) {
		for (unsigned byte = 0; byte < 8; ++byte) {
			unsigned rotate = byte & 7;
			body[byte] ^= (uint8_t)((cipher_byte << rotate) | (cipher_byte >> ((8 - rotate) & 7)));
		}
		body[8] = (uint8_t)native_age;
		body[9] = (uint8_t)(native_age >> 8);
	}
	queue_node_reply(uart, body, (native || magnet) ? 10 : sizeof(body), response_size, node, 0x11,
		input_scan_sequence);
}

/* Locate a synthetic factory/calibration block for a node, if the profile
 * declares one (a Radium mech board such as King Kong's node-10 Multi-Servo
 * SPI board). Returns NULL for ordinary nodes, which keeps the F2 reply empty
 * (fail-closed) exactly as before. */
static const machine_nodebus_factory_block_t *factory_block_for_node(
	const spike2_uart_t *uart, uint8_t node)
{
	const machine_nodebus_profile_t *nodebus = nodebus_profile(uart);
	if (!nodebus || !nodebus->factory_blocks)
		return NULL;
	for (size_t index = 0; index < nodebus->factory_block_count; index++) {
		if (nodebus->factory_blocks[index].node == node)
			return &nodebus->factory_blocks[index];
	}
	return NULL;
}

/* Build the 64-byte factory block the guest's mech-board reader validates:
 * byte[0] board type, bytes[1..3] the game key, six calibration values at
 * bytes[4..9], their sum XOR 0x93d3 at checksum_offset, and the shared factory
 * magic 9a 78 54 32 at byte 0x3c. King Kong copies these six bytes into its
 * operator adjustments, so a zero placeholder would erase a valid calibration.
 * Uses the shared factory-block layout with a profile-specific checksum
 * position and payload width. */
static void build_factory_block(
	const machine_nodebus_factory_block_t *factory, uint8_t block[64])
{
	memset(block, 0, 64);
	block[0] = factory->type_byte;
	block[1] = (uint8_t)factory->key[0];
	block[2] = (uint8_t)factory->key[1];
	block[3] = (uint8_t)factory->key[2];
	uint16_t sum = 0;
	for (int index = 4; index <= 9; index++) {
		block[index] = factory->calibration[index - 4];
		sum = (uint16_t)(sum + block[index]);
	}
	uint16_t checksum = (uint16_t)(sum ^ 0x93d3u);
	if (factory->checksum_offset + 1u < 64u) {
		block[factory->checksum_offset] = (uint8_t)checksum;
		block[factory->checksum_offset + 1u] = (uint8_t)(checksum >> 8);
	}
	static const uint8_t factory_magic[4] = {0x9au, 0x78u, 0x54u, 0x32u};
	memcpy(block + 60, factory_magic, sizeof(factory_magic));
}

/* Answer a mech-board F2 (0xf2) read with a window of the factory block. The
 * first inner byte is the read offset (as in the shared F2 factory read);
 * the guest copies the returned bytes into its node record and validates the
 * magic + key + checksum there. */
static void handle_factory_block(
	spike2_uart_t *uart,
	const uint8_t *request,
	size_t request_length,
	uint8_t response_size,
	uint8_t node,
	const machine_nodebus_factory_block_t *factory)
{
	int data_size = (int)response_size - 2;
	if (data_size < 0 || response_size > 64)
		return;
	uint8_t block[64];
	build_factory_block(factory, block);
	uint8_t offset = request_length > 3 ? request[3] : 0;
	uint8_t body[64] = {0};
	for (int index = 0; index < data_size; index++) {
		int source = (int)offset + index;
		body[index] = source < 64 ? block[source] : 0;
	}
	queue_node_reply(
		uart, body, (size_t)data_size, response_size, node, 0xf2, 0);
}

static void handle_qr_status(
	spike2_uart_t *uart,
	const uint8_t *request,
	size_t request_length,
	uint8_t inner_length,
	uint8_t response_size,
	uint8_t node, int apply_effects)
{
	int data_size = (int)response_size - 2;
	if (data_size < 0 || response_size > 64)
		return;
	spike2_uart_qr_pending_fn pending = apply_effects
		? uart->config.qr_pending : uart->config.observe_qr_pending;
	spike2_uart_qr_chunk_fn chunk = apply_effects
		? uart->config.qr_chunk : uart->config.observe_qr_chunk;
	uint8_t body[64] = {0};
	uint8_t subcommand =
		(inner_length >= 2 && request_length > 3) ? request[3] : 0xff;
	if (nodebus_census_enabled()) {
		static uint8_t seen_subcommand[256];
		if (!seen_subcommand[subcommand]) {
			seen_subcommand[subcommand] = 1;
			const spike2_uart_write_context_t *context =
				uart->active_write_context_valid
					? &uart->active_write_context
					: NULL;
			kiki_run_log_fprintf(
				stderr, "nodebus_bridge.log",
				"[nodebus] [qr] first subcommand=0x%02x inner_len=%u "
				"response_size=%u tid=%u pc=0x%08x lr=0x%08x\n",
				subcommand, inner_length, response_size,
				context ? context->tid : 0u,
				context ? context->pc : 0u,
				context ? context->link_register : 0u);
		}
	}
	if (subcommand == 0x00) {
		static const char ready[] = "READY";
		int name_capacity = data_size < 8 ? data_size : 8;
		int name_length = (int)sizeof(ready) - 1;
		if (name_length > name_capacity)
			name_length = name_capacity;
		if (name_length > 0)
			memcpy(body, ready, (size_t)name_length);
		if (data_size >= 10) {
			const machine_nodebus_slot_t *slot = find_wire_slot(uart, node);
			uint8_t v1, v2, v3, v0;
			firmware_version_for_slot(
				uart, slot, node, &v1, &v2, &v3, &v0);
			body[8] = v2;
			body[9] = v1;
		}
	} else if (subcommand == 0x05 && data_size >= 3 &&
	           pending) {
		uint16_t length = 0;
		uint8_t status = 0;
		if (apply_effects) uart->nodes[node].qr_length = 0;
		if (pending(
		        uart->config.callback_user, &length, &status) && length) {
			if (apply_effects) uart->nodes[node].qr_length = length;
			body[0] = (uint8_t)length;
			body[1] = (uint8_t)(length >> 8);
			body[2] = status;
			if (apply_effects && nodebus_census_enabled())
				kiki_run_log_fprintf(
					stderr, "nodebus_bridge.log",
					"[nodebus] [qr] announced pending scan "
					"length=%u status=%u\n",
					(unsigned)length, (unsigned)status);
		}
	} else if (subcommand == 0x06 && data_size > 0 && inner_length >= 5 &&
	           request_length > 6 &&
	           chunk) {
		uint16_t offset = (uint16_t)((uint16_t)request[4] |
		                             ((uint16_t)request[5] << 8));
		uint8_t requested = request[6];
		size_t copied = chunk(
			uart->config.callback_user, offset, requested,
			body, (size_t)data_size);
		if (apply_effects && copied && uart->nodes[node].qr_length &&
		    (size_t)offset + copied >= uart->nodes[node].qr_length) {
			/* Retain the completed scan's STRING falling edge even when a
			 * replacement arrives before the next input poll. Do not query
			 * qr_pending here: it could already describe that replacement. */
			uart->nodes[node].qr_length = 0;
			uart->nodes[node].sampled_inputs[0] &= (uint8_t)~2u;
			if (uart->nodes[node].service_mask[0] & 2u)
				uart->nodes[node].traffic_flags |= 1u;
		}
		if (apply_effects && copied && nodebus_census_enabled())
			kiki_run_log_fprintf(
				stderr, "nodebus_bridge.log",
				"[nodebus] [qr] delivered scan chunk "
				"offset=%u requested=%u copied=%zu\n",
				(unsigned)offset, (unsigned)requested, copied);
	}
	queue_node_reply(
		uart, body, (size_t)data_size, response_size, node, 0xf2, 0);
}

static void handle_serial(
	spike2_uart_t *uart,
	const machine_nodebus_slot_t *slot,
	uint8_t node,
	const uint8_t *request,
	size_t request_length,
	uint8_t response_size)
{
	uint8_t body[16] = {0};
	uint8_t subindex = request_length > 3 ? request[3] : 0;
	if (subindex == 0) {
		if (slot && slot->role == NODEBUS_SLOT_ROLE_QR_READER) {
			uint8_t v1, v2, v3, v0;
			firmware_version_for_slot(
				uart, slot, node, &v1, &v2, &v3, &v0);
			body[4] = v1;
			body[5] = v2;
		}
		uint32_t serial = serial_for_slot(uart, slot, node);
		body[8] = (uint8_t)serial;
		body[9] = (uint8_t)(serial >> 8);
		body[10] = (uint8_t)(serial >> 16);
		body[11] = (uint8_t)(serial >> 24);
	}
	queue_node_reply(uart, body, sizeof(body), response_size, node, 0xf9, 0);
}

/* KIKI_LOG_NODE_LCD=1: one line per LCD selection/brightness command. The
 * environment is read once; when unset the cost is one predictable branch. */
static int node_lcd_log_enabled(void)
{
	static int state = -1;
	if (state < 0) {
		const char *value = kiki_diagnostic_getenv("KIKI_LOG_NODE_LCD");
		state = value && value[0] && strcmp(value, "0") != 0;
	}
	return state;
}

void spike2_uart_lcd_tick(spike2_uart_t *uart, uint64_t now_ns)
{
	if (!uart)
		return;
	for (unsigned node = 0; node < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++node) {
		if (!uart->lcd_used[node])
			continue;
		spike2_lcd_tick(&uart->lcd[node], now_ns);
		for (uint8_t panel = 0; panel < SPIKE2_LCD_PANELS; ++panel) {
			uint32_t frame;
			uint8_t brightness;
			if (spike2_lcd_take_frame(&uart->lcd[node], panel, &frame,
			        &brightness) && uart->config.lcd_frame)
				uart->config.lcd_frame(uart->config.callback_user,
					(uint8_t)node, panel, frame, brightness, now_ns);
		}
	}
}

void spike2_uart_lcd_rebase(spike2_uart_t *uart, uint64_t captured_ns,
	uint64_t now_ns)
{
	for (unsigned node = 0; node < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++node)
		if (uart->lcd_used[node])
			spike2_lcd_rebase(&uart->lcd[node], captured_ns, now_ns);
}

static void reset_lcd_controllers(spike2_uart_t *uart)
{
	memset(uart->lcd_used, 0, sizeof(uart->lcd_used));
	uint64_t now_ns = uart->config.monotonic_ns
		? uart->config.monotonic_ns(uart->config.callback_user)
		: uart->now_ms * UINT64_C(1000000);
	for (uint8_t wire = 1; wire < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++wire) {
		const machine_nodebus_slot_t *slot = find_wire_slot(uart, wire);
		if (!slot || slot->role != NODEBUS_SLOT_ROLE_LCD_INSERT ||
		    slot->slot >= SPIKE2_UART_BLOCKED_SLOT_COUNT)
			continue;
		spike2_lcd_init(&uart->lcd[slot->slot]);
		spike2_lcd_tick(&uart->lcd[slot->slot], now_ns);
		uart->lcd_used[slot->slot] = 1;
	}
	spike2_uart_refresh_periodic_tick(uart);
}

void spike2_uart_init(
	spike2_uart_t *uart, const spike2_uart_config_t *config)
{
	if (!uart)
		return;
	memset(uart, 0, sizeof(*uart));
	atomic_init(&uart->periodic_tick_mask, 0);
	atomic_init(&uart->host_now_ms, 0);
	uart->log_nodebus_cached = -1;
	uart->read_provenance_window_generation = 1;
	if (config)
		uart->config = *config;
	uart->boards = nodebus_provider_for_platform(
		uart->config.profile ? uart->config.profile->platform : NULL);
	reset_node_protocols(uart);
	reset_lcd_controllers(uart);
	if (uart->config.monotonic_ns)
		spike2_uart_lighting_tick(uart,
			uart->config.monotonic_ns(uart->config.callback_user));
}

void spike2_uart_lighting_tick(spike2_uart_t *uart, uint64_t now_ns)
{
	if (uart)
		nodebus_bridge_lamp_advance(&uart->bridge_lamp, now_ns);
}

void spike2_uart_reset(spike2_uart_t *uart)
{
	if (!uart)
		return;
	reset_node_protocols(uart);
	memset(uart->response_sequences, 0, sizeof(uart->response_sequences));
	memset(
		uart->response_source_identities, 0,
		sizeof(uart->response_source_identities));
	uart->response_head = 0;
	uart->response_length = 0;
	uart->dropped_responses = 0;
	uart->output_errors = 0;
	uart->uart_write_sequence = 0;
	uart->driver_command_sequence = 0;
	uart->driver_command_write_index = 0;
	uart->driver_command_count = 0;
	memset(uart->driver_commands, 0, sizeof(uart->driver_commands));
	uart->motor_command_total = 0;
	uart->motor_malformed_commands = 0;
	memset(uart->motor_commands, 0, sizeof(uart->motor_commands));
	/* A switch-targeted output is a drive direction, not a position: a host
	 * left holding a nonzero one would keep moving the mech across the
	 * restart, so stop it before the slots are forgotten. */
	for (uint32_t index = 0; index < SPIKE2_UART_MOTOR_SLOT_COUNT; index++) {
		spike2_uart_motor_slot_t *slot = &uart->motor_slots[index];
		if (slot->used && slot->switch_targeted)
			spike2_motor_publish_drive(uart, slot, 0);
	}
	memset(uart->motor_slots, 0, sizeof(uart->motor_slots));
	memset(uart->sensors, 0, sizeof(uart->sensors));
	uart->now_ms = 0;
	atomic_store_explicit(&uart->host_now_ms, 0, memory_order_release);
	reset_lcd_controllers(uart);
	uart->input_response_sequence = 0;
	uart->input_response_write_index = 0;
	uart->input_response_count = 0;
	memset(uart->input_responses, 0, sizeof(uart->input_responses));
	uart->uart_read_sequence = 0;
	uart->uart_discard_sequence = 0;
	uart->untracked_consumed_bytes = 0;
	uart->read_provenance_sequence = 0;
	uart->read_provenance_window_generation = 1;
	uart->read_provenance_cleared_window_records = 0;
	uart->read_provenance_write_index = 0;
	uart->read_provenance_count = 0;
	memset(uart->read_provenance, 0, sizeof(uart->read_provenance));
	uart->active_write_sequence = 0;
	uart->active_request_hash = 0;
	uart->active_request_length = 0;
	uart->active_inner_length = 0;
	memset(&uart->active_write_context, 0, sizeof(uart->active_write_context));
	uart->active_write_context_valid = 0;
	if (uart->config.node_request_reset)
		uart->config.node_request_reset(
			uart->config.node_request_user);
}

size_t spike2_uart_write(
	spike2_uart_t *uart, const uint8_t *request, size_t request_length)
{
	return spike2_uart_write_with_context(
		uart, request, request_length, NULL);
}

static int node_request_checksum_valid(const uint8_t *request, size_t length)
{
	/* Check the original wire address before logical aliases. The trailing
	 * bridge reply hint is outside the pin receiver's checksum domain. Cipher
	 * encodings are unsupported here and must not reach a plaintext decoder. */
	if (!request || length < 4 || length > SPIKE2_UART_REQUEST_CAPACITY ||
	    (request[0] & 0xc0u) != 0x80u || request[1] < 2 ||
	    (size_t)request[1] + 2u > length)
		return 0;
	uint8_t sum = 0;
	for (size_t i = 0; i < (size_t)request[1] + 2u; ++i)
		sum = (uint8_t)(sum + request[i]);
	return sum == 0;
}

static int node_request_capacity_valid(const spike2_uart_t *uart, const uint8_t *request)
{
	const machine_nodebus_slot_t *slot = find_wire_slot(uart, request[0] & 0x7fu);
	if (slot && slot->role == NODEBUS_SLOT_ROLE_LCD_INSERT)
		return request[1] <= SPIKE2_LCD_RECEIVE_PAYLOAD_CAPACITY + 2u;
	const nodebus_lighting_application_t *app = slot
		? nodebus_lighting_application_for_slot(uart->boards, nodebus_profile(uart), slot->slot) : NULL;
	if (app) return request[1] <= app->receive_payload_capacity + 2u;
	return !slot || !nodebus_ws_protocol_for_slot(uart->boards, nodebus_profile(uart), slot->slot) ||
		request[1] <= nodebus_ws_receive_payload_capacity_for_slot(
			uart->boards, nodebus_profile(uart), slot->slot) + 2u;
}

static void lcd_packet_end(spike2_uart_t *uart, uint8_t node, uint8_t inner_length)
{
	/* LCD 1.33 main decrements after dispatch, even for ignored broadcasts.
	 * Addressed F2 completes inside its owner; F1 spins before this boundary.
	 * Each receiver independently rejects broadcasts above its own capacity. */
	if (inner_length > SPIKE2_LCD_RECEIVE_PAYLOAD_CAPACITY + 2u) return;
	for (uint8_t target = 1; target < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++target) {
		if (node && target != node) continue;
		const machine_nodebus_slot_t *slot = find_wire_slot(uart, target);
		if (slot && slot->role == NODEBUS_SLOT_ROLE_LCD_INSERT &&
		    slot->slot < SPIKE2_UART_BLOCKED_SLOT_COUNT && uart->lcd_used[slot->slot])
			spike2_lcd_packet_end(&uart->lcd[slot->slot]);
	}
}

static void receive_lighting(spike2_uart_t *uart)
{
	const machine_profile_t *profile = uart->config.profile;
	if (!profile || !profile->platform || strcmp(profile->platform, "spike2") ||
	    !profile->netbridge_version || strcmp(profile->netbridge_version, "0.5.0") || !profile->nodebus) return;
	const machine_nodebus_profile_t *nb = profile->nodebus;
	uint32_t receivers = 0;
	for (size_t i = 0; i < nb->populated_slot_count + nb->optional_slot_count; ++i) {
		const machine_nodebus_slot_t *slot;
		if (i < nb->populated_slot_count) {
			slot = &nb->populated_slots[i];
		} else {
			const machine_nodebus_optional_slot_t *optional = &nb->optional_slots[i - nb->populated_slot_count];
			if (!optional_slot_enabled(uart, optional)) continue;
			slot = &optional->slot;
		}
		if ((slot->role == NODEBUS_SLOT_ROLE_PINNODE || slot->role == NODEBUS_SLOT_ROLE_WS2812NODE) &&
		    slot->slot < NODEBUS_LED_SHADOW_SLOTS)
			receivers |= UINT32_C(1) << slot->slot;
	}
	/* All forwarded bytes share the accepted write's nominal timestamp.
	 * Reload independently of address, checksum and per-command suppression:
	 * a custom command owner does not replace the physical receive lifecycle. */
	nodebus_output_receive_lighting(uart->config.output_sink, receivers);
}

int spike2_uart_preflight_write(
	const spike2_uart_t *uart,
	const uint8_t *request,
	size_t request_length)
{
	if (!uart || !uart->config.node_request_preflight ||
	    !node_request_checksum_valid(request, request_length) || !node_request_capacity_valid(uart, request))
		return SPIKE2_UART_NODE_REQUEST_READY;
	uint8_t command = request[2];
	if (command == 0xf1 || command == 0xf0)
		return SPIKE2_UART_NODE_REQUEST_READY;
	return uart->config.node_request_preflight(
		uart->config.node_request_user,
		request[0] & 0x7fu, command);
}

void spike2_uart_note_node_request_blocked(
	spike2_uart_t *uart, uint64_t blocked_nanoseconds)
{
	if (uart && uart->config.node_request_blocked)
		uart->config.node_request_blocked(
			uart->config.node_request_user, blocked_nanoseconds);
}

static size_t dispatch_uart_write(
	spike2_uart_t *uart, const uint8_t *request, size_t request_length,
	const spike2_uart_write_context_t *context)
{
	if (!uart || !request || request_length == 0)
		return 0;
	if (spike2_uart_preflight_write(
	        uart, request, request_length) ==
	    SPIKE2_UART_NODE_REQUEST_WOULD_BLOCK)
		return 0;
	uint64_t write_sequence = ++uart->uart_write_sequence;
	if (spike2_uart_log_nodebus_enabled(uart))
		kiki_nodebus_record_always("spike2", uart->config.profile ? uart->config.profile->profile_id : NULL,
			"wire", "request", request[0] & 0x7f,
			(request[0] & 0x80u) && request_length >= 3 ? request[2] : request[0],
			request, request_length);
	uint8_t first = request[0];
	if (first == 0x00) {
		/* netbridge 0.5.0 polls node addresses during enumeration. Even an
		 * empty bus transmits marked 1f, reloading qualified lamp receivers. */
		receive_lighting(uart);
		uint8_t node = next_node(uart);
		(void)queue_bytes(uart, &node, 1);
		return request_length;
	}
	if ((first & 0x80u) == 0) {
		if (uart->config.monotonic_ns)
			spike2_uart_lighting_tick(uart,
				uart->config.monotonic_ns(uart->config.callback_user));
		switch (first) {
		case 0x07:
		case 0x08:
			if (request_length >= 3 && request[1] == 1) {
				uint8_t bit = first == 0x07 ? 1u : 2u;
				if (request[2])
					uart->bridge_control_flags |= bit;
				else
					uart->bridge_control_flags &= (uint8_t)~bit;
			}
			break;
		case 0x09:
			if (request_length >= 4 && request[1] == 2)
				(void)nodebus_bridge_lamp_command(&uart->bridge_lamp,
					first, request + 2, request[1]);
			break;
		case 0x0b:
			if (request_length >= 3 && request[1] == 1)
				(void)nodebus_bridge_lamp_command(&uart->bridge_lamp,
					first, request + 2, request[1]);
			break;
		case 0x0a: {
			if (request_length >= 2 && request[1] == 0) {
				/* netbridge 0.5.0 controls plus current backbox brightness.
				 * Bit 2 retains the healthy-watchdog assumption. */
				uint8_t response[] = {uart->bridge_control_flags | 4u,
					nodebus_bridge_lamp_value(&uart->bridge_lamp)};
				(void)queue_bytes(uart, response, sizeof(response));
			}
			break;
		}
		case 0x03: {
			static const uint8_t response[] = {0x00, 0x05, 0x00};
			(void)queue_bytes(uart, response, sizeof(response));
			break;
		}
		case 0x05: {
			uint8_t response[4];
			for (unsigned i = 0; i < 4; ++i)
				response[i] = (uint8_t)(uart->bridge_status >> (8u * i));
			uart->bridge_status = 0;
			(void)queue_bytes(uart, response, sizeof(response));
			break;
		}
		default:
			break;
		}
		return request_length;
	}
	if (request_length < 3) {
		receive_lighting(uart);
		return request_length;
	}

	/* Preserve unsupported address/cipher encodings as absent nodes rather
	 * than aliasing them onto a live board. */
	uint8_t node = first & 0x7fu;
	uint8_t inner_length = request[1];
	uint8_t command = request[2];
	uint8_t response_size =
		(size_t)inner_length + 2u < request_length
			? request[(size_t)inner_length + 2u]
			: 0;
	/* Ahead of the enumeration, blocking and routing gates below, so the census
	 * records the frame whichever branch it goes on to take. */
	log_node_request_census(node, command, inner_length);
	char rx_detail[32];
	(void)snprintf(
		rx_detail, sizeof(rx_detail), "hint=%u", response_size);
	nodebus_summary_count(
		0, "rx", node, command, inner_length, rx_detail);
	uart->active_write_sequence = write_sequence;
	uart->active_request_hash = request_hash(request, request_length);
	uart->active_request_length = request_length > UINT32_MAX
		? UINT32_MAX : (uint32_t)request_length;
	uart->active_inner_length = inner_length;
	uart->active_write_context_valid = context != NULL;
	if (context)
		uart->active_write_context = *context;
	if (!node_request_checksum_valid(request, request_length)) {
		receive_lighting(uart);
		/* UART observation and bridge reply handling survive node rejection.
		 * No external owner, node counter or command side effect sees this frame. */
		queue_absent_node(uart, response_size, node, command);
		return request_length;
	}

	const machine_nodebus_slot_t *slot = find_wire_slot(uart, node);
	uint8_t logical_node = slot ? slot->slot : node;
	if (!node_request_capacity_valid(uart, request)) {
		receive_lighting(uart);
		queue_absent_node(uart, response_size, node, command);
		return request_length;
	}
	if (slot && node != 0 && node < SPIKE2_UART_BLOCKED_SLOT_COUNT)
		uart->nodes[node].message_count++;
	/* Original pinnode 1.33/1.35/1.37 dispatch only accepts F0/F1 as
	 * broadcasts. A broadcast service-mask write must have no effect. */
	if (node == 0 && command == 0x71) {
		receive_lighting(uart);
		lcd_packet_end(uart, node, inner_length);
		return request_length;
	}
	if (command == 0xf1 || command == 0xf0) {
		receive_lighting(uart);
		/* F0 applies (mask,value) to each addressed board, including a broadcast.
		 * A broadcast is not part of any board's addressed-message counter. */
		for (uint8_t target = 1; target < SPIKE2_UART_BLOCKED_SLOT_COUNT; ++target) {
			if ((node && target != node) || !find_wire_slot(uart, target)) continue;
			if (find_wire_slot(uart, target)->role == NODEBUS_SLOT_ROLE_LCD_INSERT &&
			    inner_length > SPIKE2_LCD_RECEIVE_PAYLOAD_CAPACITY + 2u) continue;
			/* Observe pending physical edges under the old mask before a
			 * control write. Enabling a mask must not request an old masked
			 * transition (original pinnode 1.33/1.35/1.37 behavior). */
			if (command != 0xf1)
				refresh_node_service(uart, target, find_wire_slot(uart, target));
			if (command == 0xf1) {
				reset_node_protocol(uart, target, 4u); /* watchdog reset */
			} else if (command == 0xf0 && inner_length >= 3 &&
			           request_length >= (size_t)inner_length + 2u) {
				(void)nodebus_output_accept_lighting(uart->config.output_sink,
					find_wire_slot(uart, target)->slot, command, request + 3,
					(size_t)inner_length - 2u);
				uint8_t mask = request[3] >> 4;
				uart->nodes[target].traffic_flags =
					(uart->nodes[target].traffic_flags & (uint8_t)~mask) |
					(request[3] & mask);
			}
		}
		if (command == 0xf0) lcd_packet_end(uart, node, inner_length);
		nodebus_summary_count(4, "noreply", node, command, inner_length, "node_control");
		return request_length;
	}
	if (is_disconnected_qr_node(uart, node)) {
		receive_lighting(uart);
		if (response_size != 0)
			queue_absent_node(uart, response_size, node, command);
		return request_length;
	}

	spike2_uart_node_route_t node_route;
	memset(&node_route, 0, sizeof(node_route));
	if ((size_t)inner_length + 2u <= request_length &&
	    request_length <= SPIKE2_UART_REQUEST_CAPACITY &&
	    uart->config.node_request_route) {
		int route_result = uart->config.node_request_route(
			uart->config.node_request_user,
			request, request_length, node,
			slot ? (uint32_t)slot->role
			     : (uint32_t)NODEBUS_SLOT_ROLE_UNKNOWN,
			command, response_size, &node_route);
		if (route_result == SPIKE2_UART_NODE_REQUEST_WOULD_BLOCK) {
			/* The transport has not accepted this write. A host-ring retry
			 * must count only the later accepted addressed message. */
			if (slot && node != 0 && node < SPIKE2_UART_BLOCKED_SLOT_COUNT)
				uart->nodes[node].message_count--;
			return 0;
		}
		if (node_route.response_body_length >
		    SPIKE2_UART_NODE_RESPONSE_BODY_CAPACITY)
			node_route.has_response = 0;
	}

	/* No remaining branch can refuse this write. Service expiry under the old
	 * lighting state and reload before applying the accepted command. */
	receive_lighting(uart);
	if (node_route.has_response)
		queue_node_reply(uart, node_route.response_body,
			node_route.response_body_length, response_size, node, command, 0);
	/* Capture/backpressure and external ownership precede command mutation. */
	if (!node_route.suppress && !(node && command == 0xf2))
		lcd_packet_end(uart, node, inner_length);

	if (command == 0x70) {
		/* Only applications compared with the original raw scanner.
		 * Capture, checksum, presence and external ownership precede us. */
		if (slot && node < SPIKE2_UART_BLOCKED_SLOT_COUNT && !node_route.suppress &&
		    nodebus_pin_input_for_slot(uart->boards, nodebus_profile(uart), logical_node))
			(void)nodebus_pin_input_configure(&uart->nodes[node].input_filter,
				request + 3, (size_t)inner_length - 2u);
		nodebus_summary_count(4, "noreply", node, command, inner_length, "input_debounce");
		return request_length;
	}
	if (command == 0x71) {
		/* Addressed service-mask writes remain part of the custom-board
		 * contract: capture and backpressure precede any built-in mutation. */
		int combined = nodebus_ws_pin_application_for_slot(uart->boards, nodebus_profile(uart), logical_node) != NULL;
		if (slot && node < SPIKE2_UART_BLOCKED_SLOT_COUNT && !node_route.suppress &&
		    ((combined && inner_length >= 4 && request_length >= (size_t)inner_length + 2u) ||
		     (!combined && inner_length == 10 && request_length >= (size_t)inner_length + 2u))) {
			/* Observe old masked edges before enabling a new service mask. */
			refresh_node_service(uart, node, slot);
			if (combined) {
				memset(uart->nodes[node].service_mask, 0, 8);
				memcpy(uart->nodes[node].service_mask, request + 3, 2);
			} else memcpy(uart->nodes[node].service_mask, request + 3, 8);
			(void)nodebus_output_accept_lighting(uart->config.output_sink,
				logical_node, command, request + 3, (size_t)inner_length - 2u);
		}
		nodebus_summary_count(4, "noreply", node, command, inner_length, "node_control");
		return request_length;
	}

	/* The LPC812 shares opcode 0x50 with the motor block, not its format.
	 * The command has no reply. Suppressed writes cannot change the node. */
	if (command == 0x50 && node < SPIKE2_UART_BLOCKED_SLOT_COUNT &&
	    uart->nodes[node].magnet.enabled) {
		if (!node_route.suppress && inner_length >= 8) {
			uint8_t previous = uart->nodes[node].magnet.raw;
			magnet_command(&uart->nodes[node].magnet, request + 3);
			magnet_changed(uart, node, previous);
		}
		return request_length;
	}

	/* Ahead of every dispatch gate so the observation survives whichever branch
	 * the frame would otherwise take, including the absent-node reply. */
	if (is_motor_command(command)) {
		handle_motor_command(
			uart, request, request_length, node, logical_node,
			inner_length, command, write_sequence);
		if (!node_route.suppress || (!node_route.has_response && response_size >= 2))
			spike2_decode_motor_command(
				uart, request, request_length, node, logical_node,
				command, node_route.has_response ? 0 : response_size,
				!node_route.suppress);
		return request_length;
	}

	/* The original WS C parser reports invalid opcodes independently of LP
	 * presentation. Preserve custom ownership and addressed-node routing. */
	if (slot && !node_route.suppress && command >= 0xc5 && command <= 0xce &&
	    nodebus_ws_protocol_for_slot(uart->boards, nodebus_profile(uart), logical_node))
		uart->nodes[node].faults |= NODEBUS_WS_INVALID_COMMAND_FAULT;

	int native_driver = nodebus_pin_output_owned(uart->config.output_sink, logical_node) && nodebus_pin_output_command(command);
	if (is_driver_command(command) || native_driver || command == 0x14 || command == 0x50 || command == 0x72 ||
	    (command >= 0x80 && command <= 0xbfu) ||
	    (command >= 0xc0 && command <= 0xcf &&
	     (nodebus_lighting_application_for_slot(uart->boards, nodebus_profile(uart), logical_node) ||
	      nodebus_ws_protocol_for_slot(uart->boards, nodebus_profile(uart), logical_node)))) {
		int output_result = 0;
		if (!node_route.suppress && uart->config.output_sink) {
			/* Node acceptance excludes the optional bridge reply hint. Supply
			 * a normalized hint even when this accepted wire prefix omitted it. */
			uint8_t decoded_request[SPIKE2_UART_REQUEST_CAPACITY];
			size_t decoded_length = (size_t)inner_length + 3u;
			memcpy(decoded_request, request, decoded_length - 1u);
			decoded_request[0] = (uint8_t)(0x80u | logical_node);
			decoded_request[decoded_length - 1u] = response_size;
			if (slot && native_driver) {
				nodebus_pin_driver_event_t event;
				(void)nodebus_output_accept_command_result(uart->config.output_sink,
					logical_node, command, request + 3, (size_t)inner_length - 2u, &event);
				output_result = nodebus_output_decode_accepted_request(uart->config.output_sink, decoded_request, decoded_length);
				if (event.reply_length) queue_node_reply(uart, event.reply, event.reply_length, response_size, node, command, 0);
			} else output_result = slot
				? nodebus_output_decode_request(uart->config.output_sink, decoded_request, decoded_length)
				: nodebus_output_decode_accepted_request(uart->config.output_sink, decoded_request, decoded_length);
			if (output_result < 0)
				uart->output_errors++;
		}
		if (is_driver_command(command) || native_driver)
			record_driver_command(
				uart, request, request_length, node, command,
				write_sequence, context, output_result);
		return request_length;
	}
	if (is_stepper_slot(uart, slot, logical_node, request, request_length) &&
	    is_stepper_command(command)) {
		if (!node_route.suppress) {
			/* Stepper frames share the motor-block trace switch; the
			 * 0x38..0x3d status polls are not traced. */
			log_motor_command_traced(
				request, request_length, node, logical_node, command);
			handle_stepper_command(
				uart, request, request_length, logical_node,
				inner_length, command);
		}
		return request_length;
	}
	if (slot && slot->role == NODEBUS_SLOT_ROLE_LCD_INSERT &&
	    command == 0xf2 && logical_node < SPIKE2_UART_BLOCKED_SLOT_COUNT) {
		if (!node_route.suppress || (!node_route.has_response && response_size >= 2)) {
			spike2_lcd_t preview;
			spike2_lcd_t *lcd = &uart->lcd[logical_node];
			if (node_route.suppress) {
				preview = *lcd;
				lcd = &preview;
			}
			if (!uart->lcd_used[logical_node]) {
				spike2_lcd_init(lcd);
				if (!node_route.suppress) {
					uart->lcd_used[logical_node] = 1;
					spike2_uart_note_periodic_tick(uart, SPIKE2_UART_TICK_LCD);
				}
			}
			uint64_t now_ns = uart->config.monotonic_ns
				? uart->config.monotonic_ns(uart->config.callback_user)
				: uart->now_ms * UINT64_C(1000000);
			if (node_route.suppress)
				spike2_lcd_tick(lcd, now_ns);
			else
				spike2_uart_lcd_tick(uart, now_ns);
			spike2_lcd_media_info_t media = {0};
			if (uart->config.lcd_media_info)
				uart->config.lcd_media_info(uart->config.callback_user,
					logical_node, &media);
			uint8_t reply[12];
			if (node_lcd_log_enabled()) {
				char text[200];
				if (spike2_lcd_describe(request + 3,
				        inner_length >= 2 ? inner_length - 2u : 0u,
				        text, sizeof(text)))
					kiki_run_log_printf("nodebus_bridge.log",
						"[node-lcd] t=%.3f node=%u cmd %s\n",
						(double)now_ns / 1e9, (unsigned)logical_node, text);
			}
			size_t bytes = spike2_lcd_command(lcd, request + 3,
				inner_length >= 2 ? inner_length - 2u : 0u,
				&media, reply);
			if (!node_route.has_response)
				queue_node_reply(uart, reply, bytes, response_size,
					node, command, 0);
		}
		return request_length;
	}
	if (node_route.has_response)
		return request_length;
	if (is_stepper_slot(uart, slot, logical_node, request, request_length) &&
	    command >= 0x38 && command <= 0x3d) {
		handle_stepper_status(
			uart, node, command, response_size, logical_node, !node_route.suppress);
		return request_length;
	}
	if (!slot) {
		queue_absent_node(uart, response_size, node, command);
		return request_length;
	}
	if (response_size < 2 && node_route.suppress)
		return request_length;
	/* The bridge hint is not forwarded to the node. In particular, FF must
	 * clear status and 11/61 must acknowledge/configure inputs even when the
	 * host requests no node bytes. Preserve external ownership above; the
	 * built-in fallback below leaves the hint to reply formatting. */
	switch (command) {
	case 0xfe:
		handle_node_version(uart, slot, node, response_size, !node_route.suppress);
		break;
	case 0xff:
		handle_node_status(uart, node, response_size, logical_node, !node_route.suppress);
		break;
	case 0x10:
	case 0x12: {
		uint8_t body[10];
		uint16_t age;
		if (!nodebus_output_read_pin_inputs(uart->config.output_sink,
			logical_node, command, body, !node_route.suppress, NULL, &age)) {
			queue_node_reply(uart, NULL, 0, response_size, node, command, 0);
			break;
		}
		/* These original reads bypass logical-input overlays and rolling XOR. */
		if (command == 0x10) {
			body[8] = (uint8_t)age; body[9] = (uint8_t)(age >> 8);
			if (!node_route.suppress) uart->nodes[node].traffic_flags &= (uint8_t)~1u;
		}
		queue_node_reply(uart, body, command == 0x10 ? 10 : 8,
			response_size, node, command, 0);
		break;
	}
	case 0x11:
		handle_inputs(uart, node, logical_node, response_size, !node_route.suppress,
			inner_length == 3 ? request[3] : 0);
		break;
	case 0x61:
		handle_sensor(uart, request, request_length, inner_length,
			node, logical_node, response_size, !node_route.suppress);
		break;
	case 0xf2:
		if (node == 4) {
			handle_qr_status(
				uart, request, request_length, inner_length, response_size, node,
				!node_route.suppress);
		} else {
			const machine_nodebus_factory_block_t *factory =
				factory_block_for_node(uart, node);
			if (factory)
				handle_factory_block(
					uart, request, request_length, response_size, node,
					factory);
			else
				queue_node_reply(
					uart, NULL, 0, response_size, node, command, 0);
		}
		break;
	case 0xf9:
		handle_serial(
			uart, slot, node, request, request_length, response_size);
		break;
	default:
		queue_node_reply(uart, NULL, 0, response_size, node, command, 0);
		break;
	}
	return request_length;
}

size_t spike2_uart_write_with_context(
	spike2_uart_t *uart, const uint8_t *request, size_t request_length,
	const spike2_uart_write_context_t *context)
{
	if (!uart || !request || !request_length) return 0;
	if (!nodebus_output_begin_write(uart->config.output_sink)) {
		if (!uart->config.admit_without_sink_reservation) return 0;
		uart->sink_reservation_refusals++;
	}
	size_t consumed = dispatch_uart_write(uart, request, request_length, context);
	nodebus_output_end_write(uart->config.output_sink);
	if (consumed == 0 || consumed != request_length || request_length < 3 ||
	    !(request[0] & 0x80u))
		return consumed;
	size_t hint_offset = (size_t)request[1] + 2u;
	if (hint_offset < request_length && request[hint_offset] == 1) {
		/* netbridge 0.5.0, 0x546: H=1 reads no node bytes and reports bridge
		 * status even if the node rejected the command or has no reply.
		 * Complete only accepted writes; owner backpressure must retain it. */
		uint8_t status = take_bridge_status(uart);
		queue_tracked_reply(uart, &status, 1, request[0] & 0x7fu, request[2], 0);
		nodebus_summary_count(1, "resp", request[0] & 0x7fu, request[2],
			request[1], "bridge_status_only");
	}
	return consumed;
}

int spike2_uart_driver_command_diagnostics(
	const spike2_uart_t *uart,
	spike2_uart_driver_command_diagnostics_t *diagnostics)
{
	if (!uart || !diagnostics)
		return -1;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->entry_count = uart->driver_command_count;
	diagnostics->total_commands = uart->driver_command_sequence;
	diagnostics->overwritten_commands =
		uart->driver_command_sequence - uart->driver_command_count;
	diagnostics->total_uart_writes = uart->uart_write_sequence;
	uint32_t first = uart->driver_command_count ==
		SPIKE2_UART_DRIVER_COMMAND_CAPACITY
		? uart->driver_command_write_index : 0u;
	for (uint32_t index = 0; index < uart->driver_command_count; index++)
		diagnostics->entries[index] = uart->driver_commands[
			(first + index) % SPIKE2_UART_DRIVER_COMMAND_CAPACITY];
	return 0;
}

int spike2_uart_motor_diagnostics(
	const spike2_uart_t *uart,
	spike2_uart_motor_diagnostics_t *diagnostics)
{
	if (!uart || !diagnostics)
		return -1;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->total_commands = uart->motor_command_total;
	diagnostics->malformed_commands = uart->motor_malformed_commands;
	memcpy(
		diagnostics->entries, uart->motor_commands,
		sizeof(diagnostics->entries));
	return 0;
}

int spike2_uart_input_response_diagnostics(
	const spike2_uart_t *uart,
	spike2_uart_input_response_diagnostics_t *diagnostics)
{
	if (!uart || !diagnostics)
		return -1;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->entry_count = uart->input_response_count;
	diagnostics->total_responses = uart->input_response_sequence;
	diagnostics->overwritten_responses =
		uart->input_response_sequence - uart->input_response_count;
	diagnostics->dropped_responses = uart->dropped_responses;
	diagnostics->total_uart_reads = uart->uart_read_sequence;
	diagnostics->total_uart_discards = uart->uart_discard_sequence;
	diagnostics->untracked_consumed_bytes = uart->untracked_consumed_bytes;
	diagnostics->pending_uart_bytes = uart->response_length > UINT32_MAX
		? UINT32_MAX : (uint32_t)uart->response_length;
	uint32_t pending_input_bytes = 0;
	for (size_t index = 0; index < uart->response_length; index++) {
		size_t slot = (uart->response_head + index) %
			SPIKE2_UART_RESPONSE_CAPACITY;
		if (uart->response_sequences[slot] != 0 &&
		    pending_input_bytes != UINT32_MAX)
			pending_input_bytes++;
	}
	diagnostics->pending_input_bytes = pending_input_bytes;
	uint32_t first = uart->input_response_count ==
		SPIKE2_UART_INPUT_RESPONSE_CAPACITY
		? uart->input_response_write_index : 0u;
	for (uint32_t index = 0; index < uart->input_response_count; index++)
		diagnostics->entries[index] = uart->input_responses[
			(first + index) % SPIKE2_UART_INPUT_RESPONSE_CAPACITY];
	return 0;
}

int spike2_uart_read_provenance_diagnostics(
	const spike2_uart_t *uart,
	spike2_uart_read_provenance_diagnostics_t *diagnostics)
{
	if (!uart || !diagnostics)
		return -1;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->entry_count = uart->read_provenance_count;
	diagnostics->requested_length_min =
		uart->config.read_trace_requested_length_min;
	diagnostics->requested_length_max =
		uart->config.read_trace_requested_length_max;
	diagnostics->destination_enabled =
		uart->config.read_trace_destination_enabled;
	diagnostics->destination_address =
		uart->config.read_trace_destination_address;
	diagnostics->total_records = uart->read_provenance_sequence;
	diagnostics->overwritten_records = uart->read_provenance_sequence >
		SPIKE2_UART_READ_PROVENANCE_CAPACITY
		? uart->read_provenance_sequence -
			SPIKE2_UART_READ_PROVENANCE_CAPACITY : 0;
	diagnostics->total_uart_reads = uart->uart_read_sequence;
	diagnostics->window_generation = uart->read_provenance_window_generation;
	diagnostics->cleared_window_records =
		uart->read_provenance_cleared_window_records;
	uint32_t first = uart->read_provenance_count ==
		SPIKE2_UART_READ_PROVENANCE_CAPACITY
		? uart->read_provenance_write_index : 0u;
	for (uint32_t index = 0; index < uart->read_provenance_count; index++)
		diagnostics->entries[index] = uart->read_provenance[
			(first + index) % SPIKE2_UART_READ_PROVENANCE_CAPACITY];
	return 0;
}

void spike2_uart_clear_read_provenance(spike2_uart_t *uart)
{
	if (!uart)
		return;
	uart->read_provenance_cleared_window_records +=
		uart->read_provenance_sequence;
	uart->read_provenance_window_generation++;
	uart->read_provenance_sequence = 0;
	uart->read_provenance_write_index = 0;
	uart->read_provenance_count = 0;
	memset(uart->read_provenance, 0, sizeof(uart->read_provenance));
}

static spike2_uart_input_response_entry_t *retained_input_response(
	spike2_uart_t *uart, uint64_t sequence)
{
	if (!uart || sequence == 0)
		return NULL;
	spike2_uart_input_response_entry_t *entry = &uart->input_responses[
		(sequence - 1u) % SPIKE2_UART_INPUT_RESPONSE_CAPACITY];
	return entry->sequence == sequence ? entry : NULL;
}

static void record_input_read(
	spike2_uart_t *uart,
	uint64_t response_sequence,
	size_t byte_count,
	uint64_t read_sequence,
	const spike2_uart_read_context_t *context,
	size_t requested,
	size_t returned,
	int coalesced)
{
	if (response_sequence == SPIKE2_UART_RESPONSE_SEQUENCE_IGNORED)
		return;
	spike2_uart_input_response_entry_t *entry = retained_input_response(
		uart, response_sequence);
	if (!entry) {
		uart->untracked_consumed_bytes += byte_count;
		return;
	}
	if (entry->read_calls == 0) {
		entry->first_read_sequence = read_sequence;
		entry->first_read_requested = requested > UINT32_MAX
			? UINT32_MAX : (uint32_t)requested;
		entry->first_read_returned = returned > UINT32_MAX
			? UINT32_MAX : (uint32_t)returned;
		if (context) {
			entry->first_read_syscall_sequence = context->syscall_sequence;
			entry->first_read_tid = context->tid;
			entry->first_read_pc = context->pc;
			entry->first_read_destination_address =
				context->destination_address;
		}
	}
	entry->last_read_sequence = read_sequence;
	entry->last_read_requested = requested > UINT32_MAX
		? UINT32_MAX : (uint32_t)requested;
	entry->last_read_returned = returned > UINT32_MAX
		? UINT32_MAX : (uint32_t)returned;
	if (context) {
		entry->last_read_syscall_sequence = context->syscall_sequence;
		entry->last_read_tid = context->tid;
		entry->last_read_pc = context->pc;
		entry->last_read_destination_address =
			context->destination_address;
	}
	entry->bytes_consumed += (uint32_t)byte_count;
	entry->read_calls++;
	if (coalesced)
		entry->coalesced_read_calls++;
}

static void record_input_discard(
	spike2_uart_t *uart,
	uint64_t response_sequence,
	size_t byte_count,
	const spike2_uart_read_context_t *context)
{
	if (response_sequence == SPIKE2_UART_RESPONSE_SEQUENCE_IGNORED)
		return;
	spike2_uart_input_response_entry_t *entry = retained_input_response(
		uart, response_sequence);
	if (!entry) {
		uart->untracked_consumed_bytes += byte_count;
		return;
	}
	entry->bytes_discarded += (uint32_t)byte_count;
	entry->discard_calls++;
	if (context) {
		entry->last_discard_syscall_sequence = context->syscall_sequence;
		entry->last_discard_tid = context->tid;
		entry->last_discard_pc = context->pc;
	}
}

static int should_trace_uart_read(
	const spike2_uart_t *uart,
	const spike2_uart_read_context_t *context)
{
	if (!uart || !context || !uart->config.read_trace_enabled)
		return 0;
	uint32_t requested = context->requested_length;
	if (requested < uart->config.read_trace_requested_length_min ||
	    requested > uart->config.read_trace_requested_length_max)
		return 0;
	return !uart->config.read_trace_destination_enabled ||
		context->destination_address ==
			uart->config.read_trace_destination_address;
}

static void record_uart_read_provenance(
	spike2_uart_t *uart,
	const spike2_uart_read_context_t *context,
	uint64_t uart_read_sequence,
	size_t count)
{
	if (!should_trace_uart_read(uart, context))
		return;
	spike2_uart_read_provenance_entry_t *entry =
		&uart->read_provenance[uart->read_provenance_write_index];
	memset(entry, 0, sizeof(*entry));
	entry->sequence = ++uart->read_provenance_sequence;
	entry->uart_read_sequence = uart_read_sequence;
	entry->syscall_sequence = context->syscall_sequence;
	entry->tid = context->tid;
	entry->syscall_number = context->syscall_number;
	entry->pc = context->pc;
	entry->link_register = context->link_register;
	entry->destination_address = context->destination_address;
	entry->requested_length = context->requested_length;
	entry->returned_length = count > UINT32_MAX ? UINT32_MAX : (uint32_t)count;
	entry->captured_length = count > SPIKE2_UART_READ_PROVENANCE_CAPTURE
		? SPIKE2_UART_READ_PROVENANCE_CAPTURE : (uint32_t)count;

	size_t index = 0;
	while (index < count) {
		size_t slot = (uart->response_head + index) %
			SPIKE2_UART_RESPONSE_CAPACITY;
		uint64_t tag = uart->response_sequences[slot];
		uint32_t source_identity = uart->response_source_identities[slot];
		size_t run = 1;
		while (index + run < count) {
			size_t run_slot = (uart->response_head + index + run) %
				SPIKE2_UART_RESPONSE_CAPACITY;
			if (uart->response_sequences[run_slot] != tag ||
			    uart->response_source_identities[run_slot] != source_identity)
				break;
			run++;
		}
		if (entry->tag_run_count < SPIKE2_UART_READ_TAG_RUN_CAPACITY) {
			spike2_uart_read_tag_run_t *tag_run = &entry->tag_runs[
				entry->tag_run_count++];
			tag_run->response_sequence = tag;
			tag_run->byte_count = run > UINT32_MAX
				? UINT32_MAX : (uint32_t)run;
			tag_run->source_identity = source_identity;
		} else {
			entry->tag_run_overflow = 1;
		}
		index += run;
	}
	for (uint32_t byte = 0; byte < entry->captured_length; byte++) {
		size_t slot = (uart->response_head + byte) %
			SPIKE2_UART_RESPONSE_CAPACITY;
		entry->bytes[byte] = uart->responses[slot];
	}
	uart->read_provenance_write_index =
		(uart->read_provenance_write_index + 1u) %
		SPIKE2_UART_READ_PROVENANCE_CAPACITY;
	if (uart->read_provenance_count < SPIKE2_UART_READ_PROVENANCE_CAPACITY)
		uart->read_provenance_count++;
}

size_t spike2_uart_read_with_context(
	spike2_uart_t *uart, uint8_t *destination, size_t capacity,
	const spike2_uart_read_context_t *context)
{
	if (!uart || !destination || capacity == 0)
		return 0;
	uint64_t read_sequence = ++uart->uart_read_sequence;
	size_t count = uart->response_length < capacity
		? uart->response_length
		: capacity;
	if (count == 0)
		return 0;
	record_uart_read_provenance(uart, context, read_sequence, count);
	uint64_t first_tag = uart->response_sequences[uart->response_head];
	int coalesced = 0;
	for (size_t index = 1; index < count; index++) {
		size_t slot = (uart->response_head + index) %
			SPIKE2_UART_RESPONSE_CAPACITY;
		if (uart->response_sequences[slot] != first_tag) {
			coalesced = 1;
			break;
		}
	}
	size_t index = 0;
	while (index < count) {
		size_t slot = (uart->response_head + index) %
			SPIKE2_UART_RESPONSE_CAPACITY;
		uint64_t tag = uart->response_sequences[slot];
		size_t run = 0;
		while (index + run < count) {
			size_t run_slot = (uart->response_head + index + run) %
				SPIKE2_UART_RESPONSE_CAPACITY;
			if (uart->response_sequences[run_slot] != tag)
				break;
			destination[index + run] = uart->responses[run_slot];
			uart->response_sequences[run_slot] = 0;
			uart->response_source_identities[run_slot] = 0;
			run++;
		}
		if (tag != 0)
			record_input_read(
				uart, tag, run, read_sequence, context,
				context ? context->requested_length : capacity,
				count, coalesced);
		index += run;
	}
	uart->response_head =
		(uart->response_head + count) % SPIKE2_UART_RESPONSE_CAPACITY;
	uart->response_length -= count;
	return count;
}

size_t spike2_uart_read(
	spike2_uart_t *uart, uint8_t *destination, size_t capacity)
{
	return spike2_uart_read_with_context(uart, destination, capacity, NULL);
}

size_t spike2_uart_discard_with_context(
	spike2_uart_t *uart, const spike2_uart_read_context_t *context)
{
	if (!uart)
		return 0;
	uart->uart_discard_sequence++;
	size_t count = uart->response_length;
	size_t index = 0;
	while (index < count) {
		size_t slot = (uart->response_head + index) %
			SPIKE2_UART_RESPONSE_CAPACITY;
		uint64_t tag = uart->response_sequences[slot];
		size_t run = 0;
		while (index + run < count) {
			size_t run_slot = (uart->response_head + index + run) %
				SPIKE2_UART_RESPONSE_CAPACITY;
			if (uart->response_sequences[run_slot] != tag)
				break;
			uart->response_sequences[run_slot] = 0;
			uart->response_source_identities[run_slot] = 0;
			run++;
		}
		if (tag != 0)
			record_input_discard(uart, tag, run, context);
		index += run;
	}
	uart->response_head =
		(uart->response_head + count) % SPIKE2_UART_RESPONSE_CAPACITY;
	uart->response_length = 0;
	return count;
}

size_t spike2_uart_pending(const spike2_uart_t *uart)
{
	return uart ? uart->response_length : 0;
}
