#ifndef KIKI_DIAGNOSTIC_RECORDER_H
#define KIKI_DIAGNOSTIC_RECORDER_H

#include "kiki/kiki_runtime.h"

/* Private recorder contract. The sampler must never wait for guest execution
 * or a lifecycle lock. The owner joins the recorder before freeing the kernel. */
typedef struct {
	uint64_t syscall_pc;
	uint64_t arguments[7];
	int64_t result;
	uint32_t result_valid;
	uint64_t exit_lr;
	uint64_t exit_sp;
} kiki_diagnostic_thread_context_t;

typedef struct {
	uint64_t monotonic_ms;
	uint64_t capture_us;
	int32_t state;
	int32_t query_status;
	char first_error[512];
	kiki_runtime_scheduler_diagnostics_t scheduler;
	kiki_diagnostic_thread_context_t contexts[KIKI_SCHEDULER_THREAD_CAPACITY];
} kiki_diagnostic_sample_t;

typedef void (*kiki_diagnostic_sampler_t)(void *, kiki_diagnostic_sample_t *);
typedef struct kiki_diagnostic_recorder kiki_diagnostic_recorder_t;

kiki_diagnostic_recorder_t *kiki_diagnostic_recorder_start(
	const char *directory, kiki_diagnostic_sampler_t sampler, void *user);
/* Joins the sampler, captures the terminal state before teardown, and frees it. */
void kiki_diagnostic_recorder_stop(kiki_diagnostic_recorder_t *recorder);

/* Single-writer operations exposed privately for deterministic asset-free tests. */
kiki_diagnostic_recorder_t *kiki_diagnostic_recorder_create(const char *directory);
void kiki_diagnostic_recorder_record(
	kiki_diagnostic_recorder_t *recorder, const kiki_diagnostic_sample_t *sample);

#endif
