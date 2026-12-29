/* Exercise the board and the host queues independently, without booting a ROM. */
#include "games/spike2/DUNGEONS_AND_DRAGONS_LE/1.11.0/machine_profile.h"
#include "games/spike2/JAWS_LE/1.02.0/machine_profile.h"
#include "games/spike2/JAWS_PRO/1.02.0/machine_profile.h"
#include "platforms/spike/kernel/nodebus_pin_output.h"

#include <stdio.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; \
} } while (0)

static nodebus_output_sink_t sink;
static kiki_coil_ring_t coils;
static uint64_t now;

static uint64_t clock_ms(void *user)
{
	(void)user;
	return now;
}

static int command(uint8_t slot, uint8_t opcode, const uint8_t *payload, size_t length)
{
	uint8_t frame[64] = {0};
	if (length > sizeof(frame) - 5) return 0;
	frame[0] = 0x80u | slot;
	frame[1] = (uint8_t)(length + 2);
	frame[2] = opcode;
	memcpy(frame + 3, payload, length);
	for (size_t i = 0; i < length + 3; ++i) frame[length + 3] -= frame[i];
	return nodebus_output_decode_request(&sink, frame, length + 5) >= 0;
}

static int startup_sweep(void)
{
	/* The two playfield boards test nine and seven outputs respectively. */
	for (uint8_t slot = 8; slot <= 9; ++slot) {
		nodebus_pin_clock_t *clock = &sink.pin_nodes[slot];
		CHECK(clock->node.driver.layout == NODEBUS_DRIVER_CONFIG_REPLACE_NOTIFICATIONS);
		for (uint8_t index = 0; index < 9; ++index) {
			if (slot == 9 && (index == 1 || index == 4)) continue;
			uint8_t test[9] = {index, 0xff, 1};
			CHECK(command(slot, 0x40, test, sizeof(test)));
			CHECK(clock->node.driver.rows[index].active.kick_ticks == 1);
			CHECK(nodebus_pin_output_prepare(&sink, slot, now + 3));
			CHECK(clock->pending_frames >= 2);
			for (unsigned tick = 0; clock->pending_frames; ++tick) {
				nodebus_pin_output_changes_t changes;
				CHECK(nodebus_pin_output_step(&sink, slot, &changes));
				uint16_t raw[9];
				CHECK(nodebus_pin_driver_outputs(&clock->node.driver, raw) & (1u << index));
				CHECK((raw[index] != 0) == (tick == 0));
				CHECK(!changes.count);
			}
			now += 3;
			CHECK(!kiki_coil_ring_pending(&sink.pin_events));
			CHECK(!kiki_coil_ring_pending(&coils));
		}
	}
	return 0;
}

static int real_drive(uint8_t slot, const uint8_t payload[9], unsigned manual_id)
{
	CHECK(command(slot, 0x40, payload, 9));
	kiki_coil_event_t events[4];
	now += 70;
	CHECK(nodebus_output_poll_reflex(&sink, events, 4, now) == 2);
	CHECK(events[0].manual_id == manual_id && events[0].value == payload[1] && !events[0].duration_ms);
	if (payload[4]) {
		CHECK(events[1].manual_id == manual_id && events[1].value == payload[4] + 1u);
		CHECK(command(slot, 0x4d, payload, 1));
		CHECK(nodebus_output_poll_reflex(&sink, &events[1], 1, ++now) == 1);
	}
	CHECK(events[1].manual_id == manual_id && !events[1].value);
	return 0;
}

static int overlapping_drives(void)
{
	const uint8_t test[14] = {1, 0xff, 1};
	const uint8_t short_drive[9] = {1, 0xfe, 1};
	const uint8_t hold[9] = {1, 0xff, 1, 0, 0x40, 100};
	kiki_coil_event_t events[4];

	/* A replacement before the first frame must not inherit the test tag. */
	CHECK(command(8, 0x40, test, sizeof(test)));
	CHECK(real_drive(8, short_drive, 1) == 0);

	/* A test replacing a real hold must still release that hold exactly once. */
	CHECK(command(8, 0x40, hold, sizeof(hold)));
	now += 3;
	CHECK(nodebus_output_poll_reflex(&sink, events, 4, now) == 2);
	CHECK(events[0].value == 255 && events[1].value == 65);
	CHECK(command(8, 0x40, test, sizeof(test)));
	now += 3;
	CHECK(nodebus_output_poll_reflex(&sink, events, 4, now) == 1);
	CHECK(events[0].manual_id == 1 && !events[0].value);

	/* A preset can have the very same waveform as a check. */
	const uint8_t preset[48] = {1, 0xff, 1};
	CHECK(command(8, 0x41, preset, sizeof(preset)));
	CHECK(command(8, 0x40, test, sizeof(test)));
	CHECK(command(8, 0x40, preset, 1));
	now += 3;
	CHECK(nodebus_output_poll_reflex(&sink, events, 4, now) == 2);
	CHECK(events[0].value == 255 && !events[1].value);
	return 0;
}

static int jaws_controls(void)
{
	/* Same firmware version, different board models. */
	const uint8_t test[9] = {1, 0xff, 1}, kick[9] = {1, 0xff, 2};
	kiki_coil_event_t event;
	now = 0;
	nodebus_output_sink_init(&sink, &jaws_le_1_02_0_profile, NULL, &coils);
	nodebus_output_sink_set_clock(&sink, clock_ms, NULL);
	CHECK(!nodebus_pin_output_owned(&sink, 8));
	CHECK(command(8, 0x40, test, sizeof(test)));
	CHECK(!kiki_coil_ring_pending(&coils));
	CHECK(command(8, 0x40, kick, sizeof(kick)));
	CHECK(kiki_coil_ring_poll(&coils, &event, 1) == 1 && event.manual_id == 260 && event.value);

	nodebus_output_sink_init(&sink, &jaws_pro_1_02_0_profile, NULL, &coils);
	nodebus_output_sink_set_clock(&sink, clock_ms, NULL);
	CHECK(nodebus_pin_output_owned(&sink, 8));
	CHECK(nodebus_output_receive_lighting(&sink, 1u << 8));
	CHECK(command(8, 0x40, test, sizeof(test)));
	now = 1003;
	CHECK(!nodebus_output_poll_reflex(&sink, &event, 1, now));
	CHECK(real_drive(8, kick, 1) == 0);
	return 0;
}

static int board_timing(void)
{
	const uint8_t test[9] = {1, 0xff, 1};
	nodebus_pin_driver_t pin;
	nodebus_pin_driver_event_t event;
	nodebus_pin_lighting_t lighting = {.receive_ticks = 100};
	CHECK(nodebus_pin_driver_init(&pin, NODEBUS_DRIVER_CONFIG_BASE));
	pin.startup_ticks = 0;
	CHECK(nodebus_pin_driver_command(&pin, 0x40, test, sizeof(test), &event) == 1);
	pin.control.kick_limit = 0;
	CHECK(nodebus_pin_driver_service(&pin, &lighting, 1, &event));
	CHECK(!event.self_test_mask && !event.drive_numerator[1]);
	pin.control.kick_limit = 4;
	CHECK(nodebus_pin_driver_service(&pin, &lighting, 1, &event));
	CHECK(event.self_test_mask == 2 && event.drive_numerator[1] == 256);

	/* A real switch-triggered kick can supersede the test in its own frame. */
	uint8_t config[47] = {1, 0xff, 1};
	config[23] = 0x40;
	config[33] = 0x42;
	CHECK(nodebus_pin_driver_command(&pin, 0x41, config, sizeof(config), &event) == 1);
	CHECK(nodebus_pin_driver_command(&pin, 0x40, test, sizeof(test), &event) == 1);
	pin.history = UINT64_MAX;
	pin.levels = ~UINT64_C(1);
	CHECK(nodebus_pin_driver_service(&pin, &lighting, 1, &event));
	CHECK(!event.self_test_mask && event.drive_numerator[1] == 256 && event.notification_count);

	/* A whole frame on a combined board lasts about 17 ms. Keep that drive. */
	nodebus_ws_pin_driver_t combined;
	nodebus_ws_pin_driver_event_t frame;
	CHECK(nodebus_ws_pin_driver_init(&combined, NODEBUS_DRIVER_CONFIG_BASE));
	combined.state.startup_ticks = 0;
	CHECK(nodebus_ws_pin_driver_command(&combined, 0x40, test, sizeof(test), &event) == 1);
	CHECK(nodebus_ws_pin_driver_service(&combined, 1, &frame));
	CHECK(!frame.driver.self_test_mask && frame.driver.drive_numerator[1] == 256);
	return 0;
}

int main(void)
{
	kiki_coil_ring_init(&coils);
	nodebus_output_sink_init(&sink, &dungeons_and_dragons_le_1_11_0_profile, NULL, &coils);
	nodebus_output_sink_set_clock(&sink, clock_ms, NULL);
	CHECK(nodebus_output_receive_lighting(&sink, (1u << 8) | (1u << 9)));
	now = 1000; /* Complete the boards' own power-on sequence. */
	CHECK(startup_sweep() == 0);

	/* Loader, diverter and first player serve from the same D&D startup. */
	const uint8_t auto_launch[9] = {4, 0xdc, 81};
	const uint8_t trough[9] = {1, 0xf0, 81};
	const uint8_t diverter[9] = {0, 0x80, 81, 0, 0x48, 0, 0x28};
	const uint8_t second_launch[9] = {4, 0xc8, 81};
	CHECK(real_drive(8, auto_launch, 2) == 0);
	CHECK(real_drive(8, trough, 1) == 0);
	CHECK(real_drive(9, diverter, 13) == 0);
	CHECK(real_drive(8, second_launch, 2) == 0);
	CHECK(real_drive(8, trough, 1) == 0);
	CHECK(overlapping_drives() == 0);
	CHECK(jaws_controls() == 0);
	CHECK(board_timing() == 0);
	return 0;
}
