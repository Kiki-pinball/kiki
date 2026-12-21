#include "api/kiki_profile_probes.h"

#include <string.h>

int kiki_profile_probes_resolve_profile(
	const machine_profile_probe_profile_t *profile,
	kiki_runtime_platform_t platform, uint32_t image_base,
	machine_profile_probe_profile_t *resolved_profile,
	machine_profile_probe_t *resolved_probes, size_t resolved_capacity)
{
	if (!profile || !resolved_profile ||
	    (profile->probe_count &&
	     (!profile->probes || !resolved_probes ||
	      profile->probe_count > resolved_capacity)))
		return -1;
	for (size_t index = 0; index < profile->probe_count; index++) {
		const machine_profile_probe_t *source = &profile->probes[index];
		uint32_t root_address;
		if (kiki_runtime_profile_resolve_arm32_rva(
		        platform, image_base, source->root_va,
		        &root_address) != 0)
			return -1;
		resolved_probes[index] = *source;
		resolved_probes[index].root_va = (uintptr_t)root_address;
	}
	*resolved_profile = *profile;
	resolved_profile->probes = profile->probe_count ? resolved_probes : NULL;
	return 0;
}

static void initialize_snapshot(
	kiki_runtime_profile_probe_diagnostics_t *diagnostics,
	uint32_t struct_size)
{
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version =
		KIKI_PROFILE_PROBE_DIAGNOSTICS_VERSION;
	diagnostics->status = KIKI_PROFILE_PROBES_UNAVAILABLE;
	diagnostics->probe_capacity = KIKI_PROFILE_PROBE_CAPACITY;
}

static int valid_guest_range(uint64_t address, size_t length)
{
	return address <= UINT32_MAX &&
	       (uint64_t)length <= UINT64_C(0x100000000) &&
	       address + (uint64_t)length <= UINT64_C(0x100000000);
}

static int add_offset(uint32_t address, int32_t offset, uint32_t *result)
{
	int64_t candidate = (int64_t)address + offset;
	if (candidate < 0 || candidate > UINT32_MAX)
		return -1;
	*result = (uint32_t)candidate;
	return 0;
}

static uint32_t read_scalar_le(const uint8_t *bytes, uint32_t width)
{
	uint32_t value = bytes[0];
	if (width >= 2u)
		value |= (uint32_t)bytes[1] << 8;
	if (width == 4u)
		value |= (uint32_t)bytes[2] << 16 |
		         (uint32_t)bytes[3] << 24;
	return value;
}

static int valid_text(const char *text, size_t capacity)
{
	return text && text[0] && strnlen(text, capacity) < capacity;
}

static int validate_profile(const machine_profile_probe_profile_t *profile)
{
	if (!profile->probes || !profile->probe_count ||
	    profile->probe_count > KIKI_PROFILE_PROBE_CAPACITY)
		return -1;
	for (size_t index = 0; index < profile->probe_count; ++index) {
		const machine_profile_probe_t *probe = &profile->probes[index];
		uint32_t first_address;
		if (!valid_text(probe->tag, KIKI_PROFILE_PROBE_TAG_CAPACITY) ||
		    !probe->root_va || probe->root_va > UINT32_MAX ||
		    probe->dereference_count >
		        MACHINE_PROFILE_PROBE_MAX_DEREFERENCES ||
		    (probe->width != 1u && probe->width != 2u &&
		     probe->width != 4u))
			return -1;
		uint32_t width_mask = probe->width == 4u
			? UINT32_MAX
			: (UINT32_C(1) << (probe->width * 8u)) - 1u;
		if (probe->shift >= probe->width * 8u ||
		    add_offset(
		        (uint32_t)probe->root_va, probe->offsets[0],
		        &first_address) != 0 ||
		    (probe->mask & ~width_mask) ||
		    (probe->mask && !(probe->mask >> probe->shift)) ||
		    (probe->value_label_count && !probe->value_labels))
			return -1;
		for (size_t prior = 0; prior < index; ++prior) {
			if (!strcmp(probe->tag, profile->probes[prior].tag))
				return -1;
		}
		for (size_t label = 0; label < probe->value_label_count; ++label) {
			const machine_profile_probe_value_label_t *candidate =
				&probe->value_labels[label];
			if (!valid_text(
			        candidate->label,
			        KIKI_PROFILE_PROBE_LABEL_CAPACITY))
				return -1;
			for (size_t prior = 0; prior < label; ++prior) {
				if (candidate->value ==
				    probe->value_labels[prior].value)
					return -1;
			}
		}
	}
	return 0;
}

static int read_exact(
	kiki_profile_probe_read_fn read_memory, void *read_user,
	uint32_t address, void *destination, size_t length)
{
	if (!valid_guest_range(address, length))
		return -1;
	return read_memory(read_user, address, destination, length);
}

static uint32_t resolve_value_address(
	const machine_profile_probe_t *probe,
	kiki_profile_probe_read_fn read_memory,
	void *read_user,
	uint32_t *value_address,
	uint32_t *failed_address)
{
	uint32_t address = (uint32_t)probe->root_va;
	for (uint32_t hop = 0; hop < probe->dereference_count; ++hop) {
		uint32_t pointer_address;
		uint8_t encoded[4];
		if (add_offset(
		        address, probe->offsets[hop], &pointer_address) != 0) {
			*failed_address = 0u;
			return KIKI_PROFILE_PROBE_INVALID_ADDRESS;
		}
		if (read_exact(
		        read_memory, read_user, pointer_address,
		        encoded, sizeof(encoded)) != 0) {
			*failed_address = pointer_address;
			return KIKI_PROFILE_PROBE_UNREADABLE_MEMORY;
		}
		address = read_scalar_le(encoded, sizeof(encoded));
		if (!address) {
			*failed_address = 0u;
			return KIKI_PROFILE_PROBE_NULL_POINTER;
		}
	}
	if (add_offset(
	        address, probe->offsets[probe->dereference_count],
	        value_address) != 0) {
		*failed_address = 0u;
		return KIKI_PROFILE_PROBE_INVALID_ADDRESS;
	}
	if (!valid_guest_range(*value_address, probe->width)) {
		*failed_address = 0u;
		return KIKI_PROFILE_PROBE_INVALID_ADDRESS;
	}
	return KIKI_PROFILE_PROBE_VALID;
}

int kiki_profile_probes_snapshot(
	const machine_profile_probe_profile_t *profile,
	kiki_profile_probe_read_fn read_memory,
	void *read_user,
	kiki_runtime_profile_probe_diagnostics_t *diagnostics)
{
	if (!diagnostics || diagnostics->struct_size < sizeof(*diagnostics))
		return -1;
	uint32_t struct_size = diagnostics->struct_size;
	initialize_snapshot(diagnostics, struct_size);
	if (!profile || !profile->verified)
		return 0;
	diagnostics->profile_verified = 1u;
	if (validate_profile(profile) != 0) {
		diagnostics->status = KIKI_PROFILE_PROBES_INVALID_PROFILE;
		return 0;
	}
	if (!read_memory) {
		diagnostics->status =
			KIKI_PROFILE_PROBES_UNREADABLE_MEMORY;
		diagnostics->probe_count = (uint32_t)profile->probe_count;
		return 0;
	}

	diagnostics->probe_count = (uint32_t)profile->probe_count;
	for (size_t index = 0; index < profile->probe_count; ++index) {
		const machine_profile_probe_t *source = &profile->probes[index];
		kiki_profile_probe_entry_t *destination =
			&diagnostics->probes[index];
		destination->struct_size = sizeof(*destination);
		destination->probe_index = (uint32_t)index;
		destination->width = source->width;
		destination->dereference_count =
			source->dereference_count;
		destination->root_address = source->root_va;
		destination->tag_bytes = (uint32_t)strlen(source->tag);
		memcpy(
			destination->tag_utf8, source->tag,
			destination->tag_bytes + 1u);

		uint32_t value_address;
		uint32_t failed_address = 0u;
		uint8_t encoded[4] = {0};
		uint32_t probe_status = resolve_value_address(
			source, read_memory, read_user, &value_address,
			&failed_address);
		if (probe_status != KIKI_PROFILE_PROBE_VALID) {
			destination->status = probe_status;
			destination->failed_address = failed_address;
			continue;
		}
		if (read_exact(
		        read_memory, read_user, value_address,
		        encoded, source->width) != 0) {
			destination->status =
				KIKI_PROFILE_PROBE_UNREADABLE_MEMORY;
			destination->failed_address = value_address;
			continue;
		}
		destination->value_address = value_address;
		destination->raw_value =
			read_scalar_le(encoded, source->width);
		uint32_t width_mask = source->width == 4u
			? UINT32_MAX
			: (UINT32_C(1) << (source->width * 8u)) - 1u;
		uint32_t mask = source->mask
			? source->mask & width_mask : width_mask;
		destination->value =
			(destination->raw_value & mask) >> source->shift;
		destination->status = KIKI_PROFILE_PROBE_VALID;
		diagnostics->valid_probe_count++;
		for (size_t label = 0;
		     label < source->value_label_count; ++label) {
			if (source->value_labels[label].value !=
			    destination->value)
				continue;
			const char *text =
				source->value_labels[label].label;
			destination->label_bytes =
				(uint32_t)strlen(text);
			memcpy(
				destination->label_utf8, text,
				destination->label_bytes + 1u);
			break;
		}
	}
	diagnostics->status =
		diagnostics->valid_probe_count == diagnostics->probe_count
			? KIKI_PROFILE_PROBES_VALID
			: KIKI_PROFILE_PROBES_PARTIAL;
	return 0;
}
