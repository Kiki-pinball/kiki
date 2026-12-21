#ifndef KIKI_CPU_LEGACY_EXTENSIONS_H
#define KIKI_CPU_LEGACY_EXTENSIONS_H

#include "cpu/cpu.h"

/* Private migration support, not a required core or architectural capability.
 * A backend may supply this immutable, static-lifetime table; absent extensions
 * never select another backend. Keep native types out of kernel code. */
enum {
    KIKI_CPU_LEGACY_MEMORY_NONE = 0,
    KIKI_CPU_LEGACY_MEMORY_MAP_PTR = 1,
    KIKI_CPU_LEGACY_MEMORY_UNMAP = 2
};

typedef struct {
    uint32_t operation;
    /* Historical diagnostic number, not kiki_cpu_status_t. */
    uint32_t result;
    uint64_t address, size;
    uint64_t total_ns, validation_ns, backend_ns, mapped_blocks_ns;
    uint64_t restore_jit_ns, region_init_ns, subregion_update_ns;
    uint64_t explicit_tlb_flush_ns, invalidate_ns, mapped_block_remove_ns;
    uint64_t transaction_commits, transaction_ns;
    uint64_t flatview_attempts, flatview_successes, flatview_attempt_ns;
    uint64_t flatview_resets, flatview_reset_ns, topology_set_ns;
    uint64_t global_listener_ns, region_listener_ns, flatviews_generated;
    uint64_t topology_generate_ns, dispatcher_build_ns, generated_ranges;
    uint64_t max_generated_ranges, max_mapped_blocks;
    uint64_t tb_invalidate_ns, tlb_invalidate_ns;
} kiki_cpu_legacy_memory_record_t;

typedef struct kiki_cpu_legacy_extensions {
    /* Existing native profiling gates, independent of ISA feature reporting. */
    bool native_diagnostics_available;
    /* Latent native ARM926 FP backing for existing ARMv7 clone policy only. */
    kiki_cpu_status_t (*copy_arm926_fp)(kiki_cpu_t *source,
        kiki_cpu_t *destination);
    /* Caller serializes a begin / one memory operation / end transaction.
     * End always attempts disable, even when query fails; return value is
     * query success and disabled independently reports disable success. */
    int (*memory_diagnostics_begin)(kiki_cpu_t *cpu);
    int (*memory_diagnostics_end)(kiki_cpu_t *cpu,
        kiki_cpu_legacy_memory_record_t *record, int *disabled);
} kiki_cpu_legacy_extensions_t;

const kiki_cpu_legacy_extensions_t *kiki_cpu_legacy_extensions_get(
    kiki_cpu_t *cpu);

#endif
