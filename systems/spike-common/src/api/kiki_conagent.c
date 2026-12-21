#include "api/kiki_conagent.h"

#include "host/run_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define fprintf(stream, ...) \
	kiki_run_log_fprintf((stream), "runtime.log", __VA_ARGS__)

#define KIKI_CONAGENT_FRAME_CAPACITY (1024u * 1024u)
#define KIKI_CONAGENT_BODY_CAPACITY (256u * 1024u)
#define KIKI_CONAGENT_FILE_CAPACITY (2u * 1024u * 1024u)
#define KIKI_CONAGENT_OUTPUT_CAPACITY KIKI_CONAGENT_RESPONSE_CAPACITY

typedef struct {
	uint8_t *bytes;
	size_t size;
	size_t capacity;
} conagent_output_t;

static uint32_t read_u32(const uint8_t *bytes)
{
	return (uint32_t)bytes[0] |
	       ((uint32_t)bytes[1] << 8u) |
	       ((uint32_t)bytes[2] << 16u) |
	       ((uint32_t)bytes[3] << 24u);
}

static void write_u32(uint8_t *bytes, uint32_t value)
{
	bytes[0] = (uint8_t)value;
	bytes[1] = (uint8_t)(value >> 8u);
	bytes[2] = (uint8_t)(value >> 16u);
	bytes[3] = (uint8_t)(value >> 24u);
}

static void write_u16(uint8_t *bytes, uint16_t value)
{
	bytes[0] = (uint8_t)value;
	bytes[1] = (uint8_t)(value >> 8u);
}

static uint64_t read_u64(const uint8_t *bytes)
{
	return (uint64_t)read_u32(bytes) |
	       ((uint64_t)read_u32(bytes + 4u) << 32u);
}

static void write_u64(uint8_t *bytes, uint64_t value)
{
	write_u32(bytes, (uint32_t)value);
	write_u32(bytes + 4u, (uint32_t)(value >> 32u));
}

static int output_reserve(conagent_output_t *output, size_t extra)
{
	if (!output || extra > KIKI_CONAGENT_OUTPUT_CAPACITY - output->size)
		return -1;
	size_t required = output->size + extra;
	if (required <= output->capacity)
		return 0;
	size_t capacity = output->capacity ? output->capacity : 256u;
	while (capacity < required) {
		if (capacity > KIKI_CONAGENT_OUTPUT_CAPACITY / 2u) {
			capacity = KIKI_CONAGENT_OUTPUT_CAPACITY;
			break;
		}
		capacity *= 2u;
	}
	uint8_t *grown = (uint8_t *)realloc(output->bytes, capacity);
	if (!grown)
		return -1;
	output->bytes = grown;
	output->capacity = capacity;
	return 0;
}

static int output_append(
	conagent_output_t *output, const void *bytes, size_t length)
{
	if (output_reserve(output, length) != 0)
		return -1;
	if (length)
		memcpy(output->bytes + output->size, bytes, length);
	output->size += length;
	return 0;
}

static int output_frame(
	conagent_output_t *output, uint8_t type, uint8_t sequence,
	const void *payload, size_t payload_bytes)
{
	if (payload_bytes > UINT32_MAX)
		return -1;
	uint8_t header[10] = {
		0x43, 0x61, 0x50, 0x4d, 0, 0, 0, 0, type, sequence
	};
	write_u32(header + 4u, (uint32_t)payload_bytes);
	return output_append(output, header, sizeof(header)) == 0 &&
	       output_append(output, payload, payload_bytes) == 0
		? 0 : -1;
}

static uint8_t conagent_env_log_nodebus(void)
{
	const char *value = getenv("KIKI_LOG_NODEBUS");
	return value && value[0] && strcmp(value, "0") != 0 ? 1u : 0u;
}

static void log_fallback(kiki_conagent_t *agent, const char *reason)
{
	if (!agent || !agent->log_nodebus)
		return;
	kiki_run_log_fprintf(stderr, "nodebus_bridge.log", "[nodebus] conagent FALLBACK: %s\n",
		reason ? reason : "protocol exchange failed");
	agent->unsupported_logged = 1;
}

static int conagent_trace_enabled(const kiki_conagent_t *agent)
{
	return agent && agent->log_nodebus != 0;
}

static int append_pending(
	kiki_conagent_t *agent, const uint8_t *bytes, size_t length)
{
	if (!agent || (length && !bytes) ||
	    length > KIKI_CONAGENT_FRAME_CAPACITY - agent->pending_bytes)
		return -1;
	size_t required = agent->pending_bytes + length;
	if (required > agent->pending_capacity) {
		size_t capacity = agent->pending_capacity
			? agent->pending_capacity : 4096u;
		while (capacity < required) {
			if (capacity > KIKI_CONAGENT_FRAME_CAPACITY / 2u) {
				capacity = KIKI_CONAGENT_FRAME_CAPACITY;
				break;
			}
			capacity *= 2u;
		}
		uint8_t *grown = (uint8_t *)realloc(agent->pending, capacity);
		if (!grown)
			return -1;
		agent->pending = grown;
		agent->pending_capacity = capacity;
	}
	if (length)
		memcpy(agent->pending + agent->pending_bytes, bytes, length);
	agent->pending_bytes = required;
	return 0;
}

static uint8_t next_sequence(kiki_conagent_t *agent)
{
	uint8_t sequence = agent->next_sequence;
	agent->next_sequence++;
	return sequence;
}

static int append_query(
	kiki_conagent_t *agent, conagent_output_t *output,
	uint32_t query, uint32_t value)
{
	uint8_t payload[8];
	write_u32(payload, query);
	write_u32(payload + 4u, value);
	return output_frame(
		output, 0x0au, next_sequence(agent),
		payload, sizeof(payload));
}

static void format_uuid(const uint8_t bytes[16], char text[37])
{
	static const char digits[] = "0123456789abcdef";
	size_t output = 0;
	for (size_t index = 0; index < 16u; index++) {
		if (index == 4u || index == 6u ||
		    index == 8u || index == 10u)
			text[output++] = '-';
		text[output++] = digits[bytes[index] >> 4u];
		text[output++] = digits[bytes[index] & 15u];
	}
	text[output] = '\0';
}

static int read_string(
	const uint8_t *payload, size_t payload_bytes, size_t *offset,
	char *destination, size_t capacity)
{
	if (!payload || !offset || !destination || !capacity ||
	    *offset > payload_bytes || payload_bytes - *offset < 4u)
		return -1;
	uint32_t length = read_u32(payload + *offset);
	*offset += 4u;
	if ((size_t)length > payload_bytes - *offset ||
	    (size_t)length >= capacity)
		return -1;
	memcpy(destination, payload + *offset, length);
	destination[length] = '\0';
	*offset += length;
	return 0;
}

static int parse_machine_identity(
	kiki_conagent_t *agent, const uint8_t *payload, size_t payload_bytes)
{
	if (!agent || !payload || payload_bytes < 16u)
		return -1;
	format_uuid(payload, agent->machine_uuid);
	size_t offset = 16u;
	char ignored[65];
	if (read_string(
		    payload, payload_bytes, &offset,
		    agent->serial_number,
		    sizeof(agent->serial_number)) != 0 ||
	    read_string(
		    payload, payload_bytes, &offset,
		    agent->machine_configuration_number,
		    sizeof(agent->machine_configuration_number)) != 0 ||
	    read_string(
		    payload, payload_bytes, &offset,
		    ignored, sizeof(ignored)) != 0 ||
	    read_string(
		    payload, payload_bytes, &offset,
		    agent->code_version, sizeof(agent->code_version)) != 0)
		return -1;
	agent->model_number[0] = '\0';
	size_t optional_offset = offset;
	if (read_string(
		    payload, payload_bytes, &optional_offset,
		    ignored, sizeof(ignored)) == 0 &&
	    read_string(
		    payload, payload_bytes, &optional_offset,
		    ignored, sizeof(ignored)) == 0)
		(void)read_string(
			payload, payload_bytes, &optional_offset,
			agent->model_number,
			sizeof(agent->model_number));
	return 0;
}

static int validate_device_identity(
	const uint8_t *payload, size_t payload_bytes)
{
	size_t offset = 0;
	char identity[65];
	if (read_string(
		    payload, payload_bytes, &offset,
		    identity, sizeof(identity)) != 0 ||
	    read_string(
		    payload, payload_bytes, &offset,
		    identity, sizeof(identity)) != 0)
		return -1;
	return offset == payload_bytes ? 0 : -1;
}

typedef struct {
	const uint8_t *bytes;
	size_t length;
} conagent_string_t;

static int copy_string_view(
	char *destination, size_t capacity,
	const conagent_string_t *string)
{
	if (!destination || !capacity || !string ||
	    string->length >= capacity)
		return -1;
	if (string->length)
		memcpy(destination, string->bytes, string->length);
	destination[string->length] = '\0';
	return 0;
}

static int read_string_view(
	const uint8_t *payload, size_t payload_bytes, size_t *offset,
	conagent_string_t *string)
{
	if (!payload || !offset || !string || *offset > payload_bytes ||
	    payload_bytes - *offset < 4u)
		return -1;
	uint32_t length = read_u32(payload + *offset);
	*offset += 4u;
	if ((size_t)length > payload_bytes - *offset)
		return -1;
	string->bytes = payload + *offset;
	string->length = length;
	*offset += length;
	return 0;
}

static int parse_network_config(
	kiki_conagent_t *agent,
	const uint8_t *payload, size_t payload_bytes)
{
	enum {
		NETWORK_SERVER_HOSTNAME,
		NETWORK_INTERFACE,
		NETWORK_IP,
		NETWORK_NETMASK,
		NETWORK_GATEWAY,
		NETWORK_PRIMARY_DNS,
		NETWORK_SECONDARY_DNS,
		NETWORK_OPTIONS,
		NETWORK_MAC_ADDRESS,
		NETWORK_STRING_COUNT
	};
	enum {
		NETWORK_APPLY = 1u,
		NETWORK_STORE = 2u,
		NETWORK_AUTOMATIC = 4u
	};
	if (!agent || !payload || payload_bytes < 24u)
		return -1;
	uint32_t queue_capacity = read_u32(payload + 8u);
	uint32_t request_size = read_u32(payload + 12u);
	uint32_t flags = read_u32(payload + 16u);
	if (queue_capacity > 16u || request_size > 65536u ||
	    (flags & (NETWORK_APPLY | NETWORK_STORE)) == 0u)
		return -1;
	size_t offset = 24u;
	conagent_string_t strings[NETWORK_STRING_COUNT];
	for (size_t index = 0; index < NETWORK_STRING_COUNT; index++) {
		if (read_string_view(
			    payload, payload_bytes, &offset,
			    &strings[index]) != 0)
			return -1;
	}
	if (offset != payload_bytes ||
	    strings[NETWORK_SERVER_HOSTNAME].length == 0u)
		return -1;
	if ((flags & NETWORK_APPLY) != 0u &&
	    (strings[NETWORK_IP].length == 0u ||
	     strings[NETWORK_MAC_ADDRESS].length == 0u))
		return -1;
	if ((flags & NETWORK_STORE) != 0u) {
		if (strings[NETWORK_INTERFACE].length == 0u)
			return -1;
		if ((flags & NETWORK_AUTOMATIC) == 0u &&
		    (strings[NETWORK_IP].length == 0u ||
		     strings[NETWORK_NETMASK].length == 0u ||
		     strings[NETWORK_GATEWAY].length == 0u ||
		     strings[NETWORK_PRIMARY_DNS].length == 0u))
			return -1;
	}
	if (strings[NETWORK_IP].length != 0u &&
	    copy_string_view(
		    agent->internal_ip_address,
		    sizeof(agent->internal_ip_address),
		    &strings[NETWORK_IP]) != 0)
		return -1;
	if (strings[NETWORK_MAC_ADDRESS].length != 0u &&
	    copy_string_view(
		    agent->mac_address,
		    sizeof(agent->mac_address),
		    &strings[NETWORK_MAC_ADDRESS]) != 0)
		return -1;
	agent->transfer_queue_capacity = queue_capacity;
	return 0;
}

static int http_request_with_limit(
	kiki_conagent_http_exchange_t exchange, void *user,
	const char *method, const char *url,
	const uint8_t *body, size_t body_bytes,
	int32_t *status, uint8_t **response, size_t *response_bytes,
	size_t response_limit)
{
	char content_type[128] = {0};
	if (!exchange || !method || !url || !status || !response ||
	    !response_bytes ||
	    exchange(
		    user, method, url, body, body_bytes,
		    status, content_type, response, response_bytes) != 0 ||
	    *status <= 0 || *response_bytes > response_limit ||
	    (*response_bytes && !*response)) {
		free(*response);
		*response = NULL;
		*response_bytes = 0;
		return -1;
	}
	return 0;
}

static int http_request(
	kiki_conagent_http_exchange_t exchange, void *user,
	const char *method, const char *url,
	const uint8_t *body, size_t body_bytes,
	int32_t *status, uint8_t **response, size_t *response_bytes)
{
	return http_request_with_limit(exchange, user, method, url, body, body_bytes,
		status, response, response_bytes, KIKI_CONAGENT_BODY_CAPACITY);
}

static int append_http_response(
	kiki_conagent_t *agent, conagent_output_t *output,
	uint32_t request_id, uint16_t action, const char *path,
	int32_t status, const uint8_t *body, size_t body_bytes)
{
	size_t path_bytes = path ? strlen(path) : 0u;
	if (path_bytes > UINT32_MAX || body_bytes > UINT32_MAX ||
	    path_bytes > KIKI_CONAGENT_FRAME_CAPACITY - 24u ||
	    body_bytes >
	        KIKI_CONAGENT_FRAME_CAPACITY - 24u - path_bytes)
		return -1;
	size_t payload_bytes = 24u + path_bytes + body_bytes;
	uint8_t *payload = (uint8_t *)malloc(payload_bytes);
	if (!payload)
		return -1;
	write_u32(payload, request_id);
	write_u32(payload + 4u, 0u);
	write_u32(payload + 8u, (uint32_t)status);
	payload[12] = (uint8_t)action;
	payload[13] = (uint8_t)(action >> 8u);
	payload[14] = 1u;
	payload[15] = 0u;
	write_u32(payload + 16u, (uint32_t)path_bytes);
	if (path_bytes)
		memcpy(payload + 20u, path, path_bytes);
	write_u32(payload + 20u + path_bytes, (uint32_t)body_bytes);
	if (body_bytes)
		memcpy(payload + 24u + path_bytes, body, body_bytes);
	int result = output_frame(
		output, 0x16u, next_sequence(agent),
		payload, payload_bytes);
	free(payload);
	return result;
}

static int body_contains_literal(
	const uint8_t *body, size_t body_bytes, const char *literal)
{
	size_t literal_bytes = literal ? strlen(literal) : 0u;
	if (!body || !literal_bytes || literal_bytes > body_bytes)
		return 0;
	for (size_t offset = 0; offset <= body_bytes - literal_bytes; offset++) {
		if (memcmp(body + offset, literal, literal_bytes) == 0)
			return 1;
	}
	return 0;
}

static int body_is_preaccepted_registration(
	const uint8_t *body, size_t body_bytes)
{
	return body_contains_literal(
		       body, body_bytes, "\"registered\":true") &&
	       body_contains_literal(body, body_bytes, "\"machine\":{") &&
	       body_contains_literal(body, body_bytes, "\"uid\":\"");
}

static int append_system_status(
	kiki_conagent_t *agent, conagent_output_t *output,
	uint32_t kind, uint32_t status,
	const uint8_t *body, size_t body_bytes)
{
	if (body_bytes > UINT32_MAX || (body_bytes && !body))
		return -1;
	size_t payload_bytes = 12u + body_bytes;
	uint8_t *payload = (uint8_t *)malloc(payload_bytes);
	if (!payload)
		return -1;
	write_u32(payload, kind);
	write_u32(payload + 4u, status);
	write_u32(payload + 8u, (uint32_t)body_bytes);
	if (body_bytes)
		memcpy(payload + 12u, body, body_bytes);
	int result = output_frame(
		output, 0x0fu, next_sequence(agent),
		payload, payload_bytes);
	free(payload);
	return result;
}

static int probe_url(
	kiki_conagent_http_exchange_t exchange, void *user,
	const char *url)
{
	int32_t status = 0;
	uint8_t *body = NULL;
	size_t body_bytes = 0;
	int result = http_request(
		exchange, user, "GET", url, NULL, 0,
		&status, &body, &body_bytes);
	free(body);
	return result == 0 && status >= 200 && status < 300;
}

static int handle_ping(
	kiki_conagent_t *agent, conagent_output_t *output,
	kiki_conagent_http_exchange_t exchange, void *user)
{
	static const char server_url[] =
		"https://api.sternpinball.io/api/v1/ping";
	static const char speed_test_url[] =
		"http://127.0.0.1:8345/speed_test_file2";
	uint8_t payload[4];
	write_u16(
		payload,
		probe_url(exchange, user, server_url) ? 1u : UINT16_MAX);
	write_u16(
		payload + 2u,
		probe_url(exchange, user, speed_test_url) ? 1u : UINT16_MAX);
	return output_frame(
		output, 0x13u, next_sequence(agent),
		payload, sizeof(payload));
}

static int handle_game_auth(
	kiki_conagent_t *agent, conagent_output_t *output,
	kiki_conagent_http_exchange_t exchange, void *user)
{
	static const char registration_path[] =
		"/api/v3/game/game_register";
	static const uint8_t registration_required_body[] =
		"{\"success\":true,\"code\":\"MACHINE_NOT_REGISTERED\","
		"\"authorized\":false,\"registered\":false,\"machine\":{"
		"\"uid\":\"00000000-0000-0000-0000-000000000000\","
		"\"authorized\":false,\"registered\":false}}";
	char url[512];
	int url_length = snprintf(
		url, sizeof(url),
		"https://api.sternpinball.io/api/v3/game/game_auth/"
		"?machine_uuid=%s&machine_configuration_number=%s"
		"&code_version=%s",
		agent->machine_uuid,
		agent->machine_configuration_number,
		agent->code_version);
	if (url_length < 0 || (size_t)url_length >= sizeof(url))
		return -1;
	int32_t status = 0;
	uint8_t *body = NULL;
	size_t body_bytes = 0;
	if (http_request(
		    exchange, user, "GET", url, NULL, 0,
		    &status, &body, &body_bytes) != 0)
		return -1;
	uint32_t machine_status = 0;
	if (status >= 200 && status < 300)
		machine_status = 0x2fu;
	else if (status == 404)
		machine_status = 0x20u;
	int send_registration_acceptance =
		machine_status == 0x2fu &&
		agent->registration_acceptance_sent == 0 &&
		strcmp(
			agent->machine_uuid,
			"00000000-0000-0000-0000-000000000000") == 0 &&
		body_is_preaccepted_registration(body, body_bytes);
	uint8_t saved_sequence = agent->next_sequence;
	size_t saved_output_size = output->size;
	uint32_t previous_liveness = agent->machine_status & UINT32_C(0x20);
	uint32_t current_liveness = machine_status & UINT32_C(0x20);
	/* Stern's kind-0 status is server liveness, not the completed auth result.
	 * It is emitted only when that state changes. Kind 1 carries the auth JSON
	 * and full registered status. */
	if (previous_liveness != current_liveness &&
	    append_system_status(
		    agent, output, 0u, current_liveness, NULL, 0u) != 0)
		goto rollback;
	/* Radium accepts SetMachineUUID only in RegistrationRequired. A fresh local
	 * machine is already registered server-side but still has a null guest UUID,
	 * so reproduce the normal transition before returning the final registered
	 * status. Kind-1 bodies are always JSON-parsed by current Radium, so the
	 * transient carries a valid unregistered object. The acceptance reuses the
	 * body already returned by the in-process service and performs no extra
	 * exchange. */
	if (send_registration_acceptance) {
		if (append_system_status(
			    agent, output, 1u, 0x20u,
			    registration_required_body,
			    sizeof(registration_required_body) - 1u) != 0 ||
		    append_http_response(
			    agent, output, 0u, 1u, registration_path,
			    status, body, body_bytes) != 0) {
			goto rollback;
		}
	}
	if (append_system_status(
		    agent, output, 1u, machine_status,
		    body, body_bytes) != 0)
		goto rollback;
	agent->machine_status = machine_status;
	if (send_registration_acceptance)
		agent->registration_acceptance_sent = 1;
	free(body);
	return 0;

rollback:
	output->size = saved_output_size;
	agent->next_sequence = saved_sequence;
	free(body);
	return -1;
}

/* COMMS_DISABLE (0x0d) must return a kind-2 SYSTEM_STATUS with the
 * enabled bit clear and an empty string. An ACK alone blocks subsequent
 * player requests. COMMS_ENABLE restores the full status. */
static int handle_comms_disable(
	kiki_conagent_t *agent, conagent_output_t *output)
{
	uint8_t payload[12];
	agent->machine_status &= ~UINT32_C(1);
	write_u32(payload, 2u);
	write_u32(payload + 4u, agent->machine_status);
	write_u32(payload + 8u, 0u);
	return output_frame(
		output, 0x0fu, next_sequence(agent),
		payload, sizeof(payload));
}

static int handle_machine_register(
	kiki_conagent_t *agent, conagent_output_t *output,
	kiki_conagent_http_exchange_t exchange, void *user,
	const uint8_t *payload, size_t payload_bytes)
{
	static const char path[] = "/api/v3/game/game_register";
	static const char url[] =
		"https://api.sternpinball.io/api/v3/game/game_register";
	if (payload_bytes != 16u)
		return -1;
	char user_uuid[37];
	format_uuid(payload, user_uuid);
	char body[1024];
	int body_length = snprintf(
		body, sizeof(body),
		"{\"serial_number\":\"%s\","
		"\"machine_configuration_number\":\"%s\","
		"\"model_number\":\"%s\","
		"\"model_version\":\"%s\","
		"\"user_uuid\":\"%s\","
		"\"mac_address\":\"%s\","
		"\"internal_ip_address\":\"%s\"}",
		agent->serial_number,
		agent->machine_configuration_number,
		agent->model_number,
		agent->code_version,
		user_uuid,
		agent->mac_address,
		agent->internal_ip_address);
	if (body_length < 0 || (size_t)body_length >= sizeof(body))
		return -1;
	int32_t status = 0;
	uint8_t *response = NULL;
	size_t response_bytes = 0;
	if (http_request(
		    exchange, user, "POST", url,
		    (const uint8_t *)body, (size_t)body_length,
		    &status, &response, &response_bytes) != 0)
		return -1;
	int result = append_http_response(
		agent, output, 0u, 1u, path,
		status, response, response_bytes);
	free(response);
	return result;
}

static int handle_set_machine_uuid(
	kiki_conagent_t *agent,
	const uint8_t *payload, size_t payload_bytes)
{
	if (!agent || !payload || payload_bytes != 16u)
		return -1;
	format_uuid(payload, agent->machine_uuid);
	if (conagent_trace_enabled(agent))
		kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
			"[nodebus] conagent machine UUID updated to %s\n",
			agent->machine_uuid);
	return 0;
}

static int handle_player_auth(
	kiki_conagent_t *agent, conagent_output_t *output,
	kiki_conagent_http_exchange_t exchange, void *user,
	const uint8_t *payload, size_t payload_bytes)
{
	if (payload_bytes != 16u)
		return -1;
	char player_uuid[37];
	format_uuid(payload, player_uuid);
	char url[384];
	int url_length = snprintf(
		url, sizeof(url),
		"https://api.sternpinball.io/api/v3/game/player_auth/"
		"?user_uuid=%s&machine_uuid=%s",
		player_uuid, agent->machine_uuid);
	if (url_length < 0 || (size_t)url_length >= sizeof(url))
		return -1;
	int32_t status = 0;
	uint8_t *body = NULL;
	size_t body_bytes = 0;
	if (http_request(
		    exchange, user, "POST", url, NULL, 0,
		    &status, &body, &body_bytes) != 0)
		return -1;
	int result = append_http_response(
		agent, output, 0u, 2u,
		"/api/v3/game/player_auth",
		status, body, body_bytes);
	free(body);
	return result;
}

static int url_append(
	char **url, size_t *size, size_t *capacity,
	const char *bytes, size_t length)
{
	if (!url || !size || !capacity || (length && !bytes) ||
	    length > KIKI_CONAGENT_FRAME_CAPACITY - *size - 1u)
		return -1;
	size_t required = *size + length + 1u;
	if (required > *capacity) {
		size_t grown_capacity = *capacity ? *capacity : 256u;
		while (grown_capacity < required) {
			if (grown_capacity > KIKI_CONAGENT_FRAME_CAPACITY / 2u) {
				grown_capacity = KIKI_CONAGENT_FRAME_CAPACITY;
				break;
			}
			grown_capacity *= 2u;
		}
		char *grown = (char *)realloc(*url, grown_capacity);
		if (!grown)
			return -1;
		*url = grown;
		*capacity = grown_capacity;
	}
	if (length)
		memcpy(*url + *size, bytes, length);
	*size += length;
	(*url)[*size] = '\0';
	return 0;
}

static int url_append_encoded(
	char **url, size_t *size, size_t *capacity,
	const uint8_t *bytes, size_t length)
{
	static const char digits[] = "0123456789ABCDEF";
	for (size_t index = 0; index < length; index++) {
		uint8_t value = bytes[index];
		int plain =
			(value >= 'a' && value <= 'z') ||
			(value >= 'A' && value <= 'Z') ||
			(value >= '0' && value <= '9') ||
			value == '-' || value == '_' || value == '.' ||
			value == '~';
		if (plain) {
			char character = (char)value;
			if (url_append(
				    url, size, capacity,
				    &character, 1u) != 0)
				return -1;
		} else {
			char encoded[3] = {
				'%', digits[value >> 4u], digits[value & 15u]
			};
			if (url_append(
				    url, size, capacity,
				    encoded, sizeof(encoded)) != 0)
				return -1;
		}
	}
	return 0;
}

static int path_needs_machine_uuid(const char *path)
{
	return path &&
		(strstr(path, "/api/v1/game/game_configuration") ||
		 strstr(path, "/api/v1/game/change_home_team_group") ||
		 strstr(path, "/api/v3/game/game_register") ||
		 strstr(path, "/api/v2/game/game_machine_registration_removed"));
}

static int agent_has_machine_uuid(const kiki_conagent_t *agent)
{
	return agent && strcmp(
		agent->machine_uuid,
		"00000000-0000-0000-0000-000000000000") != 0;
}

static int handle_post(
	kiki_conagent_t *agent, conagent_output_t *output,
	kiki_conagent_http_exchange_t exchange, void *user,
	const uint8_t *payload, size_t payload_bytes)
{
	if (payload_bytes < 16u)
		return -1;
	uint32_t request_id = read_u32(payload);
	size_t offset = 8u;
	uint32_t path_bytes = read_u32(payload + offset);
	offset += 4u;
	if ((size_t)path_bytes > payload_bytes - offset ||
	    payload_bytes - offset - path_bytes < 4u)
		return -1;
	const char *path = (const char *)(payload + offset);
	offset += path_bytes;
	uint32_t body_bytes = read_u32(payload + offset);
	offset += 4u;
	if ((size_t)body_bytes != payload_bytes - offset)
		return -1;
	char *path_text = (char *)malloc((size_t)path_bytes + 1u);
	char *url = (char *)malloc((size_t)path_bytes + 96u);
	if (!path_text || !url) {
		free(path_text);
		free(url);
		return -1;
	}
	memcpy(path_text, path, path_bytes);
	path_text[path_bytes] = '\0';
	if (path_needs_machine_uuid(path_text) &&
	    agent_has_machine_uuid(agent))
		snprintf(
			url, (size_t)path_bytes + 96u,
			"https://api.sternpinball.io%s%cmachine_uuid=%s",
			path_text, strchr(path_text, '?') ? '&' : '?',
			agent->machine_uuid);
	else
		snprintf(
			url, (size_t)path_bytes + 96u,
			"https://api.sternpinball.io%s", path_text);
	int32_t status = 0;
	uint8_t *body = NULL;
	size_t response_bytes = 0;
	int result = http_request(
		exchange, user, "POST", url,
		payload + offset, body_bytes,
		&status, &body, &response_bytes);
	if (result == 0)
		result = append_http_response(
			agent, output, request_id, 8u, path_text,
			status, body, response_bytes);
	free(body);
	free(url);
	free(path_text);
	return result;
}

static int handle_get(
	kiki_conagent_t *agent, conagent_output_t *output,
	kiki_conagent_http_exchange_t exchange, void *user,
	const uint8_t *payload, size_t payload_bytes)
{
	if (payload_bytes < 14u)
		return -1;
	uint32_t request_id = read_u32(payload);
	size_t offset = 8u;
	uint8_t marker = payload[offset++];
	uint8_t parameter_count = payload[offset++];
	if (marker != 0x10u || payload_bytes - offset < 4u)
		return -1;
	uint32_t path_bytes = read_u32(payload + offset);
	offset += 4u;
	if ((size_t)path_bytes > payload_bytes - offset)
		return -1;
	char *path = (char *)malloc((size_t)path_bytes + 1u);
	char *url = NULL;
	size_t url_size = 0;
	size_t url_capacity = 0;
	if (!path)
		return -1;
	memcpy(path, payload + offset, path_bytes);
	path[path_bytes] = '\0';
	offset += path_bytes;
	if (url_append(
		    &url, &url_size, &url_capacity,
		    "https://api.sternpinball.io",
		    sizeof("https://api.sternpinball.io") - 1u) != 0 ||
	    url_append(
		    &url, &url_size, &url_capacity,
		    path, path_bytes) != 0) {
		free(path);
		free(url);
		return -1;
	}
	/* CaPM serializes the typed names as one list, then a shared eight-byte
	 * trailer and the values in the same order. An interleaved decoder only
	 * works by coincidence for one parameter (Deadpool LE 1.16.0 capture). */
	conagent_string_t keys[UINT8_MAX];
	for (size_t parameter = 0; parameter < parameter_count; parameter++) {
		if (offset >= payload_bytes || payload[offset++] != 0x04u ||
		    read_string_view(payload, payload_bytes, &offset, &keys[parameter]) != 0)
			goto invalid;
	}
	if (parameter_count) {
		if (payload_bytes - offset < 8u)
			goto invalid;
		offset += 8u;
	}
	for (size_t parameter = 0; parameter < parameter_count; parameter++) {
		conagent_string_t value;
		if (read_string_view(payload, payload_bytes, &offset, &value) != 0)
			goto invalid;
		char separator = parameter ? '&' : '?';
		if (url_append(
			    &url, &url_size, &url_capacity,
			    &separator, 1u) != 0 ||
		    url_append_encoded(
			    &url, &url_size, &url_capacity,
			    keys[parameter].bytes, keys[parameter].length) != 0 ||
		    url_append(
			    &url, &url_size, &url_capacity,
			    "=", 1u) != 0 ||
		    url_append_encoded(
			    &url, &url_size, &url_capacity,
			    value.bytes, value.length) != 0)
			goto invalid;
	}
	if (offset != payload_bytes)
		goto invalid;
	if (path_needs_machine_uuid(path) &&
	    agent_has_machine_uuid(agent)) {
		const char separator = strchr(url, '?') ? '&' : '?';
		if (url_append(
			    &url, &url_size, &url_capacity,
			    &separator, 1u) != 0 ||
		    url_append(
			    &url, &url_size, &url_capacity,
			    "machine_uuid=",
			    sizeof("machine_uuid=") - 1u) != 0 ||
		    url_append(
			    &url, &url_size, &url_capacity,
			    agent->machine_uuid,
			    strlen(agent->machine_uuid)) != 0)
			goto invalid;
	}
	int32_t status = 0;
	uint8_t *body = NULL;
	size_t body_bytes = 0;
	int result = http_request(
		exchange, user, "GET", url, NULL, 0,
		&status, &body, &body_bytes);
	if (result == 0)
		result = append_http_response(
			agent, output, request_id, 9u, path,
			status, body, body_bytes);
	free(body);
	free(path);
	free(url);
	return result;

invalid:
	free(path);
	free(url);
	return -1;
}

static int handle_achievement_descriptors(
	kiki_conagent_t *agent, conagent_output_t *output,
	kiki_conagent_http_exchange_t exchange, void *user)
{
	static const char path[] =
		"/api/v3/game/game_achievement_descriptors";
	static const char url[] =
		"https://api.sternpinball.io"
		"/api/v3/game/game_achievement_descriptors";
	int32_t status = 0;
	uint8_t *body = NULL;
	size_t body_bytes = 0;
	if (http_request(
		    exchange, user, "GET", url, NULL, 0,
		    &status, &body, &body_bytes) != 0)
		return -1;
	int result = append_http_response(
		agent, output, 0u, 7u, path,
		status, body, body_bytes);
	free(body);
	return result;
}

static int handle_time(
	kiki_conagent_t *agent, conagent_output_t *output,
	kiki_conagent_http_exchange_t exchange, void *user)
{
	static const char url[] =
		"http://127.0.0.1:8345/b8Ag3XU6TH/"
		"wibbly_wobbly_timey_wimey/";
	int32_t status = 0;
	uint8_t *body = NULL;
	size_t body_bytes = 0;
	if (http_request(
		    exchange, user, "GET", url, NULL, 0,
		    &status, &body, &body_bytes) != 0)
		return -1;
	uint8_t *payload = (uint8_t *)malloc(body_bytes + 4u);
	if (!payload) {
		free(body);
		return -1;
	}
	write_u32(payload, (uint32_t)body_bytes);
	if (body_bytes)
		memcpy(payload + 4u, body, body_bytes);
	free(body);
	int result = output_frame(
		output, 0x28u, next_sequence(agent),
		payload, body_bytes + 4u);
	free(payload);
	return result;
}

/* CaPM transfers (0x21-0x26) use an ID to associate the URL and local
 * guest path with each progress report. Complete the file_sink write and
 * report its status before acknowledging the request. Otherwise the guest
 * can leave an avatar or a sign-in queued behind the pending transfer. */

static kiki_conagent_transfer_t *find_transfer(
	kiki_conagent_t *agent, uint64_t request_id)
{
	for (size_t index = 0;
	     index < KIKI_CONAGENT_TRANSFER_HISTORY; index++) {
		kiki_conagent_transfer_t *transfer = &agent->transfers[index];
		if (transfer->used && transfer->request_id == request_id)
			return transfer;
	}
	return NULL;
}

static kiki_conagent_transfer_t *allocate_transfer(
	kiki_conagent_t *agent, uint64_t request_id)
{
	kiki_conagent_transfer_t *transfer = find_transfer(agent, request_id);
	if (!transfer) {
		transfer = &agent->transfers[
			agent->transfer_next % KIKI_CONAGENT_TRANSFER_HISTORY];
		agent->transfer_next =
			(agent->transfer_next + 1u) %
			KIKI_CONAGENT_TRANSFER_HISTORY;
	}
	memset(transfer, 0, sizeof(*transfer));
	transfer->used = 1;
	transfer->request_id = request_id;
	return transfer;
}

static int append_transfer_status(
	kiki_conagent_t *agent, conagent_output_t *output,
	const kiki_conagent_transfer_t *transfer)
{
	size_t url_bytes = strlen(transfer->url);
	size_t path_bytes = strlen(transfer->local_path);
	size_t payload_bytes = 52u + 4u + url_bytes + 4u + path_bytes;
	uint8_t *payload = (uint8_t *)malloc(payload_bytes);
	if (!payload)
		return -1;
	write_u64(payload, transfer->request_id);
	write_u64(payload + 8u, transfer->bytes);
	write_u64(payload + 16u, transfer->bytes);
	write_u64(payload + 24u, 0u);
	write_u32(payload + 32u, 0u);
	write_u32(payload + 36u, transfer->http_status);
	write_u32(payload + 40u, transfer->priority);
	write_u32(payload + 44u, transfer->state);
	write_u32(payload + 48u, 0u);
	size_t offset = 52u;
	write_u32(payload + offset, (uint32_t)url_bytes);
	offset += 4u;
	memcpy(payload + offset, transfer->url, url_bytes);
	offset += url_bytes;
	write_u32(payload + offset, (uint32_t)path_bytes);
	offset += 4u;
	memcpy(payload + offset, transfer->local_path, path_bytes);
	int result = output_frame(
		output, 0x22u, next_sequence(agent), payload, payload_bytes);
	free(payload);
	return result;
}

static int handle_file_transfer_request(
	kiki_conagent_t *agent, conagent_output_t *output,
	kiki_conagent_http_exchange_t exchange,
	kiki_conagent_file_sink_t file_sink, void *user,
	const uint8_t *payload, size_t payload_bytes)
{
	if (payload_bytes < 36u)
		return -1;
	uint64_t request_id = read_u64(payload);
	uint32_t priority = read_u32(payload + 16u);
	uint32_t transfer_type = read_u32(payload + 20u);
	size_t offset = 24u;
	conagent_string_t content_type;
	conagent_string_t url;
	conagent_string_t local_path;
	if (read_string_view(
		    payload, payload_bytes, &offset, &content_type) != 0 ||
	    read_string_view(payload, payload_bytes, &offset, &url) != 0 ||
	    read_string_view(
		    payload, payload_bytes, &offset, &local_path) != 0 ||
	    offset != payload_bytes)
		return -1;
	kiki_conagent_transfer_t *transfer =
		allocate_transfer(agent, request_id);
	transfer->priority = priority;
	/* conagent drops a request with no URL, no local path, an unknown
	 * transfer type, or an over-long string and lets the game find out
	 * through its retry timer; answering REJECTED fails it at once. */
	transfer->state = KIKI_CONAGENT_TRANSFER_REJECTED;
	if (url.length == 0u || local_path.length == 0u ||
	    local_path.bytes[0] != '/' ||
	    (transfer_type != 1u && transfer_type != 2u &&
	     transfer_type != 3u) ||
	    copy_string_view(
		    transfer->url, sizeof(transfer->url), &url) != 0 ||
	    copy_string_view(
		    transfer->local_path, sizeof(transfer->local_path),
		    &local_path) != 0) {
		transfer->url[0] = '\0';
		transfer->local_path[0] = '\0';
		log_fallback(agent, "FILE_TRANSFER_REQUEST rejected");
		return append_transfer_status(agent, output, transfer);
	}
	int32_t status = 0;
	uint8_t *body = NULL;
	size_t body_bytes = 0;
	/* File bytes go to the sink; only their small status frame goes back
	 * over CaPM. Match the IC artwork service's 2 MiB file bound without
	 * increasing the 256 KiB cap for API response frames. */
	int fetched = http_request_with_limit(
		exchange, user, "GET", transfer->url, NULL, 0,
		&status, &body, &body_bytes, KIKI_CONAGENT_FILE_CAPACITY);
	transfer->http_status = fetched == 0 ? (uint32_t)status : 0u;
	transfer->state = KIKI_CONAGENT_TRANSFER_FAILED;
	if (fetched == 0 && status >= 200 && status < 300 && file_sink &&
	    file_sink(user, transfer->local_path, body, body_bytes) == 0) {
		transfer->bytes = body_bytes;
		transfer->state = KIKI_CONAGENT_TRANSFER_COMPLETED;
	}
	free(body);
	if (conagent_trace_enabled(agent))
		kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
			"[nodebus] conagent file transfer %llu %s -> %s "
			"state=%u http=%u bytes=%llu\n",
			(unsigned long long)transfer->request_id,
			transfer->url, transfer->local_path,
			(unsigned)transfer->state,
			(unsigned)transfer->http_status,
			(unsigned long long)transfer->bytes);
	return append_transfer_status(agent, output, transfer);
}

/* FILE_TRANSFER_QUERY (0x23): u64 request id (game 0x70a090). The game
 * sends it when a request has waited about ten seconds without a status. */
static int handle_file_transfer_query(
	kiki_conagent_t *agent, conagent_output_t *output,
	const uint8_t *payload, size_t payload_bytes)
{
	if (payload_bytes != 8u)
		return -1;
	uint64_t request_id = read_u64(payload);
	const kiki_conagent_transfer_t *transfer =
		find_transfer(agent, request_id);
	kiki_conagent_transfer_t unknown;
	if (!transfer) {
		memset(&unknown, 0, sizeof(unknown));
		unknown.request_id = request_id;
		unknown.state = KIKI_CONAGENT_TRANSFER_UNKNOWN;
		transfer = &unknown;
	}
	return append_transfer_status(agent, output, transfer);
}

/* FILE_TRANSFER_UPDATE (0x24): u32 action (game 0x70a180) for pausing,
 * resuming, or cancelling queued transfers. conagent applies it to its
 * engine without a reply (client_game.cpp 0x5ed0); every transfer here
 * has already finished, so the ACK is the whole answer. */
static int handle_file_transfer_update(
	kiki_conagent_t *agent, const uint8_t *payload, size_t payload_bytes)
{
	if (payload_bytes != 4u)
		return -1;
	if (conagent_trace_enabled(agent))
		kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
			"[nodebus] conagent file transfer update action=%u\n",
			(unsigned)read_u32(payload));
	(void)agent;
	return 0;
}

/* FILE_TRANSFER_ENGINE_QUERY (0x25, empty) -> FILE_TRANSFER_ENGINE_STATUS
 * (0x26): u32 queue size | u32 total capacity | u32 active count |
 * u32 queued count | u32 paused count, each count followed by that many
 * u64 request ids (game 0x25aa730, conagent 0x9170). Nothing is ever
 * queued here, so the id lists stay empty. */
static int handle_file_transfer_engine_query(
	kiki_conagent_t *agent, conagent_output_t *output)
{
	uint8_t payload[20];
	write_u32(payload, agent->transfer_queue_capacity);
	write_u32(payload + 4u, agent->transfer_queue_capacity);
	write_u32(payload + 8u, 0u);
	write_u32(payload + 12u, 0u);
	write_u32(payload + 16u, 0u);
	return output_frame(
		output, 0x26u, next_sequence(agent), payload, sizeof(payload));
}

static int handle_frame(
	kiki_conagent_t *agent, conagent_output_t *output,
	kiki_conagent_http_exchange_t exchange,
	kiki_conagent_file_sink_t file_sink, void *user,
	uint8_t type, uint8_t sequence,
	const uint8_t *payload, size_t payload_bytes)
{
	if (type == 0x01u)
		return 0;
	if (output_frame(output, 0x01u, sequence, NULL, 0u) != 0)
		return -1;
	switch (type) {
	case 0x04u:
		return payload_bytes == 2u ? 0 : -1;
	case 0x06u:
		return validate_device_identity(payload, payload_bytes) == 0
			? append_query(agent, output, 1u, 12u) : -1;
	case 0x07u:
		return parse_network_config(
			       agent, payload, payload_bytes) == 0
			? append_query(agent, output, 2u, 0u) : -1;
	case 0x08u:
		return parse_machine_identity(
			       agent, payload, payload_bytes) == 0
			? append_query(agent, output, 3u, 4u) : -1;
	case 0x0cu:
		return payload_bytes == 0u
			? handle_game_auth(agent, output, exchange, user)
			: -1;
	case 0x0du:
		return payload_bytes == 0u
			? handle_comms_disable(agent, output)
			: -1;
	case 0x10u:
		return handle_machine_register(
			agent, output, exchange, user,
			payload, payload_bytes);
	case 0x11u:
		return handle_set_machine_uuid(
			agent, payload, payload_bytes);
	case 0x12u:
		return payload_bytes == 0u
			? handle_ping(agent, output, exchange, user)
			: -1;
	case 0x17u:
		return handle_player_auth(
			agent, output, exchange, user,
			payload, payload_bytes);
	case 0x1cu:
		return payload_bytes == 1u
			? handle_achievement_descriptors(
				agent, output, exchange, user)
			: -1;
	case 0x21u:
		return handle_file_transfer_request(
			agent, output, exchange, file_sink, user,
			payload, payload_bytes);
	case 0x23u:
		return handle_file_transfer_query(
			agent, output, payload, payload_bytes);
	case 0x24u:
		return handle_file_transfer_update(
			agent, payload, payload_bytes);
	case 0x25u:
		return payload_bytes == 0u
			? handle_file_transfer_engine_query(agent, output)
			: -1;
	case 0x27u:
		return payload_bytes == 0u
			? handle_time(agent, output, exchange, user)
			: -1;
	case 0x29u:
		return handle_post(
			agent, output, exchange, user,
			payload, payload_bytes);
	case 0x2au:
		return handle_get(
			agent, output, exchange, user,
			payload, payload_bytes);
	default:
		log_fallback(agent, "unrecognized CaPM message type");
		return 0;
	}
}

void kiki_conagent_init(kiki_conagent_t *agent)
{
	if (!agent)
		return;
	memset(agent, 0, sizeof(*agent));
	kiki_conagent_reset(agent);
}

void kiki_conagent_reset(kiki_conagent_t *agent)
{
	if (!agent)
		return;
	agent->pending_bytes = 0;
	agent->next_sequence = 2u;
	memcpy(
		agent->machine_uuid,
		"00000000-0000-0000-0000-000000000000", 37u);
	agent->serial_number[0] = '\0';
	agent->machine_configuration_number[0] = '\0';
	agent->model_number[0] = '\0';
	agent->code_version[0] = '\0';
	agent->internal_ip_address[0] = '\0';
	agent->mac_address[0] = '\0';
	agent->machine_status = 0;
	agent->registration_acceptance_sent = 0;
	agent->transfer_queue_capacity = 0;
	memset(agent->transfers, 0, sizeof(agent->transfers));
	agent->transfer_next = 0;
	agent->unsupported_logged = 0;
	agent->log_nodebus = conagent_env_log_nodebus();
}

void kiki_conagent_destroy(kiki_conagent_t *agent)
{
	if (!agent)
		return;
	free(agent->pending);
	memset(agent, 0, sizeof(*agent));
}

int kiki_conagent_clone(
	kiki_conagent_t *destination, const kiki_conagent_t *source)
{
	if (!destination || !source || destination == source ||
	    source->pending_bytes > source->pending_capacity ||
	    source->pending_capacity > KIKI_CONAGENT_FRAME_CAPACITY ||
	    (source->pending_capacity && !source->pending))
		return -1;
	kiki_conagent_t clone = *source;
	clone.pending = NULL;
	if (source->pending_capacity) {
		clone.pending = (uint8_t *)malloc(source->pending_capacity);
		if (!clone.pending)
			return -1;
		if (source->pending_bytes)
			memcpy(
				clone.pending, source->pending,
				source->pending_bytes);
		if (source->pending_bytes < source->pending_capacity)
			memset(
				clone.pending + source->pending_bytes, 0,
				source->pending_capacity - source->pending_bytes);
	}
	kiki_conagent_destroy(destination);
	*destination = clone;
	return 0;
}

int kiki_conagent_exchange(
	kiki_conagent_t *agent,
	kiki_conagent_http_exchange_t http_exchange,
	kiki_conagent_file_sink_t file_sink, void *http_user,
	const uint8_t *request, size_t request_bytes,
	uint8_t **response, size_t *response_bytes)
{
	static const uint8_t greeting[] = {
		0x43, 0x61, 0x50, 0x4d,
		0x02, 0x00, 0x00, 0x00,
		0x04, 0x01, 0x06, 0x00
	};
	if (!agent || !response || !response_bytes ||
	    (request_bytes && !request))
		return -1;
	*response = NULL;
	*response_bytes = 0;
	if (!request && !request_bytes) {
		kiki_conagent_reset(agent);
		*response = (uint8_t *)malloc(sizeof(greeting));
		if (!*response)
			return -1;
		memcpy(*response, greeting, sizeof(greeting));
		*response_bytes = sizeof(greeting);
		if (conagent_trace_enabled(agent))
			kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
				"[nodebus] conagent attached; greeting_bytes=%zu\n",
				sizeof(greeting));
		return 0;
	}
	if (conagent_trace_enabled(agent))
		kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
			"[nodebus] conagent received request_bytes=%zu pending_bytes=%zu\n",
			request_bytes, agent->pending_bytes);
	if (append_pending(agent, request, request_bytes) != 0) {
		log_fallback(agent, "CaPM reassembly capacity exceeded");
		return -1;
	}
	conagent_output_t output = {0};
	size_t consumed = 0;
	while (agent->pending_bytes - consumed >= 10u) {
		const uint8_t *frame = agent->pending + consumed;
		if (memcmp(frame, "CaPM", 4u) != 0) {
			log_fallback(agent, "invalid CaPM frame magic");
			free(output.bytes);
			agent->pending_bytes = 0;
			return -1;
		}
		uint32_t payload_bytes = read_u32(frame + 4u);
		if ((size_t)payload_bytes >
		    KIKI_CONAGENT_FRAME_CAPACITY - 10u) {
			log_fallback(agent, "CaPM payload length exceeds capacity");
			free(output.bytes);
			agent->pending_bytes = 0;
			return -1;
		}
		size_t frame_bytes = 10u + (size_t)payload_bytes;
		if (frame_bytes > agent->pending_bytes - consumed)
			break;
		int frame_result = handle_frame(
			    agent, &output, http_exchange, file_sink, http_user,
			    frame[8], frame[9], frame + 10u,
			    payload_bytes);
		if (conagent_trace_enabled(agent))
			kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
				"[nodebus] conagent frame type=0x%02x sequence=%u "
				"payload_bytes=%u result=%d response_bytes=%zu\n",
				(unsigned)frame[8], (unsigned)frame[9],
				(unsigned)payload_bytes, frame_result, output.size);
		if (frame_result != 0) {
			if (conagent_trace_enabled(agent)) {
				/* Keep opt-in protocol failure evidence bounded. The request
				 * buffer is cleared below, so retries otherwise lose the
				 * field encoding that the parser rejected. */
				char hex[513];
				size_t shown = payload_bytes < 256u ? payload_bytes : 256u;
				static const char digits[] = "0123456789abcdef";
				for (size_t i = 0; i < shown; ++i) {
					hex[i * 2u] = digits[frame[10u + i] >> 4u];
					hex[i * 2u + 1u] = digits[frame[10u + i] & 15u];
				}
				hex[shown * 2u] = '\0';
				kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
					"[nodebus] conagent rejected payload type=0x%02x "
					"bytes=%u shown=%zu hex=%s\n",
					(unsigned)frame[8], (unsigned)payload_bytes, shown, hex);
			}
			log_fallback(agent, "CaPM frame validation or service failed");
			free(output.bytes);
			agent->pending_bytes = 0;
			return -1;
		}
		consumed += frame_bytes;
	}
	if (consumed) {
		memmove(
			agent->pending, agent->pending + consumed,
			agent->pending_bytes - consumed);
		agent->pending_bytes -= consumed;
	}
	*response = output.bytes;
	*response_bytes = output.size;
	return 0;
}
