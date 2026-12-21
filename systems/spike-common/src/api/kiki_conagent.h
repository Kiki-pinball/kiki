#ifndef KIKI_CONAGENT_H
#define KIKI_CONAGENT_H

#include <stddef.h>
#include <stdint.h>

#define KIKI_CONAGENT_RESPONSE_CAPACITY (1280u * 1024u)

typedef int (*kiki_conagent_http_exchange_t)(
	void *user, const char *method, const char *url,
	const uint8_t *body, size_t body_bytes,
	int32_t *status, char content_type[128],
	uint8_t **response, size_t *response_bytes);

/* Stores one downloaded file at a guest path such as
 * /connectivity/cache/Connectivity/Avatars/Axe.png. The host owns the
 * guest-to-host path mapping; the agent never touches the filesystem. */
typedef int (*kiki_conagent_file_sink_t)(
	void *user, const char *guest_path,
	const uint8_t *bytes, size_t length);

#define KIKI_CONAGENT_TRANSFER_HISTORY 8u
#define KIKI_CONAGENT_TRANSFER_URL_CAPACITY 512u
#define KIKI_CONAGENT_TRANSFER_PATH_CAPACITY 256u

/* State 5 completes a download, 3 keeps it pending, and every other
 * value lets the game retry. */
enum {
	KIKI_CONAGENT_TRANSFER_UNKNOWN = 0u,
	KIKI_CONAGENT_TRANSFER_REJECTED = 1u,
	KIKI_CONAGENT_TRANSFER_IN_PROGRESS = 3u,
	KIKI_CONAGENT_TRANSFER_COMPLETED = 5u,
	KIKI_CONAGENT_TRANSFER_FAILED = 6u
};

typedef struct {
	uint64_t request_id;
	uint64_t bytes;
	uint32_t http_status;
	uint32_t priority;
	uint32_t state;
	int used;
	char url[KIKI_CONAGENT_TRANSFER_URL_CAPACITY];
	char local_path[KIKI_CONAGENT_TRANSFER_PATH_CAPACITY];
} kiki_conagent_transfer_t;

typedef struct {
	uint8_t *pending;
	size_t pending_bytes;
	size_t pending_capacity;
	uint8_t next_sequence;
	char machine_uuid[37];
	char serial_number[65];
	char machine_configuration_number[65];
	char model_number[65];
	char code_version[65];
	char internal_ip_address[65];
	char mac_address[65];
	/* Last complete auth status reported to the game. Bit 0x20 is server
	 * liveness; the remaining 0x0f bits describe authenticated/registered
	 * communications. COMMS_DISABLE clears bit 0 only. */
	uint32_t machine_status;
	/* Prevent duplicate pre-registered acceptance frames while the game is
	 * processing the first one and has not sent SET_MACHINE_UUID yet. */
	int registration_acceptance_sent;
	/* Transfer queue capacity from CONFIG_NETWORK, reported back by
	 * FILE_TRANSFER_ENGINE_STATUS. */
	uint32_t transfer_queue_capacity;
	/* Ring of the most recent file transfers so FILE_TRANSFER_QUERY can
	 * repeat a final status. */
	kiki_conagent_transfer_t transfers[KIKI_CONAGENT_TRANSFER_HISTORY];
	uint32_t transfer_next;
	int unsupported_logged;
	uint8_t log_nodebus;
} kiki_conagent_t;

void kiki_conagent_init(kiki_conagent_t *agent);
void kiki_conagent_reset(kiki_conagent_t *agent);
void kiki_conagent_destroy(kiki_conagent_t *agent);
int kiki_conagent_clone(
	kiki_conagent_t *destination, const kiki_conagent_t *source);

/* file_sink may be NULL; every FILE_TRANSFER_REQUEST then fails with
 * state KIKI_CONAGENT_TRANSFER_FAILED instead of stalling the game. Both
 * callbacks receive http_user. */
int kiki_conagent_exchange(
	kiki_conagent_t *agent,
	kiki_conagent_http_exchange_t http_exchange,
	kiki_conagent_file_sink_t file_sink, void *http_user,
	const uint8_t *request, size_t request_bytes,
	uint8_t **response, size_t *response_bytes);

#endif
