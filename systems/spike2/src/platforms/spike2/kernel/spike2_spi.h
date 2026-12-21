#ifndef KIKI_EMU_SPIKE2_SPI_H
#define KIKI_EMU_SPIKE2_SPI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SPIKE2_SPI_IOC_WR_MODE UINT32_C(0x40016b01)
#define SPIKE2_SPI_IOC_WR_MAX_SPEED_HZ UINT32_C(0x40046b04)
#define SPIKE2_SPI_IOC_MESSAGE_1 UINT32_C(0x40206b00)

#define SPIKE2_SPI_ARM32_TRANSFER_SIZE 32u
#define SPIKE2_SPI_TRANSFER_LENGTH 8u

typedef enum {
	SPIKE2_SPI_OK = 0,
	SPIKE2_SPI_INVALID_ARGUMENT = -1,
	SPIKE2_SPI_UNSUPPORTED_REQUEST = -2,
	SPIKE2_SPI_GUEST_MEMORY_ERROR = -3,
	SPIKE2_SPI_INVALID_TRANSFER_LENGTH = -4,
	SPIKE2_SPI_INVALID_TRANSFER_POINTER = -5,
} spike2_spi_status_t;

/* Linux UAPI struct spi_ioc_transfer as encoded by the ARM32 guest. Pointer
 * slots remain __u64 in this ABI, so they must not be decoded as native host
 * pointers or truncated to uint32_t. The encoded structure is exactly 32
 * bytes; the fields below are its host-side, alignment-independent view. */
typedef struct {
	uint64_t tx_buffer;
	uint64_t rx_buffer;
	uint32_t length;
	uint32_t speed_hz;
	uint16_t delay_usecs;
	uint8_t bits_per_word;
	uint8_t cs_change;
	uint32_t reserved;
} spike2_spi_transfer32_t;

/* Callbacks return zero only when the entire requested range was transferred.
 * Guest addresses are kept 64-bit so the integration layer, rather than this
 * portable device, owns address-space validation and error translation. */
typedef int (*spike2_spi_guest_read_fn)(
	void *user, uint64_t guest_address, void *destination, size_t length);
typedef int (*spike2_spi_guest_write_fn)(
	void *user, uint64_t guest_address, const void *source, size_t length);
typedef void (*spike2_spi_fill_inputs_fn)(
	void *user, uint8_t node, uint8_t bytes[16]);

typedef struct {
	void *user;
	spike2_spi_guest_read_fn read;
	spike2_spi_guest_write_fn write;
} spike2_spi_guest_memory_t;

typedef struct spike2_spi {
	uint8_t mode;
	uint8_t mode_is_set;
	uint8_t max_speed_is_set;
	uint32_t max_speed_hz;
	spike2_spi_transfer32_t last_transfer;
	uint8_t last_tx[SPIKE2_SPI_TRANSFER_LENGTH];
	uint8_t last_transfer_is_set;
	uint64_t transfer_count;
	uint64_t command_counts[256];
	void *input_user;
	spike2_spi_fill_inputs_fn fill_inputs;
} spike2_spi_t;

void spike2_spi_init(spike2_spi_t *spi);
void spike2_spi_reset(spike2_spi_t *spi);
void spike2_spi_set_input_source(
	spike2_spi_t *spi, void *user, spike2_spi_fill_inputs_fn fill_inputs);

void spike2_spi_set_mode(spike2_spi_t *spi, uint8_t mode);
void spike2_spi_set_max_speed_hz(spike2_spi_t *spi, uint32_t speed_hz);

/* Decode one exact ARM32 guest spi_ioc_transfer without depending on compiler
 * layout or host endianness. */
spike2_spi_status_t spike2_spi_decode_transfer32(
	const uint8_t *encoded,
	size_t encoded_length,
	spike2_spi_transfer32_t *transfer);

/* Execute an already-decoded transfer. Godzilla uses one full-duplex 8-byte
 * transfer. Success returns 8, matching Linux SPI_IOC_MESSAGE(1); errors are a
 * negative spike2_spi_status_t. */
int spike2_spi_transfer(
	spike2_spi_t *spi,
	const spike2_spi_transfer32_t *transfer,
	const spike2_spi_guest_memory_t *memory);

/* Portable ioctl boundary for arm32_linux. WR_MODE and WR_MAX_SPEED_HZ read
 * their one- and four-byte little-endian arguments through memory->read.
 * MESSAGE_1 reads and decodes the exact 32-byte transfer structure, then uses
 * both callbacks for the guest TX/RX buffers. */
int spike2_spi_ioctl(
	spike2_spi_t *spi,
	uint32_t request,
	uint64_t argument,
	const spike2_spi_guest_memory_t *memory);

#ifdef __cplusplus
}
#endif

#endif
