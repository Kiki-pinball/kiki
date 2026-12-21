#ifndef KIKI_EMU_SPIKE2_I2C_H
#define KIKI_EMU_SPIKE2_I2C_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SPIKE2_I2C_SLAVE UINT32_C(0x0703)
#define SPIKE2_I2C_SLAVE_FORCE UINT32_C(0x0706)
#define SPIKE2_I2C_RDWR UINT32_C(0x0707)
#define SPIKE2_I2C_SMBUS UINT32_C(0x0720)

#define SPIKE2_I2C_M_RD UINT16_C(0x0001)

#define SPIKE2_I2C_SMBUS_WRITE 0u
#define SPIKE2_I2C_SMBUS_READ 1u
#define SPIKE2_I2C_SMBUS_QUICK UINT32_C(0)
#define SPIKE2_I2C_SMBUS_BYTE UINT32_C(1)
#define SPIKE2_I2C_SMBUS_BYTE_DATA UINT32_C(2)
#define SPIKE2_I2C_SMBUS_WORD_DATA UINT32_C(3)
#define SPIKE2_I2C_SMBUS_BLOCK_DATA UINT32_C(5)
#define SPIKE2_I2C_SMBUS_I2C_BLOCK_BROKEN UINT32_C(6)
#define SPIKE2_I2C_SMBUS_I2C_BLOCK_DATA UINT32_C(8)

#define SPIKE2_I2C_ARM32_RDWR_SIZE 8u
#define SPIKE2_I2C_ARM32_MESSAGE_SIZE 12u
#define SPIKE2_I2C_ARM32_SMBUS_SIZE 12u
#define SPIKE2_I2C_RDWR_MAX_MESSAGES 42u
#define SPIKE2_I2C_SMBUS_BLOCK_MAX 32u
#define SPIKE2_I2C_MAX_TRANSFER_SIZE 4096u
#define SPIKE2_I2C_REGISTER_SLAVES 128u
#define SPIKE2_I2C_REGISTER_COUNT 256u
#define SPIKE2_I2C_EEPROM_SIZE (32u * 1024u)
#define SPIKE2_I2C_EEPROM_COUNT 2u

typedef enum {
	SPIKE2_I2C_OK = 0,
	SPIKE2_I2C_INVALID_ARGUMENT = -1,
	SPIKE2_I2C_UNSUPPORTED_REQUEST = -2,
	SPIKE2_I2C_GUEST_MEMORY_ERROR = -3,
	SPIKE2_I2C_LIMIT_EXCEEDED = -4,
	SPIKE2_I2C_PERSISTENCE_ERROR = -5,
} spike2_i2c_status_t;

/* All guest pointers in the ARM32 Linux I2C UAPI are 32-bit. Callbacks return
 * zero only when the complete range was transferred. The portable device
 * never depends on Unicorn or treats a guest pointer as a native pointer. */
typedef int (*spike2_i2c_guest_read_fn)(
	void *user, uint64_t guest_address, void *destination, size_t length);
typedef int (*spike2_i2c_guest_write_fn)(
	void *user, uint64_t guest_address, const void *source, size_t length);

typedef struct {
	void *user;
	spike2_i2c_guest_read_fn read;
	spike2_i2c_guest_write_fn write;
} spike2_i2c_guest_memory_t;

/* Persistence callbacks transfer one complete 32-KiB EEPROM image. A load
 * callback may return fewer bytes through loaded_length; the remaining bytes
 * stay erased (0xff). Returning nonzero reports an I/O error. */
typedef int (*spike2_i2c_persistence_load_fn)(
	void *user,
	uint8_t slave,
	uint8_t *destination,
	size_t capacity,
	size_t *loaded_length);
typedef int (*spike2_i2c_persistence_save_fn)(
	void *user,
	uint8_t slave,
	const uint8_t *source,
	size_t length);

typedef struct {
	void *user;
	spike2_i2c_persistence_load_fn load;
	spike2_i2c_persistence_save_fn save;
	/* Reference EEPROMs durably flush every changed write. Set only when the
	 * callbacks own a real persistent state root; an in-memory/no-save model
	 * retains dirty state without turning ordinary guest writes into errors. */
	int flush_on_write;
} spike2_i2c_persistence_t;

typedef struct {
	uint16_t address;
	uint16_t flags;
	uint16_t length;
	uint32_t buffer;
} spike2_i2c_message32_t;

typedef struct {
	uint8_t slave;
	uint8_t data[SPIKE2_I2C_EEPROM_SIZE];
	uint16_t pointer;
	uint8_t dirty;
} spike2_i2c_eeprom_t;

/* One instance represents one emulated controller/open description. Keeping
 * selected_slave here prevents I2C_SLAVE state from leaking between runtimes.
 * A future implementation with multiple independent opens can use one instance
 * per open, or move the selected byte into its descriptor state. */
typedef struct spike2_i2c {
	spike2_i2c_persistence_t persistence;
	uint8_t selected_slave;
	uint8_t register_file[SPIKE2_I2C_REGISTER_SLAVES]
	                     [SPIKE2_I2C_REGISTER_COUNT];
	uint8_t register_pointer[SPIKE2_I2C_REGISTER_SLAVES];
	spike2_i2c_eeprom_t eeprom[SPIKE2_I2C_EEPROM_COUNT];
	/* QEMU's trace counter advances once per ioctl before request dispatch. */
	uint32_t ioctl_count;
	uint64_t transaction_count;
	/* Emit EEPROM and transfer diagnostics independent of the environment. */
	int reference_logging;
	/* Called once per non-EEPROM register write. Reset preserves the observer. */
	void *write_observer_user;
	void (*write_observer)(void *user, uint8_t slave,
		const uint8_t *bytes, size_t length);
	/* -1 = dynamic KIKI_LOG_NODEBUS lookup (standalone tests), 0/1 = cached. */
	int8_t log_nodebus_cached;
} spike2_i2c_t;

void spike2_i2c_init(
	spike2_i2c_t *i2c, const spike2_i2c_persistence_t *persistence);

/* Reset volatile controller/chip state while retaining EEPROM contents and
 * dirty state. EEPROM persistence is explicit through load/save. */
void spike2_i2c_reset(spike2_i2c_t *i2c);
spike2_i2c_status_t spike2_i2c_load(spike2_i2c_t *i2c);
spike2_i2c_status_t spike2_i2c_save(spike2_i2c_t *i2c);

/* Raw read/write use the slave most recently selected through I2C_SLAVE or
 * I2C_SLAVE_FORCE. Success returns a byte count; errors are negative statuses. */
int spike2_i2c_read(
	spike2_i2c_t *i2c, uint8_t *destination, size_t capacity);
int spike2_i2c_write(
	spike2_i2c_t *i2c, const uint8_t *source, size_t length);

spike2_i2c_status_t spike2_i2c_decode_message32(
	const uint8_t *encoded,
	size_t encoded_length,
	spike2_i2c_message32_t *message);

/* I2C_SLAVE/FORCE consume argument as the immediate slave address. I2C_RDWR
 * and I2C_SMBUS decode their exact little-endian ARM32 UAPI structures via
 * guest-memory callbacks. RDWR returns nmsgs on success, matching Linux. */
int spike2_i2c_ioctl(
	spike2_i2c_t *i2c,
	uint32_t request,
	uint64_t argument,
	const spike2_i2c_guest_memory_t *memory);

#ifdef __cplusplus
}
#endif

#endif
