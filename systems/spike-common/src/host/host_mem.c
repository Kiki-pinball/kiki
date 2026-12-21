#include "host/host_mem.h"

#if defined(_WIN32)
#include <malloc.h>
#include <windows.h>
#else
#include <stdlib.h>
#include <unistd.h>
#endif

void *host_alloc_aligned(size_t size, size_t alignment)
{
#if defined(_WIN32)
    return _aligned_malloc(size, alignment);
#else
    void *p = NULL;
    /* posix_memalign requires alignment to be a power of two and a multiple
       of sizeof(void *); page sizes satisfy both. */
    if (posix_memalign(&p, alignment, size) != 0)
        return NULL;
    return p;
#endif
}

void host_free_aligned(void *ptr)
{
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    free(ptr);
#endif
}

size_t host_page_size(void)
{
#if defined(_WIN32)
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return (size_t)si.dwPageSize;
#else
    long ps = sysconf(_SC_PAGESIZE);
    return ps > 0 ? (size_t)ps : 4096u;
#endif
}
