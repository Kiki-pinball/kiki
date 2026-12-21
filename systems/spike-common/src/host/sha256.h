#ifndef KIKI_HOST_SHA256_H
#define KIKI_HOST_SHA256_H

#include <stddef.h>

#define KIKI_SHA256_HEX_CAPACITY 65u

/* Write the lowercase SHA-256 digest of bytes to a NUL-terminated buffer. */
void kiki_sha256_hex(
	const void *bytes, size_t length, char output[KIKI_SHA256_HEX_CAPACITY]);
int kiki_sha256_matches_hex(
	const void *bytes, size_t length, const char *expected);

#endif
