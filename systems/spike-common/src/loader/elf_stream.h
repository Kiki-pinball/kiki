#pragma once

#include "host/host_fs.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static inline uint8_t *elf_read_stream(FILE *file, size_t *length)
{
	if (!file)
		return NULL;
	if (fseek(file, 0, SEEK_END) != 0) {
		return NULL;
	}
	long size = ftell(file);
	if (size <= 0 || fseek(file, 0, SEEK_SET) != 0) {
		return NULL;
	}
	uint8_t *bytes = (uint8_t *)malloc((size_t)size);
	if (!bytes)
		return NULL;
	if (fread(bytes, 1, (size_t)size, file) != (size_t)size) {
		free(bytes);
		return NULL;
	}
	*length = (size_t)size;
	return bytes;
}

/* Exactly a bounded extent's bytes; the whole stream otherwise. */
static inline uint8_t *elf_read_stream_extent(
	FILE *file, const kiki_host_fs_extent_t *extent, size_t *length)
{
	if (!extent || !extent->bounded)
		return elf_read_stream(file, length);
	if (!file || !extent->length || extent->length > SIZE_MAX ||
	    extent->offset > (uint64_t)INT64_MAX)
		return NULL;
#if defined(_WIN32)
	if (_fseeki64(file, (int64_t)extent->offset, SEEK_SET) != 0)
		return NULL;
#else
	if (fseeko(file, (off_t)extent->offset, SEEK_SET) != 0)
		return NULL;
#endif
	uint8_t *bytes = (uint8_t *)malloc((size_t)extent->length);
	if (!bytes)
		return NULL;
	if (fread(bytes, 1, (size_t)extent->length, file) != (size_t)extent->length) {
		free(bytes);
		return NULL;
	}
	*length = (size_t)extent->length;
	return bytes;
}
