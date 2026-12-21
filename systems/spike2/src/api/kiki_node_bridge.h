#ifndef KIKI_NODE_BRIDGE_H
#define KIKI_NODE_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#include "api/kiki_runtime.h"
#include "games/game_profile.h"
#include "platforms/spike2/kernel/spike2_uart.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_NODE_EXTERNAL_REQUEST_CAPACITY 4096u
#define KIKI_NODE_OBSERVATION_REQUEST_CAPACITY 256u
#define KIKI_NODE_RESPONSE_RULE_CAPACITY 64u

typedef struct kiki_node_bridge kiki_node_bridge_t;

kiki_node_bridge_t *kiki_node_bridge_create(
	const machine_profile_t *profile);
void kiki_node_bridge_destroy(kiki_node_bridge_t *bridge);

int kiki_node_bridge_has_claims(const kiki_node_bridge_t *bridge);
int kiki_node_bridge_has_pending_host_request(const kiki_node_bridge_t *bridge);
int32_t kiki_node_bridge_configure_board(
	kiki_node_bridge_t *bridge,
	const kiki_node_board_config_t *config,
	const char **error);
int32_t kiki_node_bridge_configure_response_rule(
	kiki_node_bridge_t *bridge,
	const kiki_node_response_rule_t *rule,
	uint32_t *rule_id,
	const char **error);
int32_t kiki_node_bridge_set_response(
	kiki_node_bridge_t *bridge,
	const kiki_node_response_t *response,
	const char **error);
int32_t kiki_node_bridge_validate_start(
	const kiki_node_bridge_t *bridge, const char **error);
void kiki_node_bridge_seal(kiki_node_bridge_t *bridge);

int32_t kiki_node_bridge_poll(
	kiki_node_bridge_t *bridge,
	kiki_node_request_t *requests,
	size_t request_capacity,
	uint8_t *request_bytes,
	size_t request_byte_capacity,
	size_t *request_count,
	size_t *request_bytes_written,
	int *external_requests_drained);
void kiki_node_bridge_get_stats(
	const kiki_node_bridge_t *bridge, kiki_node_io_stats_t *stats);

/* Installs the bridge callbacks without disturbing the ordinary input/output
 * callback user already stored in the UART configuration. */
void kiki_node_bridge_bind_uart(
	kiki_node_bridge_t *bridge, spike2_uart_config_t *config);

#ifdef __cplusplus
}
#endif

#endif
