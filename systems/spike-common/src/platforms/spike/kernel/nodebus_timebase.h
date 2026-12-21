#ifndef KIKI_NODEBUS_TIMEBASE_H
#define KIKI_NODEBUS_TIMEBASE_H

#include "games/game_profile.h"

/* Original FE handlers in the supplied Deadpool 1.16.0 (1.33), Godzilla
 * 1.15.0 (1.35), and D&D 1.10.0 (1.37) applications. See node-timebase.md.
 * Zero means unqualified: callers retain their legacy 1000-Hz compatibility
 * behavior, rather than asserting a clock for another firmware family. */
static inline uint16_t nodebus_verified_node_tick_hz(
	uint8_t v1, uint8_t v2, uint8_t v3, uint8_t image_id,
	machine_nodebus_slot_role_t role)
{
	/* Exact D&D 1.11.0 coil4node and tmc5041node LPC1313 1.41 FE
	 * handlers (0x2878 and 0x17ac) emit 00 05. Other 1.41 image IDs
	 * require their own qualification or selected native application. */
	if (v1 == 1 && v2 == 41 && v3 == 0 &&
	    (image_id == 4 || image_id == 13))
		return 1280;
	if (v1 != 1 || v3 != 0 || (v2 != 33 && v2 != 35 && v2 != 37))
		return 0;
	/* Older profiles omit the image ID. Only these two roles identify an
	 * unambiguous clock family; SPI_SERVO and other roles are not inferred. */
	if (!image_id) {
		if (role == NODEBUS_SLOT_ROLE_PINNODE)
			image_id = 1;
		else if (role == NODEBUS_SLOT_ROLE_WS2812NODE)
			image_id = 5;
	}
	switch (image_id) {
	case 1:  /* pinnode */
	case 4:  /* coil4node */
	case 10: /* tmc2590node */
	case 11: /* hdminode */
	case 13: /* tmc5041node */
	case 16: /* coil4_lednode */
		return 1280;
	case 5:  /* ws2812node */
	case 12: /* hdmi_ws2812node */
	case 14: /* ws2812pinnode */
		return 60;
	default:
		return 0;
	}
}

#endif
