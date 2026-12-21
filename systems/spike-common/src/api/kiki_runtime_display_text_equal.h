#ifndef KIKI_RUNTIME_DISPLAY_TEXT_EQUAL_H
#define KIKI_RUNTIME_DISPLAY_TEXT_EQUAL_H

#include <string.h>

#include "api/kiki_runtime.h"
#include "kernel/linux_display_text.h"

/* Frame number and capture time deliberately do not participate: repeated
 * publication of static content must not advance the host sequence. */
static inline int kiki_runtime_display_text_contents_equal(
	const kiki_display_text_frame_t *published,
	const kiki_linux_display_text_frame_t *observed)
{
	if (!published || !observed ||
	    published->item_count != observed->item_count ||
	    ((published->flags & KIKI_DISPLAY_TEXT_FRAME_OVERFLOW) != 0) !=
	        ((observed->flags & KIKI_LINUX_DISPLAY_TEXT_FRAME_OVERFLOW) != 0))
		return 0;
	for (uint32_t index = 0; index < observed->item_count; index++) {
		const kiki_display_text_item_t *left = &published->items[index];
		const kiki_linux_display_text_item_t *right =
			&observed->items[index];
		if (left->element_id != right->element_id ||
		    left->source != right->source || left->flags != right->flags ||
		    left->draw_order != right->draw_order ||
		    left->name_bytes != right->name_bytes ||
		    left->text_bytes != right->text_bytes ||
		    memcmp(
		        left->name_utf8, right->name_utf8,
		        right->name_bytes + 1u) != 0 ||
		    memcmp(
		        left->text_utf8, right->text_utf8,
		        right->text_bytes + 1u) != 0)
			return 0;
	}
	return 1;
}

#endif
