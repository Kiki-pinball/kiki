/*
 * Shared guest futex wait-queue mechanics.
 *
 * Hashed buckets hold intrusive waiters embedded in guest threads.
 * Guest keys are 64-bit. ARM32 addresses use only the low 32 bits.
 *
 * Locking contract: the owning kernel serializes every call below with its
 * process-wide futex lock. The waiter's condition variable is broadcast
 * while that lock is held; the sleeping side must wait on it with the same
 * lock, exactly as the ARM32 wait loop always has.
 */

#ifndef KIKI_KERNEL_GUEST_FUTEX_CPU_H
#define KIKI_KERNEL_GUEST_FUTEX_CPU_H

#include <stdint.h>

#include "host/host_thread.h"
#include "cpu/cpu.h"

#define GUEST_FUTEX_BUCKET_COUNT 64u

typedef struct guest_futex_key {
	uint64_t object;
	uint64_t offset;
} guest_futex_key_t;

typedef struct guest_futex_waiter {
	host_cond_t cond;
	int cond_initialized;
	guest_futex_key_t key;
	uint32_t bitset;
	int queued;
	int woken;
	int interrupted;
	int has_deadline;
	struct guest_futex_waiter *next;
} guest_futex_waiter_t;

typedef struct {
	guest_futex_waiter_t *head;
	guest_futex_waiter_t *tail;
} guest_futex_bucket_t;

typedef enum {
	GUEST_FUTEX_SELECTED_WAKE,
	GUEST_FUTEX_SELECTED_REQUEUE
} guest_futex_selection_t;

/* Optional internal observer of an actual queue selection. It runs under the
 * owning futex lock, before a wake is broadcast, and must not change the queue
 * or acquire an owning kernel lock. The observer and its context are installed
 * only for the synchronous wake/requeue call that owns their lifetime. */
typedef void (*guest_futex_selection_fn)(
	void *user, guest_futex_selection_t selection,
	const guest_futex_waiter_t *waiter,
	guest_futex_key_t source, guest_futex_key_t destination);

typedef struct {
	guest_futex_bucket_t buckets[GUEST_FUTEX_BUCKET_COUNT];
	guest_futex_selection_fn observe_selection;
	void *selection_user;
} guest_futex_table_t;

int32_t guest_futex_read_word_cpu(kiki_cpu_t *cpu, uint64_t address, uint32_t *value);
int32_t guest_futex_write_word_cpu(kiki_cpu_t *cpu, uint64_t address, uint32_t value);
void guest_futex_enqueue_locked(
	guest_futex_table_t *table, guest_futex_waiter_t *waiter,
	uint64_t address, uint32_t bitset);
void guest_futex_enqueue_key_locked(
	guest_futex_table_t *table, guest_futex_waiter_t *waiter,
	guest_futex_key_t key, uint32_t bitset);
void guest_futex_remove_locked(
	guest_futex_table_t *table, guest_futex_waiter_t *waiter);
uint32_t guest_futex_wake_locked(
	guest_futex_table_t *table, uint64_t address, uint32_t maximum,
	uint32_t mask);
uint32_t guest_futex_wake_key_locked(
	guest_futex_table_t *table, guest_futex_key_t key, uint32_t maximum,
	uint32_t mask);
uint32_t guest_futex_requeue_locked(
	guest_futex_table_t *table, uint64_t source, uint64_t destination,
	uint32_t maximum);
uint32_t guest_futex_requeue_key_locked(
	guest_futex_table_t *table, guest_futex_key_t source,
	guest_futex_key_t destination, uint32_t maximum);
void guest_futex_broadcast_all_locked(guest_futex_table_t *table);
void guest_futex_broadcast_timed_locked(guest_futex_table_t *table);
void guest_futex_interrupt_all_locked(guest_futex_table_t *table);

#endif
