#ifndef KIKI_EMU_ARM32_PROCESS_CPU_H
#define KIKI_EMU_ARM32_PROCESS_CPU_H

#include <stdint.h>

#include "guest/guest_mem_cpu.h"
#include "loader/elf32_loader_cpu.h"

#define ARM32_PROCESS_PAGE_SIZE 4096u

typedef struct {
	uint32_t sp;
	uint32_t pc;
	uint32_t cpsr;
	uint32_t at_random;
	uint32_t at_platform;
	uint32_t at_execfn;
} arm32_process_start_t;

/* Construct the initial Linux ARM process stack and entry registers. The main
 * image supplies AT_PHDR/AT_ENTRY; an optional interpreter supplies AT_BASE
 * and becomes the initial PC. All pointers and auxv words are 32-bit. */
/* Neutral entrypoint borrows an already-configured CPU. */
int arm32_process_setup_stack_cpu(
	kiki_cpu_t *cpu,
	guest_mem_t *stack,
	const elf32_image_t *main_image,
	const elf32_image_t *interpreter,
	const char *exec_path,
	int argc,
	const char *const *argv,
	const char *const *envp,
	arm32_process_start_t *start,
	const char **error);

/* Construct ARMv5TE auxv without advertising VFP/NEON. A static ELF image
 * passes interpreter=NULL and enters at the main image entry. */
/* Neutral entrypoint borrows an already-configured CPU. */
int arm32_process_setup_stack_armv5_cpu(
	kiki_cpu_t *cpu,
	guest_mem_t *stack,
	const elf32_image_t *main_image,
	const elf32_image_t *interpreter,
	const char *exec_path,
	int argc,
	const char *const *argv,
	const char *const *envp,
	arm32_process_start_t *start,
	const char **error);

#endif
