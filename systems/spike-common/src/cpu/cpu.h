#ifndef KIKI_CPU_H
#define KIKI_CPU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Internal execution interface, not the public machine ABI. No backend enums,
 * native pointers, host scheduling policy or Linux syscall policy belong here. */
typedef struct kiki_cpu_backend kiki_cpu_backend_t;
typedef struct kiki_cpu_domain kiki_cpu_domain_t;
typedef struct kiki_cpu kiki_cpu_t;
typedef struct kiki_cpu_context kiki_cpu_context_t;
typedef struct kiki_cpu_hook kiki_cpu_hook_t;
typedef struct kiki_cpu_state kiki_cpu_state_t;

typedef enum {
    KIKI_CPU_ARMV5TE = 1,
    KIKI_CPU_ARMV7,
    KIKI_CPU_AARCH64
} kiki_cpu_model_t;
#define KIKI_CPU_MODEL_LAST KIKI_CPU_AARCH64

/* Guest-advertisable architectural groups, not an inventory of individual
 * decoded instructions or a claim that the entire model is implemented.
 * Partial groups stay absent even when some of their instructions work.
 * These are CPU capabilities; OS-specific auxiliary-vector bits belong in
 * the process loader. They do not depend on current FP enable/control state. */
#define KIKI_CPU_FEATURE_ARM_SWP       (UINT64_C(1) << 0)
#define KIKI_CPU_FEATURE_ARM_HALF      (UINT64_C(1) << 1)
#define KIKI_CPU_FEATURE_ARM_THUMB     (UINT64_C(1) << 2)
#define KIKI_CPU_FEATURE_ARM_FAST_MULT (UINT64_C(1) << 3)
#define KIKI_CPU_FEATURE_ARM_EDSP      (UINT64_C(1) << 4)
#define KIKI_CPU_FEATURE_ARM_VFP       (UINT64_C(1) << 5)
#define KIKI_CPU_FEATURE_ARM_THUMBEE   (UINT64_C(1) << 6)
#define KIKI_CPU_FEATURE_ARM_NEON      (UINT64_C(1) << 7)
#define KIKI_CPU_FEATURE_ARM_VFPV3     (UINT64_C(1) << 8)
#define KIKI_CPU_FEATURE_ARM_TLS       (UINT64_C(1) << 9)
#define KIKI_CPU_FEATURE_ARM_VFPD32    (UINT64_C(1) << 10)

typedef enum {
    KIKI_CPU_OK = 0,
    KIKI_CPU_INVALID_ARGUMENT,
    KIKI_CPU_NOT_SUPPORTED,
    KIKI_CPU_NO_MEMORY,
    KIKI_CPU_BUSY,
    KIKI_CPU_MAP_ERROR,
    KIKI_CPU_READ_UNMAPPED,
    KIKI_CPU_WRITE_UNMAPPED,
    KIKI_CPU_FETCH_UNMAPPED,
    KIKI_CPU_READ_PROTECTED,
    KIKI_CPU_WRITE_PROTECTED,
    KIKI_CPU_FETCH_PROTECTED,
    KIKI_CPU_UNALIGNED,
    KIKI_CPU_INVALID_INSTRUCTION,
    KIKI_CPU_EXCEPTION,
    KIKI_CPU_BACKEND_ERROR
} kiki_cpu_status_t;

enum {
    KIKI_CPU_READ = 1,
    KIKI_CPU_WRITE = 2,
    KIKI_CPU_EXEC = 4,
    KIKI_CPU_PAGE_SIZE = 4096,
    KIKI_CPU_REGISTER_BATCH_MAX = 128
};

/* GPR: A32 R0..R15 (4 bytes), A64 X0..X30 (8). SP/PC have architectural
 * address width; STATUS is 4-byte CPSR/PSTATE. TLS index 0 is writable guest
 * TLS (unsupported on ARMv5TE), 1 is read-only guest TLS. VECTOR is a
 * little-endian 16-byte Q/V value:
 * A32 Q0..Q15, A64 V0..V31. A32 FPSCR uses FP_STATUS; FPEXC uses FP_ENABLE.
 * A64 FPCR/FPSR use FP_CONTROL/FP_STATUS (4 bytes). Scalar indexes must be 0.
 * Unsupported banks, indexes and sizes fail; they never silently truncate. */
typedef enum {
    KIKI_CPU_GPR,
    KIKI_CPU_SP,
    KIKI_CPU_PC,
    KIKI_CPU_STATUS,
    KIKI_CPU_TLS,
    KIKI_CPU_VECTOR,
    KIKI_CPU_FP_CONTROL,
    KIKI_CPU_FP_STATUS,
    KIKI_CPU_FP_ENABLE,
    KIKI_CPU_VECTOR64 /* 8-byte D0..D31 alias, unsupported on ARMv5TE. */
} kiki_cpu_register_bank_t;

typedef struct {
    kiki_cpu_register_bank_t bank;
    uint32_t index;
} kiki_cpu_register_t;

typedef struct {
    uint64_t begin; /* A32 bit 0 selects Thumb; PC itself remains aligned. */
    uint64_t end;   /* Exclusive stop address; zero means no address limit. */
    uint64_t timeout_us; /* Host watchdog, not guest time or CPU cycles. */
    size_t instruction_limit; /* Zero is unbounded; counting has overhead. */
} kiki_cpu_run_t;

enum {
    KIKI_CPU_EVENT_INSTRUCTION = 1u << 0,
    KIKI_CPU_EVENT_SVC = 1u << 1,
    KIKI_CPU_EVENT_BREAKPOINT = 1u << 2,
    KIKI_CPU_EVENT_EXCEPTION = 1u << 3,
    KIKI_CPU_EVENT_MEMORY_FAULT = 1u << 4,
    KIKI_CPU_EVENT_INVALID_INSTRUCTION = 1u << 5,
    KIKI_CPU_EVENT_BLOCK = 1u << 6,
    KIKI_CPU_EVENT_MEMORY_WRITE = 1u << 7,
    KIKI_CPU_EVENT_ALL = (1u << 8) - 1u
};

typedef struct {
    uint32_t kind;
    uint64_t pc; /* After SVC; trapping PC for faults; 0 for MEMORY_WRITE. */
    uint64_t address; /* Memory address for data events, otherwise instruction. */
    uint32_t size; /* Instruction/access bytes; zero if unavailable. */
    uint32_t access; /* READ, WRITE or EXEC for memory events, else zero. */
    kiki_cpu_status_t status;
    int64_t value; /* Native write bit pattern; meaningful for memory writes/faults. */
} kiki_cpu_event_t;

/* Synchronous on the execution owner. A true return retries a MEMORY_FAULT
 * after the callback repairs that mapping. For INVALID_INSTRUCTION it reports
 * that the callback emulated/skipped the instruction; otherwise ignored. Callbacks
 * may read/write registers or request synchronous stop, but must not recursively
 * execute, destroy the CPU, or add/remove hooks. Shared topology repair still
 * requires the caller to quiesce every peer using that address space. */
typedef bool (*kiki_cpu_event_fn)(kiki_cpu_t *, const kiki_cpu_event_t *, void *);

const char *kiki_cpu_status_string(kiki_cpu_status_t status);
const char *kiki_cpu_backend_name(const kiki_cpu_backend_t *backend);

/* A domain owns shared exclusive-monitor state, not RAM or guest threads.
 * All CPUs aliasing one process's RAM must use the same domain. The caller
 * owns synchronization and serializes all domain membership changes, including
 * creation/destruction of different CPUs. Topology edits require quiescence.
 * Destroy returns BUSY while CPUs remain. Backing RAM outlives every mapping. */
kiki_cpu_status_t kiki_cpu_domain_create(const kiki_cpu_backend_t *backend,
    kiki_cpu_model_t model, kiki_cpu_domain_t **out);
kiki_cpu_status_t kiki_cpu_domain_destroy(kiki_cpu_domain_t *domain);
kiki_cpu_status_t kiki_cpu_create(kiki_cpu_domain_t *domain, kiki_cpu_t **out);
/* Destroys this CPU's hooks/contexts too; their handles then become invalid.
 * It never frees mapped caller RAM. Only call when the execution owner is idle. */
void kiki_cpu_destroy(kiki_cpu_t *cpu);
kiki_cpu_model_t kiki_cpu_model(const kiki_cpu_t *cpu);
/* Immutable for the CPU's lifetime, including during execution. No execution
 * owner or register access is needed; callers must still protect its lifetime.
 * NULL (or a backend without a feature declaration) returns zero. */
uint64_t kiki_cpu_features(const kiki_cpu_t *cpu);

enum {
    KIKI_CPU_DOMAIN_SHARED_EXCLUSIVES = 1u,
    /* The kernel promises to announce every guest store to executable memory
     * with kiki_cpu_invalidate on every CPU that maps it, as ARM Linux's
     * cacheflush does for user code. A backend may then let guest stores to
     * writable executable pages skip its own translation invalidation. It
     * never relaxes permissions; host writes keep their existing obligations. */
    KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES = 2u,
    /* All CPUs in the domain share one canonical guest address space. Topology
     * edits applied through any member update the domain-wide mappings and
     * invalidate translations on every member; callers must quiesce all members
     * before editing topology or adding/removing MEMORY_WRITE hooks. Per-CPU
     * code/write hook delivery stays per-CPU. */
    KIKI_CPU_DOMAIN_SHARED_ADDRESS_SPACE = 4u
};
/* create() defaults to shared exclusives. flags=0 preserves kernels whose
 * scheduler clears local reservations instead of installing a shared monitor. */
kiki_cpu_status_t kiki_cpu_domain_create_ex(const kiki_cpu_backend_t *backend,
    kiki_cpu_model_t model, uint32_t flags, kiki_cpu_domain_t **out);
kiki_cpu_domain_t *kiki_cpu_get_domain(const kiki_cpu_t *cpu);
uint32_t kiki_cpu_domain_flags(const kiki_cpu_domain_t *domain);
/* Only profiles of the same architecture may share a domain. */
kiki_cpu_status_t kiki_cpu_create_model(kiki_cpu_domain_t *domain,
    kiki_cpu_model_t model, kiki_cpu_t **out);
/* All members must be quiescent; this never supplies scheduler locking. */
kiki_cpu_status_t kiki_cpu_domain_set_shared_exclusives(kiki_cpu_domain_t *domain,
    bool enabled);
kiki_cpu_status_t kiki_cpu_domain_clear_exclusive(kiki_cpu_domain_t *domain);

kiki_cpu_status_t kiki_cpu_read_register(kiki_cpu_t *cpu,
    kiki_cpu_register_t reg, void *value, size_t size);
kiki_cpu_status_t kiki_cpu_write_register(kiki_cpu_t *cpu,
    kiki_cpu_register_t reg, const void *value, size_t size);

/* Validate every descriptor/pointer/width before accessing any register. A
 * backend failure after access begins may leave partial results. Entries run
 * in array order; overlapping register aliases are allowed. Count is 1..MAX.
 * Backends may batch the operation to avoid repeated execution-state sync. */
kiki_cpu_status_t kiki_cpu_read_registers(kiki_cpu_t *cpu,
    const kiki_cpu_register_t *regs, void *const *values,
    const size_t *sizes, size_t count);
kiki_cpu_status_t kiki_cpu_write_registers(kiki_cpu_t *cpu,
    const kiki_cpu_register_t *regs, const void *const *values,
    const size_t *sizes, size_t count);

/* Page-aligned guest ranges, nonempty and nonwrapping. Host pointer is borrowed.
 * Permission zero is valid. Permissions constrain guest accesses, whereas
 * read/write_memory are privileged host copies (e.g. loaders/debuggers). */
kiki_cpu_status_t kiki_cpu_map(kiki_cpu_t *cpu, uint64_t address, size_t size,
    uint32_t permissions, void *host);
/* Borrow ordinary RAM whose storage identity is its host address. Every alias
 * of these bytes in this domain must use the same corresponding host bytes,
 * never a separate host view of shared storage. Preserve that property until
 * unmap. Backends may use this ownership guarantee to avoid unnecessary code
 * invalidation; otherwise behavior and borrowed lifetime match map(). Use
 * map() for backing with unknown aliases, including shared-file views. */
kiki_cpu_status_t kiki_cpu_map_host_ram(kiki_cpu_t *cpu, uint64_t address,
    size_t size, uint32_t permissions, void *host);
kiki_cpu_status_t kiki_cpu_unmap(kiki_cpu_t *cpu, uint64_t address, size_t size);
kiki_cpu_status_t kiki_cpu_protect(kiki_cpu_t *cpu, uint64_t address, size_t size,
    uint32_t permissions);

enum {
    /* Same storage-identity and lifetime guarantee as map_host_ram(). */
    KIKI_CPU_MAPPING_HOST_RAM = 1u
};
typedef struct {
    uint64_t address;
    size_t size;
    uint32_t permissions;
    void *host;
    uint32_t flags; /* Zero preserves conservative handling of unknown aliases. */
} kiki_cpu_mapping_t;
typedef struct {
    uint64_t begin, end; /* Inclusive end; snapshot of logical protection runs. */
    uint32_t permissions;
} kiki_cpu_region_t;
/* Empty, idle CPU only. All descriptors validate before access; backend errors
 * can leave earlier entries mapped. Backing ownership remains with caller. */
kiki_cpu_status_t kiki_cpu_map_batch(kiki_cpu_t *cpu,
    const kiki_cpu_mapping_t *mappings, size_t count);
/* Backend owns the zero-filled storage until unmap or CPU destruction. */
kiki_cpu_status_t kiki_cpu_map_anonymous(kiki_cpu_t *cpu, uint64_t address,
    size_t size, uint32_t permissions);
kiki_cpu_status_t kiki_cpu_regions(kiki_cpu_t *cpu,
    kiki_cpu_region_t **regions, uint32_t *count);
void kiki_cpu_regions_free(kiki_cpu_region_t *regions);
/* Physical mapping count, distinct from logical protection runs. */
kiki_cpu_status_t kiki_cpu_mapping_count(kiki_cpu_t *cpu, uint32_t *count);
kiki_cpu_status_t kiki_cpu_page_size(kiki_cpu_t *cpu, size_t *size);
kiki_cpu_status_t kiki_cpu_flush(kiki_cpu_t *cpu);
/* Atomic across CPUs sharing writable host RAM; never a read/write emulation. */
kiki_cpu_status_t kiki_cpu_atomic_cmpxchg32(kiki_cpu_t *cpu, uint64_t address,
    uint32_t expected, uint32_t desired, bool *stored);
kiki_cpu_status_t kiki_cpu_read_memory(kiki_cpu_t *cpu, uint64_t address,
    void *bytes, size_t size);
kiki_cpu_status_t kiki_cpu_write_memory(kiki_cpu_t *cpu, uint64_t address,
    const void *bytes, size_t size);
/* Optional host-backing mutation transaction (for example, lazy zeroing).
 * The caller owns a live contiguous backing span and keeps its lifetime and
 * topology stable. The backend excludes domain accesses overlapping that span
 * and invalidates affected reservations/code, including guest aliases.
 * Qualified reads of unrelated backing may proceed during the callback.
 * Guest mapping permissions do not apply. Only the supplied span may change;
 * the callback must not reenter any CPU API or wait for guest execution.
 * Called exactly once on OK, never on an error (including NOT_SUPPORTED).
 * Partial callback effects are not rolled back. Call from the CPU owner while
 * idle or in its callback. NOT_SUPPORTED leaves existing caller synchronization
 * obligations intact; it does not authorize an unsynchronized fallback. */
typedef void (*kiki_cpu_backing_mutation_fn)(void *backing, size_t size, void *user);
kiki_cpu_status_t kiki_cpu_mutate_backing(kiki_cpu_t *cpu, void *backing,
    size_t size, kiki_cpu_backing_mutation_fn mutation, void *user);
/* Inspect current mapped-byte permissions without copying bytes or invoking
 * events. access is exactly one of READ, WRITE or EXEC; size is nonzero and
 * the exclusive end must fit the model's address range and uint64_t. No
 * alignment is required. The first failing address returns its access-specific
 * UNMAPPED or PROTECTED status. Invalid ranges/access return INVALID_ARGUMENT.
 * This changes no CPU, RAM, translation or exclusive-monitor state. Call only
 * while idle or from the execution owner's callback; the caller keeps topology
 * quiescent through this check and any dependent copy. It is not a memory access
 * or a promise that a later guest instruction will succeed. */
kiki_cpu_status_t kiki_cpu_check_memory(kiki_cpu_t *cpu, uint64_t address,
    size_t size, uint32_t access);
/* After direct host writes to executable backing, invalidate on every CPU that
 * maps those bytes. Does not broadcast to peers or provide a memory barrier. */
kiki_cpu_status_t kiki_cpu_invalidate(kiki_cpu_t *cpu,
    uint64_t address, size_t size);

/* OK means the call yielded, not that a program succeeded or a cycle count is
 * known. A matching SVC hook may continue the slice; a matching breakpoint
 * yields. Unhandled traps and generic exceptions return EXCEPTION. A32 trap
 * callbacks expose architectural CPSR.T, including Thumb SVC resume state.
 * One host execution owner per CPU; no other operations may race it except
 * request_stop. */
kiki_cpu_status_t kiki_cpu_execute(kiki_cpu_t *cpu, const kiki_cpu_run_t *run);
kiki_cpu_status_t kiki_cpu_stop(kiki_cpu_t *cpu); /* Owner callback only. */
/* Cross-thread and sticky: a request immediately before execute must also
 * stop that next call, preserving resumable PC/Thumb state. Lifetime is owned
 * by the caller; this does not synchronize destruction. */
kiki_cpu_status_t kiki_cpu_request_stop(kiki_cpu_t *cpu);
kiki_cpu_status_t kiki_cpu_clear_exclusive(kiki_cpu_t *cpu);

/* Range [begin,end) filters data-event address or other event PC; (0,0) means all.
 * Hooks run synchronously
 * in registration order within one event kind. Instruction hooks are opt-in. */
kiki_cpu_status_t kiki_cpu_hook_add(kiki_cpu_t *cpu, uint32_t events,
    uint64_t begin, uint64_t end, kiki_cpu_event_fn callback, void *user,
    kiki_cpu_hook_t **out);
void kiki_cpu_hook_remove(kiki_cpu_hook_t *hook);
/* Explicit externally-quiesced edit path for kernels that park executors in
 * host syscall/exception waits after leaving translated code. Pausing inside
 * an instruction callback is insufficient: it can resume within an already
 * translated block. No callback being edited may be active; no guest may run
 * until editing completes. Ordinary callbacks must use the guarded API above.
 * Data events filter address; other events filter PC. MEMORY_WRITE.pc is 0. */
kiki_cpu_status_t kiki_cpu_hook_add_quiescent(kiki_cpu_t *cpu, uint32_t events,
    uint64_t begin, uint64_t end, kiki_cpu_event_fn callback, void *user,
    kiki_cpu_hook_t **out);
void kiki_cpu_hook_remove_quiescent(kiki_cpu_hook_t *hook);

/* Opaque snapshots are local to their originating CPU/backend/session. They
 * include CPU/FP/TLS state, not RAM, maps, hooks, clocks, files or peer CPUs.
 * Restoring clears reservations; a snapshot is not a portable machine save. */
kiki_cpu_status_t kiki_cpu_context_save(kiki_cpu_t *cpu,
    kiki_cpu_context_t **out);
kiki_cpu_status_t kiki_cpu_context_restore(kiki_cpu_t *cpu,
    const kiki_cpu_context_t *context);
void kiki_cpu_context_destroy(kiki_cpu_context_t *context);

/* Reusable detached execution state for kernel checkpoints and injected calls.
 * Opaque and backend/session-specific, not serializable or portable. It may
 * outlive its source CPU and restore to the same backend/model. Capture/restore
 * require idle CPU or its synchronous owning callback. Capture allocates no
 * wrapper; backend storage is reserved by create. Destroy explicitly, even if
 * the source CPU is destroyed. The ordinary context API above remains local.
 * These userspace profiles do not promise privileged debug or MPU/SAU state. */
enum { KIKI_CPU_STATE_PRESERVE_EXCLUSIVE = 1u };
kiki_cpu_status_t kiki_cpu_state_create(kiki_cpu_t *cpu, kiki_cpu_state_t **out);
kiki_cpu_status_t kiki_cpu_state_capture(kiki_cpu_t *cpu, kiki_cpu_state_t *state);
kiki_cpu_status_t kiki_cpu_state_restore(kiki_cpu_t *cpu,
    const kiki_cpu_state_t *state, uint32_t flags);
size_t kiki_cpu_state_size(const kiki_cpu_state_t *state);
void kiki_cpu_state_destroy(kiki_cpu_state_t *state);

#ifdef __cplusplus
}
#endif
#endif
