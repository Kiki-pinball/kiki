#ifndef KIKI_RUNTIME_WORKER_H
#define KIKI_RUNTIME_WORKER_H

#include "api/kiki_runtime.h"
#include "cpu/cpu.h"

#include <stdint.h>

#define KIKI_RUNTIME_WORKER_ERROR_CAPACITY 512u

typedef struct {
	kiki_runtime_state_t state;
	char error[KIKI_RUNTIME_WORKER_ERROR_CAPACITY];
	/* Execution ended solely through exit/exit_group, without a CPU or
	 * syscall failure. Exit metadata alone does not establish this. */
	int completed_process_exit;
	int guest_exit_valid;
	int32_t guest_exit_status;
	uint32_t guest_exit_tid;
	uint32_t guest_exit_group;
	uint32_t guest_process_exit;
	uint64_t guest_exit_sequence;
	uint64_t guest_exit_pc;
} kiki_runtime_worker_result_t;

typedef void (*kiki_runtime_worker_publish_fn)(
	void *user, const kiki_runtime_worker_result_t *result);

typedef struct {
	void *kernel;
	kiki_cpu_t *cpu;
	uint64_t entry;
	void *publish_user;
	kiki_runtime_worker_publish_fn publish;
} kiki_runtime_worker_context_t;

void kiki_runtime_arm32_worker(void *argument);

#endif
