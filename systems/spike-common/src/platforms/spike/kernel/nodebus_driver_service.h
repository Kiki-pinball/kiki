#ifndef KIKI_NODEBUS_DRIVER_SERVICE_H
#define KIKI_NODEBUS_DRIVER_SERVICE_H

#include "platforms/spike/kernel/nodebus_driver_row.h"

typedef struct {
	uint64_t levels, changed;
} nodebus_driver_inputs_t;

typedef struct {
	uint16_t ordinary[NODEBUS_DRIVER_ROWS];
	uint16_t ordinary_level[NODEBUS_DRIVER_ROWS];
	nodebus_driver_notification_t notifications[2 * NODEBUS_DRIVER_ROWS];
	uint8_t notification_count, used_kicks;
} nodebus_driver_service_result_t;

/* One ordinary/reflex service pass in the supplied permutation of all nine
 * drivers. The node owner supplies the raw input snapshot and XOR change mask;
 * NULL inputs skips switch rules but still maintains admitted row counters.
 * Admission is evaluated once, before reflex activation. Notifications retain
 * original order and duplicates; no callback runs here. Each notification
 * updates inputs->levels before the next row reads it; inputs->changed remains
 * the initial scan XOR. The node owner applies registration/change-mark effects
 * from the returned requests and retains the initial levels as scan history.
 * Returns 1, or -1 without mutation for invalid pointers/layout/order. Conditions
 * that reference a nonexistent row fail closed rather than reading past rows.
 * Startup/recovery, raw history, pattern/fade service and final inhibition are
 * outside this pass. Serialize all state; arguments/results must be disjoint. */
int nodebus_driver_rows_tick(nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS],
	nodebus_pinnode_driver_fade_t fades[NODEBUS_DRIVER_ROWS],
	nodebus_driver_config_layout_t layout, const uint8_t order[NODEBUS_DRIVER_ROWS],
	uint8_t kick_limit, int receive_active, nodebus_driver_inputs_t *inputs,
	nodebus_driver_service_result_t *result);

/* The plain pin-node owner uses this single-row phase to interleave notification
 * bookkeeping and final output selection before visiting the next row. Start
 * with a zeroed result, call once per row in validated order, and retain the
 * same input scan/used-kick count throughout. Invalid arguments or insufficient
 * notification capacity return -1 without mutation. */
int nodebus_driver_row_service(nodebus_driver_row_t rows[NODEBUS_DRIVER_ROWS],
	nodebus_pinnode_driver_fade_t fades[NODEBUS_DRIVER_ROWS],
	nodebus_driver_config_layout_t layout, unsigned index, uint8_t kick_limit,
	int receive_active, nodebus_driver_inputs_t *inputs,
	nodebus_driver_service_result_t *result);

#endif
