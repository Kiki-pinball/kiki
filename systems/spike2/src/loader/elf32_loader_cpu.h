#ifndef KIKI_EMU_ELF32_LOADER_CPU_H
#define KIKI_EMU_ELF32_LOADER_CPU_H

#include <stdio.h>
#include <stdint.h>

#include "guest/guest_mem_cpu.h"
#include "host/host_fs.h"

typedef struct {
	uint32_t entry;
	uint32_t load_bias;
	uint32_t phdr_addr;
	uint32_t phent;
	uint32_t phnum;
	uint32_t min_vaddr;
	uint32_t load_end;
	uint32_t flags;
	uint16_t type;
	char interp[256];
	/* Digest of the exact loaded file/member bytes; empty for inspection only. */
	char sha256[65];
} elf32_image_t;

int elf32_inspect(const char *path, elf32_image_t *image, const char **error);
/* Load through the backend-neutral CPU contract. Mapping borrows memory's
 * backing; quiesce execution and release mappings before guest_mem_destroy.
 * On a failure after mapping, memory remains owned by the caller as before. */
int elf32_load_cpu(kiki_cpu_t *cpu, const char *path, elf32_image_t *image,
                   guest_mem_t *memory, const char **error);
int elf32_load_cpu_at(kiki_cpu_t *cpu, const char *path, uint32_t map_base,
                      elf32_image_t *image, guest_mem_t *memory,
                      const char **error);
int elf32_load_cpu_file_at(kiki_cpu_t *cpu, FILE *file, uint32_t map_base,
                           elf32_image_t *image, guest_mem_t *memory,
                           const char **error);
int elf32_load_cpu_verified_file_at(
    kiki_cpu_t *cpu, FILE *file, uint32_t map_base, const char *expected_sha256,
    elf32_image_t *image, guest_mem_t *memory, const char **error);
/* The same for an executable that is one member of a ROM-set archive: only
 * the extent's bytes are read, hashed and loaded. NULL or an unbounded
 * extent means the whole file. */
int elf32_load_cpu_verified_extent_at(
    kiki_cpu_t *cpu, FILE *file, const kiki_host_fs_extent_t *extent,
    uint32_t map_base, const char *expected_sha256,
    elf32_image_t *image, guest_mem_t *memory, const char **error);

#endif
