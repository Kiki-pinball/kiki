#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <io.h>
#include <windows.h>
#else
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

typedef struct {
	void *object;
	void *base;
	size_t bytes;
	uint8_t *data;
} kiki_readonly_file_view_t;

/* Share a read-only host view between the ARM kernels. A ZIP member may
 * start at any byte. Keep the aligned base for unmapping and zero only the
 * private last pages past the member. Returns 1 for the bounded copy path. */
static inline int kiki_readonly_file_view(
	FILE *file, uint64_t host_offset, uint64_t content, size_t size,
	int allow_unaligned, kiki_readonly_file_view_t *result)
{
	memset(result, 0, sizeof(*result));
#if defined(_WIN32)
	SYSTEM_INFO info;
	GetSystemInfo(&info);
	if (!info.dwAllocationGranularity ||
	    (!allow_unaligned && host_offset % info.dwAllocationGranularity != 0))
		return 1;
	uint64_t map_offset = host_offset - host_offset % info.dwAllocationGranularity;
	uint64_t delta = host_offset - map_offset;
	if ((uint64_t)size > SIZE_MAX - delta)
		return -1;
	/* Map the whole guest span, including its page-rounded tail. A very
	 * short ZIP trailer can leave too few host pages; use the ordinary
	 * zero-filled backing in that uncommon case, never an undersized view. */
	int64_t host_bytes = _filelengthi64(_fileno(file));
	if (host_bytes < 0 || map_offset >= (uint64_t)host_bytes)
		return -1;
	uint64_t available = (uint64_t)host_bytes - map_offset;
	uint64_t view_size = delta + size;
	if (view_size > available) {
		if (view_size > available + (info.dwPageSize - available % info.dwPageSize) % info.dwPageSize)
			return 1;
		view_size = available;
	}
	intptr_t descriptor = _get_osfhandle(_fileno(file));
	if (descriptor == -1)
		return -1;
	HANDLE object = CreateFileMappingW(
		(HANDLE)descriptor, NULL, PAGE_WRITECOPY, 0, 0, NULL);
	if (!object)
		return -1;
	void *view = MapViewOfFile(
		object, FILE_MAP_READ, (DWORD)(map_offset >> 32), (DWORD)map_offset,
		(SIZE_T)view_size);
	if (!view) {
		CloseHandle(object);
		return -1;
	}
	if (content < size) {
		void *tail = (uint8_t *)view + delta + content;
		SIZE_T tail_size = (SIZE_T)(size - content);
		DWORD previous;
		/* FILE_MAP_COPY charges commit for the entire view on Windows.
		 * Instead, enable copy-on-write on just these one or two pages. */
		if (!VirtualProtect(tail, tail_size, PAGE_WRITECOPY, &previous)) {
			UnmapViewOfFile(view);
			CloseHandle(object);
			return -1;
		}
		memset(tail, 0, tail_size);
		if (!VirtualProtect(tail, tail_size, PAGE_READONLY, &previous)) {
			UnmapViewOfFile(view);
			CloseHandle(object);
			return -1;
		}
	}
	result->object = object;
	result->base = view;
	result->bytes = (size_t)view_size;
#else
	(void)allow_unaligned;
	long page_size = sysconf(_SC_PAGESIZE);
	if (page_size <= 0)
		return -1;
	uint64_t map_offset = host_offset - host_offset % (uint64_t)page_size;
	uint64_t delta = host_offset - map_offset;
	if (size > SIZE_MAX - delta)
		return -1;
	struct stat host_stat;
	if (fstat(fileno(file), &host_stat) != 0 || host_stat.st_size < 0)
		return -1;
	uint64_t host_end = (uint64_t)host_stat.st_size;
	uint64_t rounded_end = host_end + ((uint64_t)page_size - host_end % (uint64_t)page_size) % (uint64_t)page_size;
	if (host_offset > rounded_end || size > rounded_end - host_offset)
		return 1;
	void *view = mmap(
		NULL, size + delta, PROT_READ, MAP_PRIVATE, fileno(file),
		(off_t)map_offset);
	if (view == MAP_FAILED)
		return -1;
	if (content < size) {
		uint64_t tail_offset = delta + content;
		uint64_t page_offset = tail_offset - tail_offset % (uint64_t)page_size;
		void *tail_page = (uint8_t *)view + page_offset;
		size_t tail_span = (size_t)(size + delta - page_offset);
		if (mprotect(tail_page, tail_span, PROT_READ | PROT_WRITE) != 0) {
			munmap(view, size + delta);
			return -1;
		}
		memset((uint8_t *)view + tail_offset, 0, (size_t)(size - content));
		if (mprotect(tail_page, tail_span, PROT_READ) != 0) {
			munmap(view, size + delta);
			return -1;
		}
	}
	result->base = view;
	result->bytes = size + delta;
#endif
	result->data = (uint8_t *)view + delta;
	return 0;
}
