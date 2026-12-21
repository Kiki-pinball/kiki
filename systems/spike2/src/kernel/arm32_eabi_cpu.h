#ifndef KIKI_EMU_ARM32_EABI_CPU_H
#define KIKI_EMU_ARM32_EABI_CPU_H

#include "cpu/cpu.h"

typedef int32_t (*arm32_eabi_cpu_dispatch_fn)(
	void *user, kiki_cpu_t *cpu, uint32_t number,
	const uint32_t arguments[7], uint32_t pc, int *stop);

typedef struct {
	kiki_cpu_t *cpu;
	kiki_cpu_hook_t *hook;
	arm32_eabi_cpu_dispatch_fn dispatch;
	void *user;
	uint64_t syscall_count;
	uint32_t last_interrupt;
	uint32_t last_number;
	uint32_t last_arguments[7];
	uint32_t last_pc;
	int installed;
	kiki_cpu_status_t cpu_error;
} arm32_eabi_cpu_t;

/* R7 is the syscall number, R0-R6 the arguments, and R0 the signed result.
 * last_pc is the architectural resume PC, with Thumb state available through
 * STATUS during dispatch. The CPU and this stable state outlive the hook.
 * Install/uninstall only while idle; uninstall before destroying the CPU. */
int arm32_eabi_cpu_install(
	arm32_eabi_cpu_t *eabi, kiki_cpu_t *cpu,
	arm32_eabi_cpu_dispatch_fn dispatch, void *user, const char **error);
void arm32_eabi_cpu_uninstall(arm32_eabi_cpu_t *eabi);

#endif
