#include "platforms/spike/kernel/nodebus_ws_pin_clock.h"

#include <string.h>

static int shape_valid(const nodebus_ws_pin_clock_t *clock)
{
	return clock && clock->phase < 1000 && clock->phase % 20u == 0 &&
		clock->lighting.qualified == 1 && clock->lighting.led_count <= NODEBUS_LAMP_WS_MAX_EVENTS &&
		clock->lighting.input_count <= 16 && clock->lighting.pattern_cursor <= 10 &&
		(!clock->scan_cursor || clock->pending_frames) &&
		nodebus_ws_pin_driver_valid(&clock->driver);
}

int nodebus_ws_pin_clock_init(nodebus_ws_pin_clock_t *clock,
	unsigned layout, uint64_t now_ms)
{
	if (!clock || (layout != NODEBUS_DRIVER_CONFIG_BASE && layout != NODEBUS_DRIVER_CONFIG_EXTENDED)) return 0;
	nodebus_ws_pin_clock_t next = {0};
	nodebus_ws_lighting_init(&next.lighting, now_ms);
	(void)nodebus_ws_pin_driver_init(&next.driver, layout);
	memset(next.lamp_enabled, 255, sizeof(next.lamp_enabled));
	next.target_ms = now_ms;
	*clock = next;
	return 1;
}

int nodebus_ws_pin_clock_prepare(nodebus_ws_pin_clock_t *clock, uint64_t now_ms)
{
	if (!nodebus_ws_pin_clock_valid(clock) || now_ms < clock->target_ms) return 0;
	if (clock->pending_frames) return now_ms == clock->target_ms;
	uint64_t elapsed = now_ms - clock->target_ms;
	uint64_t seconds = elapsed / 1000u;
	unsigned fraction = (unsigned)(elapsed % 1000u) * 60u + clock->phase;
	uint64_t tail = fraction / 1000u;
	if (seconds > (UINT64_MAX - tail) / 60u) return 0;
	clock->pending_frames = seconds * 60u + tail;
	clock->logical_ticks += (uint32_t)clock->pending_frames;
	clock->phase = (uint16_t)(fraction % 1000u);
	clock->target_ms = now_ms;
	return 1;
}

static int next_time(const nodebus_ws_pin_clock_t *clock,
	nodebus_frame_time_t *time)
{
	if (!time || !shape_valid(clock) || !clock->pending_frames) return 0;
	uint64_t n = clock->pending_frames - 1u;
	uint64_t seconds = n / 60u;
	unsigned remainder = (unsigned)(n % 60u) * 1000u + clock->phase;
	unsigned tail = remainder / 60u;
	if (seconds > (UINT64_MAX - tail) / 1000u) return 0;
	uint64_t distance = seconds * 1000u + tail;
	unsigned fraction = remainder % 60u;
	if (distance > clock->target_ms || (fraction && distance == clock->target_ms)) return 0;
	nodebus_frame_time_t next = {clock->target_ms - distance, 0};
	if (fraction) { --next.ms; next.fraction_96 = (uint8_t)(96u - 32u * (fraction / 20u)); }
	*time = next;
	return 1;
}

int nodebus_ws_pin_clock_valid(const nodebus_ws_pin_clock_t *clock)
{
	nodebus_frame_time_t time;
	return shape_valid(clock) && (!clock->pending_frames || next_time(clock, &time));
}

int nodebus_ws_pin_clock_next(const nodebus_ws_pin_clock_t *clock,
	nodebus_frame_time_t *time)
{
	return next_time(clock, time);
}

int nodebus_ws_pin_clock_step(nodebus_ws_pin_clock_t *clock,
	nodebus_pin_driver_event_t *event, uint64_t *budget)
{
	if (!event || !budget || !nodebus_ws_pin_clock_valid(clock) || !clock->pending_frames) return 0;
	while (clock->scan_cursor != UINT32_MAX) {
		if (!*budget) return 0;
		unsigned channel = clock->scan_cursor ? clock->scan_cursor - 1u : 0;
		nodebus_ws_lighting_slice(&clock->lighting, channel, channel == 0);
		--*budget;
		++channel;
		clock->scan_cursor = channel < clock->lighting.led_count || clock->lighting.pattern_cursor < 10
			? channel + 1u : UINT32_MAX;
	}
	if (!*budget) return 0;
	nodebus_ws_pin_driver_event_t driver;
	/* A resumed partial scan still belongs to this frame's nominal tick. */
	clock->driver.state.current_input_tick = clock->logical_ticks - (uint32_t)(clock->pending_frames - 1u);
	(void)nodebus_ws_pin_driver_service(&clock->driver, clock->lighting.receive_ticks != 0, &driver);
	if (driver.enable_lamps) memset(clock->lamp_enabled, 255, sizeof(clock->lamp_enabled));
	/* The original transmits the completed serialized WS frame before driver
	 * service. Expiry comes last and preserves that final published image. */
	nodebus_ws_lighting_frame_end(&clock->lighting);
	--*budget;
	--clock->pending_frames;
	clock->scan_cursor = 0;
	*event = driver.driver;
	return 1;
}

int nodebus_ws_pin_clock_rebase(nodebus_ws_pin_clock_t *clock, uint64_t restored_ms)
{
	if (!nodebus_ws_pin_clock_valid(clock) || clock->pending_frames || clock->scan_cursor) return 0;
	clock->target_ms = restored_ms;
	return 1;
}
