#include "api/kiki_runtime_worker.h"

#include "kernel/arm32_linux_cpu.h"

#include <stdio.h>
#include <string.h>

static void copy_text(char *destination, size_t capacity, const char *source)
{
	if (!destination || capacity == 0)
		return;
	if (!source)
		source = "";
	snprintf(destination, capacity, "%s", source);
}

void kiki_runtime_arm32_worker(void *argument)
{
	kiki_runtime_worker_context_t *context =
		(kiki_runtime_worker_context_t *)argument;
	arm32_linux_t *linux = context ? (arm32_linux_t *)context->kernel : NULL;
	kiki_cpu_t *cpu = context ? context->cpu : NULL;
	if (!context || !linux || !cpu || !context->publish)
		return;

	kiki_runtime_worker_result_t result;
	memset(&result, 0, sizeof(result));
	result.state = KIKI_RUNTIME_FAILED;
	kiki_cpu_status_t run_error = KIKI_CPU_OK;
	int run_result = arm32_linux_run_cpu(linux, (uint32_t)context->entry, &run_error);
	uint32_t fault_tid = 1000u, fault_pc = 0;
	uint32_t fault_cpsr = 0, fault_instruction = 0;
	kiki_cpu_status_t fault_error = KIKI_CPU_OK;
	int has_fault = arm32_linux_last_fault_cpu(
		linux, &fault_tid, &fault_pc, &fault_cpsr,
		&fault_instruction, &fault_error) == 0;
	uint32_t memory_address = 0, memory_size = 0;
	uint32_t memory_mapping_base = 0, memory_mapping_size = 0;
	uint32_t memory_recorded_protection = 0, memory_parent_protection = 0;
	uint32_t memory_child_protection = 0;
	uint32_t memory_r0 = 0, memory_r1 = 0, memory_r2 = 0, memory_r3 = 0;
	uint32_t memory_r4 = 0, memory_r5 = 0, memory_r6 = 0, memory_r7 = 0;
	uint32_t memory_lr = 0;
	kiki_cpu_status_t memory_type = KIKI_CPU_READ_UNMAPPED;
	uint64_t memory_value = 0;
	int has_memory_fault = arm32_linux_last_memory_fault_cpu(
		linux, &memory_type, &memory_address, &memory_size, &memory_value,
		&memory_mapping_base, &memory_mapping_size, &memory_recorded_protection,
		&memory_parent_protection, &memory_child_protection,
		&memory_r0, &memory_r1, &memory_r2, &memory_r3, &memory_r4,
		&memory_r5, &memory_r6, &memory_r7, &memory_lr) == 0;
	uint32_t madvise_address = 0, madvise_length = 0;
	uint32_t madvise_advice = 0, madvise_count = 0;
	int has_madvise = arm32_linux_last_madvise(
		linux, &madvise_address, &madvise_length,
		&madvise_advice, &madvise_count) == 0;
	uint32_t exit_syscall = 0, exit_status = 0, exit_tid = 0, exit_pc = 0;
	int has_guest_exit = arm32_linux_guest_exit_detail(
		linux, &exit_syscall, &exit_status, &exit_tid, &exit_pc) != 0;
	char missing_open[128] = {0};
	int has_missing_open = arm32_linux_last_missing_open(
		linux, missing_open, sizeof(missing_open)) == 0;
	char progress[256] = {0};
	if (has_madvise || has_missing_open) {
		snprintf(progress, sizeof(progress), "%s%s%s%s",
		         has_madvise ? ", last_madvise=" : "",
		         has_madvise ? "recorded" : "",
		         has_missing_open ? ", last_open_miss=" : "",
		         has_missing_open ? missing_open : "");
		if (has_madvise) {
			char madvise_detail[96];
			snprintf(madvise_detail, sizeof(madvise_detail),
			         ", last_madvise=0x%08x/0x%x advice=%u count=%u",
			         madvise_address, madvise_length,
			         madvise_advice, madvise_count);
			if (has_missing_open)
				snprintf(progress, sizeof(progress), "%s, last_open_miss=%s",
				         madvise_detail, missing_open);
			else
				copy_text(progress, sizeof(progress), madvise_detail);
		}
	}

	if (arm32_linux_stopped_on_fatal_signal(linux)) {
		uint32_t signal = 0, tid = 0, target = 0, pc = 0;
		(void)arm32_linux_fatal_signal_detail(
			linux, &signal, &tid, &target, &pc);
		snprintf(result.error, sizeof(result.error),
		         "ARM32 guest aborted: thread %u raised signal %u on thread %u "
		         "at 0x%08x after %u successful clone(s)%s",
		         tid, signal, target, pc,
		         arm32_linux_clone_count(linux), progress);
	} else if (arm32_linux_stopped_on_unknown(linux)) {
		uint32_t tid = arm32_linux_unknown_tid(linux);
		uint32_t number = arm32_linux_unknown_number(linux);
		uint32_t pc = arm32_linux_unknown_pc(linux);
		uint32_t arguments[7] = {0};
		(void)arm32_linux_unknown_arguments(linux, arguments);
		if (number == 120u) {
			snprintf(result.error, sizeof(result.error),
			         "ARM32 thread %u requested unsupported clone syscall 120 "
			         "at 0x%08x after %u successful clone(s) "
			         "(flags=0x%08x, child_stack=0x%08x%s)",
			         tid, pc, arm32_linux_clone_count(linux),
			         arguments[0], arguments[1], progress);
		} else {
			snprintf(result.error, sizeof(result.error),
			         "ARM32 thread %u requested unsupported ARM Linux syscall %u "
			         "at 0x%08x after %u successful clone(s) "
			         "(r0=0x%08x, r1=0x%08x, r2=0x%08x%s)",
			         tid, number, pc, arm32_linux_clone_count(linux),
			         arguments[0], arguments[1], arguments[2], progress);
		}
	} else if (has_fault || run_result != 0 || run_error != KIKI_CPU_OK) {
		if (!has_fault) {
			fault_error = run_error;
			(void)kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0},
			    &fault_pc, sizeof(fault_pc));
		}
		if (has_memory_fault) {
			const char *memory_operation =
				memory_type == KIKI_CPU_READ_PROTECTED ||
				        memory_type == KIKI_CPU_READ_UNMAPPED
					? "read" : "write";
			snprintf(result.error, sizeof(result.error),
			         "ARM32 thread %u failed at 0x%08x after %u successful clone(s): "
			         "%s (CPSR=0x%08x, instruction=0x%08x, %s=0x%08x/%u "
			         "value=0x%llx, r0-r5=%08x/%08x/%08x/%08x/%08x/%08x, "
			         "r6-r7=%08x/%08x, lr=%08x, "
			         "mapping=0x%08x+0x%x, prot recorded/parent/child=%u/%u/%u)",
			         fault_tid, fault_pc, arm32_linux_clone_count(linux),
			         kiki_cpu_status_string(fault_error), fault_cpsr, fault_instruction,
			         memory_operation, memory_address, memory_size,
			         (unsigned long long)memory_value,
			         memory_r0, memory_r1, memory_r2, memory_r3, memory_r4,
			         memory_r5, memory_r6, memory_r7, memory_lr,
			         memory_mapping_base, memory_mapping_size,
			         memory_recorded_protection, memory_parent_protection,
			         memory_child_protection);
		} else {
			snprintf(result.error, sizeof(result.error),
			         "ARM32 thread %u failed at 0x%08x after %u successful clone(s): "
			         "%s (CPSR=0x%08x, instruction=0x%08x)",
			         fault_tid, fault_pc, arm32_linux_clone_count(linux),
			         kiki_cpu_status_string(fault_error), fault_cpsr, fault_instruction);
		}
	} else if (has_guest_exit) {
		snprintf(result.error, sizeof(result.error),
		         "ARM32 guest exited itself: %s(%u) on thread %u at 0x%08x "
		         "after %u successful clone(s), threads_remaining=%u, "
		         "syscalls=%llu%s",
		         exit_syscall == 248u ? "exit_group" : "exit",
		         exit_status, exit_tid, exit_pc,
		         arm32_linux_clone_count(linux),
		         arm32_linux_thread_count(linux),
		         (unsigned long long)arm32_linux_syscall_count(linux), progress);
		result.state = exit_status == 0u
			? KIKI_RUNTIME_STOPPED : KIKI_RUNTIME_FAILED;
	} else {
		uint32_t final_pc = 0;
		(void)kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0},
			    &final_pc, sizeof(final_pc));
		snprintf(result.error, sizeof(result.error),
		         "ARM32 emulation stopped without a requested shutdown: "
		         "run_result=%d, %s, threads_remaining=%u, clones=%u, "
		         "syscalls=%llu, pc=0x%08x%s",
		         run_result, kiki_cpu_status_string(run_error),
		         arm32_linux_thread_count(linux),
		         arm32_linux_clone_count(linux),
		         (unsigned long long)arm32_linux_syscall_count(linux),
		         final_pc, progress);
	}
	context->publish(context->publish_user, &result);
}
