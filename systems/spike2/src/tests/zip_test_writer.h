/*
 * A small ZIP writer for asset-free archive tests: classic or ZIP64 records,
 * Unix modes and links, and deliberately malformed variants (another method,
 * flags, a mismatched local name, an oversized declared size, a broken end
 * record). Members are stored; CRCs are zero because readers under test do
 * not check them.
 */
#ifndef KIKI_TESTS_ZIP_TEST_WRITER_H
#define KIKI_TESTS_ZIP_TEST_WRITER_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


enum {
	MEMBER_FILE = 0,
	MEMBER_DIRECTORY,
	MEMBER_SYMLINK,
};

typedef struct {
	const char *name;      /* as stored, including a directory's slash */
	int kind;
	const char *data;
	uint32_t permissions;
	uint16_t method;       /* 0 stored; anything else is refused */
	uint16_t flags;
	const char *local_name; /* overrides the local header's name */
	uint64_t declared_size_extra; /* added to the central size only */
	size_t data_length;    /* binary data length; 0 means strlen(data) */
} member_spec_t;

typedef struct {
	uint8_t *bytes;
	size_t length;
	size_t capacity;
} buffer_t;

static inline void put_bytes(buffer_t *buffer, const void *data, size_t length)
{
	if (buffer->length + length > buffer->capacity) {
		size_t capacity = buffer->capacity ? buffer->capacity * 2u : 4096u;
		while (capacity < buffer->length + length) capacity *= 2u;
		uint8_t *grown = (uint8_t *)realloc(buffer->bytes, capacity);
		if (!grown) { perror("realloc"); exit(2); }
		buffer->bytes = grown;
		buffer->capacity = capacity;
	}
	memcpy(buffer->bytes + buffer->length, data, length);
	buffer->length += length;
}

static inline void put16(buffer_t *buffer, uint32_t value)
{
	uint8_t bytes[2] = {(uint8_t)value, (uint8_t)(value >> 8)};
	put_bytes(buffer, bytes, 2);
}

static inline void put32(buffer_t *buffer, uint32_t value)
{
	put16(buffer, value & 0xffffu);
	put16(buffer, value >> 16);
}

static inline void put64(buffer_t *buffer, uint64_t value)
{
	put32(buffer, (uint32_t)value);
	put32(buffer, (uint32_t)(value >> 32));
}

static inline int write_archive(
	const char *path, const member_spec_t *members, size_t count, int zip64,
	const char *comment, int break_comment_length)
{
	buffer_t file = {0};
	buffer_t central = {0};
	for (size_t member_index = 0; member_index < count; member_index++) {
		const member_spec_t *member = &members[member_index];
		const char *local_name = member->local_name ? member->local_name : member->name;
		size_t data_length = member->data_length ? member->data_length
			: member->data ? strlen(member->data) : 0;
		uint64_t local_offset = file.length;
		uint32_t mode = member->permissions |
			(member->kind == MEMBER_DIRECTORY ? 0040000u
			 : member->kind == MEMBER_SYMLINK ? 0120000u : 0100000u);
		/* local header */
		put32(&file, 0x04034b50u);
		put16(&file, zip64 ? 45 : 20);
		put16(&file, member->flags);
		put16(&file, member->method);
		put16(&file, 0x6000u); /* 12:00:00 */
		put16(&file, (uint16_t)(((2026 - 1980) << 9) | (11 << 5) | 29));
		put32(&file, 0); /* CRC is not checked by the index */
		put32(&file, zip64 ? 0xffffffffu : (uint32_t)data_length);
		put32(&file, zip64 ? 0xffffffffu : (uint32_t)data_length);
		put16(&file, (uint32_t)strlen(local_name));
		put16(&file, zip64 ? 20 : 0);
		put_bytes(&file, local_name, strlen(local_name));
		if (zip64) {
			put16(&file, 0x0001);
			put16(&file, 16);
			put64(&file, data_length);
			put64(&file, data_length);
		}
		put_bytes(&file, member->data ? member->data : "", data_length);
		/* central header */
		uint64_t central_size = data_length + member->declared_size_extra;
		put32(&central, 0x02014b50u);
		put16(&central, (3u << 8) | 63u); /* made by Unix */
		put16(&central, zip64 ? 45 : 20);
		put16(&central, member->flags);
		put16(&central, member->method);
		put16(&central, 0x6000u);
		put16(&central, (uint16_t)(((2026 - 1980) << 9) | (11 << 5) | 29));
		put32(&central, 0);
		put32(&central, zip64 ? 0xffffffffu : (uint32_t)central_size);
		put32(&central, zip64 ? 0xffffffffu : (uint32_t)central_size);
		put16(&central, (uint32_t)strlen(member->name));
		put16(&central, zip64 ? 28 : 0);
		put16(&central, 0); /* comment */
		put16(&central, 0); /* disk */
		put16(&central, 0); /* internal attributes */
		put32(&central, mode << 16);
		put32(&central, zip64 ? 0xffffffffu : (uint32_t)local_offset);
		put_bytes(&central, member->name, strlen(member->name));
		if (zip64) {
			put16(&central, 0x0001);
			put16(&central, 24);
			put64(&central, central_size);
			put64(&central, central_size);
			put64(&central, local_offset);
		}
	}
	uint64_t central_offset = file.length;
	put_bytes(&file, central.bytes, central.length);
	if (zip64) {
		uint64_t record_offset = file.length;
		put32(&file, 0x06064b50u);
		put64(&file, 44);
		put16(&file, 45);
		put16(&file, 45);
		put32(&file, 0);
		put32(&file, 0);
		put64(&file, count);
		put64(&file, count);
		put64(&file, central.length);
		put64(&file, central_offset);
		put32(&file, 0x07064b50u);
		put32(&file, 0);
		put64(&file, record_offset);
		put32(&file, 1);
	}
	size_t comment_length = comment ? strlen(comment) : 0;
	put32(&file, 0x06054b50u);
	put16(&file, 0);
	put16(&file, 0);
	put16(&file, zip64 ? 0xffffu : (uint32_t)count);
	put16(&file, zip64 ? 0xffffu : (uint32_t)count);
	put32(&file, zip64 ? 0xffffffffu : (uint32_t)central.length);
	put32(&file, zip64 ? 0xffffffffu : (uint32_t)central_offset);
	put16(&file, (uint32_t)(comment_length + (break_comment_length ? 1u : 0u)));
	put_bytes(&file, comment ? comment : "", comment_length);

	FILE *output = fopen(path, "wb");
	int ok = output && fwrite(file.bytes, 1, file.length, output) == file.length;
	if (output && fclose(output) != 0) ok = 0;
	free(file.bytes);
	free(central.bytes);
	return ok;
}


#endif
