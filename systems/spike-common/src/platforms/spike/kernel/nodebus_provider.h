#pragma once

#include "platforms/spike/kernel/nodebus_lighting_profile.h"

struct nodebus_output_sink;

/* Immutable board catalog of one platform. The default catalog has no extra
 * applications or callbacks. Never probe files or load code here. */
typedef struct nodebus_provider {
	const char *platform;
	const nodebus_lighting_application_t *pin;
	size_t pin_count;
	const nodebus_lighting_application_t *ws_pin;
	size_t ws_pin_count;
	const char *const *ws;
	size_t ws_count;
	const char *const *compact_ws;
	size_t compact_ws_count;
	const char *const *ws130;
	size_t ws130_count;
	void (*init_letters)(struct nodebus_output_sink *);
	void (*reset_letters)(struct nodebus_output_sink *);
	void (*note_letter)(struct nodebus_output_sink *, uint8_t, uint16_t, uint8_t, const char *);
	/* Return a source for a configured pulse, or NULL for the standard decoder. */
	const char *(*configured_motor)(struct nodebus_output_sink *, uint8_t, uint8_t,
		const uint8_t *, int);
} nodebus_provider_t;

/* The built-in catalog, used by every platform without its own provider. */
extern const nodebus_provider_t kiki_default_nodebus_provider;

/* The provider an adapter registered for this exact platform name, otherwise
 * the default catalog; never NULL. The composition generates the registry, so
 * a platform's selection does not depend on which other adapters are linked.
 * Resolve once per session, never on the node-bus path. */
const nodebus_provider_t *nodebus_provider_for_platform(const char *platform);
