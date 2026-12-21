#include "platforms/spike/kernel/nodebus_coil_program.h"
#include "host/host_spin.h"

#include <stdlib.h>
#include <string.h>

enum { COIL4_1112_133 = 1, COIL4_1313_133, COIL4_1313_142 };

static void lock_program(nodebus_coil_program_t *p)
{
	host_fast_lock(&p->lock);
}

static void unlock_program(nodebus_coil_program_t *p)
{
	host_fast_unlock(&p->lock);
}

static uint64_t ticks_now(uint64_t ms)
{
	return ms <= UINT64_MAX / 32 ? ms * 32 : UINT64_MAX;
}

static uint16_t little16(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

void nodebus_coil_program_init(nodebus_coil_program_t *p,
	const machine_profile_t *profile)
{
	memset(p, 0, sizeof(*p));
	host_fast_lock_init(&p->lock);
	kiki_coil_ring_init(&p->events);
	if (!profile) return;
	for (size_t i = 0; i < profile->driver_count; ++i) {
		const machine_driver_t *row = &profile->drivers[i];
		if (row->slot >= 32 || row->dr_idx >= 9 ||
		    !(profile->coil_program_driver_masks[row->slot] & (1u << row->dr_idx)) ||
		    row->kind == MACHINE_DRIVER_SERVO || !row->manual_id)
			continue;
		char *end;
		unsigned long id = strtoul(row->manual_id, &end, 10);
		if (!*row->manual_id || *end || id > UINT32_MAX ||
		    p->count == NODEBUS_COIL_PROGRAM_CAPACITY) continue;
		nodebus_coil_program_driver_t *d = &p->drivers[p->count++];
		d->manual_id = (uint32_t)id;
		d->slot = row->slot;
		d->index = row->dr_idx;
		/* The explicit mask, board type/version and chip must agree. The
		 * LPC1112 parser lacks the LPC1313 inhibit notification. */
		if (profile->nodebus) {
			for (size_t j = 0; j < profile->nodebus->slot_version_count; ++j) {
				const machine_nodebus_slot_version_t *v = &profile->nodebus->slot_versions[j];
				if (v->slot == row->slot && v->firmware_v0 == 4 &&
				    v->firmware_v1 == 1 && (v->firmware_v2 == 33 || v->firmware_v2 == 42) && !v->firmware_v3)
					for (size_t k = 0; k < profile->nodebus->populated_slot_count; ++k) {
						const machine_nodebus_slot_t *s = &profile->nodebus->populated_slots[k];
						if (s->slot != row->slot) continue;
						if (s->chip_id == 0x2c40102bu)
							d->coil4 = v->firmware_v2 == 42 ? COIL4_1313_142 : COIL4_1313_133;
						else if (v->firmware_v2 == 33 && s->chip_id == 0x042d502bu)
							d->coil4 = COIL4_1112_133;
					}
			}
		}
	}
}

static void publish(nodebus_coil_program_t *p, nodebus_coil_program_driver_t *d,
	uint8_t level, int repeat, const nodebus_program_observers_t *o)
{
	if (d->masked) level = 0;
	if (!repeat && d->published == level) return;
	/* Explicit phase transitions own expiry; duration zero also prevents host
	 * pulse filters from discarding legitimate sub-30-ms firmware programs. */
	if (kiki_coil_ring_push(&p->events, d->manual_id, level, 0) != KIKI_COIL_RING_PUSHED)
		return;
	d->published = level;
	(void)o; /* The existing coil-delivery hook publishes output observers. */
}

static void notify(nodebus_coil_program_driver_t *d, uint8_t reference,
	int active, const nodebus_program_observers_t *o)
{
	if (!(reference & 0x40)) return;
	/* LPC1313 1.37 reports local-rule feedback active-low regardless of bit7. */
	int closed = !active;
	if (d->notification_valid && d->notification_state == closed) return;
	d->notification_valid = 1;
	d->notification_state = (uint8_t)closed;
	if (o && o->notify) o->notify(d->slot, reference & 63, closed, o->user);
}

static void service(nodebus_coil_program_t *p, nodebus_coil_program_driver_t *d,
	uint64_t now, const nodebus_program_observers_t *o)
{
	if (d->coil4 >= COIL4_1313_133 && d->inhibit_notification && now >= d->recycle_due) {
		notify(d, d->inhibit_notification, 0, o);
		d->inhibit_notification = 0;
	}
	if (d->phase && now >= d->end_due) {
		d->phase = 0;
		notify(d, d->active_notification, 0, o);
	} else if (d->phase == 1 && now >= d->kick_due) {
		d->phase = 2;
	}
	publish(p, d, d->phase == 1 ? d->active_kick :
		d->phase == 2 ? d->active_hold : 0, 0, o);
}

static void start(nodebus_coil_program_t *p, nodebus_coil_program_driver_t *d,
	uint8_t kick, uint16_t kick_ticks, uint8_t hold, uint16_t hold_ticks,
	uint8_t notification, uint64_t now, const nodebus_program_observers_t *o)
{
	if (!notification) notify(d, d->active_notification, 0, o);
	d->local = notification != 0;
	d->active_kick = kick;
	d->active_hold = hold;
	d->active_notification = notification;
	d->kick_due = now + (uint64_t)kick_ticks * 25;
	d->end_due = d->kick_due + (uint64_t)hold_ticks * 25;
	d->phase = kick_ticks ? 1 : hold_ticks ? 2 : 0;
	publish(p, d, kick_ticks ? kick : hold_ticks ? hold : 0,
		kick_ticks || hold_ticks, o);
	notify(d, notification, d->phase != 0, o);
}

/* D&D LE 1.10.0 pinnode LPC1313 1.37, SHA-256 5d04f8a1...:
 * dispatcher 0x3498; tick 0x1ddc. Qualify the observed two-phase rule and
 * same-driver idle condition; other interlocks/stages remain unsupported. */
static int supported_config(const uint8_t *b, size_t n)
{
	if (n != 48 || b[47] != 0xff) return 0;
	if (b[35] && b[35] != (uint8_t)((b[0] << 4) | 2)) return 0;
	if ((b[23] || b[24]) && b[29]) return 0;
	if ((b[23] && !(b[23] & 0x40)) ||
	    (b[24] && !(b[24] & 0x40)) ||
	    (b[29] && !(b[29] & 0x40)) ||
	    (b[33] && !(b[33] & 0x40))) return 0;
	for (size_t i = 7; i < 47; ++i)
		if (i != 11 && i != 12 && i != 23 && i != 24 && i != 29 && i != 33 && i != 35 && b[i]) return 0;
	return 1;
}

/* Metallica coil4 LPC1112/101 1.33, SHA-256 73e42962...:
 * dispatcher 0x2486, service 0x17f0. Only the observed motor shape is
 * qualified: saved kick/hold, zero-delay stop and same-edge one-tick inhibit.
 * LPC1313 SHA-256 7a934885... (dispatcher 0x32cc, service 0x1cc0)
 * additionally reports inhibit transitions through byte 34. LPC1112 ignores it.
 * LPC1313 1.42 (804a297d..., dispatcher 0x3264, service 0x1c94) adds
 * selector 47. The 1.05.0 game sends 0xff for an unlinked motor. */
static int supported_coil4_config(uint8_t model, const uint8_t *b, size_t n)
{
	if (model == COIL4_1313_142) {
		if (n != 48 || (b[47] && b[47] != 0xff)) return 0;
		--n;
	}
	if (n != 47 || b[0] >= 4) return 0;
	int clear = 1;
	for (size_t i = 1; i < n; ++i) clear &= b[i] == 0;
	if (clear) return 1; /* Full configuration clear retains explicit motion. */
	if (b[17] != 1 ||
	    !(b[27] & 0x40) || b[28] != b[27] || b[34] != 0xff) return 0;
	for (size_t i = 7; i < n; ++i)
		if (i != 17 && i != 27 && i != 28 && i != 34 && b[i]) return 0;
	return 1;
}

int nodebus_coil_program_command(nodebus_coil_program_t *p, uint8_t slot,
	uint8_t command, const uint8_t *b, size_t n, uint64_t ms,
	const nodebus_program_observers_t *o)
{
	if (!p || !b || !n) return -1;
	nodebus_coil_program_driver_t *d = NULL;
	int owns_slot = 0;
	for (size_t i = 0; i < p->count; ++i) {
		if (p->drivers[i].slot != slot) continue;
		owns_slot = 1;
		if (p->drivers[i].index == b[0]) d = &p->drivers[i];
	}
	if (!owns_slot || (command != 0x46 && !d)) return -1;
	lock_program(p);
	uint64_t now = ticks_now(ms);
	for (size_t i = 0; i < p->count; ++i) service(p, &p->drivers[i], now, o);
	/* 1.42 short Configure zero-fills the payload after the selector
	 * (0x3614). It removes the stop rule without stopping a CPU drive. */
	uint8_t clear[48] = {0};
	if (command == 0x41 && n == 1 && d && d->coil4 == COIL4_1313_142) {
		clear[0] = b[0];
		b = clear;
		n = sizeof(clear);
	}
	int handled = 1;
	if (command == 0x46 && n == 2) {
		uint16_t mask = little16(b);
		for (size_t i = 0; i < p->count; ++i) {
			nodebus_coil_program_driver_t *row = &p->drivers[i];
			if (row->slot != slot) continue;
			row->masked = (mask >> row->index) & 1;
			service(p, row, now, o);
		}
	} else if (command == 0x40 && n == 9 && !b[7] && !b[8]) {
		if (now >= d->recycle_due) {
			d->recycle_ticks = 0;
			d->stop_reference = d->inhibit_ticks = 0;
			start(p, d, b[1], little16(b + 2), b[4], little16(b + 5),
				0, now, o);
		}
	} else if (command == 0x40 && n == 1) {
		if (now >= d->recycle_due) {
			d->recycle_due = now + (uint64_t)d->recycle_ticks * 25;
			start(p, d, d->kick, d->kick_ticks, d->hold, d->hold_ticks,
				0, now, o);
		}
	} else if (command == 0x4d && n == 1 && (!d->coil4 || d->coil4 == COIL4_1313_142)) {
		/* 0x3318 sends an empty live drive to 0x1b28. The saved kick
		 * survives, but the live motor stop reference does not. */
		if (d->coil4) d->stop_reference = d->inhibit_ticks = 0;
		d->recycle_ticks = 0;
		d->recycle_due = 0;
		start(p, d, 0, 0, 0, 0, 0, now, o);
	} else if (command == 0x41 && n == 1 && !d->coil4) {
		/* Firmware clears an autonomous rule's drive, but does not interrupt
		 * an explicit CPU drive. Removing the notification does not emit an
		 * invented release edge on its former virtual switch. */
		if (d->local) {
			d->active_notification = 0;
			start(p, d, 0, 0, 0, 0, 0, now, o);
		}
		d->kick = d->hold = d->trigger = d->secondary_trigger = d->notification = 0;
		d->require_idle = 0;
		d->kick_ticks = d->hold_ticks = d->recycle_ticks = 0;
	} else if (command == 0x41 && d->coil4 && supported_coil4_config(d->coil4, b, n)) {
		d->kick = b[1]; d->kick_ticks = little16(b + 2);
		d->hold = b[4]; d->hold_ticks = little16(b + 5);
		d->stop_reference = b[27]; d->inhibit_ticks = b[17];
		/* 1.42 retires a removed inhibit reference low at 0x35b8. */
		if (d->coil4 == COIL4_1313_142 && d->inhibit_notification && !b[34])
			notify(d, d->inhibit_notification, 0, o);
		if (d->notification != b[34]) d->notification_valid = 0;
		d->notification = d->coil4 >= COIL4_1313_133 ? b[34] : 0;
		if (d->inhibit_notification) d->inhibit_notification = d->notification;
	} else if (command == 0x41 && !d->coil4 && supported_config(b, n)) {
		d->kick = b[1]; d->kick_ticks = little16(b + 2);
		d->hold = b[4]; d->hold_ticks = little16(b + 5);
		d->trigger = b[23] ? b[23] : b[24] ? b[24] : b[29];
		d->secondary_trigger = b[23] ? b[24] : 0;
		d->recycle_ticks = little16(b + 11);
		d->require_idle = b[35] != 0;
		d->notification_valid = 0;
		d->notification = b[33];
		notify(d, d->notification, 0, o);
	} else {
		/* A replacement we cannot interpret must not leave an old switch
		 * rule or short-trigger program armed. An already running drive keeps
		 * its deadline; unsupported fields cannot invent a replacement. */
		if (command == 0x41 && d) {
			d->kick = d->hold = d->trigger = d->secondary_trigger = d->notification = 0;
			d->require_idle = 0;
			d->kick_ticks = d->hold_ticks = d->recycle_ticks = 0;
			/* Keep a running motor's proven stop rule until its deadline.
			 * An unsupported replacement must not remove that protection. */
		}
		++p->unsupported;
		handled = 0;
	}
	unlock_program(p);
	return handled;
}

void nodebus_coil_program_switch(nodebus_coil_program_t *p, uint8_t slot,
	uint8_t bit, int closed, uint64_t ms, const nodebus_program_observers_t *o)
{
	lock_program(p);
	uint64_t now = ticks_now(ms);
	for (size_t i = 0; i < p->count; ++i) {
		nodebus_coil_program_driver_t *d = &p->drivers[i];
		service(p, d, now, o);
		if (d->slot != slot) continue;
		if (d->coil4) {
			/* Only changed physical edges reach this function. The controller
			 * samples active-low raw contacts: bit7 selects the raw level.
			 * Already being at a limit is not an invented new edge. */
			if (d->stop_reference && (d->stop_reference & 63) == bit &&
			    !!closed != !!(d->stop_reference & 0x80)) {
				d->recycle_due = now + (uint64_t)d->inhibit_ticks * 25;
				d->phase = 0;
				publish(p, d, 0, 0, o);
				if (d->coil4 >= COIL4_1313_133 && d->inhibit_ticks) {
					d->inhibit_notification = d->notification;
					notify(d, d->notification, 1, o);
				}
			}
			continue;
		}
		int primary = d->trigger && (d->trigger & 63) == bit &&
			!!closed == !!(d->trigger & 0x80);
		int secondary = d->secondary_trigger && (d->secondary_trigger & 63) == bit &&
			!!closed == !!(d->secondary_trigger & 0x80);
		uint8_t last = d->secondary_trigger ? d->secondary_trigger : d->trigger;
		int inhibited = now < d->recycle_due;
		/* LPC1313 1.37 condition 0x1750 tests the uint16 sum of remaining
		 * kick/hold ticks, even for masked or zero-power drives. service above
		 * has already expired a completed waveform; round remaining ticks up. */
		int idle_allowed = !d->require_idle || !d->phase ||
			(uint16_t)((d->end_due - now + 24) / 25) == 0;
		/* Firmware refreshes recycle on either edge of the last configured
		 * reference while inhibited; earlier refs refresh only on activation.
		 * A condition-rejected edge cannot begin a new inhibit interval. */
		if (((primary || secondary) && (inhibited || idle_allowed)) ||
		    (inhibited && last && (last & 63) == bit))
			d->recycle_due = now + (uint64_t)d->recycle_ticks * 25;
		if ((primary || secondary) && !inhibited && idle_allowed) {
			start(p, d, d->kick, d->kick_ticks, d->hold, d->hold_ticks,
				d->notification, now, o);
			d->local = 1;
		}
	}
	unlock_program(p);
}

size_t nodebus_coil_program_poll(nodebus_coil_program_t *p,
	kiki_coil_event_t *events, size_t capacity, uint64_t ms,
	const nodebus_program_observers_t *o)
{
	lock_program(p);
	for (size_t i = 0; i < p->count; ++i)
		service(p, &p->drivers[i], ticks_now(ms), o);
	size_t count = kiki_coil_ring_poll(&p->events, events, capacity);
	unlock_program(p);
	return count;
}

size_t nodebus_coil_program_pending(nodebus_coil_program_t *p)
{
	lock_program(p);
	size_t pending = kiki_coil_ring_pending(&p->events);
	for (size_t i = 0; i < p->count; ++i)
		pending += p->drivers[i].phase != 0 || p->drivers[i].inhibit_notification != 0;
	unlock_program(p);
	return pending;
}

void nodebus_coil_program_rebase(nodebus_coil_program_t *p,
	uint64_t captured_ms, uint64_t restored_ms)
{
	for (size_t i = 0; i < p->count; ++i) {
		nodebus_coil_program_driver_t *d = &p->drivers[i];
		uint64_t captured = ticks_now(captured_ms), restored = ticks_now(restored_ms);
		if (d->recycle_due)
			d->recycle_due = restored + (d->recycle_due > captured ? d->recycle_due - captured : 0);
		if (!d->phase) continue;
		d->kick_due = restored + (d->kick_due > captured ? d->kick_due - captured : 0);
		d->end_due = restored + (d->end_due > captured ? d->end_due - captured : 0);
	}
}
