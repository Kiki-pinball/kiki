#include "api/kiki_startup.h"
#include <limits.h>
#include <string.h>

static int read_value(kiki_event_queue_read_fn read, void *user,
    uint64_t address, unsigned width, uint32_t *value)
{
    uint8_t bytes[4];
    if (!read || !address || (width != 1 && width != 2 && width != 4) ||
        address + width > UINT64_C(0x100000000) || read(user, (uint32_t)address, bytes, width)) return -1;
    *value = 0;
    for (unsigned i = 0; i < width; ++i) *value |= (uint32_t)bytes[i] << (8*i);
    return 0;
}

int kiki_startup_resolve(const machine_startup_profile_t *p,
    kiki_runtime_platform_t platform, uint32_t base, machine_startup_profile_t *out)
{
    if (!p || !out || !p->verified || !p->bitmap_size || p->bitmap_size > 32 ||
        p->root_return_sp_adjust != -36 || p->root_return_saved_lr_off != 32) return -1;
    *out = *p;
#define RESOLVE(field) do { uint32_t address; \
    if (!p->field || kiki_runtime_profile_resolve_arm32_rva(platform, base, p->field, &address)) return -1; \
    out->field = address; } while (0)
    RESOLVE(initialization_entry_va); RESOLVE(node_initialization_entry_va);
    RESOLVE(root_entry_va); RESOLVE(root_return_va); RESOLVE(root_continuation_va);
    RESOLVE(node_flags_va); RESOLVE(node_state_va); RESOLVE(boot_complete_va);
    RESOLVE(factory_bitmap_pointer_va);
#undef RESOLVE
    return 0;
}

void kiki_startup_reset(kiki_startup_observer_t *s, unsigned supported, uint32_t reason)
{
    uint64_t next = s->generation + 1;
    memset(s, 0, sizeof(*s));
    s->generation = next ? next : 1;
    s->supported = supported;
    s->reason = reason;
}

void kiki_startup_event(kiki_startup_observer_t *s, const machine_startup_profile_t *p,
    const machine_event_queue_profile_t *q, unsigned event, uint32_t tid,
    uint32_t sp, uint32_t lr, kiki_event_queue_read_fn read, void *user)
{
    if (event == KIKI_STARTUP_HOOK_FAILURE) {
        kiki_startup_reset(s, 0, KIKI_STARTUP_REASON_HOOKS); return;
    }
    if (event == KIKI_STARTUP_RESTORE) {
        kiki_startup_reset(s, s->supported, KIKI_STARTUP_REASON_RESTORED); return;
    }
    if (!s->supported || !p || !q) return;
    if (event == KIKI_STARTUP_READ_FAILURE) {
        s->reason = KIKI_STARTUP_REASON_UNREADABLE; s->latched = 0; return;
    }
    if (event == KIKI_STARTUP_ROOT_CONTINUATION && !s->armed) return;
    const uintptr_t addresses[] = {p->initialization_entry_va, p->node_initialization_entry_va,
        p->root_entry_va, p->root_return_va, p->root_continuation_va};
    const uint32_t words[] = {p->initialization_entry_instruction, p->node_initialization_entry_instruction,
        p->root_entry_instruction, p->root_return_instruction, p->root_continuation_instruction};
    uint32_t word, task, id;
    if (event >= 5 || read_value(read, user, addresses[event], 4, &word) || word != words[event]) {
        s->reason = KIKI_STARTUP_REASON_LINEAGE; s->latched = 0; return;
    }
    if (event <= KIKI_STARTUP_NODE_ENTRY) { kiki_startup_reset(s, 1, 0); return; }
    /* The shared trampoline sees every cooperative callback. Ignore unrelated
     * returns unless this exact startup root has armed its verified epilogue. */
    if (event == KIKI_STARTUP_ROOT_CONTINUATION && !s->armed) return;
    if (read_value(read, user, q->queue_state_va + q->current_ptr_off, 4, &task) ||
        !task || read_value(read, user, (uint64_t)task + q->entry_id_off, 2, &id) || id != 0x32) {
        s->reason = KIKI_STARTUP_REASON_LINEAGE; s->latched = 0; return;
    }
    if (event == KIKI_STARTUP_ROOT_ENTRY) {
        kiki_startup_reset(s, 1, 0);
        if (!tid || !sp || lr != p->root_continuation_va) { s->reason = KIKI_STARTUP_REASON_LINEAGE; return; }
        s->entered = 1; s->task = task; s->tid = tid; s->sp = sp; s->lr = lr;
    } else if (!s->entered || s->task != task || s->tid != tid) {
        s->reason = KIKI_STARTUP_REASON_LINEAGE; s->latched = 0;
    } else if (event == KIKI_STARTUP_ROOT_RETURN) {
        uint32_t saved_lr;
        int64_t expected_sp = (int64_t)s->sp + p->root_return_sp_adjust;
        if (expected_sp < 0 || sp != (uint32_t)expected_sp ||
            read_value(read, user, (uint64_t)sp + p->root_return_saved_lr_off, 4, &saved_lr) || saved_lr != s->lr) {
            s->reason = KIKI_STARTUP_REASON_LINEAGE; return;
        }
        s->armed = 1; /* Not completed until the actual return has executed. */
    } else if (sp != s->sp) {
        s->reason = KIKI_STARTUP_REASON_LINEAGE; s->armed = 0;
    } else {
        s->completed = 1; s->armed = 0;
    }
}

void kiki_startup_snapshot(kiki_startup_observer_t *s, const machine_startup_profile_t *p,
    const machine_event_queue_profile_t *q, kiki_event_queue_read_fn read, void *user,
    kiki_runtime_startup_status_t *out)
{
    out->reinitialization_generation = s->generation;
    out->required_roots = s->supported ? 1 : 0;
    out->entered_roots = s->entered;
    out->completed_roots = s->completed;
    out->reason_flags = s->reason;
    out->status = s->reason && s->reason != KIKI_STARTUP_REASON_PROFILE && s->reason != KIKI_STARTUP_REASON_NOT_RUNNING
        ? KIKI_STARTUP_UNKNOWN : !s->supported ? KIKI_STARTUP_UNAVAILABLE : KIKI_STARTUP_INITIALIZING;
    if (!s->supported || s->reason) return;
    if (s->latched) { out->status = KIKI_STARTUP_COMPLETE; return; }
    uint32_t boot, flags, state, bitmap;
    uint8_t bytes[32];
    if (!p || !q || !p->bitmap_size || p->bitmap_size > sizeof(bytes) ||
        read_value(read, user, p->boot_complete_va, 1, &boot) ||
        read_value(read, user, p->node_flags_va, 4, &flags) ||
        read_value(read, user, p->node_state_va, 4, &state) ||
        read_value(read, user, p->factory_bitmap_pointer_va, 4, &bitmap) || !bitmap ||
        (uint64_t)bitmap + p->bitmap_size > UINT64_C(0x100000000) ||
        read(user, bitmap, bytes, p->bitmap_size)) {
        out->status = KIKI_STARTUP_UNKNOWN; out->reason_flags = KIKI_STARTUP_REASON_UNREADABLE; return;
    }
    kiki_runtime_event_queue_diagnostics_t queue;
    memset(&queue, 0, sizeof(queue)); queue.struct_size = sizeof(queue);
    if (kiki_event_queue_diagnostics_snapshot(q, read, user, &queue) ||
        queue.status != KIKI_EVENT_QUEUE_VALID || !queue.tail_matches_walk ||
        (queue.current_address && !queue.current_in_queue) ||
        (queue.walk_status != KIKI_EVENT_QUEUE_WALK_EMPTY && queue.walk_status != KIKI_EVENT_QUEUE_WALK_TERMINATED)) {
        out->status = KIKI_STARTUP_UNKNOWN; out->reason_flags = KIKI_STARTUP_REASON_QUEUE; return;
    }
    uint32_t previous = 0;
    for (uint32_t i = 0; i < queue.entry_count; ++i) {
        if (queue.entries[i].previous_address != previous) {
            out->status = KIKI_STARTUP_UNKNOWN; out->reason_flags = KIKI_STARTUP_REASON_QUEUE; return;
        }
        previous = queue.entries[i].entry_address;
    }
    for (uint32_t i = 0; i < queue.entry_count; ++i) {
        uint32_t id = queue.entries[i].event_id;
        if (id == 0x32 || (id >= 0x35 && id <= 0x44)) return;
    }
    /* Factory CHECKED is the startup milestone; credit/fault flags, gameplay
     * eligibility, CMode, and recurring events46/49 are deliberately unrelated. */
    if (s->completed && boot == 1 && !(flags & 1) && state == 2 && (bytes[0] & 4)) {
        s->latched = 1; out->status = KIKI_STARTUP_COMPLETE;
    }
}
