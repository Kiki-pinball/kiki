#include "platforms/spike/kernel/nodebus_pin_clock.h"

static int valid(const nodebus_pin_clock_t *clock)
{
	return clock && clock->phase < 1000 && clock->phase % 40u == 0 &&
		clock->node.lighting.grammar == (clock->node.driver.layout == NODEBUS_DRIVER_CONFIG_PIN143
			? NODEBUS_LAMP_GRAMMAR_PIN1313_143 : NODEBUS_LAMP_GRAMMAR_PIN1313) &&
		clock->node.lighting.capacity == 96 && clock->node.lighting.led_count <= 96 &&
		nodebus_driver_config_valid(clock->node.driver.layout);
}

int nodebus_pin_time_compare(nodebus_pin_time_t left, nodebus_pin_time_t right)
{
	if (left.ms != right.ms) return left.ms < right.ms ? -1 : 1;
	return (left.fraction_32 > right.fraction_32) - (left.fraction_32 < right.fraction_32);
}

int nodebus_pin_clock_next(const nodebus_pin_clock_t *clock, nodebus_pin_time_t *time)
{
	if (!valid(clock) || !time || !clock->pending_frames) return 0;
	uint64_t n = clock->pending_frames - 1u;
	uint64_t seconds = n / 1280u;
	unsigned remainder = (unsigned)(n % 1280u) * 1000u + clock->phase;
	unsigned tail = remainder / 1280u;
	if (seconds > (UINT64_MAX - tail) / 1000u) return 0;
	uint64_t distance = seconds * 1000u + tail;
	unsigned fraction = remainder % 1280u;
	if (distance > clock->target_ms || (fraction && distance == clock->target_ms)) return 0;
	nodebus_pin_time_t next = {clock->target_ms - distance, 0};
	if (fraction) {
		--next.ms;
		next.fraction_32 = (uint8_t)(32u - fraction / 40u);
	}
	*time = next;
	return 1;
}

int nodebus_pin_clock_init(nodebus_pin_clock_t *clock, unsigned layout, uint64_t now_ms)
{
	if (!clock || !nodebus_driver_config_valid(layout)) return 0;
	nodebus_pin_clock_t next = {0};
	(void)nodebus_pin_lighting_init(&next.node.lighting, layout == NODEBUS_DRIVER_CONFIG_PIN143
		? NODEBUS_LAMP_GRAMMAR_PIN1313_143 : NODEBUS_LAMP_GRAMMAR_PIN1313);
	(void)nodebus_pin_driver_init(&next.node.driver, layout);
	next.target_ms = now_ms;
	*clock = next;
	return 1;
}

int nodebus_pin_clock_prepare(nodebus_pin_clock_t *clock, uint64_t now_ms)
{
	if (!valid(clock) || now_ms < clock->target_ms) return 0;
	if (clock->pending_frames) return now_ms == clock->target_ms;
	uint64_t elapsed = now_ms - clock->target_ms;
	uint64_t seconds = elapsed / 1000u;
	unsigned fraction = (unsigned)(elapsed % 1000u) * 1280u + clock->phase;
	uint64_t tail = fraction / 1000u;
	if (seconds > (UINT64_MAX - tail) / 1280u) return 0;
	clock->pending_frames = seconds * 1280u + tail;
	clock->logical_ticks += (uint32_t)clock->pending_frames;
	clock->phase = (uint16_t)(fraction % 1000u);
	clock->target_ms = now_ms;
	return 1;
}

int nodebus_pin_clock_step(nodebus_pin_clock_t *clock, nodebus_pin_frame_t *frame)
{
	if (!valid(clock) || !frame || !clock->pending_frames ||
	    !nodebus_pin_driver_valid(&clock->node.driver, clock->node.driver.layout)) return 0;
	nodebus_pin_lighting_t *lp = &clock->node.lighting;
	/* Prepared time may be ahead of this frame under backpressure. */
	clock->node.driver.current_input_tick = clock->logical_ticks - (uint32_t)(clock->pending_frames - 1u);
	/* A mode-zero initializer may already have serviced channel zero. Finishing
	 * the retained cursor avoids ticking it twice in the first post-init scan. */
	while (nodebus_pin_lighting_service(lp)) {}
	nodebus_pin_frame_t next = {0};
	next.word_count = (uint8_t)nodebus_pin_lighting_publish_words(lp, next.wire);
	(void)nodebus_pin_driver_service(&clock->node.driver, lp, 1, &next.driver);
	nodebus_pin_lighting_frame_end(lp);
	--clock->pending_frames;
	*frame = next;
	return 1;
}

int nodebus_pin_clock_rebase(nodebus_pin_clock_t *clock, uint64_t restored_ms)
{
	if (!valid(clock) || clock->pending_frames) return 0;
	clock->target_ms = restored_ms;
	return 1;
}
