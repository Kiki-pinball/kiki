#ifndef KIKI_EMU_HOST_MEM_H
#define KIKI_EMU_HOST_MEM_H

#include <stddef.h>

/*
 * Host-abstraction layer — page-aligned allocation.
 *
 * Guest execution must not call host OS primitives directly. Every host
 * facility the emulator needs goes through this layer, so the same code runs
 * on Linux (posix_memalign) and Windows (_aligned_malloc) unchanged.
 *
 * Unicorn requires host regions mapped via uc_mem_map_ptr to be page-aligned.
 */

#ifdef __cplusplus
extern "C" {
#endif

/* Allocate `size` bytes aligned to `alignment` (must be a power of two).
 * Returns NULL on failure. Memory is NOT zeroed — caller zeroes if needed. */
void *host_alloc_aligned(size_t size, size_t alignment);

/* Free a pointer returned by host_alloc_aligned (NULL is a no-op). */
void host_free_aligned(void *ptr);

/* Host page size in bytes. */
size_t host_page_size(void);

#ifdef __cplusplus
}
#endif

#endif /* KIKI_EMU_HOST_MEM_H */
