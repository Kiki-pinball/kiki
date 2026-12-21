#ifndef KIKI_SPIKE2_LCD_H
#define KIKI_SPIKE2_LCD_H

#include <stddef.h>
#include <stdint.h>

/* Node LCD firmware 1.33.0, supplied with Batman 66 1.14.0: four panels,
 * sixteen queued selections per panel. The bus selects stored frame numbers;
 * media decoding and host presentation are deliberately outside this model.
 * Plain value state can be copied with a session checkpoint. */
#define SPIKE2_LCD_PANELS 4u
#define SPIKE2_LCD_QUEUE 16u
/* LCD 1.33 UART receiver: 135-byte queue stride, 129 command payload bytes. */
#define SPIKE2_LCD_RECEIVE_PAYLOAD_CAPACITY 129u
/* Programmed nominal 48 MHz / 37500-cycle SysTick; physical phase is unqualified. */
#define SPIKE2_LCD_TICK_NS UINT64_C(781250)

typedef struct {
	uint32_t first, loop_first, loop_last, last, current;
	uint16_t loops, period, remaining;
	int8_t direction;
	uint8_t flags;
} spike2_lcd_selection_t;

typedef struct {
	spike2_lcd_selection_t queue[SPIKE2_LCD_QUEUE];
	uint32_t frame;
	uint16_t brightness, target;
	/* Service-latched logical output; physical variant routing is separate. */
	uint16_t published_brightness;
	int16_t fade_step;
	uint8_t read, write, empty, changed;
} spike2_lcd_panel_t;

typedef struct {
	spike2_lcd_panel_t panels[SPIKE2_LCD_PANELS];
	uint64_t clock_ns;
	uint32_t service_ticks, startup_tick;
	uint8_t clock_valid, startup_state, startup_panel, output_ready;
	uint8_t arming_count;
} spike2_lcd_t;

/* Image identity is supplied independently of the selection controller. A
 * missing provider supplies zero metadata; this never invents a flash image. */
typedef struct {
	uint16_t frame_count, width, height;
	uint8_t depth;
	uint32_t checksum;
} spike2_lcd_media_info_t;

void spike2_lcd_init(spike2_lcd_t *lcd);
void spike2_lcd_tick(spike2_lcd_t *lcd, uint64_t now_ns);
void spike2_lcd_rebase(spike2_lcd_t *lcd, uint64_t captured_ns, uint64_t now_ns);
/* Original main consumes the arm after each processed packet, even an ignored
 * broadcast. F1 never returns to that boundary; watchdog recovery is separate. */
void spike2_lcd_packet_end(spike2_lcd_t *lcd);

/* Payload starts with the F2 subcommand, excluding command/envelope/checksum.
 * Returns reply length (including the LCD status byte), at most twelve bytes.
 * Includes packet completion. Status bit 0 means unarmed; malformed/unsupported
 * requests add 0x04 without changing selections/brightness. Busy is unmodeled. */
size_t spike2_lcd_command(spike2_lcd_t *lcd, const uint8_t *payload,
	size_t bytes, const spike2_lcd_media_info_t *media, uint8_t reply[12]);

/* Diagnostic text for a selection (0x98) or brightness (0x80) command; other
 * commands (status polls, media info) yield 0 so callers can skip them. Pure:
 * touches no state. Returns the length written (NUL-terminated, truncated to
 * capacity). */
size_t spike2_lcd_describe(const uint8_t *payload, size_t bytes,
	char *out, size_t capacity);

/* Consume a changed frame/brightness pair. No dependency on media availability. */
int spike2_lcd_take_frame(spike2_lcd_t *lcd, uint8_t panel,
	uint32_t *frame, uint8_t *brightness);

#endif
