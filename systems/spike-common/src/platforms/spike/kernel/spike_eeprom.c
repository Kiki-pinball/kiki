#include "platforms/spike/kernel/spike_eeprom.h"
#include "platforms/spike/kernel/spike_i2c_bus.h"
#include "host/run_log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static spike2_i2c_eeprom_t *profile_eeprom(
	spike2_i2c_t *i2c, uint8_t slave)
{
	if (!i2c)
		return NULL;
	for (size_t index = 0; index < SPIKE2_I2C_EEPROM_COUNT; index++)
		if (i2c->eeprom[index].slave == slave)
			return &i2c->eeprom[index];
	return NULL;
}

static int marker_checksum(
	const machine_eeprom_marker_repair_t *repair,
	const uint8_t *marker,
	uint16_t *checksum)
{
	if (!repair || !marker || !checksum ||
	    repair->checksum_kind !=
	        MACHINE_EEPROM_MARKER_CHECKSUM16_LE_ONES_COMPLEMENT_BYTES)
		return -1;
	uint32_t sum = 0;
	for (uint8_t index = 0; index < repair->payload_len; index++)
		sum += marker[index];
	*checksum = (uint16_t)(0xffffu - sum);
	return 0;
}

size_t spike_repair_eeprom_markers(
	const machine_profile_t *profile, struct spike2_i2c *i2c)
{
	if (!profile || !i2c || !profile->eeprom_marker_repairs)
		return 0;
	spike2_i2c_t *device = (spike2_i2c_t *)i2c;
	size_t repaired_count = 0;
	for (size_t index = 0; index < profile->eeprom_marker_repair_count;
	     index++) {
		const machine_eeprom_marker_repair_t *repair =
			&profile->eeprom_marker_repairs[index];
		spike2_i2c_eeprom_t *eeprom =
			profile_eeprom(device, repair->slave);
		if (!eeprom || repair->payload_len == 0 ||
		    repair->state_index >= repair->payload_len ||
		    repair->checksum_index < repair->payload_len ||
		    (size_t)repair->offset + repair->payload_len >
		        SPIKE2_I2C_EEPROM_SIZE ||
		    (size_t)repair->offset + repair->checksum_index + 2u >
		        SPIKE2_I2C_EEPROM_SIZE)
			continue;

		uint8_t *marker = eeprom->data + repair->offset;
		uint8_t *stored_bytes = marker + repair->checksum_index;
		uint16_t expected = 0;
		uint16_t stored = (uint16_t)stored_bytes[0] |
		                  ((uint16_t)stored_bytes[1] << 8);
		if (marker[repair->state_index] != repair->incomplete_state ||
		    marker_checksum(repair, marker, &expected) != 0 ||
		    stored != expected)
			continue;

		uint8_t before_state = marker[repair->state_index];
		marker[repair->state_index] = repair->complete_state;
		if (marker_checksum(repair, marker, &expected) != 0) {
			marker[repair->state_index] = repair->incomplete_state;
			continue;
		}
		stored_bytes[0] = (uint8_t)expected;
		stored_bytes[1] = (uint8_t)(expected >> 8);
		eeprom->dirty = 1;
		repaired_count++;
		if (getenv("KIKI_LOG_NODEBUS"))
			kiki_run_log_fprintf(
				stderr, "shim_game.log",
				"[eeprom_%02x] repaired marker %s @0x%04x "
				"state %u->%u checksum %04x->%04x\n",
				(unsigned)repair->slave,
				repair->tag ? repair->tag : "unnamed",
				(unsigned)repair->offset,
				(unsigned)before_state,
				(unsigned)marker[repair->state_index],
				(unsigned)stored, (unsigned)expected);
	}
	return repaired_count;
}
