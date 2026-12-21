#ifndef KIKI_EMU_ARM32_EABI_CPU_INTERNAL_H
#define KIKI_EMU_ARM32_EABI_CPU_INTERNAL_H

#include "kernel/arm32_eabi_cpu.h"

/* Stack-only views keep legacy public fields live during dispatch without
 * changing their layout or retaining a second copy of syscall state. */
typedef struct {
	uint64_t *syscall_count;
	uint32_t *last_interrupt;
	uint32_t *last_number;
	uint32_t *last_arguments;
	uint32_t *last_pc;
	kiki_cpu_status_t *cpu_error;
	arm32_eabi_cpu_dispatch_fn invoke;
	void *owner;
} arm32_eabi_cpu_view_t;

bool arm32_eabi_cpu_handle_event(kiki_cpu_t *cpu,
	const kiki_cpu_event_t *event, const arm32_eabi_cpu_view_t *view);

#endif
