#ifndef KIKI_TEST_MEDIA_GUARD_H
#define KIKI_TEST_MEDIA_GUARD_H

/* Test-only storage ending at an inaccessible page. Unlike a canary, this
 * catches reads as well as writes, including inside uninstrumented libraries. */
#include <stdint.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif
#endif

typedef struct media_guard {
	uint8_t *mapping, *data;
	size_t mapping_bytes, bytes;
} media_guard_t;

static int media_guard_create(media_guard_t *guard, size_t bytes)
{
	memset(guard, 0, sizeof(*guard));
#ifdef _WIN32
	SYSTEM_INFO info;
	GetSystemInfo(&info);
	size_t page = info.dwPageSize;
#else
	long queried_page = sysconf(_SC_PAGESIZE);
	if (queried_page <= 0) return -1;
	size_t page = (size_t)queried_page;
#endif
	if (!bytes || bytes > SIZE_MAX - 3 * page) return -1;
	size_t readable = (bytes + page - 1) / page * page;
	guard->mapping_bytes = readable + 2 * page;
#ifdef _WIN32
	guard->mapping = VirtualAlloc(NULL, guard->mapping_bytes,
		MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS);
	if (!guard->mapping) return -1;
	DWORD old;
	if (!VirtualProtect(guard->mapping + page, readable, PAGE_READWRITE, &old)) {
		VirtualFree(guard->mapping, 0, MEM_RELEASE);
		guard->mapping = NULL;
		return -1;
	}
#else
	guard->mapping = mmap(NULL, guard->mapping_bytes, PROT_NONE,
		MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (guard->mapping == MAP_FAILED) { guard->mapping = NULL; return -1; }
	if (mprotect(guard->mapping + page, readable, PROT_READ | PROT_WRITE)) {
		munmap(guard->mapping, guard->mapping_bytes);
		guard->mapping = NULL;
		return -1;
	}
#endif
	guard->data = guard->mapping + page + readable - bytes;
	guard->bytes = bytes;
	return 0;
}

static void media_guard_destroy(media_guard_t *guard)
{
	if (guard->mapping) {
#ifdef _WIN32
		VirtualFree(guard->mapping, 0, MEM_RELEASE);
#else
		munmap(guard->mapping, guard->mapping_bytes);
#endif
	}
	memset(guard, 0, sizeof(*guard));
}
#endif
