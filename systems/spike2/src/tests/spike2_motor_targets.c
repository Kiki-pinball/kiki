/* Exercise the actual UART, scanned switches and host output ring without
 * booting a guest. Each game's motor and diverter have the same board address. */
#include "api/kiki_runtime_internal.h"
#include "games/spike2/JOHN_WICK_LE/1.02.0/machine_profile.h"
#include "games/spike2/STAR_WARS_LE/1.31.0/machine_profile.h"

#include <stdio.h>

#define CHECK(c) do { if (!(c)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; \
} } while (0)

static kiki_runtime_t star_wars, john_wick;
static kiki_runtime_t *machine;

static int send_frame(uint8_t *frame, size_t length)
{
	uint8_t checksum = 0;
	for (size_t i = 0; i < length - 2; ++i)
		checksum -= frame[i];
	frame[length - 2] = checksum;
	return spike2_uart_write(&machine->uart, frame, length) == length;
}

static int move_to(uint8_t bit, uint8_t option)
{
	uint8_t go[12] = {0x89, 9, 0x55, 0, 0x40 | bit, 0, 100, 0x10, 0x27, option};
	return send_frame(go, sizeof(go));
}

static int position(const char *id, int closed)
{
	uint8_t scan[SPIKE2_INPUT_BYTES_PER_CHANNEL];
	if (spike2_input_set_switch_id(&machine->inputs, id, closed) != 0)
		return 0;
	spike2_input_fill_node(&machine->inputs, 9, scan);
	return 1;
}

static int drive(int expected)
{
	kiki_output_event_t events[2];
	return kiki_output_ring_poll(&machine->outputs, events, 2) == 1 &&
		events[0].kind == KIKI_OUTPUT_MOTOR && events[0].manual_id == 1 &&
		(int32_t)events[0].value == expected;
}

static int star_wars_fork_ramp(void)
{
	machine = &star_wars;
	machine->profile = &star_wars_le_1_31_0_profile;
	CHECK(runtime_initialize_spike2_devices(machine, 0));
	uint8_t configure[24] = {0x89, 0x15, 0x51, 0};
	configure[10] = 0x80 | 56;
	configure[11] = 57;
	configure[12] = 58;
	CHECK(send_frame(configure, sizeof(configure)));
	CHECK(position("61", 1));
	CHECK(move_to(5, 2)); /* Already home. */
	CHECK(move_to(8, 2)); /* Unrelated switch. */
	CHECK(kiki_output_ring_pending(&machine->outputs) == 0);
	CHECK(move_to(6, 2));
	CHECK(drive(1));
	CHECK(position("61", 0));
	spike2_uart_motor_tick(&machine->uart, 100);
	CHECK(kiki_output_ring_pending(&machine->outputs) == 0);
	CHECK(position("62", 1));
	spike2_uart_motor_tick(&machine->uart, 1000);
	CHECK(drive(0));
	CHECK(move_to(5, 6));
	CHECK(drive(-1));
	CHECK(position("62", 0));
	CHECK(position("61", 1));
	spike2_uart_motor_tick(&machine->uart, 2000);
	CHECK(drive(0));
	CHECK(move_to(7, 6));
	CHECK(drive(-1));
	CHECK(position("61", 0));
	CHECK(position("63", 1));
	spike2_uart_motor_tick(&machine->uart, 3000);
	CHECK(drive(0));
	/* The node stops a stalled motor even if the table never trips the target. */
	CHECK(move_to(5, 2));
	CHECK(drive(1));
	spike2_uart_motor_tick(&machine->uart, 3100);
	spike2_uart_motor_tick(&machine->uart, 13101);
	CHECK(drive(0));
	kiki_runtime_spike2_feedback_destroy(&machine->driver_feedback);
	return 0;
}

static int john_wick_car(void)
{
	/* Boot frames as the game sends them: home 9-SW-4 (45), away 9-SW-3 (44). */
	uint8_t configure[] = {0x89, 0x15, 0x51, 0x00, 0x44, 0x43, 0x0f, 0, 0, 0,
		0xd0, 0x51, 0x52, 0, 0, 0x80, 0, 0, 0, 0, 0, 0, 0x88, 0};
	uint8_t home[] = {0x89, 0x07, 0x53, 0x00, 0xfa, 0x14, 0x00, 0x0a, 0x05, 0};
	uint8_t away[] = {0x89, 0x07, 0x54, 0x00, 0xfa, 0x14, 0x00, 0x0a, 0x04, 0};
	machine = &john_wick;
	machine->profile = &john_wick_le_1_02_0_profile;
	CHECK(runtime_initialize_spike2_devices(machine, 0));
	CHECK(position("45", 1));
	CHECK(send_frame(configure, sizeof(configure)));
	CHECK(send_frame(home, sizeof(home))); /* Already home. */
	CHECK(kiki_output_ring_pending(&machine->outputs) == 0);
	CHECK(send_frame(away, sizeof(away)));
	CHECK(drive(1));
	CHECK(position("45", 0));
	spike2_uart_motor_tick(&machine->uart, 100);
	CHECK(kiki_output_ring_pending(&machine->outputs) == 0);
	CHECK(position("44", 1));
	spike2_uart_motor_tick(&machine->uart, 600);
	CHECK(drive(0));
	CHECK(send_frame(home, sizeof(home)));
	CHECK(drive(-1));
	CHECK(position("44", 0));
	CHECK(position("45", 1));
	spike2_uart_motor_tick(&machine->uart, 1200);
	CHECK(drive(0));
	kiki_runtime_spike2_feedback_destroy(&machine->driver_feedback);
	return 0;
}

int main(void)
{
	if (star_wars_fork_ramp() || john_wick_car())
		return 1;
	puts("Switch-targeted motor: forward, reverse, wrap, stop and timeout passed");
	return 0;
}
