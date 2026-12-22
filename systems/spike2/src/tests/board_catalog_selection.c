/* A SPIKE 2 session selects the built-in board catalog and no additional
 * machine, whichever adapters the composition links. */
#include "api/kiki_runtime_internal.h"
#include "platforms/spike/kernel/nodebus_output.h"
#include "platforms/spike/kernel/nodebus_pin_clock.h"
#include "platforms/spike/kernel/nodebus_provider.h"
#include "platforms/spike2/kernel/spike2_uart.h"

#include <stdio.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; \
} } while (0)

static nodebus_output_sink_t sink;
static spike2_uart_t uart;

static size_t control_frame(uint8_t *request, uint8_t node, uint8_t inner_length)
{
	size_t length = (size_t)inner_length + 3u; /* trailing bridge hint */
	memset(request, 0, length);
	request[0] = 0x80u | node;
	request[1] = inner_length;
	request[2] = 0x70;
	uint8_t checksum = 0;
	for (size_t i = 0; i < length - 2u; ++i) checksum -= request[i];
	request[length - 2u] = checksum;
	return length;
}

int main(void)
{
	const nodebus_provider_t *spike2 = nodebus_provider_for_platform("spike2");
	CHECK(spike2 == &kiki_default_nodebus_provider);
	CHECK(spike2->platform == NULL && spike2->pin_count == 0 && spike2->ws_pin_count == 0 &&
		spike2->ws_count == 0 && spike2->compact_ws_count == 0 && spike2->ws130_count == 0 && !spike2->init_letters &&
		!spike2->reset_letters && !spike2->note_letter && !spike2->configured_motor);
	CHECK(nodebus_provider_for_platform(NULL) == &kiki_default_nodebus_provider);
	CHECK(nodebus_provider_for_platform("") == &kiki_default_nodebus_provider);
	CHECK(runtime_machine_for_platform(KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF) == NULL);
	CHECK(runtime_machine_for_platform(KIKI_RUNTIME_PLATFORM_UNKNOWN) == NULL);

	machine_profile_t profile;
	memset(&profile, 0, sizeof(profile));
	profile.platform = "spike2";
	nodebus_output_sink_init(&sink, &profile, NULL, NULL);
	CHECK(sink.boards == &kiki_default_nodebus_provider);
	CHECK(!sink.board_mapped);
	spike2_uart_config_t config;
	memset(&config, 0, sizeof(config));
	config.profile = &profile;
	spike2_uart_init(&uart, &config);
	CHECK(uart.boards == &kiki_default_nodebus_provider);

	/* A built-in pin-node application resolves the same with the session's
	 * catalog as with the built-in catalog alone. */
	machine_nodebus_slot_t slot = {8, 0x042d502bu, NODEBUS_SLOT_ROLE_PINNODE};
	machine_nodebus_lighting_application_t selected = {
		8, "3ac06a8426735a13a29d7c4a750525f74cf8a6d709590329483ea3e8efd51b57"};
	machine_nodebus_profile_t bus;
	memset(&bus, 0, sizeof(bus));
	bus.populated_slots = &slot;
	bus.populated_slot_count = 1;
	bus.lighting_applications = &selected;
	bus.lighting_application_count = 1;
	const nodebus_lighting_application_t *app =
		nodebus_lighting_application_for_slot(spike2, &bus, 8);
	CHECK(app && app == nodebus_lighting_application_for_slot(NULL, &bus, 8));

	/* The new 1.44.0 WS images use the strict grammar and 130-byte limit;
	 * the existing Godzilla image keeps its independent 129-byte limit. */
	slot.role = NODEBUS_SLOT_ROLE_WS2812NODE;
	slot.chip_id = 0x2c40102bu;
	selected.application_sha256 = "5e54538d222a4df25f4f0dd23e2981613c8ab88c069bff60992fe383a1ca03a0";
	CHECK(nodebus_ws_lamp_grammar_for_slot(spike2, &bus, 8) == NODEBUS_LAMP_GRAMMAR_WS1313_143);
	CHECK(nodebus_ws_receive_payload_capacity_for_slot(spike2, &bus, 8) == 130);
	selected.application_sha256 = "847baa61bc97ce97d78075b6b0bc1c5c649dc63c23b5b379a9e559cb7340a268";
	CHECK(nodebus_ws_lamp_grammar_for_slot(spike2, &bus, 8) == NODEBUS_LAMP_GRAMMAR_WS1313_143);
	CHECK(nodebus_ws_receive_payload_capacity_for_slot(spike2, &bus, 8) == 129);

	/* Pin and playfield applications retain their exact layouts while
	 * carrying their independently measured receiver limits. */
	slot.role = NODEBUS_SLOT_ROLE_PINNODE;
	slot.chip_id = 0x042d502bu;
	selected.application_sha256 = "1583b93083279141b82bd12b01dfe3e66498f4d497e78ada0bf20e5a7740f376";
	app = nodebus_lighting_application_for_slot(spike2, &bus, 8);
	CHECK(app && app->receive_payload_capacity == 66 && app->firmware_v2 == 44 &&
		app->lamp_grammar == NODEBUS_LAMP_GRAMMAR_PIN1112_143);
	slot.chip_id = 0x2c40102bu;
	selected.application_sha256 = "486c530f42aa55d982bdbbc3c3ef5952ddeb47851de18dec7f0e40749e9feff4";
	app = nodebus_lighting_application_for_slot(spike2, &bus, 8);
	CHECK(app && app->receive_payload_capacity == 130 &&
		app->driver_layout == NODEBUS_DRIVER_CONFIG_PIN143 &&
		app->lamp_grammar == NODEBUS_LAMP_GRAMMAR_PIN1313_143);
	nodebus_pin_clock_t clock;
	CHECK(nodebus_pin_clock_init(&clock, app->driver_layout, 0));

	/* Exercise the integrated UART dispatcher, not just descriptor metadata.
	 * An addressed checksummed frame increments message_count only after its
	 * application-specific capacity check. Each exact payload is accepted and
	 * one additional byte is rejected as an absent-node request. */
	static const struct {
		uint32_t role, chip_id;
		const char *hash;
		uint8_t capacity;
	} receivers[] = {
		{NODEBUS_SLOT_ROLE_PINNODE, 0x042d502bu,
		 "1583b93083279141b82bd12b01dfe3e66498f4d497e78ada0bf20e5a7740f376", 66},
		{NODEBUS_SLOT_ROLE_WS2812NODE, 0x2c40102bu,
		 "847baa61bc97ce97d78075b6b0bc1c5c649dc63c23b5b379a9e559cb7340a268", 129},
		{NODEBUS_SLOT_ROLE_PINNODE, 0x2c40102bu,
		 "486c530f42aa55d982bdbbc3c3ef5952ddeb47851de18dec7f0e40749e9feff4", 130},
		{NODEBUS_SLOT_ROLE_WS2812NODE, 0x2c40102bu,
		 "5e54538d222a4df25f4f0dd23e2981613c8ab88c069bff60992fe383a1ca03a0", 130},
	};
	profile.netbridge_version = "0.5.0";
	profile.nodebus = &bus;
	for (size_t i = 0; i < sizeof(receivers) / sizeof(receivers[0]); ++i) {
		slot.role = receivers[i].role;
		slot.chip_id = receivers[i].chip_id;
		selected.application_sha256 = receivers[i].hash;
		memset(&uart, 0, sizeof(uart));
		memset(&config, 0, sizeof(config));
		config.profile = &profile;
		spike2_uart_init(&uart, &config);
		uint8_t request[SPIKE2_UART_REQUEST_CAPACITY];
		size_t length = control_frame(request, 8, receivers[i].capacity + 2u);
		CHECK(spike2_uart_write(&uart, request, length) == length);
		CHECK(uart.nodes[8].message_count == 1);
		length = control_frame(request, 8, receivers[i].capacity + 3u);
		CHECK(spike2_uart_write(&uart, request, length) == length);
		CHECK(uart.nodes[8].message_count == 1);
	}
	puts("board catalog selection: ok");
	return 0;
}
