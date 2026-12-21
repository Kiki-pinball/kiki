#pragma once

#include "platforms/spike/kernel/spike2_i2c.h"

/* Calls into the register and EEPROM model after validating a guest transfer.
 * The selected transport owns descriptor layout and completion semantics. */
typedef int (*spike_i2c_transfer_fn)(spike2_i2c_t *device, uint64_t argument,
	const spike2_i2c_guest_memory_t *memory);
typedef struct {
	spike_i2c_transfer_fn rdwr;
	spike_i2c_transfer_fn smbus;
} spike_i2c_transport_t;

int spike_i2c_dispatch(spike2_i2c_t *device, uint32_t request, uint64_t argument,
	const spike2_i2c_guest_memory_t *memory, const spike_i2c_transport_t *transport);

size_t spike_i2c_write_slave(spike2_i2c_t *device, uint8_t slave,
	const uint8_t *source, size_t length);
size_t spike_i2c_read_slave(spike2_i2c_t *device, uint8_t slave,
	uint8_t *destination, size_t capacity);

static inline uint16_t spike_i2c_u16_le(const uint8_t *bytes)
{
	return (uint16_t)bytes[0] | (uint16_t)((uint16_t)bytes[1] << 8);
}

static inline uint32_t spike_i2c_u32_le(const uint8_t *bytes)
{
	return (uint32_t)bytes[0] |
	       ((uint32_t)bytes[1] << 8) |
	       ((uint32_t)bytes[2] << 16) |
	       ((uint32_t)bytes[3] << 24);
}
