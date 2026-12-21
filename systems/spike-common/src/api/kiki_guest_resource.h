#ifndef KIKI_GUEST_RESOURCE_H
#define KIKI_GUEST_RESOURCE_H

#include <stddef.h>

#define KIKI_SPIKE2_HEADLESS_GUEST_PATH \
	"/tmp/kiki/kiki_spike2_headless.so"

int kiki_guest_resource_stage(
	const char *state_root, char *error, size_t error_capacity);

/* Linked platforms supply fixed relative paths after checking their own ELF. */
int kiki_stage_verified_shim(const char *state_root, const char *path, const char *temporary,
	const unsigned char *blob, size_t bytes, char *error, size_t error_capacity);

#endif
