#include "api/kiki_devbus.h"

#include "host/run_log.h"
#include "host/host_thread.h"
#include "nodebus/devbus_driver_op.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Devbus event lines live in shim_game.log on the retired reference
 * (shim_devbus.c writes them through SHIM_LOG), not nodebus_bridge.log. */
#define fprintf(stream, ...) \
	kiki_run_log_fprintf((stream), "shim_game.log", __VA_ARGS__)

#define KIKI_DEVBUS_QUEUE_CAPACITY 1024u
#define KIKI_DEVBUS_SHADOW_CAPACITY 2048u
#define KIKI_DEVBUS_SHADOW_HASH_SIZE 4096u
#define KIKI_DEVBUS_FLAP_WINDOW_NS UINT64_C(1000000000)
#define KIKI_DEVBUS_DRIVER_SLOT_COUNT 32u
#define KIKI_DEVBUS_DRIVER_INDEX_COUNT 64u
#define KIKI_DEVBUS_SERVO_INDEX_COUNT 16u
#define KIKI_DEVBUS_TOPPER_INDEX_COUNT 8u

typedef struct {
	kiki_devbus_event_t events[KIKI_DEVBUS_QUEUE_CAPACITY];
	atomic_uint_least64_t write_sequence;
	atomic_uint_least64_t read_sequence;
} kiki_devbus_queue_t;

typedef struct {
	uint64_t window_start_ns;
	uint32_t edge;
	uint32_t changes;
	uint32_t last_changes;
	uint32_t valid;
} kiki_devbus_switch_state_t;

struct kiki_devbus {
	const machine_profile_t *profile;
	/* The host switch setter and serialized guest output decoder are distinct
	 * SPSC producers. A single consumer merges their globally numbered heads. */
	kiki_devbus_queue_t switches;
	kiki_devbus_queue_t outputs;
	atomic_uint_least64_t next_sequence;
	atomic_uint_least64_t total_events;
	atomic_uint_least64_t dropped_events;
	atomic_uint_least32_t fallback_logged;
	atomic_uint_least32_t consumer_attached;
	kiki_devbus_switch_state_t *switch_state;
	size_t switch_state_count;
	host_mutex_t shadow_lock;
	int shadow_lock_initialized;
	kiki_devbus_event_t shadows[KIKI_DEVBUS_SHADOW_CAPACITY];
	/* Open-addressed index into shadows[] (0 = empty, stored = index + 1).
	 * Rebuilt on reset and checkpoint restore; keeps shadow lookups O(1). */
	uint16_t shadow_hash[KIKI_DEVBUS_SHADOW_HASH_SIZE];
	uint32_t shadow_count;
	uint8_t suppressed_unprofiled_driver_logged
		[KIKI_DEVBUS_DRIVER_SLOT_COUNT][KIKI_DEVBUS_DRIVER_INDEX_COUNT];
	uint8_t log_nodebus;
};

struct kiki_devbus_checkpoint {
	const machine_profile_t *profile;
	kiki_devbus_event_t switch_events[KIKI_DEVBUS_QUEUE_CAPACITY];
	kiki_devbus_event_t output_events[KIKI_DEVBUS_QUEUE_CAPACITY];
	uint64_t switch_write_sequence;
	uint64_t switch_read_sequence;
	uint64_t output_write_sequence;
	uint64_t output_read_sequence;
	uint64_t next_sequence;
	uint64_t total_events;
	uint64_t dropped_events;
	uint64_t captured_at_ns;
	uint32_t fallback_logged;
	kiki_devbus_switch_state_t *switch_state;
	size_t switch_state_count;
	kiki_devbus_event_t shadows[KIKI_DEVBUS_SHADOW_CAPACITY];
	uint32_t shadow_count;
	uint8_t suppressed_unprofiled_driver_logged
		[KIKI_DEVBUS_DRIVER_SLOT_COUNT][KIKI_DEVBUS_DRIVER_INDEX_COUNT];
};

static uint64_t now_ns(void)
{
	return host_now_ns();
}

static void copy_text(char *out, size_t capacity, const char *text)
{
	if (!out || !capacity)
		return;
	if (!text)
		text = "";
	size_t i = 0;
	size_t limit = capacity - 1u;
	while (i < limit && text[i] != '\0') {
		out[i] = text[i];
		++i;
	}
	memset(out + i, 0, capacity - i);
}

static int text_equals_truncated(
	const char *stored, size_t capacity, const char *incoming)
{
	if (!capacity)
		return 1;
	if (!incoming)
		incoming = "";
	size_t limit = capacity - 1u;
	for (size_t i = 0; i < limit; ++i) {
		if (stored[i] != incoming[i])
			return 0;
		if (stored[i] == '\0')
			return 1;
	}
	return stored[limit] == '\0';
}

static const machine_lamp_t *find_lamp(
	const machine_profile_t *profile, uint8_t slot, uint16_t index)
{
	if (!profile || !profile->lamps)
		return NULL;
	for (size_t item = 0; item < profile->lamp_count; ++item)
		if (profile->lamps[item].slot == slot &&
		    profile->lamps[item].lp_idx == index)
			return &profile->lamps[item];
	return NULL;
}

static const machine_driver_t *find_driver(
	const machine_profile_t *profile, uint8_t slot, uint8_t index)
{
	if (!profile || !profile->drivers)
		return NULL;
	for (size_t item = 0; item < profile->driver_count; ++item)
		if (profile->drivers[item].slot == slot &&
		    profile->drivers[item].dr_idx == index)
			return &profile->drivers[item];
	return NULL;
}

/* A node-bus motor/servo mech's dr_idx deliberately repeats an existing
 * coil's index on the same slot (see MACHINE_DRIVER_MOTOR's doc comment in
 * game_profile.h; Ghostbusters LE's Slimer boom, Godzilla LE's building
 * stepper, Black Knight: Sword of Rage LE's flail all do this), so the plain
 * (slot, index) lookup above returns whichever row sorts first in the array
 * -- usually the coil, not the mech. Servo/motor telemetry must match on kind
 * too. */
static const machine_driver_t *find_servo_driver(
	const machine_profile_t *profile, uint8_t slot, uint8_t index)
{
	if (!profile || !profile->drivers)
		return NULL;
	for (size_t item = 0; item < profile->driver_count; ++item) {
		const machine_driver_t *candidate = &profile->drivers[item];
		if (candidate->slot == slot && candidate->dr_idx == index &&
		    (candidate->kind == MACHINE_DRIVER_MOTOR ||
		     candidate->kind == MACHINE_DRIVER_SERVO))
			return candidate;
	}
	return NULL;
}

static void fill_common(
	kiki_devbus_t *devbus, kiki_devbus_event_t *event, uint32_t kind,
	uint8_t slot, uint32_t index, const char *source)
{
	memset(event, 0, sizeof(*event));
	event->struct_size = (uint32_t)sizeof(*event);
	event->event_version = KIKI_DEVBUS_VERSION;
	event->kind = kind;
	event->slot = slot;
	event->index = index;
	event->timestamp_ns = now_ns();
	copy_text(event->source, sizeof(event->source), source);
	snprintf(event->wire_label, sizeof(event->wire_label), "N%u:%u",
		(unsigned)slot, (unsigned)index);
}

static uint8_t devbus_env_log_nodebus(void)
{
	const char *value = getenv("KIKI_LOG_NODEBUS");
	return value && value[0] && strcmp(value, "0") != 0 ? 1u : 0u;
}

static void log_drop(kiki_devbus_t *devbus, const char *stream)
{
	atomic_fetch_add_explicit(&devbus->dropped_events, 1, memory_order_relaxed);
	if (devbus->log_nodebus &&
	    atomic_exchange_explicit(
		    &devbus->fallback_logged, 1, memory_order_relaxed) == 0)
		kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
			"[nodebus] devbus transport FALLBACK: %s event queue full\n",
			stream);
}

static void queue_push(
	kiki_devbus_t *devbus, kiki_devbus_queue_t *queue,
	const kiki_devbus_event_t *event, const char *stream)
{
	/* The reference creates per-client rings only after accept(). Before the
	 * in-process consumer's first poll/snapshot, retain output shadows but do
	 * not accumulate an event backlog that has no corresponding client. */
	if (!atomic_load_explicit(
		    &devbus->consumer_attached, memory_order_acquire))
		return;
	uint64_t write = atomic_load_explicit(
		&queue->write_sequence, memory_order_relaxed);
	uint64_t read = atomic_load_explicit(
		&queue->read_sequence, memory_order_acquire);
	if (write - read >= KIKI_DEVBUS_QUEUE_CAPACITY) {
		log_drop(devbus, stream);
		return;
	}
	queue->events[write % KIKI_DEVBUS_QUEUE_CAPACITY] = *event;
	atomic_store_explicit(
		&queue->write_sequence, write + 1, memory_order_release);
	atomic_fetch_add_explicit(&devbus->total_events, 1, memory_order_relaxed);
}

static uint32_t shadow_key_hash(
	uint32_t kind, uint8_t slot, uint32_t index, int is_config,
	const char *letter)
{
	uint32_t h = kind * UINT32_C(2654435761);
	h ^= (uint32_t)slot * UINT32_C(2246822519);
	h ^= index * UINT32_C(3266489917);
	if (is_config)
		h ^= UINT32_C(0x9e3779b9);
	if (letter) {
		for (const unsigned char *p = (const unsigned char *)letter;
		     *p; ++p)
			h = h * UINT32_C(16777619) ^ *p;
	}
	h ^= h >> 16;
	return h & (KIKI_DEVBUS_SHADOW_HASH_SIZE - 1u);
}

static int shadow_matches_key(
	const kiki_devbus_event_t *shadow, uint32_t kind, uint8_t slot,
	uint32_t index, int is_config, const char *letter)
{
	return shadow->kind == kind && shadow->slot == slot &&
	       shadow->index == index &&
	       (strcmp(shadow->operation, "config") == 0) == is_config &&
	       strcmp(shadow->letter, letter ? letter : "") == 0;
}

static uint32_t shadow_find_unlocked(
	const kiki_devbus_t *devbus, uint32_t kind, uint8_t slot,
	uint32_t index, int is_config, const char *letter)
{
	uint32_t bucket = shadow_key_hash(kind, slot, index, is_config, letter);
	for (;;) {
		uint16_t entry = devbus->shadow_hash[bucket];
		if (!entry)
			return KIKI_DEVBUS_SHADOW_CAPACITY;
		uint32_t idx = (uint32_t)(entry - 1u);
		if (shadow_matches_key(
			    &devbus->shadows[idx], kind, slot, index,
			    is_config, letter))
			return idx;
		bucket = (bucket + 1u) & (KIKI_DEVBUS_SHADOW_HASH_SIZE - 1u);
	}
}

static void shadow_hash_insert_unlocked(
	kiki_devbus_t *devbus, uint32_t idx)
{
	const kiki_devbus_event_t *shadow = &devbus->shadows[idx];
	int is_config = strcmp(shadow->operation, "config") == 0;
	uint32_t bucket = shadow_key_hash(
		shadow->kind, shadow->slot, shadow->index, is_config,
		shadow->letter);
	while (devbus->shadow_hash[bucket])
		bucket = (bucket + 1u) & (KIKI_DEVBUS_SHADOW_HASH_SIZE - 1u);
	devbus->shadow_hash[bucket] = (uint16_t)(idx + 1u);
}

static int event_state_equal(
	const kiki_devbus_event_t *left, const kiki_devbus_event_t *right)
{
	kiki_devbus_event_t left_state = *left;
	kiki_devbus_event_t right_state = *right;
	left_state.sequence = right_state.sequence = 0;
	left_state.timestamp_ns = right_state.timestamp_ns = 0;
	return memcmp(&left_state, &right_state, sizeof(left_state)) == 0;
}

static int shadow_store(
	kiki_devbus_t *devbus, kiki_devbus_event_t *event)
{
	int is_config = strcmp(event->operation, "config") == 0;
	uint32_t index = shadow_find_unlocked(
		devbus, event->kind, event->slot, event->index, is_config,
		event->letter);
	uint32_t count = devbus->shadow_count;
	if (index == KIKI_DEVBUS_SHADOW_CAPACITY) {
		if (count >= KIKI_DEVBUS_SHADOW_CAPACITY) {
			log_drop(devbus, "shadow");
			return 0;
		}
		index = count;
	}
	int changed = index == count ||
		!event_state_equal(&devbus->shadows[index], event);
	event->sequence = 0;
	devbus->shadows[index] = *event;
	if (index == count) {
		devbus->shadow_count = count + 1;
		shadow_hash_insert_unlocked(devbus, index);
	}
	return changed;
}

static int publish_output(
	kiki_devbus_t *devbus, kiki_devbus_event_t *event)
{
	/* UART commands and host-serviced node programs can both publish outputs.
	 * Keep shadow update and queue publication in the same producer lock. */
	host_mutex_lock(&devbus->shadow_lock);
	int changed = shadow_store(devbus, event);
	if (changed)
		queue_push(devbus, &devbus->outputs, event, "output");
	host_mutex_unlock(&devbus->shadow_lock);
	return changed;
}

static const char *driver_kind_name(uint32_t kind)
{
	switch ((machine_driver_kind_t)kind) {
	case MACHINE_DRIVER_COIL: return "COIL";
	case MACHINE_DRIVER_MOTOR: return "MOTOR";
	case MACHINE_DRIVER_SERVO: return "SERVO";
	case MACHINE_DRIVER_MAGNET: return "MAGNET";
	case MACHINE_DRIVER_DIGITAL: return "DIGITAL";
	}
	return "UNKNOWN";
}

kiki_devbus_t *kiki_devbus_create(const machine_profile_t *profile)
{
	kiki_devbus_t *devbus = (kiki_devbus_t *)calloc(1, sizeof(*devbus));
	if (!devbus)
		return NULL;
	host_mutex_init(&devbus->shadow_lock);
	devbus->shadow_lock_initialized = 1;
	kiki_devbus_reset(devbus, profile);
	return devbus;
}

void kiki_devbus_destroy(kiki_devbus_t *devbus)
{
	if (!devbus)
		return;
	free(devbus->switch_state);
	if (devbus->shadow_lock_initialized)
		host_mutex_destroy(&devbus->shadow_lock);
	free(devbus);
}

void kiki_devbus_reset(kiki_devbus_t *devbus, const machine_profile_t *profile)
{
	if (!devbus)
		return;
	host_mutex_t shadow_lock = devbus->shadow_lock;
	int shadow_lock_initialized = devbus->shadow_lock_initialized;
	free(devbus->switch_state);
	memset(devbus, 0, sizeof(*devbus));
	devbus->shadow_lock = shadow_lock;
	devbus->shadow_lock_initialized = shadow_lock_initialized;
	devbus->profile = profile;
	atomic_init(&devbus->switches.write_sequence, 0);
	atomic_init(&devbus->switches.read_sequence, 0);
	atomic_init(&devbus->outputs.write_sequence, 0);
	atomic_init(&devbus->outputs.read_sequence, 0);
	atomic_init(&devbus->next_sequence, 0);
	atomic_init(&devbus->total_events, 0);
	atomic_init(&devbus->dropped_events, 0);
	atomic_init(&devbus->fallback_logged, 0);
	atomic_init(&devbus->consumer_attached, 0);
	devbus->log_nodebus = devbus_env_log_nodebus();
	devbus->switch_state_count = profile ? profile->switch_count : 0;
	if (devbus->switch_state_count)
		devbus->switch_state = (kiki_devbus_switch_state_t *)calloc(
			devbus->switch_state_count, sizeof(*devbus->switch_state));
	if (devbus->switch_state_count && !devbus->switch_state &&
	    devbus->log_nodebus)
		kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
			"[nodebus] devbus switch flap state FALLBACK: allocation failed\n");
}

kiki_devbus_checkpoint_t *kiki_devbus_checkpoint_create(
	const kiki_devbus_t *devbus)
{
	if (!devbus)
		return NULL;
	kiki_devbus_checkpoint_t *checkpoint =
		(kiki_devbus_checkpoint_t *)calloc(1, sizeof(*checkpoint));
	if (!checkpoint)
		return NULL;
	checkpoint->profile = devbus->profile;
	checkpoint->switch_state_count = devbus->switch_state_count;
	if (checkpoint->switch_state_count) {
		if (!devbus->switch_state) {
			free(checkpoint);
			return NULL;
		}
		checkpoint->switch_state =
			(kiki_devbus_switch_state_t *)malloc(
				checkpoint->switch_state_count *
				sizeof(*checkpoint->switch_state));
		if (!checkpoint->switch_state) {
			free(checkpoint);
			return NULL;
		}
		memcpy(
			checkpoint->switch_state, devbus->switch_state,
			checkpoint->switch_state_count *
				sizeof(*checkpoint->switch_state));
	}
	checkpoint->switch_write_sequence = atomic_load_explicit(
		&devbus->switches.write_sequence, memory_order_acquire);
	checkpoint->switch_read_sequence = atomic_load_explicit(
		&devbus->switches.read_sequence, memory_order_acquire);
	checkpoint->output_write_sequence = atomic_load_explicit(
		&devbus->outputs.write_sequence, memory_order_acquire);
	checkpoint->output_read_sequence = atomic_load_explicit(
		&devbus->outputs.read_sequence, memory_order_acquire);
	memcpy(
		checkpoint->switch_events, devbus->switches.events,
		sizeof(checkpoint->switch_events));
	memcpy(
		checkpoint->output_events, devbus->outputs.events,
		sizeof(checkpoint->output_events));
	checkpoint->next_sequence = atomic_load_explicit(
		&devbus->next_sequence, memory_order_acquire);
	checkpoint->total_events = atomic_load_explicit(
		&devbus->total_events, memory_order_acquire);
	checkpoint->dropped_events = atomic_load_explicit(
		&devbus->dropped_events, memory_order_acquire);
	checkpoint->captured_at_ns = now_ns();
	checkpoint->fallback_logged = atomic_load_explicit(
		&devbus->fallback_logged, memory_order_acquire);
	kiki_devbus_t *mutable_devbus = (kiki_devbus_t *)devbus;
	host_mutex_lock(&mutable_devbus->shadow_lock);
	checkpoint->shadow_count = devbus->shadow_count;
	memcpy(
		checkpoint->shadows, devbus->shadows,
		sizeof(checkpoint->shadows));
	host_mutex_unlock(&mutable_devbus->shadow_lock);
	memcpy(
		checkpoint->suppressed_unprofiled_driver_logged,
		devbus->suppressed_unprofiled_driver_logged,
		sizeof(checkpoint->suppressed_unprofiled_driver_logged));
	return checkpoint;
}

int kiki_devbus_checkpoint_restore(
	kiki_devbus_t *devbus, const kiki_devbus_checkpoint_t *checkpoint)
{
	if (!devbus || !checkpoint || checkpoint->profile != devbus->profile ||
	    checkpoint->switch_state_count != devbus->switch_state_count ||
	    (checkpoint->switch_state_count &&
	     (!checkpoint->switch_state || !devbus->switch_state)))
		return -1;
	if (checkpoint->switch_state_count)
		memcpy(
			devbus->switch_state, checkpoint->switch_state,
			checkpoint->switch_state_count *
				sizeof(*devbus->switch_state));
	memcpy(
		devbus->switches.events, checkpoint->switch_events,
		sizeof(checkpoint->switch_events));
	memcpy(
		devbus->outputs.events, checkpoint->output_events,
		sizeof(checkpoint->output_events));
	uint64_t restored_at_ns = now_ns();
	uint64_t elapsed_ns = restored_at_ns >= checkpoint->captured_at_ns
		? restored_at_ns - checkpoint->captured_at_ns : 0;
	for (size_t index = 0; index < KIKI_DEVBUS_QUEUE_CAPACITY; ++index) {
		if (devbus->switches.events[index].timestamp_ns <=
		    UINT64_MAX - elapsed_ns)
			devbus->switches.events[index].timestamp_ns += elapsed_ns;
		if (devbus->outputs.events[index].timestamp_ns <=
		    UINT64_MAX - elapsed_ns)
			devbus->outputs.events[index].timestamp_ns += elapsed_ns;
	}
	for (size_t index = 0; index < devbus->switch_state_count; ++index)
		if (devbus->switch_state[index].window_start_ns <=
		    UINT64_MAX - elapsed_ns)
			devbus->switch_state[index].window_start_ns += elapsed_ns;
	atomic_store_explicit(
		&devbus->switches.write_sequence,
		checkpoint->switch_write_sequence, memory_order_release);
	atomic_store_explicit(
		&devbus->switches.read_sequence,
		checkpoint->switch_read_sequence, memory_order_release);
	atomic_store_explicit(
		&devbus->outputs.write_sequence,
		checkpoint->output_write_sequence, memory_order_release);
	atomic_store_explicit(
		&devbus->outputs.read_sequence,
		checkpoint->output_read_sequence, memory_order_release);
	atomic_store_explicit(
		&devbus->next_sequence, checkpoint->next_sequence,
		memory_order_release);
	atomic_store_explicit(
		&devbus->total_events, checkpoint->total_events,
		memory_order_release);
	atomic_store_explicit(
		&devbus->dropped_events, checkpoint->dropped_events,
		memory_order_release);
	atomic_store_explicit(
		&devbus->fallback_logged, checkpoint->fallback_logged,
		memory_order_release);
	host_mutex_lock(&devbus->shadow_lock);
	devbus->shadow_count = checkpoint->shadow_count;
	memcpy(
		devbus->shadows, checkpoint->shadows,
		sizeof(checkpoint->shadows));
	memset(devbus->shadow_hash, 0, sizeof(devbus->shadow_hash));
	for (uint32_t index = 0; index < devbus->shadow_count; ++index) {
		if (devbus->shadows[index].timestamp_ns <=
		    UINT64_MAX - elapsed_ns)
			devbus->shadows[index].timestamp_ns += elapsed_ns;
		shadow_hash_insert_unlocked(devbus, index);
	}
	host_mutex_unlock(&devbus->shadow_lock);
	memcpy(
		devbus->suppressed_unprofiled_driver_logged,
		checkpoint->suppressed_unprofiled_driver_logged,
		sizeof(devbus->suppressed_unprofiled_driver_logged));
	return 0;
}

size_t kiki_devbus_checkpoint_payload_bytes(
	const kiki_devbus_checkpoint_t *checkpoint)
{
	return checkpoint
		? sizeof(*checkpoint) + checkpoint->switch_state_count *
			sizeof(*checkpoint->switch_state)
		: 0;
}

void kiki_devbus_checkpoint_destroy(kiki_devbus_checkpoint_t *checkpoint)
{
	if (!checkpoint)
		return;
	free(checkpoint->switch_state);
	free(checkpoint);
}

void kiki_devbus_note_switch(
	kiki_devbus_t *devbus, const machine_switch_t *sw, int closed,
	const char *source)
{
	if (!devbus || !sw)
		return;
	uint64_t timestamp_ns = 0;
	uint32_t edge = 0;
	uint32_t flap = 0;
	int have_switch_state = 0;
	if (devbus->profile && devbus->switch_state) {
		size_t index = (size_t)(sw - devbus->profile->switches);
		if (index < devbus->switch_state_count) {
			timestamp_ns = now_ns();
			kiki_devbus_switch_state_t *state =
				&devbus->switch_state[index];
			if (!state->valid) {
				state->valid = 1;
				state->window_start_ns = timestamp_ns;
				state->changes = 0;
				state->last_changes = 0;
			} else if (
			    timestamp_ns - state->window_start_ns >
				    KIKI_DEVBUS_FLAP_WINDOW_NS) {
				state->last_changes = state->changes;
				state->window_start_ns = timestamp_ns;
				state->changes = 0;
			}
			edge = ++state->edge;
			flap = state->last_changes;
			if (state->edge > 1)
				state->changes++;
			have_switch_state = 1;
		}
	}
	if (!atomic_load_explicit(
		    &devbus->consumer_attached, memory_order_acquire))
		return;
	kiki_devbus_event_t event;
	memset(&event, 0, sizeof(event));
	event.struct_size = (uint32_t)sizeof(event);
	event.event_version = KIKI_DEVBUS_VERSION;
	event.kind = KIKI_DEVBUS_SWITCH;
	event.slot = sw->channel;
	event.index = sw->bit_idx;
	event.timestamp_ns = have_switch_state ? timestamp_ns : now_ns();
	copy_text(event.source, sizeof(event.source), source);
	event.state = closed != 0;
	event.logical = event.state;
	event.profiled = 1;
	copy_text(event.address, sizeof(event.address), sw->address);
	copy_text(event.manual_id, sizeof(event.manual_id), sw->manual_id);
	copy_text(event.name, sizeof(event.name), sw->name);
	snprintf(event.wire_label, sizeof(event.wire_label), "SW%u:%u",
		(unsigned)sw->channel, (unsigned)sw->bit_idx);
	event.edge = edge;
	event.flap = flap;
	queue_push(devbus, &devbus->switches, &event, "switch");
}

void kiki_devbus_note_lamp(
	kiki_devbus_t *devbus, uint8_t slot, uint16_t index,
	uint8_t active, uint8_t level, uint8_t fade, uint8_t fade_time,
	const char *source)
{
	if (!devbus || slot >= KIKI_DEVBUS_DRIVER_SLOT_COUNT)
		return;
	uint8_t new_state = active != 0;
	uint8_t new_level = active ? level : 0;
	uint8_t new_fade = fade != 0;

	/* Fast path: update existing lamp shadow in-place without profile scan,
	 * struct zeroing, snprintf formatting, or 624-byte struct comparison. */
	host_mutex_lock(&devbus->shadow_lock);
	uint32_t existing = shadow_find_unlocked(
		devbus, KIKI_DEVBUS_LAMP, slot, index, 0, "");
	if (existing < KIKI_DEVBUS_SHADOW_CAPACITY) {
		kiki_devbus_event_t *shadow = &devbus->shadows[existing];
		int source_same = text_equals_truncated(
			shadow->source, sizeof(shadow->source), source);
		int changed = shadow->state != new_state ||
			shadow->level != new_level ||
			shadow->fade != new_fade ||
			shadow->fade_time != fade_time ||
			!source_same;
		shadow->sequence = 0;
		shadow->timestamp_ns = now_ns();
		if (changed) {
			shadow->state = new_state;
			shadow->logical = new_state;
			shadow->level = new_level;
			shadow->fade = new_fade;
			shadow->fade_time = fade_time;
			shadow->fade_ms = (uint32_t)fade_time *
				KIKI_LAMP_FADE_MS_PER_COUNT;
			if (!source_same)
				copy_text(shadow->source, sizeof(shadow->source), source);
			if (shadow->profiled && shadow->lamp_kind == MACHINE_LAMP_RGB_R)
				shadow->red = new_level;
			else if (shadow->profiled && shadow->lamp_kind == MACHINE_LAMP_RGB_G)
				shadow->green = new_level;
			else if (shadow->profiled && shadow->lamp_kind == MACHINE_LAMP_RGB_B)
				shadow->blue = new_level;
			else
				shadow->red = shadow->green = shadow->blue = new_level;
			queue_push(devbus, &devbus->outputs, shadow, "output");
		}
		host_mutex_unlock(&devbus->shadow_lock);
		return;
	}
	host_mutex_unlock(&devbus->shadow_lock);

	kiki_devbus_event_t event;
	fill_common(devbus, &event, KIKI_DEVBUS_LAMP, slot, index, source);
	event.state = new_state;
	event.logical = new_state;
	event.level = new_level;
	/* Carried whether or not the lamp is on: a fade to zero is still a fade, and
	 * a consumer drawing the transition needs to know it ramps down. */
	event.fade = new_fade;
	event.fade_time = fade_time;
	event.fade_ms = (uint32_t)fade_time * KIKI_LAMP_FADE_MS_PER_COUNT;
	const machine_lamp_t *lamp = find_lamp(devbus->profile, slot, index);
	if (lamp) {
		event.profiled = 1;
		event.lamp_kind = lamp->kind;
		copy_text(event.address, sizeof(event.address), lamp->address);
		copy_text(event.manual_id, sizeof(event.manual_id), lamp->manual_id);
		copy_text(event.name, sizeof(event.name), lamp->name);
		if (lamp->kind == MACHINE_LAMP_RGB_R)
			event.red = event.level;
		else if (lamp->kind == MACHINE_LAMP_RGB_G)
			event.green = event.level;
		else if (lamp->kind == MACHINE_LAMP_RGB_B)
			event.blue = event.level;
		else
			event.red = event.green = event.blue = event.level;
	} else {
		event.lamp_kind = MACHINE_LAMP_FEATURE;
		event.red = event.green = event.blue = event.level;
	}
	publish_output(devbus, &event);
}

void kiki_devbus_note_driver(
	kiki_devbus_t *devbus, uint8_t slot, uint8_t index,
	uint8_t level, uint16_t duration_ms, const char *source)
{
	if (!devbus || slot >= KIKI_DEVBUS_DRIVER_SLOT_COUNT ||
	    index >= KIKI_DEVBUS_DRIVER_INDEX_COUNT)
		return;
	const char *operation = devbus_driver_op_from_source(source);
	int is_config = strcmp(operation, "config") == 0;
	int is_mask = strcmp(operation, "mask") == 0;
	uint8_t new_state = level != 0;

	host_mutex_lock(&devbus->shadow_lock);
	uint32_t existing = shadow_find_unlocked(
		devbus, KIKI_DEVBUS_DRIVER, slot, index, is_config, "");
	if (existing < KIKI_DEVBUS_SHADOW_CAPACITY) {
		kiki_devbus_event_t *shadow = &devbus->shadows[existing];
		int suppress_candidate = !shadow->profiled && is_mask &&
			devbus->profile && devbus->profile->drivers &&
			devbus->profile->driver_count > 0;
		if (!suppress_candidate) {
			int op_same = text_equals_truncated(
				shadow->operation, sizeof(shadow->operation), operation);
			int source_same = text_equals_truncated(
				shadow->source, sizeof(shadow->source), source);
			int changed = shadow->state != new_state ||
				shadow->level != level ||
				shadow->duration_ms != duration_ms ||
				!op_same || !source_same;
			shadow->sequence = 0;
			shadow->timestamp_ns = now_ns();
			kiki_devbus_event_t logged;
			if (changed) {
				shadow->state = new_state;
				shadow->logical = new_state;
				shadow->level = level;
				shadow->duration_ms = duration_ms;
				if (!op_same)
					copy_text(shadow->operation,
						sizeof(shadow->operation), operation);
				if (!source_same)
					copy_text(shadow->source,
						sizeof(shadow->source), source);
				queue_push(devbus, &devbus->outputs, shadow, "output");
				logged = *shadow;
			}
			host_mutex_unlock(&devbus->shadow_lock);
			if (changed && devbus->log_nodebus)
				kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
					"[devbus] driver_change %u-DR-%u active=%u level=%u "
					"duration_ms=%u source=%s profiled=%u kind=%s op=%s name=%s\n",
					slot, index, logged.state, logged.level, logged.duration_ms,
					logged.source, logged.profiled,
					driver_kind_name(logged.driver_kind), logged.operation,
					logged.name);
			return;
		}
	}
	host_mutex_unlock(&devbus->shadow_lock);

	kiki_devbus_event_t event;
	fill_common(devbus, &event, KIKI_DEVBUS_DRIVER, slot, index, source);
	event.state = new_state;
	event.logical = event.state;
	event.level = level;
	event.duration_ms = duration_ms;
	event.driver_kind = KIKI_DEVBUS_DRIVER_KIND_UNKNOWN;
	copy_text(event.name, sizeof(event.name), "-");
	copy_text(event.operation, sizeof(event.operation), operation);
	const machine_driver_t *driver = find_driver(devbus->profile, slot, index);
	if (!driver && devbus->profile && devbus->profile->drivers &&
	    devbus->profile->driver_count > 0 && is_mask) {
		if (slot < KIKI_DEVBUS_DRIVER_SLOT_COUNT &&
		    !devbus->suppressed_unprofiled_driver_logged[slot][index]) {
			devbus->suppressed_unprofiled_driver_logged[slot][index] = 1;
			kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
				"[devbus] suppress_unprofiled_driver "
				"%u-DR-%u profiled=0 kind=UNKNOWN op=%s source=%s\n",
				slot, index, operation, source ? source : "unknown");
		}
		return;
	}
	if (driver) {
		event.profiled = 1;
		event.driver_kind = driver->kind;
		copy_text(event.address, sizeof(event.address), driver->address);
		copy_text(event.manual_id, sizeof(event.manual_id), driver->manual_id);
		copy_text(event.name, sizeof(event.name), driver->name);
	}
	if (publish_output(devbus, &event) && devbus->log_nodebus)
		kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
			"[devbus] driver_change %u-DR-%u active=%u level=%u "
			"duration_ms=%u source=%s profiled=%u kind=%s op=%s name=%s\n",
			slot, index, event.state, event.level, event.duration_ms,
			event.source, event.profiled,
			driver_kind_name(event.driver_kind), event.operation,
			event.name);
}

void kiki_devbus_note_servo(
	kiki_devbus_t *devbus, uint8_t slot, uint8_t index, uint8_t active,
	uint16_t position, uint16_t duration_ms, const char *source)
{
	if (!devbus || slot >= KIKI_DEVBUS_DRIVER_SLOT_COUNT ||
	    index >= KIKI_DEVBUS_SERVO_INDEX_COUNT)
		return;
	uint8_t new_state = active != 0;

	host_mutex_lock(&devbus->shadow_lock);
	uint32_t existing = shadow_find_unlocked(
		devbus, KIKI_DEVBUS_SERVO, slot, index, 0, "");
	if (existing < KIKI_DEVBUS_SHADOW_CAPACITY) {
		kiki_devbus_event_t *shadow = &devbus->shadows[existing];
		int source_same = text_equals_truncated(
			shadow->source, sizeof(shadow->source), source);
		int changed = shadow->state != new_state ||
			shadow->position != position ||
			shadow->duration_ms != duration_ms ||
			!source_same;
		shadow->sequence = 0;
		shadow->timestamp_ns = now_ns();
		kiki_devbus_event_t logged;
		if (changed) {
			shadow->state = new_state;
			shadow->logical = new_state;
			shadow->position = position;
			shadow->duration_ms = duration_ms;
			if (!source_same)
				copy_text(shadow->source, sizeof(shadow->source), source);
			queue_push(devbus, &devbus->outputs, shadow, "output");
			logged = *shadow;
		}
		host_mutex_unlock(&devbus->shadow_lock);
		if (changed && devbus->log_nodebus)
			kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
				"[devbus] servo_change %u-DR-%u active=%u position=%u "
				"duration_ms=%u source=%s\n",
				slot, index, logged.state, logged.position,
				logged.duration_ms, logged.source);
		return;
	}
	host_mutex_unlock(&devbus->shadow_lock);

	kiki_devbus_event_t event;
	fill_common(devbus, &event, KIKI_DEVBUS_SERVO, slot, index, source);
	event.state = new_state;
	event.logical = event.state;
	event.position = position;
	event.duration_ms = duration_ms;
	event.driver_kind = MACHINE_DRIVER_SERVO;
	const machine_driver_t *driver = find_servo_driver(devbus->profile, slot, index);
	if (driver) {
		event.profiled = 1;
		event.driver_kind = driver->kind;
		copy_text(event.address, sizeof(event.address), driver->address);
		copy_text(event.manual_id, sizeof(event.manual_id), driver->manual_id);
		copy_text(event.name, sizeof(event.name), driver->name);
	}
	if (publish_output(devbus, &event) && devbus->log_nodebus)
		kiki_run_log_fprintf(stderr, "nodebus_bridge.log",
			"[devbus] servo_change %u-DR-%u active=%u position=%u "
			"duration_ms=%u source=%s\n",
			slot, index, event.state, event.position, event.duration_ms,
			event.source);
}

void kiki_devbus_note_topper(
	kiki_devbus_t *devbus, uint8_t slot, uint8_t index,
	const char *letter, uint8_t active, uint8_t level, const char *source)
{
	if (!devbus || slot >= KIKI_DEVBUS_DRIVER_SLOT_COUNT ||
	    index >= KIKI_DEVBUS_TOPPER_INDEX_COUNT)
		return;
	uint8_t new_state = active != 0;
	uint8_t new_level = active ? level : 0;
	char letter_buf[sizeof(((kiki_devbus_event_t *)0)->letter)];
	copy_text(letter_buf, sizeof(letter_buf), letter);

	host_mutex_lock(&devbus->shadow_lock);
	uint32_t existing = shadow_find_unlocked(
		devbus, KIKI_DEVBUS_TOPPER, slot, index, 0, letter_buf);
	if (existing < KIKI_DEVBUS_SHADOW_CAPACITY) {
		kiki_devbus_event_t *shadow = &devbus->shadows[existing];
		const char *name_text = letter && letter[0] ? letter : "?";
		int name_same = text_equals_truncated(
			shadow->name, sizeof(shadow->name), name_text);
		int source_same = text_equals_truncated(
			shadow->source, sizeof(shadow->source), source);
		int changed = shadow->state != new_state ||
			shadow->level != new_level ||
			!name_same || !source_same;
		shadow->sequence = 0;
		shadow->timestamp_ns = now_ns();
		if (changed) {
			shadow->state = new_state;
			shadow->logical = new_state;
			shadow->level = new_level;
			if (!name_same)
				copy_text(shadow->name, sizeof(shadow->name), name_text);
			if (!source_same)
				copy_text(shadow->source, sizeof(shadow->source), source);
			queue_push(devbus, &devbus->outputs, shadow, "output");
		}
		host_mutex_unlock(&devbus->shadow_lock);
		return;
	}
	host_mutex_unlock(&devbus->shadow_lock);

	kiki_devbus_event_t event;
	fill_common(devbus, &event, KIKI_DEVBUS_TOPPER, slot, index, source);
	event.state = new_state;
	event.logical = event.state;
	event.level = new_level;
	event.profiled = 1;
	copy_text(event.letter, sizeof(event.letter), letter);
	copy_text(event.name, sizeof(event.name),
		letter && letter[0] ? letter : "?");
	publish_output(devbus, &event);
}

void kiki_devbus_note_hardware_outputs(
	kiki_devbus_t *devbus, const uint8_t bytes[8], const char *source)
{
	if (!devbus || !bytes)
		return;
	host_mutex_lock(&devbus->shadow_lock);
	uint32_t existing = shadow_find_unlocked(
		devbus, KIKI_DEVBUS_HARDWARE_OUTPUTS, 0, 0, 0, "");
	if (existing < KIKI_DEVBUS_SHADOW_CAPACITY) {
		kiki_devbus_event_t *shadow = &devbus->shadows[existing];
		int bytes_same = memcmp(
			shadow->hardware_outputs, bytes,
			sizeof(shadow->hardware_outputs)) == 0;
		int source_same = text_equals_truncated(
			shadow->source, sizeof(shadow->source), source);
		int changed = !bytes_same || !source_same;
		shadow->sequence = 0;
		shadow->timestamp_ns = now_ns();
		if (changed) {
			if (!bytes_same)
				memcpy(shadow->hardware_outputs, bytes,
					sizeof(shadow->hardware_outputs));
			if (!source_same)
				copy_text(shadow->source, sizeof(shadow->source), source);
			queue_push(devbus, &devbus->outputs, shadow, "output");
		}
		host_mutex_unlock(&devbus->shadow_lock);
		return;
	}
	host_mutex_unlock(&devbus->shadow_lock);

	kiki_devbus_event_t event;
	fill_common(
		devbus, &event, KIKI_DEVBUS_HARDWARE_OUTPUTS, 0, 0, source);
	event.hardware_outputs_valid = 1;
	memcpy(event.hardware_outputs, bytes, sizeof(event.hardware_outputs));
	publish_output(devbus, &event);
}

static int queue_peek(
	kiki_devbus_queue_t *queue, kiki_devbus_event_t *event)
{
	uint64_t read = atomic_load_explicit(
		&queue->read_sequence, memory_order_relaxed);
	uint64_t write = atomic_load_explicit(
		&queue->write_sequence, memory_order_acquire);
	if (read == write)
		return 0;
	*event = queue->events[read % KIKI_DEVBUS_QUEUE_CAPACITY];
	return 1;
}

static void queue_pop(kiki_devbus_queue_t *queue)
{
	uint64_t read = atomic_load_explicit(
		&queue->read_sequence, memory_order_relaxed);
	atomic_store_explicit(
		&queue->read_sequence, read + 1, memory_order_release);
}

size_t kiki_devbus_poll(
	kiki_devbus_t *devbus, kiki_devbus_event_t *events, size_t capacity)
{
	if (!devbus || !events || !capacity)
		return 0;
	atomic_store_explicit(
		&devbus->consumer_attached, 1, memory_order_release);
	size_t count = 0;
	while (count < capacity) {
		kiki_devbus_event_t sw;
		kiki_devbus_event_t output;
		int has_sw = queue_peek(&devbus->switches, &sw);
		int has_output = queue_peek(&devbus->outputs, &output);
		if (!has_sw && !has_output)
			break;
		if (has_sw &&
		    (!has_output || sw.timestamp_ns <= output.timestamp_ns)) {
			sw.sequence = atomic_fetch_add_explicit(
				&devbus->next_sequence, 1, memory_order_relaxed) + 1;
			events[count++] = sw;
			queue_pop(&devbus->switches);
		} else {
			output.sequence = atomic_fetch_add_explicit(
				&devbus->next_sequence, 1, memory_order_relaxed) + 1;
			events[count++] = output;
			queue_pop(&devbus->outputs);
		}
	}
	/* shim_devbus.c:703-730: a timed driver pulse owns a persistent active
	 * shadow until the polling consumer's reaper publishes its explicit off.
	 * Expiry runs only after all older queued records, so global order remains
	 * monotonic even when the caller supplies a small batch. */
	if (count < capacity) {
		host_mutex_lock(&devbus->shadow_lock);
		uint64_t current_ns = now_ns();
		for (uint32_t item = 0;
		     item < devbus->shadow_count && count < capacity; ++item) {
			kiki_devbus_event_t *shadow = &devbus->shadows[item];
			if (shadow->kind != KIKI_DEVBUS_DRIVER || !shadow->state ||
			    strcmp(shadow->operation, "config") == 0 ||
			    !shadow->duration_ms ||
			    current_ns < shadow->timestamp_ns ||
			    current_ns - shadow->timestamp_ns <
				    (uint64_t)shadow->duration_ms * UINT64_C(1000000))
				continue;
			kiki_devbus_event_t expired = *shadow;
			expired.state = 0;
			expired.logical = 0;
			expired.level = 0;
			expired.timestamp_ns = current_ns;
			expired.sequence = atomic_fetch_add_explicit(
				&devbus->next_sequence, 1, memory_order_relaxed) + 1;
			copy_text(
				expired.operation, sizeof(expired.operation), "expire");
			*shadow = expired;
			events[count++] = expired;
			atomic_fetch_add_explicit(
				&devbus->total_events, 1, memory_order_relaxed);
		}
		host_mutex_unlock(&devbus->shadow_lock);
	}
	return count;
}

size_t kiki_devbus_snapshot_outputs(
	const kiki_devbus_t *devbus, kiki_devbus_event_t *entries, size_t capacity,
	size_t *total_entries)
{
	if (!devbus || !total_entries)
		return 0;
	kiki_devbus_t *mutable_devbus = (kiki_devbus_t *)devbus;
	atomic_store_explicit(
		&mutable_devbus->consumer_attached, 1, memory_order_release);
	host_mutex_lock(&mutable_devbus->shadow_lock);
	/* Configuration remains observable in the event stream, but its PWM and
	 * duration describe a rule, not current drive. Keep it separate from the
	 * physical shadow so refreshes cannot start, stop or extend a real pulse. */
	*total_entries = 0;
	size_t copied = 0;
	for (uint32_t item = 0; item < devbus->shadow_count; ++item) {
		const kiki_devbus_event_t *shadow = &devbus->shadows[item];
		if (strcmp(shadow->operation, "config") == 0)
			continue;
		++*total_entries;
		if (copied < capacity)
			entries[copied++] = *shadow;
	}
	host_mutex_unlock(&mutable_devbus->shadow_lock);
	return copied;
}

uint64_t kiki_devbus_sequence(const kiki_devbus_t *devbus)
{
	return devbus ? atomic_load_explicit(
		&devbus->next_sequence, memory_order_acquire) : 0;
}

uint64_t kiki_devbus_total_events(const kiki_devbus_t *devbus)
{
	return devbus ? atomic_load_explicit(
		&devbus->total_events, memory_order_acquire) : 0;
}

uint64_t kiki_devbus_dropped_events(const kiki_devbus_t *devbus)
{
	return devbus ? atomic_load_explicit(
		&devbus->dropped_events, memory_order_acquire) : 0;
}
