#include "api/kiki_diagnostic_recorder.h"
#include "host/host_thread.h"
#include "host/utf8_path.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HISTORY_CAPACITY 120u
#define SEGMENT_SAMPLES 60u

struct kiki_diagnostic_recorder {
	char directory[4096];
	kiki_diagnostic_sample_t history[HISTORY_CAPACITY];
	uint64_t sequence;
	uint64_t last_progress_ms;
	uint64_t last_syscalls;
	uint64_t last_slices;
	uint64_t write_failures;
	int progress_valid;
	int failure_saved;
	int stall_saved;
	int bql_wait_saved;
	atomic_int stopping;
	host_thread_t *thread;
	kiki_diagnostic_sampler_t sampler;
	void *user;
};

static FILE *open_report(kiki_diagnostic_recorder_t *recorder,
	const char *name, const char *mode)
{
	char path[4224];
	int length = snprintf(path, sizeof(path), "%s/%s", recorder->directory, name);
	if (length < 0 || (size_t)length >= sizeof(path)) return NULL;
	return kiki_path_fopen(path, mode);
}

static void json_string(FILE *file, const char *value, size_t capacity)
{
	fputc('"', file);
	for (size_t i = 0; i < capacity && value[i]; ++i) {
		unsigned char c = (unsigned char)value[i];
		if (c == '"' || c == '\\') fprintf(file, "\\%c", c);
		else if (c < 32 || c >= 128) fprintf(file, "\\u%04x", c);
		else fputc(c, file);
	}
	fputc('"', file);
}

static void write_sample(FILE *file, const kiki_diagnostic_sample_t *sample,
	uint64_t sequence, uint64_t write_failures)
{
	const kiki_runtime_scheduler_diagnostics_t *s = &sample->scheduler;
	fprintf(file, "{\"format\":1,\"sequence\":%llu,\"monotonic_ms\":%llu,"
		"\"capture_us\":%llu,\"state\":%d,\"query_status\":%d,"
		"\"write_failures\":%llu,\"first_error\":",
		(unsigned long long)sequence, (unsigned long long)sample->monotonic_ms,
		(unsigned long long)sample->capture_us, sample->state, sample->query_status,
		(unsigned long long)write_failures);
	json_string(file, sample->first_error, sizeof(sample->first_error));
	fprintf(file, ",\"uptime_ms\":%llu,\"syscalls\":%llu,\"slices\":%llu,"
		"\"thread_count\":%u,\"thread_capacity\":%u,\"runnable\":%u,"
		"\"waiting\":%u,\"done\":%u,\"threads\":[",
		(unsigned long long)s->uptime_ms, (unsigned long long)s->total_syscalls,
		(unsigned long long)s->total_slices, s->thread_count, s->thread_capacity,
		s->runnable_threads, s->waiting_threads, s->done_threads);
	for (uint32_t i = 0; i < s->thread_count && i < KIKI_SCHEDULER_THREAD_CAPACITY; ++i) {
		const kiki_runtime_thread_diagnostics_t *t = &s->threads[i];
		if (i) fputc(',', file);
		fprintf(file, "{\"tid\":%u,\"name\":", t->tid);
		json_string(file, t->name, sizeof(t->name));
		const kiki_diagnostic_thread_context_t *context = &sample->contexts[i];
		fprintf(file, ",\"syscall_pc\":\"0x%llx\"", (unsigned long long)context->syscall_pc);
		fputs(",\"syscall_arguments\":[", file);
		for (unsigned argument = 0; argument < 7; ++argument)
			fprintf(file, "%s\"0x%llx\"", argument ? "," : "",
				(unsigned long long)context->arguments[argument]);
		fprintf(file, "],\"syscall_result_valid\":%u,\"syscall_result\":%lld,"
			"\"exit_lr\":\"0x%llx\",\"exit_sp\":\"0x%llx\"",
			context->result_valid, (long long)context->result,
			(unsigned long long)context->exit_lr, (unsigned long long)context->exit_sp);
		fprintf(file, ",\"state\":%u,\"wait_reason\":%u,\"last_syscall\":%u,"
			"\"pc\":\"0x%llx\",\"last_pc\":\"0x%llx\",\"syscalls\":%llu,"
			"\"slices\":%llu,\"futex_waits\":%llu,\"futex_wakes\":%llu,"
			"\"bql_wait_total_us\":%llu,\"bql_wait_current_us\":%llu,"
			"\"bql_wait_max_us\":%llu,\"first_run_ms\":%llu,"
			"\"last_run_ms\":%llu,\"last_slice_us\":%llu,\"max_slice_us\":%llu}",
			t->state, t->wait_reason, t->last_syscall,
			(unsigned long long)t->current_pc, (unsigned long long)t->last_pc,
			(unsigned long long)t->syscall_count, (unsigned long long)t->slice_count,
			(unsigned long long)t->futex_wait_count, (unsigned long long)t->futex_wake_count,
			(unsigned long long)t->bql_wait_total_us, (unsigned long long)t->bql_wait_current_us,
			(unsigned long long)t->bql_wait_max_us, (unsigned long long)t->first_run_ms,
			(unsigned long long)t->last_run_ms, (unsigned long long)t->last_slice_us,
			(unsigned long long)t->max_slice_us);
	}
	fputs("]}\n", file);
}

static int close_report(kiki_diagnostic_recorder_t *recorder, FILE *file)
{
	if (!file) { recorder->write_failures++; return 0; }
	int failed = ferror(file);
	if (fclose(file) != 0) failed = 1;
	if (failed) recorder->write_failures++;
	return !failed;
}

static int save_history(kiki_diagnostic_recorder_t *recorder, const char *name)
{
	/* A guest reboot can create another runtime in the same host session.
	 * Preserve the first incident across that reboot as well. */
	if (strncmp(name, "first-", 6) == 0) {
		FILE *existing = open_report(recorder, name, "rb");
		if (existing) { fclose(existing); return 1; }
	}
	FILE *file = open_report(recorder, name, "wb");
	if (file) {
		uint64_t first = recorder->sequence > HISTORY_CAPACITY
			? recorder->sequence - HISTORY_CAPACITY : 0;
		for (uint64_t i = first; i < recorder->sequence; ++i)
			write_sample(file, &recorder->history[i % HISTORY_CAPACITY], i + 1,
				recorder->write_failures);
	}
	return close_report(recorder, file);
}

kiki_diagnostic_recorder_t *kiki_diagnostic_recorder_create(const char *directory)
{
	if (!directory || !directory[0] || strlen(directory) >= 4096) return NULL;
	kiki_diagnostic_recorder_t *r = calloc(1, sizeof(*r));
	if (!r) return NULL;
	memcpy(r->directory, directory, strlen(directory) + 1);
	atomic_init(&r->stopping, 0);
	return r;
}

void kiki_diagnostic_recorder_record(
	kiki_diagnostic_recorder_t *r, const kiki_diagnostic_sample_t *s)
{
	if (!r || !s) return;
	r->history[r->sequence % HISTORY_CAPACITY] = *s;
	char name[48];
	snprintf(name, sizeof(name), "thread-history-%u.jsonl",
		(unsigned)((r->sequence / SEGMENT_SAMPLES) % 2));
	FILE *file = open_report(r, name, r->sequence % SEGMENT_SAMPLES ? "ab" : "wb");
	r->sequence++;
	if (file) write_sample(file, s, r->sequence, r->write_failures);
	close_report(r, file);
	if (!r->failure_saved && s->first_error[0])
		r->failure_saved = save_history(r, "first-failure.jsonl");
	for (uint32_t i = 0; !r->bql_wait_saved && s->query_status == KIKI_STATUS_OK &&
	     i < s->scheduler.thread_count && i < KIKI_SCHEDULER_THREAD_CAPACITY; ++i)
		if (s->scheduler.threads[i].bql_wait_current_us >= 5000000)
			r->bql_wait_saved = save_history(r, "first-long-bql-wait.jsonl");
	/* This is evidence of quiescence, not a deadlock verdict. Normal idle,
	 * pauses and breakpoints can also stop guest progress. Invalid snapshots
	 * reset the baseline; absent observations must not count as zero progress. */
	if (s->query_status != KIKI_STATUS_OK || s->state != KIKI_RUNTIME_RUNNING) {
		r->progress_valid = 0;
	} else {
		if (!r->progress_valid || s->scheduler.total_syscalls != r->last_syscalls ||
		    s->scheduler.total_slices != r->last_slices)
			r->last_progress_ms = s->monotonic_ms;
		r->progress_valid = 1;
		r->last_syscalls = s->scheduler.total_syscalls;
		r->last_slices = s->scheduler.total_slices;
		if (!r->stall_saved && s->monotonic_ms >= r->last_progress_ms &&
		    s->monotonic_ms - r->last_progress_ms >= 5000)
			r->stall_saved = save_history(r, "first-no-progress.jsonl");
	}
}

static void sample_once(kiki_diagnostic_recorder_t *r)
{
	kiki_diagnostic_sample_t sample;
	memset(&sample, 0, sizeof(sample));
	sample.state = -1;
	sample.query_status = KIKI_STATUS_INVALID_STATE;
	uint64_t begin = host_now_ns();
	sample.monotonic_ms = host_now_ms();
	r->sampler(r->user, &sample);
	sample.capture_us = (host_now_ns() - begin) / 1000;
	kiki_diagnostic_recorder_record(r, &sample);
}

static void recorder_main(void *user)
{
	kiki_diagnostic_recorder_t *r = user;
	while (!atomic_load_explicit(&r->stopping, memory_order_acquire)) {
		sample_once(r);
		for (unsigned i = 0; i < 10 &&
		     !atomic_load_explicit(&r->stopping, memory_order_acquire); ++i)
			host_sleep_us(100000);
	}
}

kiki_diagnostic_recorder_t *kiki_diagnostic_recorder_start(
	const char *directory, kiki_diagnostic_sampler_t sampler, void *user)
{
	if (!sampler) return NULL;
	kiki_diagnostic_recorder_t *r = kiki_diagnostic_recorder_create(directory);
	if (!r) return NULL;
	r->sampler = sampler;
	r->user = user;
	r->thread = host_thread_create(recorder_main, r);
	if (!r->thread) { free(r); return NULL; }
	return r;
}

void kiki_diagnostic_recorder_stop(kiki_diagnostic_recorder_t *r)
{
	if (!r) return;
	atomic_store_explicit(&r->stopping, 1, memory_order_release);
	host_thread_join(r->thread);
	if (r->sampler) sample_once(r);
	save_history(r, "shutdown-history.jsonl");
	free(r);
}
