#include "api/kiki_event_queue_diagnostics.h"

#include <limits.h>
#include <string.h>

#define KIKI_EVENT_QUEUE_MAX_OBJECT_SIZE 4096u

int kiki_event_queue_diagnostics_resolve_profile(
	const machine_event_queue_profile_t *profile,
	kiki_runtime_platform_t platform, uint32_t image_base,
	machine_event_queue_profile_t *resolved_profile)
{
	if (!profile || !resolved_profile)
		return -1;
	uint32_t queue_state_address;
	if (kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, profile->queue_state_va,
	        &queue_state_address) != 0)
		return -1;
	*resolved_profile = *profile;
	resolved_profile->queue_state_va = (uintptr_t)queue_state_address;
	return 0;
}

static uint16_t read_u16_le(const uint8_t bytes[2])
{
	return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static uint32_t read_u32_le(const uint8_t bytes[4])
{
	return (uint32_t)bytes[0] |
	       ((uint32_t)bytes[1] << 8) |
	       ((uint32_t)bytes[2] << 16) |
	       ((uint32_t)bytes[3] << 24);
}

static int valid_guest_range(uint64_t address, size_t length)
{
	return address <= UINT32_MAX &&
	       (uint64_t)length <= UINT64_C(0x100000000) &&
	       address + (uint64_t)length <=
	           UINT64_C(0x100000000);
}

static int valid_offset(uint32_t offset, uint32_t field_size, uint32_t size)
{
	return field_size <= size && offset <= size - field_size;
}

static void initialize_snapshot(
	kiki_runtime_event_queue_diagnostics_t *diagnostics, uint32_t struct_size)
{
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version = KIKI_EVENT_QUEUE_DIAGNOSTICS_VERSION;
	diagnostics->status = KIKI_EVENT_QUEUE_UNAVAILABLE;
	diagnostics->entry_capacity = KIKI_EVENT_QUEUE_ENTRY_CAPACITY;
}

static void fail_snapshot(
	kiki_runtime_event_queue_diagnostics_t *diagnostics, uint32_t status,
	uint32_t failed_address)
{
	uint32_t struct_size = diagnostics->struct_size;
	initialize_snapshot(diagnostics, struct_size);
	diagnostics->profile_verified = 1;
	diagnostics->status = status;
	diagnostics->failed_address = failed_address;
}

static int read_exact(
	kiki_event_queue_read_fn read_memory, void *read_user,
	uint64_t address, void *destination, size_t length)
{
	if (!valid_guest_range(address, length))
		return -1;
	return read_memory(read_user, (uint32_t)address, destination, length);
}

static int validate_profile(const machine_event_queue_profile_t *profile)
{
	if (!profile->queue_state_va || !profile->queue_state_size ||
	    profile->queue_state_size > KIKI_EVENT_QUEUE_MAX_OBJECT_SIZE ||
	    !profile->entry_size ||
	    profile->entry_size > KIKI_EVENT_QUEUE_MAX_OBJECT_SIZE ||
	    !valid_guest_range(
	        (uint64_t)profile->queue_state_va, profile->queue_state_size) ||
	    !valid_offset(profile->head_ptr_off, 4u, profile->queue_state_size) ||
	    !valid_offset(profile->current_ptr_off, 4u, profile->queue_state_size) ||
	    !valid_offset(profile->tail_ptr_off, 4u, profile->queue_state_size) ||
	    !valid_offset(profile->free_ptr_off, 4u, profile->queue_state_size) ||
	    !valid_offset(profile->entry_id_off, 2u, profile->entry_size) ||
	    !valid_offset(profile->entry_flags_off, 2u, profile->entry_size) ||
	    !valid_offset(profile->entry_previous_off, 4u, profile->entry_size) ||
	    !valid_offset(profile->entry_next_off, 4u, profile->entry_size) ||
	    !valid_offset(profile->entry_ticks_off, 4u, profile->entry_size) ||
	    (profile->head_ptr_off & 3u) ||
	    (profile->current_ptr_off & 3u) ||
	    (profile->tail_ptr_off & 3u) ||
	    (profile->free_ptr_off & 3u) ||
	    (profile->entry_id_off & 1u) ||
	    (profile->entry_flags_off & 1u) ||
	    (profile->entry_previous_off & 3u) ||
	    (profile->entry_next_off & 3u) ||
	    (profile->entry_ticks_off & 3u))
		return -1;
	return 0;
}

static int read_pointer(
	kiki_event_queue_read_fn read_memory, void *read_user,
	uint64_t address, uint32_t *value)
{
	uint8_t encoded[4];
	if (read_exact(
	        read_memory, read_user, address, encoded, sizeof(encoded)) != 0)
		return -1;
	*value = read_u32_le(encoded);
	return 0;
}

int kiki_event_queue_diagnostics_snapshot(
	const machine_event_queue_profile_t *profile,
	kiki_event_queue_read_fn read_memory,
	void *read_user,
	kiki_runtime_event_queue_diagnostics_t *diagnostics)
{
	if (!diagnostics || diagnostics->struct_size < sizeof(*diagnostics))
		return -1;
	uint32_t struct_size = diagnostics->struct_size;
	initialize_snapshot(diagnostics, struct_size);
	if (!profile || !profile->verified)
		return 0;
	diagnostics->profile_verified = 1;
	if (validate_profile(profile) != 0) {
		fail_snapshot(
			diagnostics, KIKI_EVENT_QUEUE_INVALID_PROFILE, 0u);
		return 0;
	}
	if (!read_memory) {
		fail_snapshot(
			diagnostics, KIKI_EVENT_QUEUE_UNREADABLE_MEMORY,
			(uint32_t)profile->queue_state_va);
		return 0;
	}

	kiki_runtime_event_queue_diagnostics_t candidate;
	initialize_snapshot(&candidate, struct_size);
	candidate.profile_verified = 1;
	candidate.queue_state_address = (uint32_t)profile->queue_state_va;
	if (read_pointer(
	        read_memory, read_user,
	        (uint64_t)profile->queue_state_va + profile->head_ptr_off,
	        &candidate.head_address) != 0 ||
	    read_pointer(
	        read_memory, read_user,
	        (uint64_t)profile->queue_state_va + profile->current_ptr_off,
	        &candidate.current_address) != 0 ||
	    read_pointer(
	        read_memory, read_user,
	        (uint64_t)profile->queue_state_va + profile->tail_ptr_off,
	        &candidate.tail_address) != 0 ||
	    read_pointer(
	        read_memory, read_user,
	        (uint64_t)profile->queue_state_va + profile->free_ptr_off,
	        &candidate.free_address) != 0) {
		fail_snapshot(
			diagnostics, KIKI_EVENT_QUEUE_UNREADABLE_MEMORY,
			(uint32_t)profile->queue_state_va);
		return 0;
	}

	uint32_t address = candidate.head_address;
	uint32_t last_address = 0;
	while (address && candidate.entry_count < candidate.entry_capacity) {
		for (uint32_t index = 0; index < candidate.entry_count; ++index) {
			if (candidate.entries[index].entry_address == address) {
				candidate.walk_status = KIKI_EVENT_QUEUE_WALK_CYCLE;
				goto walk_complete;
			}
		}
		uint8_t id[2];
		uint8_t flags[2];
		uint8_t ticks[4];
		kiki_event_queue_entry_t *entry =
			&candidate.entries[candidate.entry_count];
		if (read_exact(
		        read_memory, read_user,
		        (uint64_t)address + profile->entry_id_off,
		        id, sizeof(id)) != 0 ||
		    read_exact(
		        read_memory, read_user,
		        (uint64_t)address + profile->entry_flags_off,
		        flags, sizeof(flags)) != 0 ||
		    read_pointer(
		        read_memory, read_user,
		        (uint64_t)address + profile->entry_previous_off,
		        &entry->previous_address) != 0 ||
		    read_pointer(
		        read_memory, read_user,
		        (uint64_t)address + profile->entry_next_off,
		        &entry->next_address) != 0 ||
		    read_exact(
		        read_memory, read_user,
		        (uint64_t)address + profile->entry_ticks_off,
		        ticks, sizeof(ticks)) != 0) {
			fail_snapshot(
				diagnostics, KIKI_EVENT_QUEUE_UNREADABLE_MEMORY,
				address);
			return 0;
		}
		entry->struct_size = sizeof(*entry);
		entry->entry_address = address;
		entry->event_id = read_u16_le(id);
		entry->flags = read_u16_le(flags);
		entry->remaining_ticks = (int32_t)read_u32_le(ticks);
		entry->is_current = address == candidate.current_address;
		candidate.current_in_queue |= entry->is_current;
		candidate.entry_count++;
		last_address = address;
		address = entry->next_address;
	}
	if (!candidate.entry_count)
		candidate.walk_status = KIKI_EVENT_QUEUE_WALK_EMPTY;
	else if (address)
		candidate.walk_status = KIKI_EVENT_QUEUE_WALK_TRUNCATED;
	else
		candidate.walk_status = KIKI_EVENT_QUEUE_WALK_TERMINATED;

walk_complete:
	candidate.tail_matches_walk =
		candidate.tail_address == last_address;
	candidate.status = KIKI_EVENT_QUEUE_VALID;
	*diagnostics = candidate;
	return 0;
}
