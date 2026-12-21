#include "api/kiki_guest_resource.h"
#include "host/host_fs.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern const unsigned char kiki_spike2_headless_blob[];
extern const size_t kiki_spike2_headless_blob_size;

static int fail(char *error, size_t capacity, const char *message)
{
	if (error && capacity) {
		snprintf(error, capacity, "%s", message);
		error[capacity - 1] = '\0';
	}
	return -1;
}

static int existing_resource_matches(const kiki_host_fs_root_t *root,
	const char *path, const unsigned char *blob, size_t bytes)
{
	FILE *file = kiki_host_fs_open(
		root, path, 0, "rb");
	if (!file)
		return 0;
	unsigned char buffer[4096];
	size_t offset = 0;
	int matches = 1;
	while (offset < bytes) {
		size_t remaining = bytes - offset;
		size_t wanted = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
		size_t count = fread(buffer, 1, wanted, file);
		if (count != wanted ||
		    memcmp(buffer, blob + offset, count) != 0) {
			matches = 0;
			break;
		}
		offset += count;
	}
	if (matches && fgetc(file) != EOF)
		matches = 0;
	if (fclose(file) != 0)
		matches = 0;
	return matches;
}

int kiki_stage_verified_shim(const char *state_root, const char *path, const char *temporary,
	const unsigned char *blob, size_t bytes, char *error, size_t error_capacity)
{
	if (!state_root || !state_root[0])
		return fail(error, error_capacity,
		            "a writable state root is required for the headless guest shim");

	kiki_host_fs_root_t root;
	if (kiki_host_fs_root_init(&root, state_root, 1) != 0)
		return fail(error, error_capacity,
		            "could not securely open the headless guest state root");
	if (kiki_host_fs_mkdir(&root, "tmp", 0775) != 0 && errno != EEXIST) {
		kiki_host_fs_root_destroy(&root);
		return fail(error, error_capacity,
		            "could not create the headless guest resource directory");
	}
	if (kiki_host_fs_mkdir(&root, "tmp/kiki", 0775) != 0 && errno != EEXIST) {
		kiki_host_fs_root_destroy(&root);
		return fail(error, error_capacity,
		            "could not create the headless guest resource directory");
	}
	if (existing_resource_matches(&root, path, blob, bytes)) {
		kiki_host_fs_root_destroy(&root);
		return 0;
	}

	FILE *file = kiki_host_fs_open(
		&root, temporary, 0, "wb");
	if (!file) {
		kiki_host_fs_root_destroy(&root);
		return fail(error, error_capacity,
		            "could not create the staged headless guest shim");
	}
	size_t count = fwrite(
		blob, 1, bytes, file);
	int write_failed = count != bytes;
	if (fflush(file) != 0)
		write_failed = 1;
	if (fclose(file) != 0)
		write_failed = 1;
	if (write_failed) {
		(void)kiki_host_fs_unlink(
			&root, temporary);
		kiki_host_fs_root_destroy(&root);
		return fail(error, error_capacity,
		            "could not write the staged headless guest shim");
	}
	if (kiki_host_fs_rename(
	        &root, temporary,
	        path, 1) != 0) {
		int rename_error = errno;
		(void)kiki_host_fs_unlink(
			&root, temporary);
		kiki_host_fs_root_destroy(&root);
		if (error && error_capacity) {
			snprintf(error, error_capacity,
			         "could not publish the staged headless guest shim: %s",
			         strerror(rename_error));
			error[error_capacity - 1u] = '\0';
		}
		return -1;
	}
	kiki_host_fs_root_destroy(&root);
	return 0;
}

#ifndef KIKI_MACHINE_ONLY
static int resource_is_armhf(void)
{
	const unsigned char *bytes = kiki_spike2_headless_blob;
	size_t size = kiki_spike2_headless_blob_size;
	if (size < 52 || bytes[0] != 0x7f || bytes[1] != 'E' ||
	    bytes[2] != 'L' || bytes[3] != 'F' || bytes[4] != 1 ||
	    bytes[5] != 1)
		return 0;
	uint16_t machine = (uint16_t)bytes[18] | ((uint16_t)bytes[19] << 8);
	uint32_t flags = (uint32_t)bytes[36] |
	                 ((uint32_t)bytes[37] << 8) |
	                 ((uint32_t)bytes[38] << 16) |
	                 ((uint32_t)bytes[39] << 24);
	return machine == 40u && (flags & UINT32_C(0x400)) != 0;
}

int kiki_guest_resource_stage(
	const char *state_root, char *error, size_t error_capacity)
{
	if (!resource_is_armhf())
		return fail(error, error_capacity,
		            "the embedded headless guest shim is not an ARMHF ELF32 image");
	return kiki_stage_verified_shim(state_root, KIKI_SPIKE2_HEADLESS_GUEST_PATH + 1,
		KIKI_SPIKE2_HEADLESS_GUEST_PATH ".staging" + 1, kiki_spike2_headless_blob,
		kiki_spike2_headless_blob_size, error, error_capacity);
}
#endif
