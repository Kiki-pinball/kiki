#ifndef KIKI_EMU_LINUX_DISPLAY_TEXT_H
#define KIKI_EMU_LINUX_DISPLAY_TEXT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_LINUX_DISPLAY_TEXT_ITEM_CAPACITY 128u
#define KIKI_LINUX_DISPLAY_TEXT_NAME_CAPACITY 96u
#define KIKI_LINUX_DISPLAY_TEXT_VALUE_CAPACITY 256u
#define KIKI_LINUX_RADIUM_RENDER_SIGNATURE_SIZE 32u
#define KIKI_LINUX_DISPLAY_TEXT_SOURCE_RADIUM 1u
#define KIKI_LINUX_DISPLAY_TEXT_SOURCE_DIRECT 3u
#define KIKI_LINUX_DISPLAY_TEXT_ITEM_RENDERED (1u << 0)
#define KIKI_LINUX_DISPLAY_TEXT_ITEM_NAME_TRUNCATED (1u << 1)
#define KIKI_LINUX_DISPLAY_TEXT_ITEM_VALUE_TRUNCATED (1u << 2)
#define KIKI_LINUX_DISPLAY_TEXT_FRAME_OVERFLOW (1u << 0)

typedef struct {
	uint64_t element_id;
	uint32_t source;
	uint32_t flags;
	uint32_t draw_order;
	uint32_t name_bytes;
	uint32_t text_bytes;
	char name_utf8[KIKI_LINUX_DISPLAY_TEXT_NAME_CAPACITY];
	char text_utf8[KIKI_LINUX_DISPLAY_TEXT_VALUE_CAPACITY];
} kiki_linux_display_text_item_t;

typedef struct {
	uint64_t frame_number;
	uint64_t captured_us;
	uint32_t flags;
	uint32_t item_count;
	kiki_linux_display_text_item_t
		items[KIKI_LINUX_DISPLAY_TEXT_ITEM_CAPACITY];
} kiki_linux_display_text_frame_t;

/* The frame pointer is a host snapshot valid only for the callback duration.
 * Implementations must copy it and return promptly. */
typedef void (*kiki_linux_display_text_publish_t)(
	void *user, const kiki_linux_display_text_frame_t *frame);

#ifdef __cplusplus
}
#endif

#endif
