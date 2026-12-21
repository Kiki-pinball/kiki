#ifndef KIKI_CONTROL_SERVER_H
#define KIKI_CONTROL_SERVER_H

#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct kiki_runtime kiki_runtime_t;
typedef struct kiki_control_server kiki_control_server_t;

/* The debug listener is disabled by port zero. An enabled listener is
 * local unless the host explicitly selects all interfaces. */
static inline const char *kiki_control_bind_address(const char *address)
{
	if (!address || !address[0] || !strcmp(address, "127.0.0.1"))
		return "127.0.0.1";
	return !strcmp(address, "0.0.0.0") ? "0.0.0.0" : NULL;
}

kiki_control_server_t *kiki_control_server_start(
	kiki_runtime_t *runtime, const void *profile,
	uint16_t port, const char *bind_address,
	const char *profile_id, uint32_t runtime_abi);

void kiki_control_server_stop(kiki_control_server_t *server);

#ifdef __cplusplus
}
#endif

#endif
