#include "guest/guest_mem_internal.h"
#include "host/host_mem.h"

#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

static size_t round_up_page(size_t size, size_t page)
{
    return (size + page - 1) & ~(page - 1);
}

/* Try to back guest memory at the host address == guest VA (identity mapping),
 * so host-side code (e.g. ported shim protocol handlers) can dereference guest
 * pointers directly. Returns the host pointer (== base on success) or NULL.
 * Safe: never clobbers an existing host mapping. */
static void *try_identity_map(uint64_t base, size_t aligned)
{
#if defined(_WIN32)
	if (base == 0)
		return NULL;
    void *p = VirtualAlloc((void *)(uintptr_t)base, aligned,
                           MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (p != (void *)(uintptr_t)base) {
        if (p) VirtualFree(p, 0, MEM_RELEASE);
        return NULL;
    }
    return p;
#elif defined(MAP_FIXED_NOREPLACE)
    void *p = mmap((void *)(uintptr_t)base, aligned, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == MAP_FAILED) return NULL;
    if (p != (void *)(uintptr_t)base) { munmap(p, aligned); return NULL; }
    return p;
#else
    (void)base; (void)aligned; return NULL;
#endif
}

int guest_mem_reserve_backing(guest_mem_t *gm, uint64_t base, size_t size)
{
    /* Guest-facing sizes align to the fixed 4 KiB granularity, never the
     * host page size: rounding to a larger host page (16 KiB on Apple Silicon)
     * makes adjacent fixed guest regions overlap. mmap/VirtualAlloc round the
     * host-side reservation up to the host page internally. */
    size_t aligned = round_up_page(size, 4096u);

    /* Prefer identity mapping (host addr == guest VA); fall back to a lazy
       anonymous mapping anywhere. Both are demand-paged, so a multi-GB region
       costs only the pages actually touched. guest_to_host()'s base-offset
       formula works for both layouts. */
    int identity = 0;   /* host == base (shim can deref guest pointers)        */
    int mmapped = 0;    /* freed with munmap (vs host_free_aligned)            */
    void *host = try_identity_map(base, aligned);
    if (host) {
        identity = mmapped = 1;
    } else {
#if !defined(_WIN32)
        host = mmap(NULL, aligned, PROT_READ | PROT_WRITE,
                    MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (host == MAP_FAILED) host = NULL; else mmapped = 1;
#else
        /* Keep the non-identity fallback lazy and discardable too.
         * _aligned_malloc followed by memset commits and touches an entire
         * large Radium worker stack before the guest uses any of it. */
        host = VirtualAlloc(
            NULL, aligned, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (host) mmapped = 1;
#endif
    }
    if (!host)
        return -1;
    if (!mmapped) memset(host, 0, aligned); /* mmap is already zero-filled */

    gm->base = base;
    gm->size = aligned;
    gm->host = host;
    gm->identity = identity;
    gm->mmapped = mmapped;
    gm->host_ram = 1;
    gm->lazy_commit = 0;
    gm->committed_size = aligned;
    return 0;
}

kiki_cpu_status_t guest_mem_reserve_cpu(guest_mem_t *gm,
    uint64_t base, size_t size)
{
    if (!gm || !size || (base & (KIKI_CPU_PAGE_SIZE - 1u)) ||
        size > SIZE_MAX - (KIKI_CPU_PAGE_SIZE - 1u))
        return KIKI_CPU_INVALID_ARGUMENT;
    size_t aligned = round_up_page(size, KIKI_CPU_PAGE_SIZE);
    if (base > UINT64_MAX - aligned)
        return KIKI_CPU_INVALID_ARGUMENT;
    return guest_mem_reserve_backing(gm, base, size) == 0 ?
        KIKI_CPU_OK : KIKI_CPU_NO_MEMORY;
}

kiki_cpu_status_t guest_mem_reserve_lazy_cpu(guest_mem_t *gm,
    uint64_t base, size_t size)
{
    if (!gm || !size || (base & (KIKI_CPU_PAGE_SIZE - 1u)) ||
        size > SIZE_MAX - (KIKI_CPU_PAGE_SIZE - 1u))
        return KIKI_CPU_INVALID_ARGUMENT;
    size_t aligned = round_up_page(size, KIKI_CPU_PAGE_SIZE);
    if (base > UINT64_MAX - aligned)
        return KIKI_CPU_INVALID_ARGUMENT;
    int identity = 0;
    void *host = NULL;
#if defined(_WIN32)
    if (base != 0) {
        void *p = VirtualAlloc((void *)(uintptr_t)base, aligned,
                               MEM_RESERVE, PAGE_NOACCESS);
        if (p == (void *)(uintptr_t)base) {
            host = p;
            identity = 1;
        } else if (p) {
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    if (!host) {
        host = VirtualAlloc(NULL, aligned, MEM_RESERVE, PAGE_NOACCESS);
    }
#else
#if defined(MAP_FIXED_NOREPLACE)
    if (base != 0) {
        void *p = mmap((void *)(uintptr_t)base, aligned, PROT_NONE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (p != MAP_FAILED) {
            if (p == (void *)(uintptr_t)base) {
                host = p;
                identity = 1;
            } else {
                munmap(p, aligned);
            }
        }
    }
#endif
    if (!host) {
        void *p = mmap(NULL, aligned, PROT_NONE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p != MAP_FAILED)
            host = p;
    }
#endif
    if (!host)
        return KIKI_CPU_NO_MEMORY;
    gm->base = base;
    gm->size = aligned;
    gm->host = host;
    gm->identity = identity;
    gm->mmapped = 1;
    gm->host_ram = 1;
    gm->lazy_commit = 1;
    gm->committed_size = 0;
    return KIKI_CPU_OK;
}

int guest_mem_set_committed(guest_mem_t *gm, size_t new_committed_size)
{
    if (!gm || !gm->host || !gm->lazy_commit ||
        (new_committed_size & (KIKI_CPU_PAGE_SIZE - 1u)) ||
        new_committed_size > gm->size)
        return -1;
    size_t old_committed = gm->committed_size;
    if (new_committed_size == old_committed)
        return 0;
#if defined(_WIN32)
    if (new_committed_size > old_committed) {
        if (!VirtualAlloc((uint8_t *)gm->host + old_committed,
                          new_committed_size - old_committed,
                          MEM_COMMIT, PAGE_READWRITE))
            return -1;
    } else {
        if (!VirtualFree((uint8_t *)gm->host + new_committed_size,
                         old_committed - new_committed_size,
                         MEM_DECOMMIT))
            return -1;
    }
#else
    long page_raw = sysconf(_SC_PAGESIZE);
    size_t host_page = page_raw > 0 ? (size_t)page_raw : 4096u;
    size_t old_host = round_up_page(old_committed, host_page);
    size_t new_host = round_up_page(new_committed_size, host_page);
    size_t max_host = round_up_page(gm->size, host_page);
    if (old_host > max_host) old_host = max_host;
    if (new_host > max_host) new_host = max_host;
    if (new_host > old_host) {
        if (mprotect((uint8_t *)gm->host + old_host, new_host - old_host,
                     PROT_READ | PROT_WRITE) != 0)
            return -1;
    } else if (new_host < old_host) {
        void *mapped = mmap((uint8_t *)gm->host + new_host, old_host - new_host,
                            PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
        if (mapped == MAP_FAILED)
            return -1;
    }
    if (new_committed_size < old_committed && new_committed_size < new_host) {
        size_t tail_end = old_committed < new_host ? old_committed : new_host;
        memset((uint8_t *)gm->host + new_committed_size, 0,
               tail_end - new_committed_size);
    }
#endif
    gm->committed_size = new_committed_size;
    return 0;
}

kiki_cpu_status_t guest_mem_create_cpu(guest_mem_t *gm, kiki_cpu_t *cpu,
    uint64_t base, size_t size)
{
    if (!cpu)
        return KIKI_CPU_INVALID_ARGUMENT;
    kiki_cpu_status_t status = guest_mem_reserve_cpu(gm, base, size);
    if (status != KIKI_CPU_OK)
        return status;
    status = guest_mem_attach_cpu(gm, cpu);
    if (status != KIKI_CPU_OK)
        guest_mem_destroy(gm);
    return status;
}

kiki_cpu_status_t guest_mem_attach_cpu(const guest_mem_t *gm, kiki_cpu_t *cpu)
{
    if (!gm)
        return KIKI_CPU_INVALID_ARGUMENT;
    if (gm->host_ram)
        return kiki_cpu_map_host_ram(cpu, gm->base, gm->size,
            KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC, gm->host);
    return kiki_cpu_map(cpu, gm->base, gm->size,
        KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC, gm->host);
}

void guest_mem_destroy(guest_mem_t *gm)
{
    if (gm->host) {
#if !defined(_WIN32)
        if (gm->mmapped) munmap(gm->host, gm->size);
        else host_free_aligned(gm->host);
#else
        if (gm->mmapped) VirtualFree(gm->host, 0, MEM_RELEASE);
        else host_free_aligned(gm->host);
#endif
        gm->host = NULL;
    }
    gm->base = 0;
    gm->size = 0;
    gm->host_ram = 0;
    gm->lazy_commit = 0;
    gm->committed_size = 0;
}

void *guest_to_host(const guest_mem_t *gm, uint64_t gva)
{
    size_t limit = gm->lazy_commit ? gm->committed_size : gm->size;
    if (gva < gm->base || gva >= gm->base + limit)
        return NULL;
    return (uint8_t *)gm->host + (gva - gm->base);
}

int guest_mem_discard_zero(guest_mem_t *gm, uint64_t guest_address, size_t size)
{
    if (!gm || !gm->host || !gm->mmapped || !size)
        return -1;
    if (guest_address < gm->base)
        return -1;
    uint64_t offset = guest_address - gm->base;
    size_t limit = gm->lazy_commit ? gm->committed_size : gm->size;
    if (offset > limit || size > limit - offset)
        return -1;
    uint8_t *host = (uint8_t *)gm->host + (size_t)offset;
#if defined(_WIN32)
    if ((((uintptr_t)host) | size) & 4095u)
        return -1;
    /* Decommit + recommit: recommitted pages demand-zero on their next touch,
     * so a multi-megabyte MADV_DONTNEED costs two kernel calls instead of a
     * dirty memset of the whole range. A guest thread touching the range
     * between the two calls would fault — but under Linux MADV_DONTNEED that
     * same race unpredictably keeps or discards the write, so no correct
     * guest performs it (allocators only discard memory they own). */
    if (!VirtualFree(host, size, MEM_DECOMMIT))
        return -1;
    /* Commit must not fail-and-return: that would leave a hole that faults on
     * a later legitimate access. The decommit just released this range's
     * commit charge, so the retry converges immediately in practice. */
    while (!VirtualAlloc(host, size, MEM_COMMIT, PAGE_READWRITE))
        Sleep(1);
    return 0;
#else
    long page = sysconf(_SC_PAGESIZE);
    if (page <= 0 || ((uintptr_t)host % (uintptr_t)page) != 0 ||
        (size % (size_t)page) != 0)
        return -1;
    /* Atomic in-place anonymous remap: fresh zero pages, no fault window. */
    void *mapped = mmap(host, size, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    return mapped == (void *)host ? 0 : -1;
#endif
}
