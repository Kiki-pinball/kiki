#include "api/kiki_scan_request.h"

#include <string.h>
#include <stdio.h>

static int is_blank(char value)
{
	return value == ' ' || value == '\t' || value == '\r';
}

size_t kiki_scan_result_format(char *text, size_t capacity,
	const char *request_id, const char *state, const char *reason)
{
	static const struct { const char *reason, *message, *action; } explanations[] = {
		{"qr_reader_unsupported", "This machine profile has no supported QR reader.", "Use a runtime release that supports QR login for this machine."},
		{"qr_notification_unsupported", "QR login notifications are not implemented for this machine profile.", "Update the runtime to a release with QR login support for this profile, then restart the game."},
		{"player_unavailable", "The selected player could not be read from the player store.", "Select a saved player and check that the player store is accessible, then try again."},
		{"runtime_not_ready", "The runtime is not ready for a scan.", "Start the game before trying again."},
		{"scan_pending", "Another scan is still pending in the reader.", "Wait for the game to consume the earlier scan."},
		{"scan_accepted", "The runtime accepted the scan.", "Watch the game for login confirmation."},
		{"reader_consumed", "The game read the scan. Authentication is not confirmed by this receipt.", "Check the player shown in the game."},
		{"qr_available", "This profile supports QR scans.", "Send a scan when the game is ready to accept a player."},
		{"session_ended", "The game session ended before delivery was confirmed.", "Start the game and try again."},
		{"delivery_unconfirmed", "Scan delivery could not be confirmed.", "Check the player shown in the game before trying again."},
		{"operation_unsupported", "This request operation is not supported.", "Use the scan or capabilities operation."},
		{"invalid_request", "The scan or player identity is invalid.", "Check the saved player identity and login code, then try again."},
	};
	const char *message = "The request failed.", *action = "Check the runtime log.";
	for (size_t i = 0; i < sizeof(explanations) / sizeof(explanations[0]); ++i) {
		if (strcmp(reason, explanations[i].reason) != 0) continue;
		message = explanations[i].message;
		action = explanations[i].action;
		break;
	}
	int length = snprintf(text, capacity,
		"version=1\nrequest_id=%s\nfeature=qr_scan\nstate=%s\nreason=%s\nmessage=%s\naction=%s\n",
		request_id, state, reason, message, action);
	return length > 0 && (size_t)length < capacity ? (size_t)length : 0;
}

/* Trims blanks and CR around one value and stores it. Overflow and an
 * embedded NUL fail instead of truncating: a clipped login code would be
 * scanned as a different, wrong code. */
static int store_value(
	char *destination, size_t capacity, const char *value, size_t length)
{
	while (length && is_blank(value[0])) {
		value++;
		length--;
	}
	while (length && is_blank(value[length - 1u]))
		length--;
	if (length >= capacity || memchr(value, '\0', length))
		return 0;
	memcpy(destination, value, length);
	destination[length] = '\0';
	return 1;
}

int kiki_scan_request_parse(
	const char *text, size_t length, kiki_scan_request_t *request)
{
	if (!request)
		return 0;
	memset(request, 0, sizeof(*request));
	if (!text)
		return 0;
	size_t offset = 0;
	while (offset < length) {
		const char *line = text + offset;
		const char *newline = memchr(line, '\n', length - offset);
		size_t line_length =
			newline ? (size_t)(newline - line) : length - offset;
		offset += line_length + 1u;
		const char *equals = memchr(line, '=', line_length);
		if (!equals)
			continue;
		const char *key = line;
		size_t key_length = (size_t)(equals - line);
		while (key_length && is_blank(key[key_length - 1u]))
			key_length--;
		while (key_length && is_blank(key[0])) {
			key++;
			key_length--;
		}
		const char *value = equals + 1;
		size_t value_length = line_length - (size_t)(equals - line) - 1u;
		char *destination;
		size_t capacity;
		if (key_length == 12u && memcmp(key, "player1_uuid", 12u) == 0) {
			destination = request->player_uuid;
			capacity = sizeof(request->player_uuid);
		} else if (key_length == 12u &&
		           memcmp(key, "player1_name", 12u) == 0) {
			destination = request->player_name;
			capacity = sizeof(request->player_name);
		} else if (key_length == 7u && memcmp(key, "payload", 7u) == 0) {
			destination = request->payload;
			capacity = sizeof(request->payload);
		} else if (key_length == 10u && memcmp(key, "request_id", 10u) == 0) {
			destination = request->request_id;
			capacity = sizeof(request->request_id);
		} else if (key_length == 9u && memcmp(key, "operation", 9u) == 0) {
			destination = request->operation;
			capacity = sizeof(request->operation);
		} else {
			continue;
		}
		if (!store_value(destination, capacity, value, value_length)) {
			memset(request, 0, sizeof(*request));
			return 0;
		}
	}
	for (const char *id = request->request_id; *id; ++id) {
		if (!((*id >= 'a' && *id <= 'z') || (*id >= 'A' && *id <= 'Z') ||
		      (*id >= '0' && *id <= '9') || *id == '-' || *id == '_')) {
			memset(request, 0, sizeof(*request));
			return 0;
		}
	}
	return request->payload[0] != '\0' ||
	       (request->request_id[0] && request->operation[0]);
}
