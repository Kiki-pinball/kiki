#pragma once

#include "api/kiki_start_diagnostics.h"
#include <string.h>

#define KIKI_START_DIAGNOSTIC_MAX_STRIDE 4096u
#define KIKI_START_DIAGNOSTIC_MAX_OBJECT_OFFSET 4096u

static inline uint16_t read_u16_le(const uint8_t bytes[2])
{
	return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static inline uint32_t read_u32_le(const uint8_t bytes[4])
{
	return (uint32_t)bytes[0] |
	       ((uint32_t)bytes[1] << 8) |
	       ((uint32_t)bytes[2] << 16) |
	       ((uint32_t)bytes[3] << 24);
}

static inline void initialize_snapshot(
	kiki_runtime_start_diagnostics_t *diagnostics, uint32_t struct_size)
{
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version = KIKI_START_DIAGNOSTICS_VERSION;
	diagnostics->status = KIKI_START_DIAGNOSTICS_UNAVAILABLE;
	diagnostics->device_capacity = KIKI_START_DIAGNOSTIC_DEVICE_CAPACITY;
	diagnostics->failed_device_index = UINT32_MAX;
}

static inline void fail_snapshot(
	kiki_runtime_start_diagnostics_t *diagnostics, uint32_t status,
	uint32_t failed_device_index)
{
	uint32_t struct_size = diagnostics->struct_size;
	initialize_snapshot(diagnostics, struct_size);
	diagnostics->profile_verified = 1;
	diagnostics->status = status;
	diagnostics->failed_device_index = failed_device_index;
}

static inline void fail_snapshot_stage(
	kiki_runtime_start_diagnostics_t *diagnostics, uint32_t status,
	uint32_t failure_stage, uint32_t failed_device_index)
{
	fail_snapshot(diagnostics, status, failed_device_index);
	diagnostics->failure_stage = failure_stage;
}
