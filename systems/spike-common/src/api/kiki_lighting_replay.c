#include "api/kiki_runtime.h"
#include "api/kiki_runtime_profile.h"
#include "api/kiki_output_ring.h"
#include "api/kiki_coil_ring.h"
#include "api/kiki_bridge_lighting.h"
#include "platforms/spike/kernel/nodebus_output.h"
#include <stdlib.h>
#include <string.h>

struct kiki_lighting_replay {
	nodebus_output_sink_t sink;
	const machine_profile_t *profile;
	kiki_output_ring_t outputs;
	kiki_coil_ring_t coils;
	uint64_t time_ns;
	uint8_t bridge_observation_valid;
	const kiki_bridge_ops_t *bridge;
	struct kiki_bridge_state *bridge_state;
};

static uint64_t replay_clock(void *user)
{
	return ((kiki_lighting_replay_t *)user)->time_ns / UINT64_C(1000000);
}

uint32_t KIKI_CALL kiki_lighting_replay_version(void)
{
	return KIKI_LIGHTING_REPLAY_VERSION;
}

int32_t KIKI_CALL kiki_lighting_replay_create(
	const char *profile_id, kiki_lighting_replay_t **replay)
{
	if (!replay) return KIKI_STATUS_INVALID_ARGUMENT;
	*replay = NULL;
	if (!profile_id || !*profile_id) return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_profile_t *profile = shim_machine_profile_by_key(profile_id);
	if (!profile || kiki_runtime_profile_platform(profile) == KIKI_RUNTIME_PLATFORM_UNKNOWN)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	kiki_lighting_replay_t *created = calloc(1, sizeof(*created));
	if (!created) return KIKI_STATUS_INTERNAL_ERROR;
	created->profile = profile;
	created->bridge = kiki_linked_bridge(profile);
	if (created->bridge) {
		created->bridge_state = created->bridge->create();
		if (!created->bridge_state) {
			free(created);
			return KIKI_STATUS_INTERNAL_ERROR;
		}
	}
	kiki_output_ring_init(&created->outputs);
	kiki_coil_ring_init(&created->coils);
	nodebus_output_sink_init(&created->sink, profile, &created->outputs, &created->coils);
	created->sink.offline_replay = 1;
	created->bridge_observation_valid = 1;
	nodebus_output_sink_set_clock(&created->sink, replay_clock, created);
	*replay = created;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_lighting_replay_feed(
	kiki_lighting_replay_t *replay, uint64_t time_ns, uint8_t slot, uint8_t command,
	const uint8_t *payload, size_t length, uint32_t flags, uint64_t optional_mask)
{
	if (!replay || time_ns < replay->time_ns || slot > 127 || length > 253 ||
	    (length && !payload) || (flags & ~3u)) return KIKI_STATUS_INVALID_ARGUMENT;
	if (!nodebus_output_prepare_replay_context(&replay->sink, time_ns / UINT64_C(1000000),
		(uint8_t)(flags & 1u), optional_mask))
		return KIKI_STATUS_NOT_IMPLEMENTED;
	uint8_t request[258] = {0};
	request[0] = 0x80u | slot;
	request[1] = (uint8_t)(length + 2);
	request[2] = command;
	if (length) memcpy(request + 3, payload, length);
	replay->time_ns = time_ns;
	replay->sink.replay_processing_disabled = (uint8_t)((flags >> 1) & 1u);
	int result = nodebus_output_decode_request(&replay->sink, request, length + 5);

	/* Keep non-light outputs isolated too; never accumulate host actuator events. */
	kiki_output_event_t events[32];
	kiki_coil_event_t coils[32];
	while (kiki_output_ring_poll(&replay->outputs, events, 32)) {}
	while (kiki_coil_ring_poll(&replay->coils, coils, 32)) {}
	return result < 0 ? KIKI_STATUS_INVALID_ARGUMENT : KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_lighting_replay_receive(
	kiki_lighting_replay_t *replay, uint64_t time_ns, uint32_t receiving_slots)
{
	if (!replay || time_ns < replay->time_ns) return KIKI_STATUS_INVALID_ARGUMENT;
	if (!nodebus_output_prepare_replay_lamps(&replay->sink, time_ns / UINT64_C(1000000)))
		return KIKI_STATUS_NOT_IMPLEMENTED;
	replay->time_ns = time_ns;
	return nodebus_output_receive_lighting(&replay->sink, receiving_slots)
		? KIKI_STATUS_OK : KIKI_STATUS_INVALID_STATE;
}

int32_t KIKI_CALL kiki_lighting_replay_sample(
	kiki_lighting_replay_t *replay, uint64_t time_ns,
	uint8_t *lamps, size_t lamp_capacity, uint8_t *gi, size_t gi_capacity,
	kiki_output_levels_t *levels)
{
	if (!replay || !levels || levels->struct_size != sizeof(*levels) ||
	    time_ns < replay->time_ns || (lamp_capacity && !lamps) || (gi_capacity && !gi))
		return KIKI_STATUS_INVALID_ARGUMENT;
	levels->lamp_count = KIKI_OUTPUT_LEVEL_LAMPS;
	/* ABI-v9 callers built before sparse GI support supplied 256 entries.
	 * Keep that prefix readable; newer callers receive the larger ID space. */
	levels->gi_count = gi_capacity >= 256u && gi_capacity < KIKI_OUTPUT_LEVEL_GI
		? (uint32_t)gi_capacity : KIKI_OUTPUT_LEVEL_GI;
	if (lamp_capacity < KIKI_OUTPUT_LEVEL_LAMPS || gi_capacity < 256u)
		return KIKI_STATUS_BUFFER_TOO_SMALL;
	if (!nodebus_output_prepare_replay_lamps(&replay->sink, time_ns / UINT64_C(1000000))) {
		levels->lamp_count = levels->gi_count = 0;
		return KIKI_STATUS_NOT_IMPLEMENTED;
	}
	replay->time_ns = time_ns;
	nodebus_output_read_levels(&replay->sink, replay_clock(replay), lamps,
		KIKI_OUTPUT_LEVEL_LAMPS, gi, levels->gi_count,
		&levels->sequence, &levels->active_fades);
	return KIKI_STATUS_OK;
}

uint32_t KIKI_CALL kiki_bridge_lighting_version(void)
{
	return KIKI_BRIDGE_LIGHTING_VERSION;
}

int32_t KIKI_CALL kiki_lighting_replay_feed_bridge(
	kiki_lighting_replay_t *replay, uint64_t time_ns, uint8_t command,
	const uint8_t *payload, size_t length)
{
	if (!replay || time_ns < replay->time_ns || (length && !payload))
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (!replay->bridge)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	if (!replay->bridge_observation_valid) return KIKI_STATUS_NOT_IMPLEMENTED;
	int32_t result = replay->bridge->feed(replay->bridge_state, time_ns,
		command, payload, length, &replay->bridge_observation_valid);
	if (result != KIKI_STATUS_OK) return result;
	replay->time_ns = time_ns;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_lighting_replay_sample_bridge(
	kiki_lighting_replay_t *replay, uint64_t time_ns,
	kiki_bridge_lighting_t *lighting)
{
	if (!replay || !lighting || lighting->struct_size < sizeof(*lighting) ||
	    time_ns < replay->time_ns)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (!replay->bridge)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	if (!replay->bridge_observation_valid) return KIKI_STATUS_NOT_IMPLEMENTED;
	replay->bridge->sample(replay->bridge_state, time_ns, lighting);
	replay->time_ns = time_ns;
	return KIKI_STATUS_OK;
}

uint32_t KIKI_CALL kiki_bridge_strip_version(void)
{
	return KIKI_BRIDGE_STRIP_VERSION;
}

uint32_t KIKI_CALL kiki_bridge_lcd_backlight_version(void)
{
	return KIKI_BRIDGE_LCD_BACKLIGHT_VERSION;
}

int32_t KIKI_CALL kiki_lighting_replay_sample_bridge_lcd_backlight(
	kiki_lighting_replay_t *replay, uint64_t time_ns,
	kiki_bridge_lcd_backlight_t *lighting)
{
	if (!replay || !lighting || lighting->struct_size < sizeof(*lighting) ||
	    time_ns < replay->time_ns) return KIKI_STATUS_INVALID_ARGUMENT;
	if (!replay->bridge || !replay->bridge->lcd) return KIKI_STATUS_UNSUPPORTED_GUEST;
	if (!replay->bridge_observation_valid) return KIKI_STATUS_NOT_IMPLEMENTED;
	replay->bridge->lcd(replay->bridge_state, time_ns, lighting);
	replay->time_ns = time_ns;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_lighting_replay_sample_bridge_strip(
	kiki_lighting_replay_t *replay, uint64_t time_ns, uint32_t chain,
	uint16_t *channels, size_t capacity, kiki_bridge_strip_t *strip)
{
	if (!replay || !strip || strip->struct_size < sizeof(*strip) ||
	    time_ns < replay->time_ns || chain >= KIKI_BRIDGE_STRIP_CHAINS ||
	    (capacity && !channels)) return KIKI_STATUS_INVALID_ARGUMENT;
	if (!replay->bridge || !replay->bridge->strip) return KIKI_STATUS_UNSUPPORTED_GUEST;
	if (!replay->bridge_observation_valid) return KIKI_STATUS_NOT_IMPLEMENTED;
	int32_t result = replay->bridge->strip(replay->bridge_state, time_ns,
		chain, channels, capacity, strip);
	if (result == KIKI_STATUS_OK) replay->time_ns = time_ns;
	return result;
}

void KIKI_CALL kiki_lighting_replay_destroy(kiki_lighting_replay_t *replay)
{
	if (replay) free(replay->bridge_state);
	free(replay);
}
