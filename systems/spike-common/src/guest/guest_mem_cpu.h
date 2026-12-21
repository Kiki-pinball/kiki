#ifndef KIKI_EMU_GUEST_MEM_CPU_H
#define KIKI_EMU_GUEST_MEM_CPU_H

#include <stdint.h>
#include <stddef.h>
#include "cpu/cpu.h"

/*
 * Guest memory — one contiguous host buffer borrowed by CPU mappings.
 *
 * The guest address space is backed by host memory we own. Owning the backing
 * is the foundation of the shared-memory multi-engine threading model:
 * several CPUs (one per guest thread) can alias the
 * SAME host bytes by mapping the same pointer, so guest atomics/futexes operate
 * on coherent memory. guest_mem_attach_cpu() demonstrates that aliasing.
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t base;  /* guest virtual base address of the region          */
    size_t   size;  /* size in bytes (rounded up to a page multiple)      */
    void    *host;  /* host backing pointer (page-aligned, we own it)     */
    int      identity; /* nonzero if host == base (guest pointers are host   *
                        * pointers — lets ported host code deref directly)  */
    int      mmapped;  /* nonzero if freed via munmap (vs host_free_aligned) */
    int      host_ram; /* aliases use the same host bytes, not separate views */
    int      lazy_commit;    /* nonzero if backing commits explicitly via guest_mem_set_committed */
    size_t   committed_size; /* guest-visible committed prefix when lazy_commit != 0 */
} guest_mem_t;

/* Neutral entrypoints. Creation maps zeroed backing with guest RWX permission;
 * reserve only allocates backing; attach borrows it at the same guest address.
 * The caller must quiesce all affected CPUs for topology changes and destroy
 * their mappings before freeing backing. Attaching does not copy per-page
 * permissions changed after creation: the caller must apply those separately.
 * Sizes round up to 4 KiB; base must be aligned and the range must not wrap. */
kiki_cpu_status_t guest_mem_create_cpu(guest_mem_t *gm, kiki_cpu_t *cpu,
    uint64_t base, size_t size);
kiki_cpu_status_t guest_mem_reserve_cpu(guest_mem_t *gm,
    uint64_t base, size_t size);
kiki_cpu_status_t guest_mem_reserve_lazy_cpu(guest_mem_t *gm,
    uint64_t base, size_t size);
int guest_mem_set_committed(guest_mem_t *gm, size_t new_committed_size);
kiki_cpu_status_t guest_mem_attach_cpu(const guest_mem_t *gm, kiki_cpu_t *cpu);

/* Free the host backing. The caller is responsible for having closed (or no
 * longer using) any CPU the region was mapped into. */
void guest_mem_destroy(guest_mem_t *gm);

/* Translate a guest virtual address to a host pointer inside the region, or
 * NULL if out of range. Lets host code read/write guest memory directly. */
void *guest_to_host(const guest_mem_t *gm, uint64_t gva);

/* Discard an anonymous sub-range so it reads as zeros on its next access
 * WITHOUT eagerly writing it (Linux MADV_DONTNEED semantics: the kernel drops
 * the pages and demand-zeroes later). Returns 0 when the backing supported a
 * native lazy discard; -1 when the caller must zero the range itself
 * (unsupported backing, alignment, or platform failure). The guest address
 * and size must be guest-page (4 KiB) aligned. */
int guest_mem_discard_zero(guest_mem_t *gm, uint64_t guest_address, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* KIKI_EMU_GUEST_MEM_CPU_H */
