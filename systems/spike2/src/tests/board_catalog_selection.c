/* A SPIKE 2 session selects the built-in board catalog and no additional
 * machine, whichever adapters the composition links. */
#include "api/kiki_runtime_internal.h"
#include "platforms/spike/kernel/nodebus_output.h"
#include "platforms/spike/kernel/nodebus_provider.h"
#include "platforms/spike2/kernel/spike2_uart.h"

#include <stdio.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; \
} } while (0)

static nodebus_output_sink_t sink;
static spike2_uart_t uart;

int main(void)
{
	const nodebus_provider_t *spike2 = nodebus_provider_for_platform("spike2");
	CHECK(spike2 == &kiki_default_nodebus_provider);
	CHECK(spike2->platform == NULL && spike2->pin_count == 0 && spike2->ws_pin_count == 0 &&
		spike2->ws_count == 0 && spike2->compact_ws_count == 0 && !spike2->init_letters &&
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
	puts("board catalog selection: ok");
	return 0;
}
