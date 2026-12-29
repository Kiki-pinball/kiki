#ifndef KIKI_NODEBUS_DRIVER_ROW_H
#define KIKI_NODEBUS_DRIVER_ROW_H

#include "platforms/spike/kernel/nodebus_driver_program.h"
#include "platforms/spike/kernel/nodebus_lighting.h"

#define NODEBUS_DRIVER_ROWS 9u

/* Encoded switch references/conditions are retained without collapsing their
 * polarity or selector bits. Configuration and remaining counters have distinct
 * lifetimes; nodebus_driver_service owns their switch-service transitions. */
typedef struct {
	uint16_t window_ticks, window_reload_ticks;
	uint16_t cutoff_kick_ticks;
	uint8_t trigger_references[5], trigger_conditions[5];
	uint8_t cutoff_reference;
	uint8_t recycle_references[2], recycle_conditions[2];
	uint8_t notification_references[2];
	uint8_t repeat_count, repeats_remaining;
	uint8_t activation_limit, activations_remaining;
	uint8_t disable_after_triggers;
	uint8_t window_count, window_skip;
	uint8_t recycle_clamp_driver;
} nodebus_driver_rule_t;

/* Ordinary state touched by qualified CPU commands and preset activation.
 * Active waveform and saved configuration have distinct lifetimes. The typed
 * state represents the fields used by the qualified configuration handler
 * and ordinary/reflex service. */
typedef struct {
	nodebus_driver_program_t active;
	uint16_t saved_kick_level, saved_hold_level;
	uint16_t saved_kick_ticks, saved_hold_ticks;
	uint16_t saved_delay_ticks, saved_recycle_ticks, saved_cooldown_ticks;
	uint16_t stop_delay_ticks;
	uint16_t recycle_minimum_ticks[2];
	uint8_t stop_references[2];
	uint8_t flags;
	/* Pending 1280 Hz board check, independent of the saved preset. */
	uint8_t self_test;
	nodebus_driver_rule_t rule;
} nodebus_driver_row_t;

typedef enum {
	NODEBUS_DRIVER_CONFIG_BASE = 1,
	NODEBUS_DRIVER_CONFIG_EXTENDED = 2,
	/* LPC1313 1.39: extended payload, retires replaced notification references. */
	NODEBUS_DRIVER_CONFIG_REPLACE_NOTIFICATIONS = 3,
	/* LPC1313 1.43 retains extended rows/retirement, but replaces command45
	 * pattern playback with a separate ten-record configuration handler. */
	NODEBUS_DRIVER_CONFIG_PIN143 = 4,
	/* Same ten-record command45, with the permissive pre-1.43 lamp parser. */
	NODEBUS_DRIVER_CONFIG_PIN142 = 5
} nodebus_driver_config_layout_t;

static inline int nodebus_driver_config_records(unsigned layout)
{
	return layout == NODEBUS_DRIVER_CONFIG_PIN142 || layout == NODEBUS_DRIVER_CONFIG_PIN143;
}

static inline int nodebus_driver_config_extended(unsigned layout)
{
	return layout == NODEBUS_DRIVER_CONFIG_EXTENDED ||
		layout == NODEBUS_DRIVER_CONFIG_REPLACE_NOTIFICATIONS ||
		nodebus_driver_config_records(layout);
}

static inline int nodebus_driver_config_valid(unsigned layout)
{
	return layout == NODEBUS_DRIVER_CONFIG_BASE || nodebus_driver_config_extended(layout);
}

static inline int nodebus_driver_config_retires_notifications(unsigned layout)
{
	return layout == NODEBUS_DRIVER_CONFIG_REPLACE_NOTIFICATIONS ||
		nodebus_driver_config_records(layout);
}

/* A requested virtual-switch update, returned for the enclosing node to apply.
 * No callback runs inside the row mutation. Configuration can produce one
 * request, including when the same reference was already configured.
 * force_change requests a change mark even when the value is already equal;
 * configuration leaves it zero (a changed value can still mark a change). */
typedef struct {
	uint8_t valid, index, value, force_change;
} nodebus_driver_notification_t;

/* Pure validation of a qualified normalized 41 payload. Return the consumed
 * prefix size (1, 47 or 48), or zero for an invalid layout/index/length.
 * Full forms ignore trailing bytes; length1 is only the extended clear. */
size_t nodebus_driver_config_payload_size(nodebus_driver_config_layout_t layout,
	const uint8_t *payload, size_t length);

/* Full normalized 41 payload. The caller selects the layout from an exact
 * qualified image: BASE needs >=47 bytes; EXTENDED needs >=48 or length1 clear.
 * Other short forms are invalid, not implicit zero-padded configurations.
 * Return 1 accepted or -1 invalid; invalid calls preserve state and notification.
 * Accepted calls release fade ownership, retain active counters and flags, and
 * replace saved configuration. The notification describes the original helper
 * request, not its later virtual-switch/delivery effects or interrupt timing.
 * Serialize all rows/fades; arguments and output storage must be disjoint. */
int nodebus_driver_rows_configure(nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS],
	nodebus_pinnode_driver_fade_t fades[NODEBUS_DRIVER_ROWS],
	nodebus_driver_config_layout_t layout, const uint8_t *payload, size_t length,
	nodebus_driver_notification_t *notification);

/* Return 0 when the active recycle counter rejects activation; otherwise 1.
 * Accepted activation releases fade ownership, retaining fade values and
 * GPIO carry. Any nonzero local flag uses the local-activation flag transition.
 * Both objects are nonnull, disjoint and owned by the enclosing node lock. */
int nodebus_driver_row_activate(nodebus_driver_row_t *row,
	nodebus_pinnode_driver_fade_t *fade, int local);

/* Full-power one-tick 40 with no hold, ramp, delay or trailing options. */
int nodebus_driver_is_self_test(uint8_t command, const uint8_t *payload, size_t length);

/* Complete normalized 40/4D payload, including its physical driver index.
 * Return 1 accepted, 0 interlock rejection, -1 invalid, -2 unsupported.
 * Rejections preserve every row/fade. Reject empty/truncated 40 rather than
 * reproducing original reads beyond declared payload. 40 length1 activates
 * the preset; lengths9/10 install basic drive, 11..13 add delay, >=14 add
 * stop reference/delay. 4D clears active drive and shared timing parameters
 * but retains saved power/duration. No method publishes output or reads time.
 * The caller serializes all node rows/fades; buffers must not overlap them. */
int nodebus_driver_rows_command(nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS],
	nodebus_pinnode_driver_fade_t fades[NODEBUS_DRIVER_ROWS], uint8_t command,
	const uint8_t *payload, size_t length);

#endif
