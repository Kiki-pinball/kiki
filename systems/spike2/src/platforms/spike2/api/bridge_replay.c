#include "api/kiki_bridge_lighting.h"
#include <stdlib.h>

struct kiki_bridge_state {
	nodebus_bridge_lamp_t lamp;
};

static int supports(const machine_profile_t *profile)
{
	return !strcmp(profile->platform, "spike2") && profile->netbridge_version &&
		!strcmp(profile->netbridge_version, "0.5.0");
}

static struct kiki_bridge_state *create(void)
{
	struct kiki_bridge_state *state = calloc(1, sizeof(*state));
	if (state) {
		nodebus_bridge_lamp_init(&state->lamp);
		nodebus_bridge_lamp_advance(&state->lamp, 0);
	}
	return state;
}

static int32_t feed(struct kiki_bridge_state *state, uint64_t time_ns,
	uint8_t command, const uint8_t *payload, size_t length, uint8_t *valid)
{
	(void)valid;
	if (command != 0x09 && command != 0x0a && command != 0x0b)
		return KIKI_STATUS_NOT_IMPLEMENTED;
	nodebus_bridge_lamp_t candidate = state->lamp;
	nodebus_bridge_lamp_advance(&candidate, time_ns);
	if (!nodebus_bridge_lamp_command(&candidate, command, payload, length))
		return KIKI_STATUS_INVALID_ARGUMENT;
	state->lamp = candidate;
	return KIKI_STATUS_OK;
}

static void sample(const struct kiki_bridge_state *state, uint64_t time_ns,
	kiki_bridge_lighting_t *lighting)
{
	kiki_bridge_lighting_sample_spike2(state->lamp, time_ns, lighting);
}

const kiki_bridge_ops_t kiki_spike2_bridge = {
	.model = KIKI_BRIDGE_LIGHTING_SPIKE2_050,
	.supports = supports,
	.create = create,
	.feed = feed,
	.sample = sample,
};
