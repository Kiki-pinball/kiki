#ifndef KIKI_CPU_INTERNAL_H
#define KIKI_CPU_INTERNAL_H

#include "cpu/cpu.h"
#include "cpu/cpu_legacy_extensions.h"

/* Private implementation contract. A new core supplies these operations;
 * clients and conformance tests include only cpu.h and its factory header. */
typedef struct {
    uint32_t models;
    uint8_t scalar_bytes, gpr_count, vector_count;
    bool separate_fp_control;
    uint64_t address_limit; /* largest representable exclusive end */
} kiki_cpu_limits_t;

#define KIKI_CPU_MODEL_BIT(model) (UINT32_C(1) << (model))

struct kiki_cpu_backend {
    const char *name;
    kiki_cpu_limits_t limits;
    kiki_cpu_status_t (*domain_open)(kiki_cpu_domain_t *);
    void (*domain_close)(kiki_cpu_domain_t *);
    kiki_cpu_status_t (*open)(kiki_cpu_t *);
    void (*close)(kiki_cpu_t *);
    kiki_cpu_status_t (*reg)(kiki_cpu_t *, kiki_cpu_register_t, void *, bool);
    kiki_cpu_status_t (*registers)(kiki_cpu_t *, const kiki_cpu_register_t *,
        void *const *, size_t, bool);
    kiki_cpu_status_t (*map)(kiki_cpu_t *, uint64_t, size_t, uint32_t, void *);
    kiki_cpu_status_t (*unmap)(kiki_cpu_t *, uint64_t, size_t);
    kiki_cpu_status_t (*protect)(kiki_cpu_t *, uint64_t, size_t, uint32_t);
    kiki_cpu_status_t (*memory)(kiki_cpu_t *, uint64_t, void *, size_t, bool);
    kiki_cpu_status_t (*invalidate)(kiki_cpu_t *, uint64_t, size_t);
    kiki_cpu_status_t (*execute)(kiki_cpu_t *, const kiki_cpu_run_t *);
    kiki_cpu_status_t (*stop)(kiki_cpu_t *, bool);
    kiki_cpu_status_t (*clear_exclusive)(kiki_cpu_t *);
    kiki_cpu_status_t (*hook_add)(kiki_cpu_hook_t *);
    void (*hook_remove)(kiki_cpu_hook_t *);
    kiki_cpu_status_t (*context_save)(kiki_cpu_context_t *);
    kiki_cpu_status_t (*context_restore)(kiki_cpu_context_t *);
    void (*context_close)(kiki_cpu_context_t *);
    kiki_cpu_status_t (*domain_shared)(kiki_cpu_domain_t *, bool);
    kiki_cpu_status_t (*domain_clear)(kiki_cpu_domain_t *);
    kiki_cpu_status_t (*map_batch)(kiki_cpu_t *, const kiki_cpu_mapping_t *, size_t);
    kiki_cpu_status_t (*map_anonymous)(kiki_cpu_t *, uint64_t, size_t, uint32_t);
    kiki_cpu_status_t (*regions)(kiki_cpu_t *, kiki_cpu_region_t **, uint32_t *);
    kiki_cpu_status_t (*mapping_count)(kiki_cpu_t *, uint32_t *);
    kiki_cpu_status_t (*page_size)(kiki_cpu_t *, size_t *);
    kiki_cpu_status_t (*flush)(kiki_cpu_t *);
    kiki_cpu_status_t (*cmpxchg32)(kiki_cpu_t *, uint64_t, uint32_t, uint32_t, bool *);
    kiki_cpu_status_t (*state_create)(kiki_cpu_t *, kiki_cpu_state_t *);
    kiki_cpu_status_t (*state_capture)(kiki_cpu_t *, kiki_cpu_state_t *);
    kiki_cpu_status_t (*state_restore)(kiki_cpu_t *, const kiki_cpu_state_t *);
    void (*state_close)(kiki_cpu_state_t *);
    /* Pure model metadata: must not inspect mutable CPU or host state. */
    uint64_t (*features)(kiki_cpu_model_t);
    kiki_cpu_status_t (*check_memory)(kiki_cpu_t *, uint64_t, size_t, uint32_t);
    kiki_cpu_status_t (*mutate_backing)(kiki_cpu_t *, void *, size_t,
        kiki_cpu_backing_mutation_fn, void *);
    const kiki_cpu_legacy_extensions_t *legacy_extensions;
    kiki_cpu_status_t (*map_host_ram)(kiki_cpu_t *, uint64_t, size_t, uint32_t, void *);
};

struct kiki_cpu_domain {
    const kiki_cpu_backend_t *backend;
    kiki_cpu_model_t model;
    size_t cpu_count;
    void *implementation;
    uint32_t flags;
    kiki_cpu_t *cpus;
};

struct kiki_cpu {
    const kiki_cpu_backend_t *backend;
    kiki_cpu_domain_t *domain;
    kiki_cpu_model_t model;
    void *implementation;
    bool borrowed;
    bool executing;
    uint32_t callback_depth;
    kiki_cpu_hook_t *hooks;
    kiki_cpu_context_t *contexts;
    kiki_cpu_t *domain_next;
};

struct kiki_cpu_hook {
    bool quiescent;
    kiki_cpu_t *cpu;
    uint32_t events;
    uint64_t begin, end;
    kiki_cpu_event_fn callback;
    void *user;
    void *implementation;
    kiki_cpu_hook_t *next;
};

struct kiki_cpu_context {
    kiki_cpu_t *cpu;
    void *implementation;
    kiki_cpu_context_t *next;
};

struct kiki_cpu_state {
    const kiki_cpu_backend_t *backend;
    kiki_cpu_model_t model;
    void *implementation;
    size_t size;
    bool captured;
};

bool kiki_cpu_deliver(kiki_cpu_hook_t *hook, const kiki_cpu_event_t *event);
bool kiki_cpu_hook_matches(const kiki_cpu_hook_t *hook, const kiki_cpu_event_t *event);
#endif
