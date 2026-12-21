#include "platforms/spike/kernel/spike_i2c_bus.h"

#include "host/run_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define fprintf(stream, ...) \
	kiki_run_log_fprintf((stream), "nodebus_bridge.log", __VA_ARGS__)
#define EEPROM_LOG(stream, ...) \
	kiki_run_log_fprintf((stream), "shim_game.log", __VA_ARGS__)
#define SHIM_LOG(...) \
	kiki_run_log_fprintf(stderr, "shim_game.log", __VA_ARGS__)

static int i2c_trace_enabled(void)
{
	static int cached = -1;
	if (cached < 0)
		cached = getenv("KIKI_LOG_NODEBUS") != NULL ? 1 : 0;
	return cached;
}

static spike2_i2c_eeprom_t *find_eeprom(
	spike2_i2c_t *i2c, uint8_t slave)
{
	if (!i2c)
		return NULL;
	for (size_t index = 0; index < SPIKE2_I2C_EEPROM_COUNT; index++) {
		if (i2c->eeprom[index].slave == slave)
			return &i2c->eeprom[index];
	}
	return NULL;
}

/* Per-device tracing overrides the normal KIKI_LOG_NODEBUS setting. */
static int eeprom_logging_enabled(const spike2_i2c_t *i2c)
{
	if (i2c && i2c->reference_logging)
		return 1;
	if (i2c && i2c->log_nodebus_cached >= 0)
		return i2c->log_nodebus_cached != 0;
	const char *value = getenv("KIKI_LOG_NODEBUS");
	return value && value[0] && strcmp(value, "0") != 0;
}

static void log_eeprom_bytes(
	const spike2_i2c_t *i2c,
	uint8_t slave, const char *operation, uint16_t address,
	const uint8_t *bytes, size_t length)
{
	if (!eeprom_logging_enabled(i2c))
		return;
	EEPROM_LOG(
		stderr,
		"[eeprom_%02x] %s @0x%04x len=%zu  "
		"first8=%02x %02x %02x %02x %02x %02x %02x %02x\n",
		(unsigned)slave, operation, (unsigned)address, length,
		length > 0 ? bytes[0] : 0, length > 1 ? bytes[1] : 0,
		length > 2 ? bytes[2] : 0, length > 3 ? bytes[3] : 0,
		length > 4 ? bytes[4] : 0, length > 5 ? bytes[5] : 0,
		length > 6 ? bytes[6] : 0, length > 7 ? bytes[7] : 0);
}

static void register_post_write(
	spike2_i2c_t *i2c, uint8_t slave, uint8_t reg)
{
	/* TAS5711/TAS5755M OSC_TRIM: a write starts calibration and the driver
	 * polls bit 6 for completion. The portable model completes immediately. */
	if (slave == 0x1b && reg == 0x1b)
		i2c->register_file[slave][reg] = 0x40;
}

size_t spike_i2c_write_slave(
	spike2_i2c_t *i2c,
	uint8_t slave,
	const uint8_t *source,
	size_t length)
{
	slave &= 0x7fu;
	if (length == 0)
		return 0;

	spike2_i2c_eeprom_t *eeprom = find_eeprom(i2c, slave);
	if (eeprom) {
		if (length == 1) {
			eeprom->pointer = (uint16_t)(
				(eeprom->pointer & 0xff00u) | source[0]);
			return length;
		}
		uint16_t address = (uint16_t)(
			((uint16_t)source[0] << 8) | source[1]);
		eeprom->pointer = address;
		if (length == 2 && eeprom_logging_enabled(i2c))
			EEPROM_LOG(
				stderr,
				"[eeprom_%02x] set ptr=0x%04x\n",
				(unsigned)slave, (unsigned)address);
		if (length > 2)
			log_eeprom_bytes(
				i2c, slave, "WRITE", address, source + 2,
				length - 2);
		for (size_t index = 2; index < length; index++) {
			uint16_t target = (uint16_t)(
				(address + index - 2u) & (SPIKE2_I2C_EEPROM_SIZE - 1u));
			if (eeprom->data[target] != source[index]) {
				eeprom->data[target] = source[index];
				eeprom->dirty = 1;
			}
		}
		if (length > 2) {
			eeprom->pointer = (uint16_t)(
				(address + length - 2u) & (SPIKE2_I2C_EEPROM_SIZE - 1u));
		}
		return length;
	}

	if (length > 1 && i2c->write_observer)
		i2c->write_observer(i2c->write_observer_user, slave, source, length);
	uint8_t reg = source[0];
	i2c->register_pointer[slave] = reg;
	for (size_t index = 1; index < length; index++) {
		size_t target = (size_t)reg + index - 1u;
		if (target >= SPIKE2_I2C_REGISTER_COUNT)
			break;
		i2c->register_file[slave][target] = source[index];
		register_post_write(i2c, slave, (uint8_t)target);
	}
	if (length > 1) {
		size_t advance = length - 1u;
		if ((size_t)reg + advance >= SPIKE2_I2C_REGISTER_COUNT)
			advance = (SPIKE2_I2C_REGISTER_COUNT - 1u) - reg;
		i2c->register_pointer[slave] = (uint8_t)(reg + advance);
	}
	return length;
}

size_t spike_i2c_read_slave(
	spike2_i2c_t *i2c,
	uint8_t slave,
	uint8_t *destination,
	size_t capacity)
{
	slave &= 0x7fu;
	if (capacity == 0)
		return 0;

	spike2_i2c_eeprom_t *eeprom = find_eeprom(i2c, slave);
	if (eeprom) {
		uint16_t address = eeprom->pointer;
		for (size_t index = 0; index < capacity; index++) {
			destination[index] = eeprom->data[
				(eeprom->pointer + index) & (SPIKE2_I2C_EEPROM_SIZE - 1u)];
		}
		eeprom->pointer = (uint16_t)(
			(eeprom->pointer + capacity) & (SPIKE2_I2C_EEPROM_SIZE - 1u));
		log_eeprom_bytes(
			i2c, slave, "READ", address, destination, capacity);
		return capacity;
	}

	uint8_t reg = i2c->register_pointer[slave];
	size_t count = capacity;
	if ((size_t)reg + count > SPIKE2_I2C_REGISTER_COUNT)
		count = SPIKE2_I2C_REGISTER_COUNT - reg;
	memcpy(destination, &i2c->register_file[slave][reg], count);
	if ((size_t)reg + count <= SPIKE2_I2C_REGISTER_COUNT - 1u)
		i2c->register_pointer[slave] = (uint8_t)(reg + count);
	else
		i2c->register_pointer[slave] = 0xff;
	return count;
}

void spike2_i2c_init(
	spike2_i2c_t *i2c, const spike2_i2c_persistence_t *persistence)
{
	if (!i2c)
		return;
	memset(i2c, 0, sizeof(*i2c));
	i2c->log_nodebus_cached = -1;
	if (persistence)
		i2c->persistence = *persistence;
	i2c->eeprom[0].slave = 0x50;
	i2c->eeprom[1].slave = 0x57;
	for (size_t index = 0; index < SPIKE2_I2C_EEPROM_COUNT; index++)
		memset(i2c->eeprom[index].data, 0xff, SPIKE2_I2C_EEPROM_SIZE);
	spike2_i2c_reset(i2c);
}

void spike2_i2c_reset(spike2_i2c_t *i2c)
{
	if (!i2c)
		return;
	i2c->selected_slave = 0;
	memset(i2c->register_file, 0, sizeof(i2c->register_file));
	memset(i2c->register_pointer, 0, sizeof(i2c->register_pointer));
	for (size_t index = 0; index < SPIKE2_I2C_EEPROM_COUNT; index++)
		i2c->eeprom[index].pointer = 0;
	i2c->ioctl_count = 0;
	i2c->transaction_count = 0;
}

spike2_i2c_status_t spike2_i2c_load(spike2_i2c_t *i2c)
{
	if (!i2c)
		return SPIKE2_I2C_INVALID_ARGUMENT;
	for (size_t index = 0; index < SPIKE2_I2C_EEPROM_COUNT; index++) {
		spike2_i2c_eeprom_t *eeprom = &i2c->eeprom[index];
		memset(eeprom->data, 0xff, sizeof(eeprom->data));
		eeprom->pointer = 0;
		eeprom->dirty = 0;
		if (i2c->persistence.load) {
			size_t loaded_length = 0;
			int result = i2c->persistence.load(
				i2c->persistence.user,
				eeprom->slave,
				eeprom->data,
				sizeof(eeprom->data),
				&loaded_length);
			if (result != 0 || loaded_length > sizeof(eeprom->data)) {
				memset(eeprom->data, 0xff, sizeof(eeprom->data));
				return SPIKE2_I2C_PERSISTENCE_ERROR;
			}
		}
	}
	return SPIKE2_I2C_OK;
}

spike2_i2c_status_t spike2_i2c_save(spike2_i2c_t *i2c)
{
	if (!i2c)
		return SPIKE2_I2C_INVALID_ARGUMENT;
	for (size_t index = 0; index < SPIKE2_I2C_EEPROM_COUNT; index++) {
		spike2_i2c_eeprom_t *eeprom = &i2c->eeprom[index];
		if (!eeprom->dirty)
			continue;
		if (!i2c->persistence.save)
			continue;
		if (i2c->persistence.save(
			i2c->persistence.user,
			eeprom->slave,
			eeprom->data,
			sizeof(eeprom->data)) != 0)
			return SPIKE2_I2C_PERSISTENCE_ERROR;
		eeprom->dirty = 0;
	}
	return SPIKE2_I2C_OK;
}

int spike2_i2c_read(
	spike2_i2c_t *i2c, uint8_t *destination, size_t capacity)
{
	if (!i2c || (capacity && !destination))
		return SPIKE2_I2C_INVALID_ARGUMENT;
	if (capacity > SPIKE2_I2C_MAX_TRANSFER_SIZE)
		return SPIKE2_I2C_LIMIT_EXCEEDED;
	size_t count = spike_i2c_read_slave(
		i2c, i2c->selected_slave, destination, capacity);
	i2c->transaction_count++;
	return (int)count;
}

int spike2_i2c_write(
	spike2_i2c_t *i2c, const uint8_t *source, size_t length)
{
	if (!i2c || (length && !source))
		return SPIKE2_I2C_INVALID_ARGUMENT;
	if (length > SPIKE2_I2C_MAX_TRANSFER_SIZE)
		return SPIKE2_I2C_LIMIT_EXCEEDED;
	(void)spike_i2c_write_slave(i2c, i2c->selected_slave, source, length);
	if (i2c->persistence.flush_on_write &&
	    spike2_i2c_save(i2c) != SPIKE2_I2C_OK)
		return SPIKE2_I2C_PERSISTENCE_ERROR;
	i2c->transaction_count++;
	return (int)length;
}

int spike_i2c_dispatch(
	spike2_i2c_t *i2c,
	uint32_t request,
	uint64_t argument,
	const spike2_i2c_guest_memory_t *memory,
	const spike_i2c_transport_t *transport)
{
	if (!i2c || !transport || !transport->rdwr || !transport->smbus)
		return SPIKE2_I2C_INVALID_ARGUMENT;
	i2c->ioctl_count++;
	if (request == SPIKE2_I2C_SLAVE ||
	    request == SPIKE2_I2C_SLAVE_FORCE) {
		i2c->selected_slave = (uint8_t)(argument & 0x7fu);
		if (eeprom_logging_enabled(i2c))
			SHIM_LOG(
				"I2C ioctl SET_SLAVE addr=0x%02llx\n",
				(unsigned long long)argument);
		return SPIKE2_I2C_OK;
	}
	if (request == SPIKE2_I2C_RDWR) {
		int result = transport->rdwr(i2c, argument, memory);
		if (result >= 0 && i2c->ioctl_count <= 10u &&
		    eeprom_logging_enabled(i2c)) {
			SHIM_LOG(
				"I2C ioctl RDWR (transfer #%u, %u msgs)\n",
				i2c->ioctl_count, (unsigned)result);
		}
		return result;
	}
	if (request == SPIKE2_I2C_SMBUS)
		return transport->smbus(i2c, argument, memory);
	if (i2c_trace_enabled())
		kiki_run_log_fprintf(stderr, "shim_game.log",
		        "[i2c] ioctl request=0x%08x FALLBACK to success "
		        "(unsupported compatibility request)\n",
		        request);
	return SPIKE2_I2C_OK;
}
