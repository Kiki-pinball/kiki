#pragma once

#include "host/host_fs.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>

static inline int host_seek(FILE *file, int64_t offset, int whence)
{
#if defined(_WIN32)
	return _fseeki64(file, offset, whence);
#else
	return fseeko(file, (off_t)offset, whence);
#endif
}

static inline int64_t host_tell(FILE *file)
{
#if defined(_WIN32)
	return _ftelli64(file);
#else
	return (int64_t)ftello(file);
#endif
}

static inline int64_t opened_file_size(FILE *file)
{
	int64_t current = host_tell(file);
	if (current < 0 || host_seek(file, 0, SEEK_END) != 0)
		return -1;
	int64_t size = host_tell(file);
	(void)host_seek(file, current, SEEK_SET);
	return size;
}

/* Guest file streams. A bounded stream is one ROM-set archive member: its
 * guest positions are member-relative and its reads stop at the member's
 * end, so the guest can never see a neighbouring member through read(). */
static inline int64_t guest_stream_tell(FILE *file, const kiki_host_fs_extent_t *extent)
{
	int64_t position = host_tell(file);
	if (position < 0 || !extent->bounded)
		return position;
	if ((uint64_t)position < extent->offset) {
		errno = EIO;
		return -1;
	}
	return position - (int64_t)extent->offset;
}

static inline int64_t guest_stream_size(FILE *file, const kiki_host_fs_extent_t *extent)
{
	if (extent->bounded)
		return extent->length > (uint64_t)INT64_MAX
			? -1 : (int64_t)extent->length;
	return opened_file_size(file);
}

/* Linux semantics: any non-negative target, including past the end. */
static inline int guest_stream_seek(FILE *file, const kiki_host_fs_extent_t *extent, int64_t offset, int whence)
{
	if (!extent->bounded)
		return host_seek(file, offset, whence);
	int64_t base;
	if (whence == SEEK_SET)
		base = 0;
	else if (whence == SEEK_CUR)
		base = guest_stream_tell(file, extent);
	else if (whence == SEEK_END)
		base = guest_stream_size(file, extent);
	else
		base = -1;
	if (base < 0 || extent->offset > (uint64_t)INT64_MAX ||
	    (offset > 0 && base > INT64_MAX - offset) ||
	    base + offset < 0 ||
	    (uint64_t)(base + offset) >
	        (uint64_t)INT64_MAX - extent->offset) {
		errno = EINVAL;
		return -1;
	}
	return host_seek(
		file,
		(int64_t)(extent->offset + (uint64_t)(base + offset)),
		SEEK_SET);
}

/* fread bounded to the stream's end; *failed reports a host error. */
static inline size_t guest_stream_read(
	FILE *file, const kiki_host_fs_extent_t *extent, void *buffer, size_t length, int *failed)
{
	*failed = 0;
	if (extent->bounded) {
		int64_t position = guest_stream_tell(file, extent);
		if (position < 0) {
			*failed = 1;
			return 0;
		}
		uint64_t remaining = (uint64_t)position >= extent->length
			? 0 : extent->length - (uint64_t)position;
		if (length > remaining)
			length = (size_t)remaining;
		if (!length)
			return 0;
	}
	size_t count = fread(buffer, 1, length, file);
	if (count < length && ferror(file))
		*failed = 1;
	return count;
}
