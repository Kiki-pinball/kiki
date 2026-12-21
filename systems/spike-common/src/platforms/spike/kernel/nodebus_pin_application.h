#pragma once

#include "platforms/spike/kernel/nodebus_driver_row.h"
#include "platforms/spike/kernel/nodebus_lighting_profile.h"

/* Common pin board layouts. Each catalog supplies only its measured identities. */
#define PIN1112_APP(hash, chip, minor, inputs) \
	{hash, chip, 64, 1280, NODEBUS_LIGHTING_PIN1112, 1, minor, 0, 1, 0, \
	 chip == 0x042d502bu ? 65 : 129, NODEBUS_LAMP_GRAMMAR_PIN1112, inputs}
#define PIN1112(hash, chip, minor) PIN1112_APP(hash, chip, minor, 0)
#define PIN1313_APP(hash, minor, layout, inputs) \
	{hash, 0x2c40102bu, 96, 1280, NODEBUS_LIGHTING_PIN1313, 1, minor, 0, 1, layout, 129, NODEBUS_LAMP_GRAMMAR_PIN1313, inputs}
#define PIN1313(hash, minor, layout) PIN1313_APP(hash, minor, layout, 0)
#define WS_PIN(hash, minor, layout) \
	{hash, 0x2c40102bu, 464, 60, NODEBUS_LIGHTING_WS_PIN1313, 1, minor, 0, 14, layout, 129, NODEBUS_LAMP_GRAMMAR_WS1313, 0}
