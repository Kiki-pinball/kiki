/* Exercise the actual UART, scanned switches and host output ring without
 * booting a guest. The motor and the diverter have the same board address. */
#include "api/kiki_runtime_internal.h"
#include "games/spike2/STAR_WARS_LE/1.31.0/machine_profile.h"

#include <stdio.h>

#define CHECK(c) do { if (!(c)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; \
} } while (0)

static kiki_runtime_t machine;

static int send_frame(uint8_t *frame, size_t length)
{
	uint8_t checksum = 0;
	for (size_t i = 0; i < length - 2; ++i)
		checksum -= frame[i];
	frame[length - 2] = checksum;
	return spike2_uart_write(&machine.uart, frame, length) == length;
}

static int move_to(uint8_t bit, uint8_t option)
{
	uint8_t go[12] = {0x89, 9, 0x55, 0, 0x40 | bit, 0, 100, 0x10, 0x27, option};
	return send_frame(go, sizeof(go));
}

static int position(const char *id, int closed)
{
	uint8_t scan[SPIKE2_INPUT_BYTES_PER_CHANNEL];
	if (spike2_input_set_switch_id(&machine.inputs, id, closed) != 0)
		return 0;
	spike2_input_fill_node(&machine.inputs, 9, scan);
	return 1;
}

static int drive(int expected)
{
	kiki_output_event_t events[2];
	return kiki_output_ring_poll(&machine.outputs, events, 2) == 1 &&
		events[0].kind == KIKI_OUTPUT_MOTOR && events[0].manual_id == 1 &&
		(int32_t)events[0].value == expected;
}

int main(void)
{
	machine.profile = &star_wars_le_1_31_0_profile;
	CHECK(runtime_initialize_spike2_devices(&machine, 0));
	uint8_t configure[24] = {0x89, 0x15, 0x51, 0};
	configure[10] = 0x80 | 56;
	configure[11] = 57;
	configure[12] = 58;
	CHECK(send_frame(configure, sizeof(configure)));
	CHECK(position("61", 1));
	CHECK(move_to(5, 2)); /* Already home. */
	CHECK(move_to(8, 2)); /* Unrelated switch. */
	CHECK(kiki_output_ring_pending(&machine.outputs) == 0);
	CHECK(move_to(6, 2));
	CHECK(drive(1));
	CHECK(position("61", 0));
	spike2_uart_motor_tick(&machine.uart, 100);
	CHECK(kiki_output_ring_pending(&machine.outputs) == 0);
	CHECK(position("62", 1));
	spike2_uart_motor_tick(&machine.uart, 1000);
	CHECK(drive(0));
	CHECK(move_to(5, 6));
	CHECK(drive(-1));
	CHECK(position("62", 0));
	CHECK(position("61", 1));
	spike2_uart_motor_tick(&machine.uart, 2000);
	CHECK(drive(0));
	CHECK(move_to(7, 6));
	CHECK(drive(-1));
	CHECK(position("61", 0));
	CHECK(position("63", 1));
	spike2_uart_motor_tick(&machine.uart, 3000);
	CHECK(drive(0));
	/* The node stops a stalled motor even if the table never trips the target. */
	CHECK(move_to(5, 2));
	CHECK(drive(1));
	spike2_uart_motor_tick(&machine.uart, 3100);
	spike2_uart_motor_tick(&machine.uart, 13101);
	CHECK(drive(0));
	kiki_runtime_spike2_feedback_destroy(&machine.driver_feedback);
	puts("Switch-targeted motor: forward, reverse, wrap, stop and timeout passed");
	return 0;
}
