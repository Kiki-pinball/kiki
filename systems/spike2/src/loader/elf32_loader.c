#include "loader/elf32_loader_cpu.h"
#include "loader/elf.h"
#include "loader/elf_stream.h"
#include "host/sha256.h"
#include "host/utf8_path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE 4096u
#define ALIGN_DOWN(value) ((value) & ~(PAGE - 1u))
#define ALIGN_UP(value) (((value) + PAGE - 1u) & ~(PAGE - 1u))

static uint8_t *read_file(const char *path, size_t *length)
{
	FILE *file = kiki_path_fopen(path, "rb");
	if (!file)
		return NULL;
	uint8_t *bytes = elf_read_stream(file, length);
	fclose(file);
	return bytes;
}

static int range_within(uint64_t offset, uint64_t length, size_t total)
{
	return offset <= total && length <= (uint64_t)total - offset;
}

static int inspect_bytes(const uint8_t *file, size_t length,
	                     elf32_image_t *image, const char **error)
{
#define FAIL(message) do { if (error) *error = message; return -1; } while (0)
	if (length < sizeof(Elf32_Ehdr)) FAIL("file is smaller than an ELF32 header");
	Elf32_Ehdr header;
	memcpy(&header, file, sizeof(header));
	if (memcmp(header.e_ident, "\x7f" "ELF", 4) != 0) FAIL("not an ELF file");
	if (header.e_ident[EI_CLASS] != ELFCLASS32) FAIL("not ELF32");
	if (header.e_ident[EI_DATA] != ELFDATA2LSB) FAIL("not little-endian");
	if (header.e_machine != EM_ARM) FAIL("not ARM");
	if (header.e_type != ET_EXEC && header.e_type != ET_DYN) FAIL("not ET_EXEC/ET_DYN");
	if (header.e_phoff == 0 || header.e_phnum == 0) FAIL("no program headers");
	if (header.e_phentsize != sizeof(Elf32_Phdr)) FAIL("unexpected ELF32 phdr size");
	if (!range_within(header.e_phoff,
	                  (uint64_t)header.e_phnum * header.e_phentsize, length))
		FAIL("program headers are out of range");

	memset(image, 0, sizeof(*image));
	image->entry = header.e_entry;
	image->phent = header.e_phentsize;
	image->phnum = header.e_phnum;
	image->flags = header.e_flags;
	image->type = header.e_type;
	image->min_vaddr = UINT32_MAX;

	for (uint16_t index = 0; index < header.e_phnum; index++) {
		Elf32_Phdr program;
		memcpy(&program, file + header.e_phoff + (size_t)index * header.e_phentsize,
		       sizeof(program));
		if (program.p_type == PT_PHDR) {
			image->phdr_addr = program.p_vaddr;
			continue;
		}
		if (program.p_type == PT_INTERP) {
			if (program.p_filesz == 0 || program.p_filesz > sizeof(image->interp) ||
			    !range_within(program.p_offset, program.p_filesz, length))
				FAIL("PT_INTERP is out of range");
			memcpy(image->interp, file + program.p_offset, program.p_filesz);
			image->interp[sizeof(image->interp) - 1] = '\0';
			if (image->interp[program.p_filesz - 1] != '\0')
				FAIL("PT_INTERP is not NUL terminated");
			continue;
		}
		if (program.p_type != PT_LOAD)
			continue;
		if (program.p_filesz > program.p_memsz)
			FAIL("PT_LOAD file size exceeds memory size");
		if (!range_within(program.p_offset, program.p_filesz, length))
			FAIL("PT_LOAD is out of file range");
		uint64_t end = (uint64_t)program.p_vaddr + program.p_memsz;
		if (end > UINT32_MAX)
			FAIL("PT_LOAD exceeds the ARM32 address space");
		if (program.p_vaddr < image->min_vaddr)
			image->min_vaddr = program.p_vaddr;
		if (end > image->load_end)
			image->load_end = (uint32_t)end;
		if (header.e_phoff >= program.p_offset &&
		    header.e_phoff < (uint64_t)program.p_offset + program.p_filesz)
			image->phdr_addr = program.p_vaddr + (header.e_phoff - program.p_offset);
	}
	if (image->min_vaddr == UINT32_MAX || image->load_end == 0)
		FAIL("no loadable segments");
	if (image->entry < image->min_vaddr || image->entry >= image->load_end)
		FAIL("entry point is outside PT_LOAD segments");
	return 0;
#undef FAIL
}

int elf32_inspect(const char *path, elf32_image_t *image, const char **error)
{
	size_t length = 0;
	uint8_t *file = read_file(path, &length);
	if (!file) {
		if (error) *error = "cannot read ELF32 file";
		return -1;
	}
	int result = inspect_bytes(file, length, image, error);
	free(file);
	return result;
}

int elf32_load_cpu(kiki_cpu_t *cpu, const char *path, elf32_image_t *image,
	           guest_mem_t *memory, const char **error)

{
	return elf32_load_cpu_at(cpu, path, 0, image, memory, error);
}

int elf32_load_cpu_at(kiki_cpu_t *cpu, const char *path, uint32_t requested_map_base,
	              elf32_image_t *image, guest_mem_t *memory,
	              const char **error)
{
	FILE *stream = kiki_path_fopen(path, "rb");
	if (!stream) {
		if (error) *error = "cannot read ELF32 file";
		return -1;
	}
	int result = elf32_load_cpu_file_at(
		cpu, stream, requested_map_base, image, memory, error);
	fclose(stream);
	return result;
}

int elf32_load_cpu_file_at(kiki_cpu_t *cpu, FILE *stream,
	                   uint32_t requested_map_base, elf32_image_t *image,
	                   guest_mem_t *memory, const char **error)
{
	return elf32_load_cpu_verified_file_at(
		cpu, stream, requested_map_base, NULL, image, memory, error);
}

int elf32_load_cpu_verified_file_at(
	kiki_cpu_t *cpu, FILE *stream, uint32_t requested_map_base,
	const char *expected_sha256, elf32_image_t *image, guest_mem_t *memory,
	const char **error)
{
	return elf32_load_cpu_verified_extent_at(
		cpu, stream, NULL, requested_map_base, expected_sha256, image, memory,
		error);
}

int elf32_load_cpu_verified_extent_at(
	kiki_cpu_t *cpu, FILE *stream, const kiki_host_fs_extent_t *extent,
	uint32_t requested_map_base, const char *expected_sha256,
	elf32_image_t *image, guest_mem_t *memory, const char **error)
{
	size_t length = 0;
	uint8_t *file = elf_read_stream_extent(stream, extent, &length);
	if (!file) {
		if (error) *error = "cannot read ELF32 file";
		return -1;
	}
	char computed_sha256[65];
	if (expected_sha256) {
		kiki_sha256_hex(file, length, computed_sha256);
		if (strlen(expected_sha256) != 64u ||
		    strcmp(computed_sha256, expected_sha256) != 0) {
			free(file);
			if (error)
				*error = "game executable SHA-256 does not match its inspection";
			return -1;
		}
	}
	if (inspect_bytes(file, length, image, error) != 0) {
		free(file);
		return -1;
	}
	/* Keep provenance from these loaded bytes, not a later reopen of the path. */
	if (expected_sha256)
		memcpy(image->sha256, computed_sha256, sizeof(computed_sha256));
	else
		kiki_sha256_hex(file, length, image->sha256);

	uint32_t natural_map_base = ALIGN_DOWN(image->min_vaddr);
	uint32_t natural_map_end = ALIGN_UP(image->load_end);
	uint32_t load_bias = 0;
	if (image->type == ET_DYN) {
		if ((requested_map_base & (PAGE - 1u)) != 0 ||
		    requested_map_base < natural_map_base) {
			free(file);
			if (error) *error = "invalid ELF32 ET_DYN map base";
			return -1;
		}
		load_bias = requested_map_base - natural_map_base;
	} else if (requested_map_base != 0 && requested_map_base != natural_map_base) {
		free(file);
		if (error) *error = "ET_EXEC cannot be relocated";
		return -1;
	}
	if ((uint64_t)natural_map_end + load_bias > UINT32_MAX) {
		free(file);
		if (error) *error = "relocated ELF32 exceeds the ARM32 address space";
		return -1;
	}
	uint32_t map_base = natural_map_base + load_bias;
	uint32_t map_end = natural_map_end + load_bias;
	if (map_end <= map_base) {
		free(file);
		if (error) *error = "invalid ELF32 load span";
		return -1;
	}
	kiki_cpu_status_t cpu_status = guest_mem_create_cpu(
		memory, cpu, map_base, map_end - map_base);
	if (cpu_status != KIKI_CPU_OK) {
		free(file);
		if (error) *error = "cannot allocate ELF32 guest memory";
		return -1;
	}

	Elf32_Ehdr header;
	memcpy(&header, file, sizeof(header));
	for (uint16_t index = 0; index < header.e_phnum; index++) {
		Elf32_Phdr program;
		memcpy(&program, file + header.e_phoff + (size_t)index * header.e_phentsize,
		       sizeof(program));
		if (program.p_type != PT_LOAD)
			continue;
		uint64_t relocated_vaddr64 = (uint64_t)program.p_vaddr + load_bias;
		if (relocated_vaddr64 > UINT32_MAX) {
			free(file);
			if (error) *error = "relocated PT_LOAD exceeds the ARM32 address space";
			return -1;
		}
		uint32_t relocated_vaddr = (uint32_t)relocated_vaddr64;
		void *destination = guest_to_host(memory, relocated_vaddr);
		if (!destination ||
		    (uint64_t)relocated_vaddr + program.p_filesz >
		    (uint64_t)memory->base + memory->size) {
			free(file);
			if (error) *error = "PT_LOAD does not fit allocated guest memory";
			return -1;
		}
		memcpy(destination, file + program.p_offset, program.p_filesz);

		uint32_t protection = 0;
		if (program.p_flags & PF_R) protection |= KIKI_CPU_READ;
		if (program.p_flags & PF_W) protection |= KIKI_CPU_WRITE;
		if (program.p_flags & PF_X) protection |= KIKI_CPU_EXEC;
		uint32_t protect_base = ALIGN_DOWN(relocated_vaddr);
		uint32_t protect_end = ALIGN_UP(relocated_vaddr + program.p_memsz);
		if (protect_end > protect_base) {
			cpu_status = kiki_cpu_protect(cpu, protect_base,
			                          protect_end - protect_base, protection);
			if (cpu_status != KIKI_CPU_OK) {
				free(file);
				if (error) *error = "cannot protect ELF32 PT_LOAD";
				return -1;
			}
		}
	}
	image->load_bias = load_bias;
	image->entry += load_bias;
	if (image->phdr_addr)
		image->phdr_addr += load_bias;
	image->min_vaddr += load_bias;
	image->load_end += load_bias;
	free(file);
	return 0;
}
