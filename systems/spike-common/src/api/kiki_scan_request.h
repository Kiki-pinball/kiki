#ifndef KIKI_SCAN_REQUEST_H
#define KIKI_SCAN_REQUEST_H

#include <stddef.h>

/* A host login request for the emulated QR reader, delivered by file.
 *
 * A cooperating host process that shares the runtime's state directory but
 * does not host the runtime in-process can hand the running game a scan
 * without an ABI call: it writes <state>/local_ic/scan_request.conf, and the
 * runtime polls the file, applies the identity, queues the payload through
 * the same path as kiki_runtime_queue_qr_scan, and deletes the file. This
 * serves a host whose runtime lives in another process; each such host
 * repository is the authority on when it writes the file. The format mirrors
 * player_profile.conf, one key=value per line:
 *
 *   player1_uuid=8-4-4-4-12 hex   optional; empty keeps the current player
 *   player1_name=display name     applied together with the UUID
 *   payload=scan text             required; normally the nine-digit Insider
 *                                 Connected login code
 *
 * Optional request_id opts into bounded receipts (see src/README.md).
 * operation=capabilities queries QR profile support without a payload.
 *
 * Unknown keys are ignored, CR/LF and surrounding blanks are trimmed, and a
 * repeated key keeps its last value. The runtime applies the same validation
 * as the public identity and QR APIs while atomically pairing the identity
 * with its scan; this parser only bounds and trims values. */
#define KIKI_SCAN_REQUEST_FILE "local_ic/scan_request.conf"
#define KIKI_SCAN_REQUEST_UUID_CAPACITY 40u
#define KIKI_SCAN_REQUEST_NAME_CAPACITY 128u
#define KIKI_SCAN_REQUEST_PAYLOAD_CAPACITY 256u
#define KIKI_SCAN_REQUEST_FILE_CAPACITY 4096u
#define KIKI_SCAN_RESULT_FILE "local_ic/scan_result.conf"
#define KIKI_SCAN_REQUEST_ID_CAPACITY 65u

typedef struct {
	char player_uuid[KIKI_SCAN_REQUEST_UUID_CAPACITY];
	char player_name[KIKI_SCAN_REQUEST_NAME_CAPACITY];
	char payload[KIKI_SCAN_REQUEST_PAYLOAD_CAPACITY];
	/* Optional correlation token; ASCII letters, digits, '-' and '_'. */
	char request_id[KIKI_SCAN_REQUEST_ID_CAPACITY];
	/* Optional "capabilities" query; empty means a scan. */
	char operation[32];
} kiki_scan_request_t;

/* Parses `length` bytes of file text into `request`. Returns 1 when a
 * non-empty payload or correlated operation was found and 0 otherwise; a value that overflows its
 * capacity or carries an embedded NUL fails the whole parse rather than
 * truncating a login silently. `request` is zeroed on failure. */
int kiki_scan_request_parse(
	const char *text, size_t length, kiki_scan_request_t *request);

/* Bounded receipt, with stable reason codes and human-readable recovery.
 * Returns byte count, or zero if the destination is too small. */
size_t kiki_scan_result_format(char *text, size_t capacity,
	const char *request_id, const char *state, const char *reason);

#endif
