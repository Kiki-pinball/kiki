#ifndef KIKI_NODE_LCD_BANK_H
#define KIKI_NODE_LCD_BANK_H
#include <stddef.h>
#include <stdint.h>

/* Immutable snapshot of canonical <index>.ppm (P6, maxval 255) files.
 * Creation loads matching regular files or verifies and maps their optional
 * Windows RGB565 cache. Playback never opens files. Missing/malformed frames publish
 * black through the display provider. Recreate the bank to observe edits.
 * The read callback runs under the node device lock; diagnostic hooks must
 * not reenter the runtime. The bank owns all pixel memory. */
#define KIKI_NODE_LCD_BANK_MAX_FRAMES 4096u
#define KIKI_NODE_LCD_BANK_MAX_BYTES (UINT64_C(256) * 1024u * 1024u)
/* 3325 RGB565 frames on the 320x240 panel require 487.1 MiB. */
#define KIKI_NODE_LCD_BANK_PANEL_BYTES (UINT64_C(512) * 1024u * 1024u)
typedef void (*kiki_node_lcd_bank_miss_fn)(void *, uint32_t, const char *);
typedef struct kiki_node_lcd_bank kiki_node_lcd_bank_t;
/* NULL on invalid/inaccessible directory, no valid frames, allocation failure
 * or resource limit. Nonmatching/malformed individual files are skipped. */
kiki_node_lcd_bank_t *kiki_node_lcd_bank_create(const char *directory,
	uint32_t width, uint32_t height,
	kiki_node_lcd_bank_miss_fn on_miss, void *miss_user);
void kiki_node_lcd_bank_destroy(kiki_node_lcd_bank_t *bank);
size_t kiki_node_lcd_bank_frame_count(const kiki_node_lcd_bank_t *bank);
int kiki_node_lcd_bank_is_mapped(const kiki_node_lcd_bank_t *bank);
int kiki_node_lcd_bank_read_frame(void *bank, uint32_t frame, uint8_t *rgb24,
	uint32_t width, uint32_t height, size_t capacity);
#endif
