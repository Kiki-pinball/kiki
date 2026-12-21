/*
 * devbus_driver_op.h — devbus event source-tag -> driver_op mapping.
 *
 * Kept in a header (not inside shim_devbus.c) so the nodebus unit tests, which
 * compile shim_nodebus.c but stub out shim_devbus.c, can pin the mapping.
 */
#ifndef KIKI_DEVBUS_DRIVER_OP_H
#define KIKI_DEVBUS_DRIVER_OP_H

#include <string.h>

/* nodebus_40* (CoilTrigger), nodebus_41 (CoilSequence ramp) and nodebus_45
 * (CoilShiftData) are coil fires; nodebus_46 masks, nodebus_4d releases.
 * nodebus_41_config is the 47-byte CoilConfig form: it describes a driver
 * without energizing it, so it is neither a fire nor an actuation. Consumers
 * that animate or chart coils must exclude "config"; it carries the coil's
 * configured kick/hold PWM, not a drive level. */
static inline const char *devbus_driver_op_from_source(const char *source) {
    if (!source) return "unknown";
    if (strcmp(source, "node_pin_drive") == 0) return "fire";
    if (strcmp(source, "node_pin_stop") == 0) return "release";
    if (strcmp(source, "node_program_drive") == 0) return "fire";
    if (strcmp(source, "node_program_stop") == 0) return "release";
    if (strcmp(source, "node_motor_stop") == 0) return "release";
    if (strcmp(source, "node_motor_refresh") == 0) return "fire";
    if (strcmp(source, "nodebus_41_config") == 0) return "config";
    if (strncmp(source, "nodebus_40", 10) == 0 ||
        strcmp(source, "nodebus_41") == 0 ||
        strcmp(source, "nodebus_45") == 0) {
        return "fire";
    }
    if (strcmp(source, "nodebus_46") == 0) return "mask";
    if (strcmp(source, "nodebus_4d") == 0) return "release";
    return "unknown";
}

#endif /* KIKI_DEVBUS_DRIVER_OP_H */
