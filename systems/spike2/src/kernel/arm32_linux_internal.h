#ifndef KIKI_EMU_ARM32_LINUX_INTERNAL_H
#define KIKI_EMU_ARM32_LINUX_INTERNAL_H

#include "kernel/arm32_linux_cpu.h"

/* The compatibility layer acquires at the original initialization boundary.
 * Publish each owned resource as soon as it exists, even on failure: the core
 * unwinds hooks and mappings first, then the CPU view and domain. The native
 * engine itself always remains caller-owned. */
typedef int (*arm32_linux_acquire_cpu_fn)(
	void *user, kiki_cpu_t **cpu, kiki_cpu_domain_t **domain,
	int *owns_cpu, int *owns_domain, const char **error);
int arm32_linux_init_internal(
	arm32_linux_t *linux, const arm32_linux_cpu_config_t *config,
	arm32_linux_acquire_cpu_fn acquire_cpu, void *acquire_user,
	const char **error);

/* Identity matching runs under state_lock; resume recovery runs under the BQL.
 * Both callbacks are synchronous and receive an already registered CPU. */
typedef int (*arm32_linux_cpu_matches_fn)(kiki_cpu_t *cpu, void *identity);
typedef int (*arm32_linux_resume_thumb_fn)(
	kiki_cpu_t *cpu, void *identity, uint32_t pc);
int32_t arm32_linux_dispatch_internal(
	arm32_linux_t *linux, kiki_cpu_t *cpu, void *identity,
	arm32_linux_cpu_matches_fn matches, arm32_linux_resume_thumb_fn resume_thumb,
	uint32_t number, const uint32_t arguments[7], uint32_t pc, int *stop);

/* Retains the legacy run entry's untouched output on invalid input. */
int arm32_linux_has_main_cpu(const arm32_linux_t *linux);

#endif
