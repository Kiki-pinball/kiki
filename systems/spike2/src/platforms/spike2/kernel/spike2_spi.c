#include "platforms/spike2/kernel/spike2_spi.h"

#include "host/run_log.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int spi_logging_enabled(void)
{
	static int cached = -1;
	if (cached < 0) {
		const char *value = getenv("KIKI_LOG_NODEBUS");
		cached = value && value[0] && value[0] != '0';
	}
	return cached;
}

static void log_spi_transfer(
	spike2_spi_t *spi, const uint8_t *tx, const uint8_t *rx, size_t length)
{
	uint8_t command = length ? tx[length - 1u] : 0u;
	uint64_t command_count = ++spi->command_counts[command];
	int first_command = command_count == 1u;
	int sampled = spi->transfer_count <= 20u ||
	              (spi->transfer_count % 1000u) == 0u;
	if (!spi_logging_enabled() || (!first_command && !sampled))
		return;
	char line[256];
	int written = snprintf(
		line, sizeof(line), "SPI #%" PRIu64 " cmd=0x%02x  TX:",
		spi->transfer_count, command);
	for (size_t index = 0;
	     index < length && index < 16u && written < (int)sizeof(line);
	     index++)
		written += snprintf(
			line + written, sizeof(line) - (size_t)written,
			" %02x", tx[index]);
	if (written < (int)sizeof(line))
		written += snprintf(
			line + written, sizeof(line) - (size_t)written, "  RX:");
	for (size_t index = 0;
	     index < length && index < 16u && written < (int)sizeof(line);
	     index++)
		written += snprintf(
			line + written, sizeof(line) - (size_t)written,
			" %02x", rx[index]);
	if (first_command && written < (int)sizeof(line))
		written += snprintf(
			line + written, sizeof(line) - (size_t)written,
			"  [FIRST]");
	if (written < (int)sizeof(line))
		(void)snprintf(
			line + written, sizeof(line) - (size_t)written, "\n");
	line[sizeof(line) - 1u] = '\0';
	(void)kiki_run_log_printf("spi.log", "%s", line);
}

static uint16_t read_u16_le(const uint8_t *bytes)
{
	return (uint16_t)bytes[0] | (uint16_t)((uint16_t)bytes[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *bytes)
{
	return (uint32_t)bytes[0] |
	       ((uint32_t)bytes[1] << 8) |
	       ((uint32_t)bytes[2] << 16) |
	       ((uint32_t)bytes[3] << 24);
}

static uint64_t read_u64_le(const uint8_t *bytes)
{
	return (uint64_t)read_u32_le(bytes) |
	       ((uint64_t)read_u32_le(bytes + 4) << 32);
}

void spike2_spi_init(spike2_spi_t *spi)
{
	if (spi)
		memset(spi, 0, sizeof(*spi));
}

void spike2_spi_reset(spike2_spi_t *spi)
{
	if (!spi)
		return;
	void *input_user = spi->input_user;
	spike2_spi_fill_inputs_fn fill_inputs = spi->fill_inputs;
	memset(spi, 0, sizeof(*spi));
	spi->input_user = input_user;
	spi->fill_inputs = fill_inputs;
}

void spike2_spi_set_input_source(
	spike2_spi_t *spi, void *user, spike2_spi_fill_inputs_fn fill_inputs)
{
	if (!spi)
		return;
	spi->input_user = user;
	spi->fill_inputs = fill_inputs;
}

void spike2_spi_set_mode(spike2_spi_t *spi, uint8_t mode)
{
	if (!spi)
		return;
	spi->mode = mode;
	spi->mode_is_set = 1;
}

void spike2_spi_set_max_speed_hz(spike2_spi_t *spi, uint32_t speed_hz)
{
	if (!spi)
		return;
	spi->max_speed_hz = speed_hz;
	spi->max_speed_is_set = 1;
}

spike2_spi_status_t spike2_spi_decode_transfer32(
	const uint8_t *encoded,
	size_t encoded_length,
	spike2_spi_transfer32_t *transfer)
{
	if (!encoded || !transfer ||
	    encoded_length != SPIKE2_SPI_ARM32_TRANSFER_SIZE)
		return SPIKE2_SPI_INVALID_ARGUMENT;

	transfer->tx_buffer = read_u64_le(encoded + 0);
	transfer->rx_buffer = read_u64_le(encoded + 8);
	transfer->length = read_u32_le(encoded + 16);
	transfer->speed_hz = read_u32_le(encoded + 20);
	transfer->delay_usecs = read_u16_le(encoded + 24);
	transfer->bits_per_word = encoded[26];
	transfer->cs_change = encoded[27];
	transfer->reserved = read_u32_le(encoded + 28);
	return SPIKE2_SPI_OK;
}

int spike2_spi_transfer(
	spike2_spi_t *spi,
	const spike2_spi_transfer32_t *transfer,
	const spike2_spi_guest_memory_t *memory)
{
	uint8_t tx[SPIKE2_SPI_TRANSFER_LENGTH];
	uint8_t inputs[16];

	if (!spi || !transfer || !memory || !memory->read || !memory->write)
		return SPIKE2_SPI_INVALID_ARGUMENT;
	if (transfer->length != SPIKE2_SPI_TRANSFER_LENGTH)
		return SPIKE2_SPI_INVALID_TRANSFER_LENGTH;
	if (transfer->tx_buffer == 0 || transfer->rx_buffer == 0)
		return SPIKE2_SPI_INVALID_TRANSFER_POINTER;

	/* Read first so an invalid TX range cannot partially mutate guest RX. */
	if (memory->read(memory->user, transfer->tx_buffer, tx, sizeof(tx)) != 0)
		return SPIKE2_SPI_GUEST_MEMORY_ERROR;
	memset(inputs, 0xff, sizeof(inputs));
	if (spi->fill_inputs)
		spi->fill_inputs(spi->input_user, 0, inputs);
	if (memory->write(memory->user, transfer->rx_buffer,
	                  inputs, SPIKE2_SPI_TRANSFER_LENGTH) != 0)
		return SPIKE2_SPI_GUEST_MEMORY_ERROR;

	spi->last_transfer = *transfer;
	memcpy(spi->last_tx, tx, sizeof(tx));
	spi->last_transfer_is_set = 1;
	spi->transfer_count++;
	log_spi_transfer(spi, tx, inputs, SPIKE2_SPI_TRANSFER_LENGTH);
	return (int)SPIKE2_SPI_TRANSFER_LENGTH;
}

int spike2_spi_ioctl(
	spike2_spi_t *spi,
	uint32_t request,
	uint64_t argument,
	const spike2_spi_guest_memory_t *memory)
{
	if (!spi || !memory || !memory->read)
		return SPIKE2_SPI_INVALID_ARGUMENT;

	if (request == SPIKE2_SPI_IOC_WR_MODE) {
		uint8_t mode;
		if (memory->read(memory->user, argument, &mode, sizeof(mode)) != 0)
			return SPIKE2_SPI_GUEST_MEMORY_ERROR;
		spike2_spi_set_mode(spi, mode);
		return SPIKE2_SPI_OK;
	}
	if (request == SPIKE2_SPI_IOC_WR_MAX_SPEED_HZ) {
		uint8_t encoded_speed[4];
		if (memory->read(memory->user, argument, encoded_speed,
		                 sizeof(encoded_speed)) != 0)
			return SPIKE2_SPI_GUEST_MEMORY_ERROR;
		spike2_spi_set_max_speed_hz(spi, read_u32_le(encoded_speed));
		return SPIKE2_SPI_OK;
	}
	if (request == SPIKE2_SPI_IOC_MESSAGE_1) {
		uint8_t encoded_transfer[SPIKE2_SPI_ARM32_TRANSFER_SIZE];
		spike2_spi_transfer32_t transfer;
		spike2_spi_status_t decode_status;
		if (!memory->write)
			return SPIKE2_SPI_INVALID_ARGUMENT;
		if (memory->read(memory->user, argument, encoded_transfer,
		                 sizeof(encoded_transfer)) != 0)
			return SPIKE2_SPI_GUEST_MEMORY_ERROR;
		decode_status = spike2_spi_decode_transfer32(
			encoded_transfer, sizeof(encoded_transfer), &transfer);
		if (decode_status != SPIKE2_SPI_OK)
			return decode_status;
		return spike2_spi_transfer(spi, &transfer, memory);
	}
	return SPIKE2_SPI_UNSUPPORTED_REQUEST;
}
