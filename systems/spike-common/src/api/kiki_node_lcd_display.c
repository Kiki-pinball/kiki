#include "api/kiki_node_lcd_display.h"

#include <stdlib.h>
#include <string.h>

int kiki_node_lcd_display_init(kiki_node_lcd_display_t *display,
	uint32_t width, uint32_t height)
{
	memset(display, 0, sizeof(*display));
	if (!kiki_display_frame_init(&display->frames, width, height, 3))
		return 0;
	display->rgb24 = calloc(1, display->frames.info.frame_bytes);
	if (!display->rgb24) {
		kiki_display_frame_destroy(&display->frames);
		return 0;
	}
	kiki_node_lcd_display_reset(display);
	return 1;
}

void kiki_node_lcd_display_reset(kiki_node_lcd_display_t *display)
{
	if (!display || !display->rgb24)
		return;
	kiki_display_frame_reset(&display->frames);
	display->content_available = 0;
	memset(display->rgb24, 0, display->frames.info.frame_bytes);
	/* The panel exists before a frame selection or media provider arrives. */
	kiki_display_frame_publish(&display->frames, display->rgb24,
		display->frames.info.frame_bytes, 0);
}

void kiki_node_lcd_display_destroy(kiki_node_lcd_display_t *display)
{
	kiki_display_frame_destroy(&display->frames);
	free(display->rgb24);
	memset(display, 0, sizeof(*display));
}

int kiki_node_lcd_display_publish(kiki_node_lcd_display_t *display,
	uint32_t frame, uint8_t brightness, uint64_t now_ns)
{
	if (!display || !display->rgb24)
		return 0;
	const kiki_display_frame_info_t *info = &display->frames.info;
	display->content_available = display->read_frame && display->read_frame(
		display->media_user, frame, display->rgb24,
		info->width, info->height, info->frame_bytes);
	if (!display->content_available) {
		memset(display->rgb24, 0, info->frame_bytes);
	} else if (brightness != 255) {
		for (size_t i = 0; i < info->frame_bytes; ++i)
			display->rgb24[i] = (uint8_t)(display->rgb24[i] * brightness / 255u);
	}
	return kiki_display_frame_publish(&display->frames, display->rgb24,
		info->frame_bytes, now_ns / 1000u);
}
