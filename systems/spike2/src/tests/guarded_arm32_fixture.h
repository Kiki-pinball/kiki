#pragma once

#include "loader/elf.h"
#include "host/sha256.h"
#include "host/utf8_path.h"
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Synthetic static image for the GODZILLA_LE/1.14.0 loader contract. */
typedef struct {
	uint32_t address;
	uint32_t expected;
} patch_guard_t;

static const patch_guard_t patch_guards[] = {
	{0x2e197cu, 0xeb03133cu},
	{0x460d38u, 0xebfd164du},
	{0x4a8bfcu, 0xebfbf69cu},
	{0x3a1088u, 0xeb001579u},
	{0x4fba54u, 0xebfaab06u},
	{0x383460u, 0xe5d00005u},
	{0x383e54u, 0xe92d4010u},
	{0x383e58u, 0xe1a04000u},
	{0x384520u, 0xe3a03001u},
	{0x3b667cu, 0xe3a03007u},
};

static int write_fixture(
	const char *path, char digest[KIKI_SHA256_HEX_CAPACITY])
{
	const uint32_t image_base = 0x00010000u;
	const uint32_t image_end = 0x00500000u;
	size_t image_size = image_end - image_base;
	uint8_t *bytes = (uint8_t *)calloc(1, image_size);
	if (!bytes) return -1;

	Elf32_Ehdr *header = (Elf32_Ehdr *)bytes;
	memcpy(header->e_ident, "\x7f" "ELF", 4);
	header->e_ident[EI_CLASS] = ELFCLASS32;
	header->e_ident[EI_DATA] = ELFDATA2LSB;
	header->e_type = ET_EXEC;
	header->e_machine = EM_ARM;
	header->e_version = 1;
	header->e_entry = image_base;
	header->e_phoff = sizeof(*header);
	header->e_ehsize = sizeof(*header);
	header->e_phentsize = sizeof(Elf32_Phdr);
	header->e_phnum = 1;
	Elf32_Phdr *program = (Elf32_Phdr *)(bytes + header->e_phoff);
	program->p_type = PT_LOAD;
	program->p_offset = 0;
	program->p_vaddr = image_base;
	program->p_paddr = image_base;
	program->p_filesz = (uint32_t)image_size;
	program->p_memsz = (uint32_t)image_size;
	program->p_flags = PF_R | PF_W | PF_X;
	program->p_align = 4096;
	for (size_t index = 0;
	     index < sizeof(patch_guards) / sizeof(patch_guards[0]); index++) {
		size_t offset = patch_guards[index].address - image_base;
		memcpy(bytes + offset, &patch_guards[index].expected, sizeof(uint32_t));
	}
	kiki_sha256_hex(bytes, image_size, digest);

	FILE *file = kiki_path_fopen(path, "wb");
	int ok = file && fwrite(bytes, 1, image_size, file) == image_size;
	if (file && fclose(file) != 0) ok = 0;
	free(bytes);
	return ok ? 0 : -1;
}
