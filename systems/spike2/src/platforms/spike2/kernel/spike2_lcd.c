#include "platforms/spike2/kernel/spike2_lcd.h"

#include <stdio.h>
#include <string.h>

static uint16_t get16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (uint16_t)p[1] << 8);
}

static uint32_t get32(const uint8_t *p)
{
	return (uint32_t)get16(p) | (uint32_t)get16(p + 2) << 16;
}

static void put16(uint8_t *p, uint16_t value)
{
	p[0] = (uint8_t)value;
	p[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *p, uint32_t value)
{
	put16(p, (uint16_t)value);
	put16(p + 2, (uint16_t)(value >> 16));
}

void spike2_lcd_init(spike2_lcd_t *lcd)
{
	memset(lcd, 0, sizeof(*lcd));
	for (unsigned i = 0; i < SPIKE2_LCD_PANELS; ++i)
		lcd->panels[i].empty = 1;
}

static void pop(spike2_lcd_panel_t *p)
{
	if (p->empty)
		return;
	p->read = (p->read + 1u) % SPIKE2_LCD_QUEUE;
	p->empty = p->read == p->write;
}

static void control(spike2_lcd_panel_t *p, uint8_t flags)
{
	spike2_lcd_selection_t *s = &p->queue[p->read];
	switch (flags & 7u) {
	case 1:
		if (!p->empty && s->loops)
			s->loops = (s->flags & 0x10) && s->direction > 0 ? 2 : 1;
		break;
	case 2: pop(p); break;
	case 3: p->read = p->write = 0; p->empty = 1; break;
	case 4: if (!p->empty) s->flags &= (uint8_t)~0x20; break;
	case 5: if (!p->empty) s->flags |= 0x20; break;
	default: break;
	}
}

static int enqueue(spike2_lcd_panel_t *p, spike2_lcd_selection_t s)
{
	s.current = s.first;
	s.direction = 1;
	if (s.first > s.last) {
		uint32_t tmp = s.first;
		s.first = s.last;
		s.last = tmp;
		s.direction = -1;
	}
	if (s.loop_first > s.loop_last) {
		uint32_t tmp = s.loop_first;
		s.loop_first = s.loop_last;
		s.loop_last = tmp;
	}
	if (s.loop_first < s.first || s.loop_last > s.last)
		s.loops = 0;
	s.flags |= 0x60;
	s.remaining = s.period;
	control(p, s.flags);
	if (!p->empty && p->read == p->write)
		return 0;
	unsigned index;
	if (s.flags & 8u) {
		p->read = (p->read + SPIKE2_LCD_QUEUE - 1u) % SPIKE2_LCD_QUEUE;
		index = p->read;
	} else {
		index = p->write;
		p->write = (p->write + 1u) % SPIKE2_LCD_QUEUE;
	}
	p->queue[index] = s;
	p->empty = 0;
	return 1;
}

static void advance(spike2_lcd_panel_t *p)
{
	if (p->empty)
		return;
	spike2_lcd_selection_t *s = &p->queue[p->read];
	if (!(s->flags & 0x20))
		return;
	if (s->remaining) {
		--s->remaining;
		return;
	}
	s->remaining = s->period;
	if (s->direction > 0) {
		if (s->current == s->loop_last && s->loops) {
			if (--s->loops) {
				if (s->flags & 0x10) {
					s->direction = -1;
					--s->current;
				} else {
					s->current = s->loop_first;
				}
				goto changed;
			}
		}
		if (s->current >= s->last) {
			pop(p);
			return;
		}
		++s->current;
	} else {
		if (s->current == s->loop_first && s->loops) {
			if (--s->loops) {
				if (s->flags & 0x10) {
					s->direction = 1;
					++s->current;
				} else {
					s->current = s->loop_last;
				}
				goto changed;
			}
			/* The firmware exits a completed loop toward the high endpoint. */
			s->direction = 1;
			if (s->current >= s->last) {
				pop(p);
				return;
			}
			++s->current;
		} else {
			if (s->current <= s->first) {
				pop(p);
				return;
			}
			--s->current;
		}
	}
changed:
	s->flags |= 0x40;
}

/* LCD 1.33 controller startup, driven by the original unsigned tick deltas.
 * Panel identification changes hardware setup but not these transitions or
 * the brightness reset. Physical reset GPIO and media setup are separate. */
static void startup_service(spike2_lcd_t *lcd)
{
	uint32_t elapsed = lcd->service_ticks - lcd->startup_tick;
	switch (lcd->startup_state) {
	case 0:
		lcd->startup_tick = lcd->service_ticks;
		lcd->startup_state = 1;
		break;
	case 1:
		if (elapsed < 256) return;
		lcd->startup_tick = lcd->service_ticks;
		lcd->startup_state = 2;
		break;
	case 2:
		if (elapsed < 25) return;
		lcd->startup_tick = lcd->service_ticks;
		lcd->startup_state = 3;
		break;
	case 3:
		if (elapsed < 160) return;
		lcd->startup_panel = 0;
		lcd->startup_state = 4;
		break;
	case 4:
		lcd->startup_tick = lcd->service_ticks;
		lcd->startup_state = 5;
		break;
	case 5:
	case 6:
		if (elapsed < 160) return;
		lcd->startup_tick = lcd->service_ticks;
		++lcd->startup_state;
		break;
	case 7: {
		if (elapsed < 160) return;
		spike2_lcd_panel_t *p = &lcd->panels[lcd->startup_panel];
		p->brightness = p->target = 255u << 7;
		p->fade_step = 0;
		p->changed = 1;
		lcd->startup_state = ++lcd->startup_panel < SPIKE2_LCD_PANELS ? 4 : 8;
		break;
	}
	default: break;
	}
}

void spike2_lcd_tick(spike2_lcd_t *lcd, uint64_t now_ns)
{
	if (!lcd->clock_valid || now_ns < lcd->clock_ns) {
		lcd->clock_ns = now_ns;
		lcd->clock_valid = 1;
		return;
	}
	uint64_t ticks = (now_ns - lcd->clock_ns) / SPIKE2_LCD_TICK_NS;
	lcd->clock_ns += ticks * SPIKE2_LCD_TICK_NS;
	/* The firmware publishes before advancing its queue. Retain that one-tick
	 * ordering so a one-frame selection is visible even with period zero. */
	while (ticks--) {
		++lcd->service_ticks;
		if (lcd->startup_state < 8) {
			startup_service(lcd);
			continue;
		}
		lcd->output_ready = 1;
		int busy = 0;
		for (unsigned i = 0; i < SPIKE2_LCD_PANELS; ++i) {
			spike2_lcd_panel_t *p = &lcd->panels[i];
			spike2_lcd_selection_t *s = &p->queue[p->read];
			if (!p->empty && (s->flags & 0x40)) {
				p->frame = s->current;
				p->changed = 1;
				s->flags &= (uint8_t)~0x40;
			}
			/* LCD 1.33 (Batman 66 1.14.0) accepts four brightness rows,
			 * but normal service advances only rows 0..2 in both board
			 * variants. Row 3 retains a pending fade until replaced. */
			if (i < 3 && p->fade_step) {
				p->brightness = (uint16_t)(p->brightness + p->fade_step);
				if (((p->fade_step ^ ((int)p->target - p->brightness)) &
				     0x8000) != 0) {
					p->brightness = p->target;
					p->fade_step = 0;
				}
			}
			/* Setters change readback immediately, but original compare writes
			 * occur here, after fade service. Keep pending host output intact
			 * across commands received before the next service tick. */
			uint16_t published = p->brightness >> 7;
			if (published != p->published_brightness) {
				p->published_brightness = published;
				p->changed = 1;
			}
			advance(p);
			busy |= (!p->empty && (p->queue[p->read].flags & 0x20)) ||
				(i < 3 && p->fade_step);
		}
		if (!busy) {
			lcd->service_ticks += (uint32_t)ticks;
			break;
		}
	}
}

void spike2_lcd_rebase(spike2_lcd_t *lcd, uint64_t captured_ns, uint64_t now_ns)
{
	/* A checkpoint can capture between host output polls. Apply whole pending
	 * ticks to the copied state before preserving its fractional phase. */
	spike2_lcd_tick(lcd, captured_ns);
	uint64_t phase = lcd->clock_valid && captured_ns >= lcd->clock_ns
		? (captured_ns - lcd->clock_ns) % SPIKE2_LCD_TICK_NS : 0;
	lcd->clock_ns = now_ns >= phase ? now_ns - phase : 0;
	lcd->clock_valid = 1;
	for (unsigned i = 0; i < SPIKE2_LCD_PANELS; ++i)
		lcd->panels[i].changed = 1;
}

void spike2_lcd_packet_end(spike2_lcd_t *lcd)
{
	if (lcd->arming_count)
		--lcd->arming_count;
}

size_t spike2_lcd_command(spike2_lcd_t *lcd, const uint8_t *data,
	size_t bytes, const spike2_lcd_media_info_t *media, uint8_t reply[12])
{
	uint8_t status = lcd->arming_count == 0;
	size_t reply_bytes = 1;
	memset(reply, 0, 12);
	if (!bytes)
		goto invalid;
	spike2_lcd_panel_t *p = &lcd->panels[data[0] & 3u];
	switch (data[0] & 0xf8u) {
	case 0x08:
		/* LCD 1.33 sets two, then main consumes this packet's count. */
		lcd->arming_count = 2;
		status = 0;
		goto done;
	case 0x30:
		if (media) {
			put16(reply, media->frame_count);
			put16(reply + 2, media->width);
			put16(reply + 4, media->height);
			reply[6] = media->depth;
			put32(reply + 7, media->checksum);
		}
		reply_bytes = 12;
		goto done;
	case 0x80:
		if (bytes < 3)
			goto invalid;
		p->target = (uint16_t)data[1] << 7;
		if (!data[2]) {
			p->brightness = p->target;
			p->fade_step = 0;
		} else {
			/* Firmware's signed 16-bit reciprocal table, including fade 1. */
			int32_t delta = (int32_t)p->target - p->brightness;
			int16_t reciprocal = (int16_t)(51200 / data[2]);
			int32_t product = delta * reciprocal;
			p->fade_step = (int16_t)(product >= 0 ? product / 1048576 :
				-((-(int64_t)product + 1048575) / 1048576));
			if (!p->fade_step)
				p->fade_step = delta > 0 ? 1 : -1;
		}
		goto done;
	case 0x90: {
		/* LCD 1.33 takes the status panel from the next payload byte;
		 * unlike brightness, all eight subcommands select the same handler. */
		if (bytes < 2)
			goto invalid;
		reply_bytes = 12;
		if (data[1] >= SPIKE2_LCD_PANELS)
			goto done;
		p = &lcd->panels[data[1]];
		const spike2_lcd_selection_t *s = &p->queue[p->read];
		put32(reply, p->frame);
		put16(reply + 4, s->loops);
		put16(reply + 6, s->remaining);
		reply[8] = (p->write + SPIKE2_LCD_QUEUE - p->read) % SPIKE2_LCD_QUEUE;
		reply[9] = s->flags;
		reply[10] = (uint8_t)(p->brightness >> 7);
		goto done;
	}
	case 0x98: {
		if (bytes != 2 && bytes != 6 && bytes != 12 && bytes != 22)
			goto invalid;
		if (bytes == 2) {
			control(p, data[1]);
			goto done;
		}
		spike2_lcd_selection_t s = {0};
		s.flags = data[1];
		s.first = get32(data + 2);
		s.last = bytes == 6 ? s.first : get32(data + 6);
		s.period = bytes == 6 ? 50 : get16(data + 10);
		if (bytes == 22) {
			s.loop_first = get32(data + 12);
			s.loop_last = get32(data + 16);
			s.loops = get16(data + 20);
		}
		if (!enqueue(p, s))
			reply[0] = 0x20;
		goto done;
	}
	default: break;
	}
invalid:
	reply[0] = 0x04;
done:
	reply[reply_bytes - 1u] |= status;
	spike2_lcd_packet_end(lcd);
	return reply_bytes;
}

int spike2_lcd_take_frame(spike2_lcd_t *lcd, uint8_t panel,
	uint32_t *frame, uint8_t *brightness)
{
	if (!lcd->output_ready || panel >= SPIKE2_LCD_PANELS ||
	    !lcd->panels[panel].changed)
		return 0;
	spike2_lcd_panel_t *p = &lcd->panels[panel];
	p->changed = 0;
	*frame = p->frame;
	*brightness = (uint8_t)p->published_brightness;
	return 1;
}

static const char *control_name(uint8_t op)
{
	static const char *const names[] = {"none", "exit-loop", "pop", "clear",
		"pause", "resume", "op6", "op7"};
	return names[op & 7u];
}

size_t spike2_lcd_describe(const uint8_t *data, size_t bytes,
	char *out, size_t capacity)
{
	if (!out || !capacity)
		return 0;
	out[0] = '\0';
	if (!bytes)
		return 0;
	unsigned panel = data[0] & 3u;
	int n = 0;
	switch (data[0] & 0xf8u) {
	case 0x80:
		if (bytes < 3)
			return 0;
		n = snprintf(out, capacity, "panel=%u brightness target=%u fade=%u",
			panel, data[1], data[2]);
		break;
	case 0x98: {
		if (bytes != 2 && bytes != 6 && bytes != 12 && bytes != 22) {
			n = snprintf(out, capacity, "panel=%u select malformed len=%zu",
				panel, bytes);
			break;
		}
		if (bytes == 2) {
			n = snprintf(out, capacity, "panel=%u queue-op=%s(%u)", panel,
				control_name(data[1]), data[1] & 7u);
			break;
		}
		uint32_t first = get32(data + 2);
		uint32_t last = bytes == 6 ? first : get32(data + 6);
		unsigned period = bytes == 6 ? 50u : get16(data + 10);
		uint8_t flags = data[1];
		n = snprintf(out, capacity,
			"panel=%u select first=%u last=%u dir=%s period=%u flags=0x%02x"
			" pre-op=%s front=%u pingpong=%u",
			panel, first, last, first > last ? "rev" : "fwd", period, flags,
			control_name(flags), (flags >> 3) & 1u, (flags >> 4) & 1u);
		if (bytes == 22 && n > 0 && (size_t)n < capacity)
			snprintf(out + n, capacity - (size_t)n,
				" loop_first=%u loop_last=%u loops=%u",
				get32(data + 12), get32(data + 16), get16(data + 20));
		n = (int)strlen(out);
		break;
	}
	default:
		return 0;
	}
	return n > 0 ? strlen(out) : 0;
}
