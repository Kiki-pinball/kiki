#ifndef KIKI_NODE_LCD_DISPLAY_H
#define KIKI_NODE_LCD_DISPLAY_H

#include "api/kiki_display_frame.h"

/* Internal media-provider boundary. A provider fills a complete, upright RGB24
 * frame, returning one on success. Zero means unavailable and publishes black,
 * so missing content cannot leave an unrelated previous image on the panel.
 * It runs under the node device lock and must not call back into the runtime. */
typedef int (*kiki_node_lcd_read_frame_fn)(void *user, uint32_t frame,
	uint8_t *rgb24, uint32_t width, uint32_t height, size_t capacity);

typedef struct {
	kiki_display_frame_store_t frames;
	uint8_t *rgb24;
	kiki_node_lcd_read_frame_fn read_frame;
	void *media_user;
	int content_available;
} kiki_node_lcd_display_t;

int kiki_node_lcd_display_init(kiki_node_lcd_display_t *display,
	uint32_t width, uint32_t height);
/* Reset with the producer quiesced. Publishes a blank panel without calling
 * the media provider; used before execution and across checkpoint restore. */
void kiki_node_lcd_display_reset(kiki_node_lcd_display_t *display);
void kiki_node_lcd_display_destroy(kiki_node_lcd_display_t *display);
int kiki_node_lcd_display_publish(kiki_node_lcd_display_t *display,
	uint32_t frame, uint8_t brightness, uint64_t now_ns);

#endif
