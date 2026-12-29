#ifndef KIKI_IC_SERVICE_H
#define KIKI_IC_SERVICE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Runtime-owned derived snapshot cache; not part of the public runtime ABI.
 * Calls must be serialized with service requests. Flush after guest threads stop. */
typedef struct kiki_ic_profile_cache kiki_ic_profile_cache_t;
kiki_ic_profile_cache_t *kiki_ic_profile_cache_create(void);
void kiki_ic_profile_cache_flush(kiki_ic_profile_cache_t *cache);
void kiki_ic_profile_cache_destroy(kiki_ic_profile_cache_t *cache);

typedef struct kiki_ic_service_config {
	uint32_t struct_size;
	const char *local_ic_dir;
	const char *game_id;
	const char *game_version;
	const char *profile_id;
	const char *machine_configuration_code;
	const char *machine_configuration_number;
	const char *stern_model_code;
	const char *stern_game_number;
	const char *machine_uuid;
	const char *player_uuid;
	const char *player_name;
	const char *player_color;
	const char *player_account_hash;
	const char *home_team_uuid;
	const char *home_team_name;
	uint32_t force_cloud_offline;
	uint32_t record_scores;
	kiki_ic_profile_cache_t *profile_cache;
	/* Only for requests that omit a wire title. Null uses the game ID. */
	const char *wire_title;
	/* Keep the emulated player service and local results, without cabinet accounts. */
	uint32_t local_players_only;
} kiki_ic_service_config_t;

typedef struct kiki_ic_service_request {
	uint32_t struct_size;
	const char *method;
	const char *url;
	const char *body;
	const char *user_agent;
} kiki_ic_service_request_t;

typedef struct kiki_ic_service_response {
	uint32_t struct_size;
	int32_t status;
	char *content_type;
	char *body;
	size_t body_length;
} kiki_ic_service_response_t;

int kiki_ic_service_handle(
	const kiki_ic_service_config_t *config,
	const kiki_ic_service_request_t *request,
	kiki_ic_service_response_t *response);
void kiki_ic_service_response_release(
	kiki_ic_service_response_t *response);

/* Only the active cabinet's authenticated poll may supply a guest grant. */
int kiki_ic_offer_guest(kiki_ic_profile_cache_t *, const char *owner,
    const char *data, const char *grant);
int kiki_ic_service_linked_uuid(kiki_ic_profile_cache_t *cache, const char *value);
/* Record an explicit scan only after the scanner has accepted its payload.
 * A game-auth request alone cannot qualify a user for upload. */
int kiki_ic_service_accept_scan(kiki_ic_profile_cache_t *cache, const char *value);
void kiki_ic_service_scan_consumed(kiki_ic_profile_cache_t *cache, const char *uuid);

/* Internal host-neutral shared-store reader for QR identity resolution.
 * 1: resolved; 0: no shared store configured (legacy behavior); -1: error.
 * A null/empty requested UUID selects the store's active player. */
int kiki_ic_service_resolve_player(kiki_ic_profile_cache_t *cache,
	const char *local_ic_dir, const char *requested_uuid,
	char *uuid, size_t uuid_capacity, char *name, size_t name_capacity);

#ifdef __cplusplus
}
#endif

#endif
