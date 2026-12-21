#ifndef KIKI_API_BRIDGE_LIGHTING_H
#define KIKI_API_BRIDGE_LIGHTING_H

#include "api/kiki_runtime.h"
#include "games/game_profile.h"
#include "platforms/spike/kernel/nodebus_lighting.h"
#include <string.h>

/* A linked bridge owns its protocol, resource accounting and replay state.
 * The host owns time ordering, validation and the replay handle lifetime. */
struct kiki_bridge_state;
typedef struct kiki_bridge_ops {
	uint32_t model;
	int (*supports)(const machine_profile_t *profile);
	struct kiki_bridge_state *(*create)(void);
	int32_t (*feed)(struct kiki_bridge_state *state, uint64_t time_ns,
		uint8_t command, const uint8_t *payload, size_t length, uint8_t *valid);
	void (*sample)(const struct kiki_bridge_state *state, uint64_t time_ns,
		kiki_bridge_lighting_t *lighting);
	void (*lcd)(const struct kiki_bridge_state *state, uint64_t time_ns,
		kiki_bridge_lcd_backlight_t *lighting);
	int32_t (*strip)(const struct kiki_bridge_state *state, uint64_t time_ns,
		uint32_t chain, uint16_t *channels, size_t capacity, kiki_bridge_strip_t *strip);
} kiki_bridge_ops_t;

/* The bridge of the adapter that owns this profile, or NULL. The composition
 * generates the list (kiki_bridge_registry.c); every other translation unit
 * is the same whichever adapters are linked. */
const kiki_bridge_ops_t *kiki_linked_bridge(const machine_profile_t *profile);

/* Number of chains supported by the version 1 strip interface. */
#define KIKI_BRIDGE_STRIP_CHAINS 3u

static inline uint32_t kiki_bridge_lighting_model(const machine_profile_t *profile)
{
	if (!profile || !profile->platform)
		return 0;
	const kiki_bridge_ops_t *bridge = kiki_linked_bridge(profile);
	return bridge ? bridge->model : 0;
}

static inline void kiki_bridge_lighting_sample_spike2(nodebus_bridge_lamp_t lamp,
	uint64_t time_ns, kiki_bridge_lighting_t *lighting)
{
	nodebus_bridge_lamp_advance(&lamp, time_ns);
	kiki_bridge_lighting_t result = {0};
	result.struct_size = lighting->struct_size;
	result.interface_version = KIKI_BRIDGE_LIGHTING_VERSION;
	result.sample_time_ns = time_ns;
	result.model = KIKI_BRIDGE_LIGHTING_SPIKE2_050;
	result.readback_value = nodebus_bridge_lamp_value(&lamp);
	result.readback_max = 255;
	result.pwm_period_register = lamp.pwm_period;
	result.pwm_compare_register = lamp.pwm_compare;
	result.pwm_shift = lamp.shift;
	result.transition_active = lamp.step != 0;
	*lighting = result;
}

#endif
