#ifndef KIKI_STARTUP_H
#define KIKI_STARTUP_H
#include "api/kiki_event_queue_diagnostics.h"

/* Serialized by the owner. Independent of optional diagnostic trace state. */
typedef struct {
    uint64_t generation;
    uint32_t reason;
    uint64_t task, sp, lr;
    uint32_t tid;
    unsigned supported, entered, armed, completed, latched;
} kiki_startup_observer_t;

enum { KIKI_STARTUP_BOOT_ENTRY, KIKI_STARTUP_NODE_ENTRY,
       KIKI_STARTUP_ROOT_ENTRY, KIKI_STARTUP_ROOT_RETURN,
       KIKI_STARTUP_ROOT_CONTINUATION, KIKI_STARTUP_HOOK_FAILURE,
       KIKI_STARTUP_RESTORE, KIKI_STARTUP_READ_FAILURE };

int kiki_startup_resolve(const machine_startup_profile_t *,
    kiki_runtime_platform_t, uint32_t, machine_startup_profile_t *);
void kiki_startup_reset(kiki_startup_observer_t *, unsigned supported, uint32_t reason);
void kiki_startup_event(kiki_startup_observer_t *, const machine_startup_profile_t *,
    const machine_event_queue_profile_t *, unsigned event, uint32_t tid,
    uint32_t sp, uint32_t lr, kiki_event_queue_read_fn, void *);
void kiki_startup_snapshot(kiki_startup_observer_t *, const machine_startup_profile_t *,
    const machine_event_queue_profile_t *, kiki_event_queue_read_fn, void *,
    kiki_runtime_startup_status_t *);
#endif
