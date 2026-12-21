#include "kernel/arm32_eabi_cpu_internal.h"

#include <string.h>

bool arm32_eabi_cpu_handle_event(kiki_cpu_t *cpu,
	const kiki_cpu_event_t *event, const arm32_eabi_cpu_view_t *view)
{
	*view->last_interrupt = event->kind == KIKI_CPU_EVENT_SVC ? 2u : 7u;
	if (event->kind != KIKI_CPU_EVENT_SVC) {
		(void)kiki_cpu_stop(cpu);
		return false;
	}
	static const kiki_cpu_register_t registers[9] = {
		{KIKI_CPU_GPR, 7},
		{KIKI_CPU_GPR, 0}, {KIKI_CPU_GPR, 1}, {KIKI_CPU_GPR, 2},
		{KIKI_CPU_GPR, 3}, {KIKI_CPU_GPR, 4}, {KIKI_CPU_GPR, 5},
		{KIKI_CPU_GPR, 6}, {KIKI_CPU_PC, 0},
	};
	static const size_t sizes[9] = {4, 4, 4, 4, 4, 4, 4, 4, 4};
	void *values[9] = {
		view->last_number,
		&view->last_arguments[0], &view->last_arguments[1],
		&view->last_arguments[2], &view->last_arguments[3],
		&view->last_arguments[4], &view->last_arguments[5],
		&view->last_arguments[6], view->last_pc,
	};
	*view->cpu_error = kiki_cpu_read_registers(cpu, registers, values, sizes, 9);
	if (*view->cpu_error != KIKI_CPU_OK)
		goto failed;
	(*view->syscall_count)++;
	int stop = 0;
	int32_t result = view->invoke(view->owner, cpu, *view->last_number,
		view->last_arguments, *view->last_pc, &stop);
	uint32_t register_result = (uint32_t)result;
	*view->cpu_error = kiki_cpu_write_register(cpu,
		(kiki_cpu_register_t){KIKI_CPU_GPR, 0},
		&register_result, sizeof(register_result));
	if (*view->cpu_error != KIKI_CPU_OK)
		goto failed;
	if (stop)
		(void)kiki_cpu_stop(cpu);
	return false;
failed:
	(void)kiki_cpu_stop(cpu);
	return false;
}

static int32_t invoke_cpu(void *owner, kiki_cpu_t *cpu, uint32_t number,
	const uint32_t arguments[7], uint32_t pc, int *stop)
{
	arm32_eabi_cpu_t *eabi = owner;
	return eabi->dispatch
		? eabi->dispatch(eabi->user, cpu, number, arguments, pc, stop) : -38;
}

static bool on_cpu_svc(kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	arm32_eabi_cpu_t *eabi = user;
	const arm32_eabi_cpu_view_t view = {
		&eabi->syscall_count, &eabi->last_interrupt, &eabi->last_number,
		eabi->last_arguments, &eabi->last_pc, &eabi->cpu_error, invoke_cpu, eabi,
	};
	return arm32_eabi_cpu_handle_event(cpu, event, &view);
}

int arm32_eabi_cpu_install(arm32_eabi_cpu_t *eabi, kiki_cpu_t *cpu,
	arm32_eabi_cpu_dispatch_fn dispatch, void *user, const char **error)
{
	if (!eabi || !cpu || (kiki_cpu_model(cpu) != KIKI_CPU_ARMV5TE &&
	    kiki_cpu_model(cpu) != KIKI_CPU_ARMV7)) {
		if (error) *error = "invalid ARM EABI hook arguments";
		return -1;
	}
	memset(eabi, 0, sizeof(*eabi));
	eabi->cpu = cpu;
	eabi->dispatch = dispatch;
	eabi->user = user;
	if (kiki_cpu_hook_add(cpu, KIKI_CPU_EVENT_SVC | KIKI_CPU_EVENT_BREAKPOINT,
			0, 0, on_cpu_svc, eabi, &eabi->hook) != KIKI_CPU_OK) {
		if (error) *error = "cannot install ARM EABI SVC hook";
		memset(eabi, 0, sizeof(*eabi));
		return -1;
	}
	eabi->installed = 1;
	if (error) *error = NULL;
	return 0;
}

void arm32_eabi_cpu_uninstall(arm32_eabi_cpu_t *eabi)
{
	if (!eabi)
		return;
	if (eabi->hook)
		(void)kiki_cpu_hook_remove(eabi->hook);
	memset(eabi, 0, sizeof(*eabi));
}
