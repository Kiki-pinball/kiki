#include "api/kiki_start_diagnostics_internal.h"

static int resolve_profile_rva(
	kiki_runtime_platform_t platform, uint32_t image_base, uintptr_t rva,
	uintptr_t *address)
{
	uint32_t resolved;
	if (!address || kiki_runtime_profile_resolve_arm32_rva(
	        platform, image_base, rva, &resolved) != 0)
		return -1;
	*address = (uintptr_t)resolved;
	return 0;
}

int kiki_start_diagnostics_resolve_profile(
	const machine_start_diag_profile_t *profile,
	kiki_runtime_platform_t platform, uint32_t image_base,
	machine_start_diag_profile_t *resolved_profile)
{
	if (!profile || !resolved_profile)
		return -1;
	machine_start_diag_profile_t resolved = *profile;
	if (resolve_profile_rva(
	        platform, image_base, profile->phase_mask_va,
	        &resolved.phase_mask_va) != 0 ||
	    resolve_profile_rva(
	        platform, image_base, profile->personality_bitmap_va,
	        &resolved.personality_bitmap_va) != 0 ||
	    resolve_profile_rva(
	        platform, image_base, profile->installed_balls_va,
	        &resolved.installed_balls_va) != 0 ||
	    resolve_profile_rva(
	        platform, image_base, profile->device_table_va,
	        &resolved.device_table_va) != 0 ||
	    resolve_profile_rva(
	        platform, image_base, profile->device_update_va,
	        &resolved.device_update_va) != 0 ||
	    resolve_profile_rva(
	        platform, image_base, profile->device_increment_va,
	        &resolved.device_increment_va) != 0 ||
	    resolve_profile_rva(
	        platform, image_base, profile->device_decrement_va,
	        &resolved.device_decrement_va) != 0 ||
	    resolve_profile_rva(
	        platform, image_base, profile->device_tick_va,
	        &resolved.device_tick_va) != 0 ||
	    resolve_profile_rva(
	        platform, image_base, profile->device_count_va,
	        &resolved.device_count_va) != 0)
		return -1;
	*resolved_profile = resolved;
	return 0;
}

static int valid_guest_range(uintptr_t address, size_t length)
{
	return (uint64_t)address <= UINT32_MAX &&
	       (uint64_t)length <= UINT64_C(0x100000000) &&
	       (uint64_t)address + (uint64_t)length <=
	           UINT64_C(0x100000000);
}

static int read_exact(
	kiki_start_diagnostics_read_fn read_memory, void *read_user,
	uintptr_t address, void *destination, size_t length)
{
	if (!valid_guest_range(address, length))
		return -1;
	return read_memory(
		read_user, (uint32_t)address, destination, length);
}

static int read_string(
	kiki_start_diagnostics_read_fn read_memory, void *read_user,
	uintptr_t address, char *destination, size_t capacity)
{
	if (!address || !destination || capacity == 0)
		return -2;
	for (size_t index = 0; index < capacity; ++index) {
		uint64_t current = (uint64_t)address + (uint64_t)index;
		if (current > UINT32_MAX ||
		    read_memory(
		        read_user, (uint32_t)current,
		        &destination[index], 1) != 0)
			return -1;
		if (!destination[index])
			return 0;
	}
	destination[capacity - 1u] = '\0';
	return -2;
}

static int validate_ball_layout(
	const machine_start_diag_profile_t *profile, uint32_t *device_count)
{
	if (profile->platform_start || profile->layout != MACHINE_START_DIAG_LAYOUT_LEGACY_DIRECT32 ||
	    profile->device_count_va)
		return -1;
	if (!profile->device_table_va)
		return profile->layout || profile->device_stride ||
		       profile->device_obj_off ||
		       profile->device_count_off || profile->device_name_off ||
		       profile->device_first || profile->device_last ||
		       profile->device_count_offsets ||
		       profile->device_count_offset_count || profile->device_names ||
		       profile->device_name_count ? -1 : 0;
	if (!profile->device_table_va || !profile->device_stride ||
	    profile->device_stride > KIKI_START_DIAGNOSTIC_MAX_STRIDE ||
	    (profile->device_stride & 3u) != 0 ||
	    profile->device_obj_off > profile->device_stride - sizeof(uint32_t) ||
	    profile->device_name_off > profile->device_stride - sizeof(uint32_t) ||
	    (profile->device_obj_off & 3u) != 0 ||
	    (profile->device_name_off & 3u) != 0 ||
	    profile->device_count_off >=
	        KIKI_START_DIAGNOSTIC_MAX_OBJECT_OFFSET ||
	    (profile->device_count_off < 3u ||
	     profile->device_count_off + 6u >=
	         KIKI_START_DIAGNOSTIC_MAX_OBJECT_OFFSET) ||
	    profile->device_first > profile->device_last)
		return -1;
	uint32_t count = (uint32_t)profile->device_last -
	                 (uint32_t)profile->device_first + 1u;
	if (!count || count > KIKI_START_DIAGNOSTIC_DEVICE_CAPACITY)
		return -1;
	if ((profile->device_count_offsets != NULL) !=
	        (profile->device_count_offset_count != 0) ||
	    (profile->device_count_offsets &&
	     profile->device_count_offset_count != count) ||
	    (profile->device_names != NULL) !=
	        (profile->device_name_count != 0) ||
	    (profile->device_names && profile->device_name_count != count))
		return -1;
	for (uint32_t index = 0; index < count; ++index) {
		uint32_t offset = profile->device_count_offsets
			? profile->device_count_offsets[index]
			: profile->device_count_off;
		if (offset >= KIKI_START_DIAGNOSTIC_MAX_OBJECT_OFFSET ||
		    (offset < 3u ||
		     offset + 6u >= KIKI_START_DIAGNOSTIC_MAX_OBJECT_OFFSET) ||
		    (profile->device_names &&
		     (!profile->device_names[index] ||
		      !profile->device_names[index][0])))
			return -1;
	}
	uint64_t last_row = (uint64_t)profile->device_table_va +
		(uint64_t)profile->device_last * profile->device_stride;
	if (last_row > UINT32_MAX ||
	    !valid_guest_range(
	        (uintptr_t)(last_row + profile->device_obj_off), sizeof(uint32_t)) ||
	    !valid_guest_range(
	        (uintptr_t)(last_row + profile->device_name_off), sizeof(uint32_t)))
		return -1;
	*device_count = count;
	return 0;
}

int kiki_start_diagnostics_snapshot(
	const machine_start_diag_profile_t *profile,
	kiki_start_diagnostics_read_fn read_memory,
	void *read_user,
	kiki_runtime_start_diagnostics_t *diagnostics)
{
	if (!diagnostics)
		return -1;
	uint32_t struct_size = diagnostics->struct_size;
	initialize_snapshot(diagnostics, struct_size);
	if (!profile || !profile->verified)
		return 0;
	diagnostics->profile_verified = 1;
	if (!read_memory) {
		diagnostics->status = KIKI_START_DIAGNOSTICS_UNREADABLE_MEMORY;
		return 0;
	}

	uint32_t device_count = 0;
	int has_ball_layout = profile->device_table_va || profile->device_stride ||
		profile->device_obj_off || profile->device_count_off ||
		profile->device_name_off || profile->device_first ||
		profile->device_last || profile->device_count_offsets ||
		profile->device_count_offset_count || profile->device_names ||
		profile->device_name_count || profile->device_count_va ||
		profile->layout || profile->platform_start;
	if ((!profile->phase_mask_va && !profile->personality_bitmap_va &&
	     !profile->installed_balls_va && !has_ball_layout) ||
	    (profile->installed_balls_va && !has_ball_layout) ||
	    (profile->phase_mask_va &&
	     !valid_guest_range(profile->phase_mask_va, sizeof(uint16_t))) ||
	    (profile->personality_bitmap_va &&
	     !valid_guest_range(profile->personality_bitmap_va, 2u * sizeof(uint32_t))) ||
	    (profile->installed_balls_va &&
	     !valid_guest_range(profile->installed_balls_va, sizeof(uint8_t))) ||
	    validate_ball_layout(profile, &device_count) != 0) {
		fail_snapshot_stage(
			diagnostics, KIKI_START_DIAGNOSTICS_INVALID_PROFILE,
			KIKI_START_DIAGNOSTIC_FAILURE_PROFILE,
			UINT32_MAX);
		return 0;
	}

	kiki_runtime_start_diagnostics_t candidate;
	initialize_snapshot(&candidate, struct_size);
	candidate.profile_verified = 1;
	if (profile->phase_mask_va) {
		uint8_t encoded[2];
		if (read_exact(
		        read_memory, read_user, profile->phase_mask_va,
		        encoded, sizeof(encoded)) != 0) {
			fail_snapshot_stage(
				diagnostics, KIKI_START_DIAGNOSTICS_UNREADABLE_MEMORY,
				KIKI_START_DIAGNOSTIC_FAILURE_PHASE,
				UINT32_MAX);
			return 0;
		}
		candidate.phase_mask = read_u16_le(encoded);
		candidate.valid_fields |= KIKI_START_DIAGNOSTIC_PHASE;
	}
	if (profile->personality_bitmap_va) {
		uint8_t encoded[8];
		if (read_exact(
		        read_memory, read_user, profile->personality_bitmap_va,
		        encoded, sizeof(encoded)) != 0) {
			fail_snapshot(
				diagnostics, KIKI_START_DIAGNOSTICS_UNREADABLE_MEMORY,
				UINT32_MAX);
			return 0;
		}
		candidate.personality_words[0] = read_u32_le(encoded);
		candidate.personality_words[1] = read_u32_le(encoded + 4);
		candidate.personality_applied =
			candidate.personality_words[0] ||
			candidate.personality_words[1];
		candidate.valid_fields |= KIKI_START_DIAGNOSTIC_PERSONALITY;
	}
	if (profile->installed_balls_va) {
		uint8_t installed = 0;
		if (read_exact(
		        read_memory, read_user, profile->installed_balls_va,
		        &installed, sizeof(installed)) != 0) {
			fail_snapshot(
				diagnostics, KIKI_START_DIAGNOSTICS_UNREADABLE_MEMORY,
				UINT32_MAX);
			return 0;
		}
		candidate.installed_balls = installed;
	}
	if (has_ball_layout) {
		candidate.device_count = device_count;
		for (uint32_t output_index = 0; output_index < device_count;
		     ++output_index) {
			uint32_t device_index =
				(uint32_t)profile->device_first + output_index;
			uintptr_t row = profile->device_table_va +
				(uintptr_t)device_index * profile->device_stride;
			uint8_t object_encoded[4];
			uint8_t name_encoded[4];
			if (read_exact(
			        read_memory, read_user, row + profile->device_obj_off,
			        object_encoded, sizeof(object_encoded)) != 0 ||
			    read_exact(
			        read_memory, read_user, row + profile->device_name_off,
			        name_encoded, sizeof(name_encoded)) != 0) {
				fail_snapshot_stage(
					diagnostics,
					KIKI_START_DIAGNOSTICS_UNREADABLE_MEMORY,
					KIKI_START_DIAGNOSTIC_FAILURE_DEVICE_ROW,
					device_index);
				return 0;
			}
			uint32_t object_address = read_u32_le(object_encoded);
			uint32_t name_address = read_u32_le(name_encoded);
			if (!object_address || !name_address) {
				fail_snapshot_stage(
					diagnostics, KIKI_START_DIAGNOSTICS_INVALID_DATA,
					KIKI_START_DIAGNOSTIC_FAILURE_DEVICE_ROW,
					device_index);
				return 0;
			}
			uint32_t count_offset = profile->device_count_offsets
				? profile->device_count_offsets[output_index]
				: profile->device_count_off;
			kiki_start_diagnostic_device_t *device =
				&candidate.devices[output_index];
			device->struct_size = sizeof(*device);
			device->device_index = device_index;
			uint8_t device_state[10];
			if (read_exact(
			        read_memory, read_user,
			        (uintptr_t)object_address + count_offset - 3u,
			        device_state, sizeof(device_state)) != 0) {
				fail_snapshot_stage(
					diagnostics,
					KIKI_START_DIAGNOSTICS_UNREADABLE_MEMORY,
					KIKI_START_DIAGNOSTIC_FAILURE_DEVICE_ROW,
					device_index);
				return 0;
			}
			device->ball_count = device_state[3];
			device->device_state_word =
				(uint32_t)read_u16_le(device_state) |
				((uint32_t)device_state[2] << 16) |
				((uint32_t)device_state[9] << 24);

			int name_result = read_string(
				read_memory, read_user, name_address,
				device->name, sizeof(device->name));
			if (name_result != 0) {
				fail_snapshot_stage(
					diagnostics,
					name_result == -1
						? KIKI_START_DIAGNOSTICS_UNREADABLE_MEMORY
						: KIKI_START_DIAGNOSTICS_INVALID_DATA,
					KIKI_START_DIAGNOSTIC_FAILURE_DEVICE_NAME,
					device_index);
				return 0;
			}
			if (profile->device_names &&
			    strcmp(
			        device->name,
			        profile->device_names[output_index]) != 0) {
				fail_snapshot_stage(
					diagnostics,
					KIKI_START_DIAGNOSTICS_INVALID_DATA,
					KIKI_START_DIAGNOSTIC_FAILURE_DEVICE_NAME,
					device_index);
				return 0;
			}
			candidate.summed_balls += device->ball_count;
		}
		if (profile->installed_balls_va) {
			candidate.balls_reconciled =
				candidate.summed_balls == candidate.installed_balls;
			candidate.valid_fields |= KIKI_START_DIAGNOSTIC_BALL_ACCOUNTING;
		} else {
			candidate.valid_fields |= KIKI_START_DIAGNOSTIC_BALL_DEVICES;
		}
	}
	candidate.status = KIKI_START_DIAGNOSTICS_VALID;
	*diagnostics = candidate;
	return 0;
}

int kiki_start_diagnostics_set_device_count(
	const machine_start_diag_profile_t *profile,
	kiki_start_diagnostics_read_fn read_memory,
	kiki_start_diagnostics_write_fn write_memory,
	void *memory_user, uint32_t device_index, uint8_t ball_count,
	uint8_t *previous_count)
{
	if (!profile || !profile->verified || !read_memory || !write_memory ||
	    !previous_count)
		return -1;
	uint32_t device_count = 0;
	if (validate_ball_layout(profile, &device_count) != 0 ||
	    !profile->installed_balls_va ||
	    device_index < profile->device_first ||
	    device_index > profile->device_last)
		return -1;
	uint8_t installed_balls = 0;
	if (read_exact(
	        read_memory, memory_user, profile->installed_balls_va,
	        &installed_balls, sizeof(installed_balls)) != 0 ||
	    ball_count > installed_balls)
		return -1;
	uintptr_t row = profile->device_table_va +
		(uintptr_t)device_index * profile->device_stride;
	uint8_t object_encoded[4];
	if (read_exact(
	        read_memory, memory_user, row + profile->device_obj_off,
	        object_encoded, sizeof(object_encoded)) != 0)
		return -1;
	uint32_t object_address = read_u32_le(object_encoded);
	uint32_t output_index = device_index - profile->device_first;
	uint32_t count_offset = profile->device_count_offsets
		? profile->device_count_offsets[output_index]
		: profile->device_count_off;
	uint64_t count_address =
		(uint64_t)object_address + count_offset;
	if (!object_address || count_address > UINT32_MAX ||
	    read_exact(
	        read_memory, memory_user, (uintptr_t)count_address,
	        previous_count, sizeof(*previous_count)) != 0 ||
	    write_memory(
	        memory_user, (uint32_t)count_address, &ball_count,
	        sizeof(ball_count)) != 0)
		return -1;
	uint8_t verified_count = 0;
	if (read_exact(
	        read_memory, memory_user, (uintptr_t)count_address,
	        &verified_count, sizeof(verified_count)) != 0 ||
	    verified_count != ball_count)
		return -1;
	return 0;
}
