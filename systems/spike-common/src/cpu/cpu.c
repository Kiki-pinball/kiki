#include "cpu/cpu_internal.h"

#include <stdlib.h>

const char *kiki_cpu_status_string(kiki_cpu_status_t status)
{
    static const char *const names[] = {
        "ok", "invalid argument", "not supported", "out of memory", "busy",
        "invalid memory mapping", "read from unmapped memory",
        "write to unmapped memory", "fetch from unmapped memory",
        "read permission fault", "write permission fault", "execute permission fault",
        "unaligned access", "invalid instruction", "CPU exception", "backend error"
    };
    return (unsigned)status < sizeof(names) / sizeof(names[0])
        ? names[status] : "unknown CPU status";
}

const char *kiki_cpu_backend_name(const kiki_cpu_backend_t *backend)
{
    return backend ? backend->name : NULL;
}

const kiki_cpu_legacy_extensions_t *kiki_cpu_legacy_extensions_get(kiki_cpu_t *cpu)
{
    return cpu ? cpu->backend->legacy_extensions : NULL;
}

kiki_cpu_status_t kiki_cpu_domain_create(const kiki_cpu_backend_t *backend,
    kiki_cpu_model_t model, kiki_cpu_domain_t **out)
{
    return kiki_cpu_domain_create_ex(backend, model, KIKI_CPU_DOMAIN_SHARED_EXCLUSIVES, out);
}

kiki_cpu_status_t kiki_cpu_domain_create_ex(const kiki_cpu_backend_t *backend,
    kiki_cpu_model_t model, uint32_t flags, kiki_cpu_domain_t **out)
{
    if (!out) return KIKI_CPU_INVALID_ARGUMENT;
    *out = NULL;
    if (!backend || model < KIKI_CPU_ARMV5TE || model > KIKI_CPU_MODEL_LAST ||
        (flags & ~(KIKI_CPU_DOMAIN_SHARED_EXCLUSIVES |
                   KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES |
                   KIKI_CPU_DOMAIN_SHARED_ADDRESS_SPACE)))
        return KIKI_CPU_INVALID_ARGUMENT;
    if (!(backend->limits.models & KIKI_CPU_MODEL_BIT(model)))
        return KIKI_CPU_NOT_SUPPORTED;
    kiki_cpu_domain_t *domain = calloc(1, sizeof(*domain));
    if (!domain) return KIKI_CPU_NO_MEMORY;
    domain->backend = backend;
    domain->model = model;
    domain->flags = flags;
    kiki_cpu_status_t status = backend->domain_open(domain);
    if (status != KIKI_CPU_OK) {
        free(domain);
        return status;
    }
    *out = domain;
    return KIKI_CPU_OK;
}

kiki_cpu_status_t kiki_cpu_domain_destroy(kiki_cpu_domain_t *domain)
{
    if (!domain) return KIKI_CPU_INVALID_ARGUMENT;
    if (domain->cpu_count) return KIKI_CPU_BUSY;
    domain->backend->domain_close(domain);
    free(domain);
    return KIKI_CPU_OK;
}

kiki_cpu_status_t kiki_cpu_create(kiki_cpu_domain_t *domain, kiki_cpu_t **out)
{
    return kiki_cpu_create_model(domain, domain ? domain->model : 0, out);
}

kiki_cpu_status_t kiki_cpu_create_model(kiki_cpu_domain_t *domain,
    kiki_cpu_model_t model, kiki_cpu_t **out)
{
    if (!out) return KIKI_CPU_INVALID_ARGUMENT;
    *out = NULL;
    if (!domain || model < KIKI_CPU_ARMV5TE || model > KIKI_CPU_MODEL_LAST ||
        !(domain->backend->limits.models & KIKI_CPU_MODEL_BIT(model)))
        return KIKI_CPU_INVALID_ARGUMENT;
    kiki_cpu_t *cpu = calloc(1, sizeof(*cpu));
    if (!cpu) return KIKI_CPU_NO_MEMORY;
    cpu->backend = domain->backend;
    cpu->model = model;
    cpu->domain = domain;
    kiki_cpu_status_t status = cpu->backend->open(cpu);
    if (status != KIKI_CPU_OK) {
        free(cpu);
        return status;
    }
    domain->cpu_count++;
    cpu->domain_next = domain->cpus;
    domain->cpus = cpu;
    *out = cpu;
    return KIKI_CPU_OK;
}

void kiki_cpu_destroy(kiki_cpu_t *cpu)
{
    if (!cpu || cpu->executing) return;
    while (cpu->hooks) kiki_cpu_hook_remove(cpu->hooks);
    while (cpu->contexts) kiki_cpu_context_destroy(cpu->contexts);
    cpu->backend->close(cpu);
    if (cpu->domain) {
        kiki_cpu_t **link = &cpu->domain->cpus;
        while (*link != cpu) link = &(*link)->domain_next;
        *link = cpu->domain_next;
        cpu->domain->cpu_count--;
    }
    free(cpu);
}

kiki_cpu_model_t kiki_cpu_model(const kiki_cpu_t *cpu)
{
    return cpu ? cpu->model : 0;
}

uint64_t kiki_cpu_features(const kiki_cpu_t *cpu)
{
    return cpu && cpu->backend->features
        ? cpu->backend->features(cpu->model) : 0;
}

kiki_cpu_domain_t *kiki_cpu_get_domain(const kiki_cpu_t *cpu)
{
    return cpu ? cpu->domain : NULL;
}

uint32_t kiki_cpu_domain_flags(const kiki_cpu_domain_t *domain)
{
    return domain ? domain->flags : 0u;
}

kiki_cpu_status_t kiki_cpu_domain_set_shared_exclusives(kiki_cpu_domain_t *domain,
    bool enabled)
{
    if (!domain) return KIKI_CPU_INVALID_ARGUMENT;
    for (kiki_cpu_t *cpu = domain->cpus; cpu; cpu = cpu->domain_next)
        if (cpu->executing) return KIKI_CPU_BUSY;
    if (!!(domain->flags & KIKI_CPU_DOMAIN_SHARED_EXCLUSIVES) == enabled)
        return KIKI_CPU_OK;
    kiki_cpu_status_t status = domain->backend->domain_shared(domain, enabled);
    if (status == KIKI_CPU_OK) {
        if (enabled) domain->flags |= KIKI_CPU_DOMAIN_SHARED_EXCLUSIVES;
        else domain->flags &= ~(uint32_t)KIKI_CPU_DOMAIN_SHARED_EXCLUSIVES;
    }
    return status;
}

kiki_cpu_status_t kiki_cpu_domain_clear_exclusive(kiki_cpu_domain_t *domain)
{
    return domain ? domain->backend->domain_clear(domain) : KIKI_CPU_INVALID_ARGUMENT;
}

static kiki_cpu_status_t check_register(const kiki_cpu_t *cpu,
    kiki_cpu_register_t reg, const void *value, size_t size)
{
    if (!cpu || !value) return KIKI_CPU_INVALID_ARGUMENT;
    const kiki_cpu_limits_t *limits = &cpu->backend->limits;
    size_t expected = limits->scalar_bytes;
    switch (reg.bank) {
    case KIKI_CPU_GPR:
        if (reg.index >= limits->gpr_count) return KIKI_CPU_INVALID_ARGUMENT;
        break;
    case KIKI_CPU_TLS:
        if (reg.index >= 2) return KIKI_CPU_INVALID_ARGUMENT;
        if (cpu->model == KIKI_CPU_ARMV5TE && !reg.index)
            return KIKI_CPU_NOT_SUPPORTED;
        break;
    case KIKI_CPU_VECTOR:
        if (cpu->model == KIKI_CPU_ARMV5TE) return KIKI_CPU_NOT_SUPPORTED;
        if (reg.index >= limits->vector_count) return KIKI_CPU_INVALID_ARGUMENT;
        expected = 16;
        break;
    case KIKI_CPU_VECTOR64:
        if (cpu->model == KIKI_CPU_ARMV5TE) return KIKI_CPU_NOT_SUPPORTED;
        if (reg.index >= 32) return KIKI_CPU_INVALID_ARGUMENT;
        expected = 8;
        break;
    case KIKI_CPU_FP_CONTROL:
        if (!limits->separate_fp_control) return KIKI_CPU_NOT_SUPPORTED;
        expected = 4;
        if (reg.index) return KIKI_CPU_INVALID_ARGUMENT;
        break;
    case KIKI_CPU_FP_ENABLE:
        if (cpu->model != KIKI_CPU_ARMV7) return KIKI_CPU_NOT_SUPPORTED;
        expected = 4;
        if (reg.index) return KIKI_CPU_INVALID_ARGUMENT;
        break;
    case KIKI_CPU_FP_STATUS:
        if (cpu->model == KIKI_CPU_ARMV5TE) return KIKI_CPU_NOT_SUPPORTED;
        expected = 4;
        if (reg.index) return KIKI_CPU_INVALID_ARGUMENT;
        break;
    case KIKI_CPU_SP:
    case KIKI_CPU_PC:
        if (reg.index) return KIKI_CPU_INVALID_ARGUMENT;
        break;
    case KIKI_CPU_STATUS:
        expected = 4;
        if (reg.index) return KIKI_CPU_INVALID_ARGUMENT;
        break;
    default:
        return KIKI_CPU_INVALID_ARGUMENT;
    }
    return size == expected ? KIKI_CPU_OK : KIKI_CPU_INVALID_ARGUMENT;
}

kiki_cpu_status_t kiki_cpu_read_register(kiki_cpu_t *cpu,
    kiki_cpu_register_t reg, void *value, size_t size)
{
    kiki_cpu_status_t status = check_register(cpu, reg, value, size);
    return status == KIKI_CPU_OK ? cpu->backend->reg(cpu, reg, value, false) : status;
}

kiki_cpu_status_t kiki_cpu_write_register(kiki_cpu_t *cpu,
    kiki_cpu_register_t reg, const void *value, size_t size)
{
    kiki_cpu_status_t status = check_register(cpu, reg, value, size);
    return status == KIKI_CPU_OK
        ? cpu->backend->reg(cpu, reg, (void *)value, true) : status;
}

static kiki_cpu_status_t registers(kiki_cpu_t *cpu,
    const kiki_cpu_register_t *regs, void *const *values,
    const size_t *sizes, size_t count, bool write)
{
    if (!cpu || !regs || !values || !sizes || !count ||
        count > KIKI_CPU_REGISTER_BATCH_MAX) return KIKI_CPU_INVALID_ARGUMENT;
    for (size_t i = 0; i < count; ++i) {
        kiki_cpu_status_t status = check_register(cpu, regs[i], values[i], sizes[i]);
        if (status != KIKI_CPU_OK) return status;
    }
    if (cpu->backend->registers)
        return cpu->backend->registers(cpu, regs, values, count, write);
    for (size_t i = 0; i < count; ++i) {
        kiki_cpu_status_t status = cpu->backend->reg(cpu, regs[i], values[i], write);
        if (status != KIKI_CPU_OK) return status;
    }
    return KIKI_CPU_OK;
}

kiki_cpu_status_t kiki_cpu_read_registers(kiki_cpu_t *cpu,
    const kiki_cpu_register_t *regs, void *const *values,
    const size_t *sizes, size_t count)
{
    return registers(cpu, regs, values, sizes, count, false);
}

kiki_cpu_status_t kiki_cpu_write_registers(kiki_cpu_t *cpu,
    const kiki_cpu_register_t *regs, const void *const *values,
    const size_t *sizes, size_t count)
{
    if (!values || count > KIKI_CPU_REGISTER_BATCH_MAX)
        return KIKI_CPU_INVALID_ARGUMENT;
    void *mutable_values[KIKI_CPU_REGISTER_BATCH_MAX];
    for (size_t i = 0; i < count; ++i) mutable_values[i] = (void *)values[i];
    return registers(cpu, regs, mutable_values, sizes, count, true);
}

static bool valid_range(const kiki_cpu_t *cpu, uint64_t address, size_t size)
{
    return cpu && size && size <= UINT64_MAX - address &&
        address + size <= cpu->backend->limits.address_limit;
}

static bool valid_pages(const kiki_cpu_t *cpu, uint64_t address, size_t size)
{
    return valid_range(cpu, address, size) &&
        !(address % KIKI_CPU_PAGE_SIZE) && !(size % KIKI_CPU_PAGE_SIZE);
}

kiki_cpu_status_t kiki_cpu_map(kiki_cpu_t *cpu, uint64_t address, size_t size,
    uint32_t permissions, void *host)
{
    if (!host || !valid_pages(cpu, address, size) || (permissions & ~7u))
        return KIKI_CPU_INVALID_ARGUMENT;
    return cpu->backend->map(cpu, address, size, permissions, host);
}

kiki_cpu_status_t kiki_cpu_map_host_ram(kiki_cpu_t *cpu, uint64_t address,
    size_t size, uint32_t permissions, void *host)
{
    if (!host || !valid_pages(cpu, address, size) || (permissions & ~7u))
        return KIKI_CPU_INVALID_ARGUMENT;
    if (cpu->backend->map_host_ram)
        return cpu->backend->map_host_ram(cpu, address, size, permissions, host);
    return cpu->backend->map(cpu, address, size, permissions, host);
}

kiki_cpu_status_t kiki_cpu_unmap(kiki_cpu_t *cpu, uint64_t address, size_t size)
{
    if (!valid_pages(cpu, address, size)) return KIKI_CPU_INVALID_ARGUMENT;
    return cpu->backend->unmap(cpu, address, size);
}

kiki_cpu_status_t kiki_cpu_protect(kiki_cpu_t *cpu, uint64_t address, size_t size,
    uint32_t permissions)
{
    if (!valid_pages(cpu, address, size) || (permissions & ~7u))
        return KIKI_CPU_INVALID_ARGUMENT;
    return cpu->backend->protect(cpu, address, size, permissions);
}

kiki_cpu_status_t kiki_cpu_map_batch(kiki_cpu_t *cpu,
    const kiki_cpu_mapping_t *mappings, size_t count)
{
    if (!cpu || (!mappings && count)) return KIKI_CPU_INVALID_ARGUMENT;
    if (cpu->executing) return KIKI_CPU_BUSY;
    for (size_t i = 0; i < count; ++i)
        if (!mappings[i].host || !valid_pages(cpu, mappings[i].address, mappings[i].size) ||
            (mappings[i].permissions & ~7u) ||
            (mappings[i].flags & ~KIKI_CPU_MAPPING_HOST_RAM)) return KIKI_CPU_INVALID_ARGUMENT;
    return cpu->backend->map_batch(cpu, mappings, count);
}

kiki_cpu_status_t kiki_cpu_map_anonymous(kiki_cpu_t *cpu, uint64_t address,
    size_t size, uint32_t permissions)
{
    if (!valid_pages(cpu, address, size) || (permissions & ~7u))
        return KIKI_CPU_INVALID_ARGUMENT;
    return cpu->backend->map_anonymous(cpu, address, size, permissions);
}

kiki_cpu_status_t kiki_cpu_regions(kiki_cpu_t *cpu,
    kiki_cpu_region_t **regions, uint32_t *count)
{
    if (!regions || !count) return KIKI_CPU_INVALID_ARGUMENT;
    *regions = NULL;
    *count = 0;
    return cpu ? cpu->backend->regions(cpu, regions, count) : KIKI_CPU_INVALID_ARGUMENT;
}

void kiki_cpu_regions_free(kiki_cpu_region_t *regions) { free(regions); }

kiki_cpu_status_t kiki_cpu_mapping_count(kiki_cpu_t *cpu, uint32_t *count)
{
    return cpu && count ? cpu->backend->mapping_count(cpu, count) : KIKI_CPU_INVALID_ARGUMENT;
}

kiki_cpu_status_t kiki_cpu_page_size(kiki_cpu_t *cpu, size_t *size)
{
    return cpu && size ? cpu->backend->page_size(cpu, size) : KIKI_CPU_INVALID_ARGUMENT;
}

kiki_cpu_status_t kiki_cpu_flush(kiki_cpu_t *cpu)
{
    return cpu ? cpu->backend->flush(cpu) : KIKI_CPU_INVALID_ARGUMENT;
}

kiki_cpu_status_t kiki_cpu_atomic_cmpxchg32(kiki_cpu_t *cpu, uint64_t address,
    uint32_t expected, uint32_t desired, bool *stored)
{
    if (!stored || (address & 3u) || !valid_range(cpu, address, 4))
        return KIKI_CPU_INVALID_ARGUMENT;
    return cpu->backend->cmpxchg32(cpu, address, expected, desired, stored);
}

kiki_cpu_status_t kiki_cpu_read_memory(kiki_cpu_t *cpu, uint64_t address,
    void *bytes, size_t size)
{
    if (!bytes || !valid_range(cpu, address, size)) return KIKI_CPU_INVALID_ARGUMENT;
    return cpu->backend->memory(cpu, address, bytes, size, false);
}

kiki_cpu_status_t kiki_cpu_write_memory(kiki_cpu_t *cpu, uint64_t address,
    const void *bytes, size_t size)
{
    if (!bytes || !valid_range(cpu, address, size)) return KIKI_CPU_INVALID_ARGUMENT;
    return cpu->backend->memory(cpu, address, (void *)bytes, size, true);
}

kiki_cpu_status_t kiki_cpu_invalidate(kiki_cpu_t *cpu, uint64_t address, size_t size)
{
    if (!valid_range(cpu, address, size)) return KIKI_CPU_INVALID_ARGUMENT;
    return cpu->backend->invalidate(cpu, address, size);
}

kiki_cpu_status_t kiki_cpu_mutate_backing(kiki_cpu_t *cpu, void *backing,
    size_t size, kiki_cpu_backing_mutation_fn mutation, void *user)
{
    if (!cpu || !backing || !size || !mutation ||
        size > UINTPTR_MAX - (uintptr_t)backing)
        return KIKI_CPU_INVALID_ARGUMENT;
    if (cpu->executing && !cpu->callback_depth) return KIKI_CPU_BUSY;
    return cpu->backend->mutate_backing
        ? cpu->backend->mutate_backing(cpu, backing, size, mutation, user)
        : KIKI_CPU_NOT_SUPPORTED;
}

kiki_cpu_status_t kiki_cpu_check_memory(kiki_cpu_t *cpu, uint64_t address,
    size_t size, uint32_t access)
{
    if (!valid_range(cpu, address, size) ||
        (access != KIKI_CPU_READ && access != KIKI_CPU_WRITE && access != KIKI_CPU_EXEC))
        return KIKI_CPU_INVALID_ARGUMENT;
    if (cpu->executing && !cpu->callback_depth) return KIKI_CPU_BUSY;
    return cpu->backend->check_memory(cpu, address, size, access);
}

kiki_cpu_status_t kiki_cpu_execute(kiki_cpu_t *cpu, const kiki_cpu_run_t *run)
{
    if (!cpu || !run || (cpu->backend->limits.address_limit != UINT64_MAX &&
        run->begin >= cpu->backend->limits.address_limit) ||
        run->end > cpu->backend->limits.address_limit)
        return KIKI_CPU_INVALID_ARGUMENT;
    if (cpu->executing) return KIKI_CPU_BUSY;
    cpu->executing = true;
    kiki_cpu_status_t status = cpu->backend->execute(cpu, run);
    cpu->executing = false;
    return status;
}

kiki_cpu_status_t kiki_cpu_stop(kiki_cpu_t *cpu)
{
    if (!cpu) return KIKI_CPU_INVALID_ARGUMENT;
    if (!cpu->callback_depth) return KIKI_CPU_BUSY;
    return cpu->backend->stop(cpu, false);
}

kiki_cpu_status_t kiki_cpu_request_stop(kiki_cpu_t *cpu)
{
    return cpu ? cpu->backend->stop(cpu, true) : KIKI_CPU_INVALID_ARGUMENT;
}

kiki_cpu_status_t kiki_cpu_clear_exclusive(kiki_cpu_t *cpu)
{
    return cpu ? cpu->backend->clear_exclusive(cpu) : KIKI_CPU_INVALID_ARGUMENT;
}

bool kiki_cpu_hook_matches(const kiki_cpu_hook_t *hook, const kiki_cpu_event_t *event)
{
    uint64_t address = event->kind & (KIKI_CPU_EVENT_MEMORY_WRITE | KIKI_CPU_EVENT_MEMORY_FAULT)
        ? event->address : event->pc;
    return (hook->events & event->kind) &&
        (!hook->end || (address >= hook->begin && address < hook->end));
}

bool kiki_cpu_deliver(kiki_cpu_hook_t *hook, const kiki_cpu_event_t *event)
{
    if (!kiki_cpu_hook_matches(hook, event)) return false;
    hook->cpu->callback_depth++;
    bool retry = hook->callback(hook->cpu, event, hook->user);
    hook->cpu->callback_depth--;
    return retry;
}

static kiki_cpu_status_t hook_add(kiki_cpu_t *cpu, uint32_t events,
    uint64_t begin, uint64_t end, kiki_cpu_event_fn callback, void *user,
    kiki_cpu_hook_t **out, bool quiescent)
{
    if (!out) return KIKI_CPU_INVALID_ARGUMENT;
    *out = NULL;
    if (!cpu || !callback || !events || (events & ~KIKI_CPU_EVENT_ALL) ||
        ((begin || end) && end <= begin))
        return KIKI_CPU_INVALID_ARGUMENT;
    if (!quiescent) {
        if (cpu->executing) return KIKI_CPU_BUSY;
        if ((cpu->domain->flags & KIKI_CPU_DOMAIN_SHARED_ADDRESS_SPACE) &&
            (events & KIKI_CPU_EVENT_MEMORY_WRITE)) {
            for (kiki_cpu_t *member = cpu->domain->cpus; member; member = member->domain_next)
                if (member->executing) return KIKI_CPU_BUSY;
        }
    }
    kiki_cpu_hook_t *hook = calloc(1, sizeof(*hook));
    if (!hook) return KIKI_CPU_NO_MEMORY;
    hook->cpu = cpu;
    hook->events = events;
    hook->quiescent = quiescent;
    hook->begin = begin;
    hook->end = end;
    hook->callback = callback;
    hook->user = user;
    kiki_cpu_status_t status = cpu->backend->hook_add(hook);
    if (status != KIKI_CPU_OK) {
        free(hook);
        return status;
    }
    kiki_cpu_hook_t **tail = &cpu->hooks;
    while (*tail) tail = &(*tail)->next;
    *tail = hook;
    *out = hook;
    return KIKI_CPU_OK;
}

kiki_cpu_status_t kiki_cpu_hook_add(kiki_cpu_t *cpu, uint32_t events,
    uint64_t begin, uint64_t end, kiki_cpu_event_fn callback, void *user,
    kiki_cpu_hook_t **out)
{
    return hook_add(cpu, events, begin, end, callback, user, out, false);
}

kiki_cpu_status_t kiki_cpu_hook_add_quiescent(kiki_cpu_t *cpu, uint32_t events,
    uint64_t begin, uint64_t end, kiki_cpu_event_fn callback, void *user,
    kiki_cpu_hook_t **out)
{
    return hook_add(cpu, events, begin, end, callback, user, out, true);
}

void kiki_cpu_hook_remove(kiki_cpu_hook_t *hook)
{
    if (!hook || hook->cpu->executing) return;
    if ((hook->cpu->domain->flags & KIKI_CPU_DOMAIN_SHARED_ADDRESS_SPACE) &&
        (hook->events & KIKI_CPU_EVENT_MEMORY_WRITE)) {
        for (kiki_cpu_t *member = hook->cpu->domain->cpus; member; member = member->domain_next)
            if (member->executing) return;
    }
    kiki_cpu_hook_remove_quiescent(hook);
}

void kiki_cpu_hook_remove_quiescent(kiki_cpu_hook_t *hook)
{
    if (!hook) return;
    kiki_cpu_hook_t **link = &hook->cpu->hooks;
    while (*link != hook) link = &(*link)->next;
    *link = hook->next;
    hook->cpu->backend->hook_remove(hook);
    free(hook);
}

kiki_cpu_status_t kiki_cpu_context_save(kiki_cpu_t *cpu, kiki_cpu_context_t **out)
{
    if (!out) return KIKI_CPU_INVALID_ARGUMENT;
    *out = NULL;
    if (!cpu) return KIKI_CPU_INVALID_ARGUMENT;
    if (cpu->executing) return KIKI_CPU_BUSY;
    kiki_cpu_context_t *context = calloc(1, sizeof(*context));
    if (!context) return KIKI_CPU_NO_MEMORY;
    context->cpu = cpu;
    kiki_cpu_status_t status = cpu->backend->context_save(context);
    if (status != KIKI_CPU_OK) {
        free(context);
        return status;
    }
    context->next = cpu->contexts;
    cpu->contexts = context;
    *out = context;
    return KIKI_CPU_OK;
}

kiki_cpu_status_t kiki_cpu_context_restore(kiki_cpu_t *cpu,
    const kiki_cpu_context_t *context)
{
    if (!cpu || !context || context->cpu != cpu) return KIKI_CPU_INVALID_ARGUMENT;
    if (cpu->executing) return KIKI_CPU_BUSY;
    kiki_cpu_status_t status = cpu->backend->context_restore((kiki_cpu_context_t *)context);
    return status == KIKI_CPU_OK ? cpu->backend->clear_exclusive(cpu) : status;
}

void kiki_cpu_context_destroy(kiki_cpu_context_t *context)
{
    if (!context || context->cpu->executing) return;
    kiki_cpu_context_t **link = &context->cpu->contexts;
    while (*link != context) link = &(*link)->next;
    *link = context->next;
    context->cpu->backend->context_close(context);
    free(context);
}

kiki_cpu_status_t kiki_cpu_state_create(kiki_cpu_t *cpu, kiki_cpu_state_t **out)
{
    if (!out) return KIKI_CPU_INVALID_ARGUMENT;
    *out = NULL;
    if (!cpu) return KIKI_CPU_INVALID_ARGUMENT;
    if (cpu->executing && !cpu->callback_depth) return KIKI_CPU_BUSY;
    kiki_cpu_state_t *state = calloc(1, sizeof(*state));
    if (!state) return KIKI_CPU_NO_MEMORY;
    state->backend = cpu->backend;
    state->model = cpu->model;
    kiki_cpu_status_t status = cpu->backend->state_create(cpu, state);
    if (status != KIKI_CPU_OK) { free(state); return status; }
    *out = state;
    return KIKI_CPU_OK;
}

static kiki_cpu_status_t state_check(kiki_cpu_t *cpu, const kiki_cpu_state_t *state)
{
    if (!cpu || !state || cpu->backend != state->backend || cpu->model != state->model)
        return KIKI_CPU_INVALID_ARGUMENT;
    return cpu->executing && !cpu->callback_depth ? KIKI_CPU_BUSY : KIKI_CPU_OK;
}

kiki_cpu_status_t kiki_cpu_state_capture(kiki_cpu_t *cpu, kiki_cpu_state_t *state)
{
    kiki_cpu_status_t status = state_check(cpu, state);
    if (status != KIKI_CPU_OK) return status;
    status = cpu->backend->state_capture(cpu, state);
    state->captured = status == KIKI_CPU_OK;
    return status;
}

kiki_cpu_status_t kiki_cpu_state_restore(kiki_cpu_t *cpu,
    const kiki_cpu_state_t *state, uint32_t flags)
{
    kiki_cpu_status_t status = state_check(cpu, state);
    if (status != KIKI_CPU_OK) return status;
    if (!state->captured || (flags & ~KIKI_CPU_STATE_PRESERVE_EXCLUSIVE))
        return KIKI_CPU_INVALID_ARGUMENT;
    status = cpu->backend->state_restore(cpu, state);
    return status == KIKI_CPU_OK && !(flags & KIKI_CPU_STATE_PRESERVE_EXCLUSIVE)
        ? cpu->backend->clear_exclusive(cpu) : status;
}

size_t kiki_cpu_state_size(const kiki_cpu_state_t *state) { return state ? state->size : 0; }

void kiki_cpu_state_destroy(kiki_cpu_state_t *state)
{
    if (!state) return;
    state->backend->state_close(state);
    free(state);
}
