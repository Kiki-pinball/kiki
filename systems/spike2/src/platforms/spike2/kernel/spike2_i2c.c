#include "platforms/spike/kernel/spike_i2c_bus.h"

#include <string.h>

static int guest_range_is_valid(uint64_t address, size_t length)
{
	if (address > UINT32_MAX)
		return 0;
	if (length == 0)
		return 1;
	if (address == 0)
		return 0;
	return (uint64_t)length <= (uint64_t)UINT32_MAX + 1u - address;
}

static int read_guest(
	const spike2_i2c_guest_memory_t *memory,
	uint64_t address,
	void *destination,
	size_t length)
{
	if (!memory || !memory->read || !destination ||
	    !guest_range_is_valid(address, length))
		return SPIKE2_I2C_GUEST_MEMORY_ERROR;
	return memory->read(memory->user, address, destination, length) == 0
		? SPIKE2_I2C_OK : SPIKE2_I2C_GUEST_MEMORY_ERROR;
}

static int write_guest(
	const spike2_i2c_guest_memory_t *memory,
	uint64_t address,
	const void *source,
	size_t length)
{
	if (!memory || !memory->write || !source ||
	    !guest_range_is_valid(address, length))
		return SPIKE2_I2C_GUEST_MEMORY_ERROR;
	return memory->write(memory->user, address, source, length) == 0
		? SPIKE2_I2C_OK : SPIKE2_I2C_GUEST_MEMORY_ERROR;
}

spike2_i2c_status_t spike2_i2c_decode_message32(
	const uint8_t *encoded,
	size_t encoded_length,
	spike2_i2c_message32_t *message)
{
	if (!encoded || !message ||
	    encoded_length != SPIKE2_I2C_ARM32_MESSAGE_SIZE)
		return SPIKE2_I2C_INVALID_ARGUMENT;
	message->address = spike_i2c_u16_le(encoded + 0);
	message->flags = spike_i2c_u16_le(encoded + 2);
	message->length = spike_i2c_u16_le(encoded + 4);
	message->buffer = spike_i2c_u32_le(encoded + 8);
	return SPIKE2_I2C_OK;
}

/* Validate every ARM32 descriptor before the first bus mutation. */
static int ioctl_rdwr(
	spike2_i2c_t *i2c,
	uint64_t argument,
	const spike2_i2c_guest_memory_t *memory)
{
	uint8_t encoded_rdwr[SPIKE2_I2C_ARM32_RDWR_SIZE];
	spike2_i2c_message32_t messages[SPIKE2_I2C_RDWR_MAX_MESSAGES];
	uint8_t transfer[SPIKE2_I2C_MAX_TRANSFER_SIZE];
	int result = read_guest(
		memory, argument, encoded_rdwr, sizeof(encoded_rdwr));
	if (result != SPIKE2_I2C_OK)
		return result;
	uint32_t messages_address = spike_i2c_u32_le(encoded_rdwr + 0);
	uint32_t message_count = spike_i2c_u32_le(encoded_rdwr + 4);
	if (message_count > SPIKE2_I2C_RDWR_MAX_MESSAGES)
		return SPIKE2_I2C_LIMIT_EXCEEDED;
	if (message_count && messages_address == 0)
		return SPIKE2_I2C_GUEST_MEMORY_ERROR;
	if ((uint64_t)messages_address +
	    (uint64_t)message_count * SPIKE2_I2C_ARM32_MESSAGE_SIZE >
	    (uint64_t)UINT32_MAX + 1u)
		return SPIKE2_I2C_GUEST_MEMORY_ERROR;

	/* Validate every descriptor before mutating bus or guest state. */
	for (uint32_t index = 0; index < message_count; index++) {
		uint8_t encoded_message[SPIKE2_I2C_ARM32_MESSAGE_SIZE];
		uint64_t message_address = messages_address +
			(uint64_t)index * SPIKE2_I2C_ARM32_MESSAGE_SIZE;
		result = read_guest(
			memory, message_address,
			encoded_message, sizeof(encoded_message));
		if (result != SPIKE2_I2C_OK)
			return result;
		if (spike2_i2c_decode_message32(
			encoded_message, sizeof(encoded_message), &messages[index]) !=
		    SPIKE2_I2C_OK)
			return SPIKE2_I2C_INVALID_ARGUMENT;
		if (messages[index].length > SPIKE2_I2C_MAX_TRANSFER_SIZE)
			return SPIKE2_I2C_LIMIT_EXCEEDED;
		if (!guest_range_is_valid(
			messages[index].buffer, messages[index].length))
			return SPIKE2_I2C_GUEST_MEMORY_ERROR;
	}

	for (uint32_t index = 0; index < message_count; index++) {
		spike2_i2c_message32_t *message = &messages[index];
		uint8_t slave = (uint8_t)(message->address & 0x7fu);
		if (message->flags & SPIKE2_I2C_M_RD) {
			size_t count = spike_i2c_read_slave(
				i2c, slave, transfer, message->length);
			if (count) {
				result = write_guest(
					memory, message->buffer, transfer, count);
				if (result != SPIKE2_I2C_OK)
					return result;
			}
		} else {
			if (message->length) {
				result = read_guest(
					memory, message->buffer,
					transfer, message->length);
				if (result != SPIKE2_I2C_OK)
					return result;
			}
			(void)spike_i2c_write_slave(
				i2c, slave, transfer, message->length);
			if (i2c->persistence.flush_on_write &&
			    spike2_i2c_save(i2c) != SPIKE2_I2C_OK)
				return SPIKE2_I2C_PERSISTENCE_ERROR;
		}
	}
	i2c->transaction_count++;
	return (int)message_count;
}

static int ioctl_smbus(
	spike2_i2c_t *i2c,
	uint64_t argument,
	const spike2_i2c_guest_memory_t *memory)
{
	uint8_t encoded[SPIKE2_I2C_ARM32_SMBUS_SIZE];
	uint8_t data[1u + SPIKE2_I2C_SMBUS_BLOCK_MAX] = {0};
	int result = read_guest(memory, argument, encoded, sizeof(encoded));
	if (result != SPIKE2_I2C_OK)
		return result;
	uint8_t read_write = encoded[0];
	uint8_t command = encoded[1];
	uint32_t size = spike_i2c_u32_le(encoded + 4);
	uint32_t data_address = spike_i2c_u32_le(encoded + 8);
	uint8_t slave = i2c->selected_slave & 0x7fu;
	int should_flush = 0;
	if (size == SPIKE2_I2C_SMBUS_QUICK) {
		i2c->transaction_count++;
		return SPIKE2_I2C_OK;
	}
	if (data_address == 0) {
		i2c->transaction_count++;
		return SPIKE2_I2C_OK;
	}

	if (size == SPIKE2_I2C_SMBUS_BYTE) {
		if (read_write == SPIKE2_I2C_SMBUS_READ) {
			(void)spike_i2c_read_slave(i2c, slave, data, 1);
			result = write_guest(memory, data_address, data, 1);
		} else {
			(void)spike_i2c_write_slave(i2c, slave, &command, 1);
			result = SPIKE2_I2C_OK;
			should_flush = 1;
		}
	} else if (size == SPIKE2_I2C_SMBUS_BYTE_DATA) {
		if (read_write == SPIKE2_I2C_SMBUS_READ) {
			(void)spike_i2c_write_slave(i2c, slave, &command, 1);
			(void)spike_i2c_read_slave(i2c, slave, data, 1);
			result = write_guest(memory, data_address, data, 1);
		} else {
			result = read_guest(memory, data_address, data + 1, 1);
			if (result == SPIKE2_I2C_OK) {
				data[0] = command;
				(void)spike_i2c_write_slave(i2c, slave, data, 2);
				should_flush = 1;
			}
		}
	} else if (size == SPIKE2_I2C_SMBUS_WORD_DATA) {
		if (read_write == SPIKE2_I2C_SMBUS_READ) {
			(void)spike_i2c_write_slave(i2c, slave, &command, 1);
			(void)spike_i2c_read_slave(i2c, slave, data, 2);
			result = write_guest(memory, data_address, data, 2);
		} else {
			result = read_guest(memory, data_address, data + 1, 2);
			if (result == SPIKE2_I2C_OK) {
				data[0] = command;
				(void)spike_i2c_write_slave(i2c, slave, data, 3);
				should_flush = 1;
			}
		}
	} else if (size == SPIKE2_I2C_SMBUS_BLOCK_DATA ||
	           size == SPIKE2_I2C_SMBUS_I2C_BLOCK_BROKEN ||
	           size == SPIKE2_I2C_SMBUS_I2C_BLOCK_DATA) {
		result = read_guest(memory, data_address, data, 1);
		if (result != SPIKE2_I2C_OK)
			return result;
		uint8_t block_length = data[0];
		if (block_length > SPIKE2_I2C_SMBUS_BLOCK_MAX)
			block_length = SPIKE2_I2C_SMBUS_BLOCK_MAX;
		if (read_write == SPIKE2_I2C_SMBUS_READ) {
			(void)spike_i2c_write_slave(i2c, slave, &command, 1);
			size_t count = spike_i2c_read_slave(
				i2c, slave, data + 1, block_length);
			result = count
				? write_guest(
					memory, (uint64_t)data_address + 1u,
					data + 1, count)
				: SPIKE2_I2C_OK;
		} else {
			result = read_guest(
				memory, (uint64_t)data_address + 1u,
				data + 1, block_length);
			if (result == SPIKE2_I2C_OK) {
				uint8_t transfer[1u + SPIKE2_I2C_SMBUS_BLOCK_MAX];
				transfer[0] = command;
				memcpy(transfer + 1, data + 1, block_length);
				(void)spike_i2c_write_slave(
					i2c, slave, transfer, (size_t)block_length + 1u);
				should_flush = 1;
			}
		}
	}
	if (result != SPIKE2_I2C_OK)
		return result;
	if (should_flush && i2c->persistence.flush_on_write &&
	    spike2_i2c_save(i2c) != SPIKE2_I2C_OK)
		return SPIKE2_I2C_PERSISTENCE_ERROR;
	i2c->transaction_count++;
	return SPIKE2_I2C_OK;
}

int spike2_i2c_ioctl(
	spike2_i2c_t *i2c,
	uint32_t request,
	uint64_t argument,
	const spike2_i2c_guest_memory_t *memory)
{
	static const spike_i2c_transport_t transport = {ioctl_rdwr, ioctl_smbus};
	return spike_i2c_dispatch(i2c, request, argument, memory, &transport);
}
