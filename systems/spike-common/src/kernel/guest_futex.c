/* Shared guest futex wait-queue mechanics. See guest_futex_cpu.h for the
 * locking contract. This is code motion from the ARM32 kernel with the
 * bucket key widened to a 64-bit guest address. */

#include "kernel/guest_futex_cpu.h"

#include <stddef.h>

#include "kernel/guest_errno.h"

static size_t futex_bucket_index(guest_futex_key_t key)
{
	uint64_t mixed = key.object ^ (key.offset >> 2u) ^
		(key.object >> 32u) ^ (key.offset >> 32u);
	return (size_t)(mixed & (GUEST_FUTEX_BUCKET_COUNT - 1u));
}

static int futex_key_equal(guest_futex_key_t left, guest_futex_key_t right)
{
	return left.object == right.object && left.offset == right.offset;
}

int32_t guest_futex_read_word_cpu(kiki_cpu_t *cpu, uint64_t address, uint32_t *value)
{
	if (address & 3u)
		return -L_EINVAL;
	return cpu && value &&
	       kiki_cpu_read_memory(cpu, address, value, sizeof(*value)) == KIKI_CPU_OK
		? 0 : -L_EFAULT;
}

int32_t guest_futex_write_word_cpu(kiki_cpu_t *cpu, uint64_t address, uint32_t value)
{
	if (address & 3u)
		return -L_EINVAL;
	return cpu &&
	       kiki_cpu_write_memory(cpu, address, &value, sizeof(value)) == KIKI_CPU_OK
		? 0 : -L_EFAULT;
}

void guest_futex_enqueue_locked(
	guest_futex_table_t *table, guest_futex_waiter_t *waiter,
	uint64_t address, uint32_t bitset)
{
	guest_futex_key_t key = { 0, address };
	guest_futex_enqueue_key_locked(table, waiter, key, bitset);
}

void guest_futex_enqueue_key_locked(
	guest_futex_table_t *table, guest_futex_waiter_t *waiter,
	guest_futex_key_t key, uint32_t bitset)
{
	guest_futex_bucket_t *bucket =
		&table->buckets[futex_bucket_index(key)];
	waiter->key = key;
	waiter->bitset = bitset;
	waiter->next = NULL;
	waiter->queued = 1;
	if (bucket->tail)
		bucket->tail->next = waiter;
	else
		bucket->head = waiter;
	bucket->tail = waiter;
}

void guest_futex_remove_locked(
	guest_futex_table_t *table, guest_futex_waiter_t *waiter)
{
	if (!waiter->queued)
		return;
	guest_futex_bucket_t *bucket =
		&table->buckets[futex_bucket_index(waiter->key)];
	guest_futex_waiter_t *previous = NULL;
	guest_futex_waiter_t *current = bucket->head;
	while (current && current != waiter) {
		previous = current;
		current = current->next;
	}
	if (!current) {
		waiter->queued = 0;
		waiter->next = NULL;
		return;
	}
	if (previous)
		previous->next = current->next;
	else
		bucket->head = current->next;
	if (bucket->tail == current)
		bucket->tail = previous;
	current->queued = 0;
	current->next = NULL;
}

uint32_t guest_futex_wake_locked(
	guest_futex_table_t *table, uint64_t address, uint32_t maximum,
	uint32_t mask)
{
	guest_futex_key_t key = { 0, address };
	return guest_futex_wake_key_locked(table, key, maximum, mask);
}

uint32_t guest_futex_wake_key_locked(
	guest_futex_table_t *table, guest_futex_key_t key, uint32_t maximum,
	uint32_t mask)
{
	guest_futex_bucket_t *bucket =
		&table->buckets[futex_bucket_index(key)];
	guest_futex_waiter_t *previous = NULL;
	guest_futex_waiter_t *current = bucket->head;
	uint32_t woken = 0;
	while (current && woken < maximum) {
		guest_futex_waiter_t *next = current->next;
		if (futex_key_equal(current->key, key) &&
		    (current->bitset & mask) != 0) {
			if (previous)
				previous->next = next;
			else
				bucket->head = next;
			if (bucket->tail == current)
				bucket->tail = previous;
			current->next = NULL;
			current->queued = 0;
			current->woken = 1;
			if (table->observe_selection)
				table->observe_selection(table->selection_user,
					GUEST_FUTEX_SELECTED_WAKE, current, key, key);
			host_cond_broadcast(&current->cond);
			woken++;
		} else {
			previous = current;
		}
		current = next;
	}
	return woken;
}

uint32_t guest_futex_requeue_locked(
	guest_futex_table_t *table, uint64_t source, uint64_t destination,
	uint32_t maximum)
{
	guest_futex_key_t source_key = { 0, source };
	guest_futex_key_t destination_key = { 0, destination };
	return guest_futex_requeue_key_locked(
		table, source_key, destination_key, maximum);
}

uint32_t guest_futex_requeue_key_locked(
	guest_futex_table_t *table, guest_futex_key_t source,
	guest_futex_key_t destination, uint32_t maximum)
{
	guest_futex_bucket_t *bucket =
		&table->buckets[futex_bucket_index(source)];
	guest_futex_waiter_t *current = bucket->head;
	uint32_t moved = 0;
	while (current && moved < maximum) {
		guest_futex_waiter_t *next = current->next;
		if (futex_key_equal(current->key, source)) {
			uint32_t bitset = current->bitset;
			guest_futex_remove_locked(table, current);
			guest_futex_enqueue_key_locked(
				table, current, destination, bitset);
			if (table->observe_selection)
				table->observe_selection(table->selection_user,
					GUEST_FUTEX_SELECTED_REQUEUE, current, source, destination);
			moved++;
		}
		current = next;
	}
	return moved;
}

void guest_futex_broadcast_all_locked(guest_futex_table_t *table)
{
	for (size_t index = 0; index < GUEST_FUTEX_BUCKET_COUNT; index++) {
		for (guest_futex_waiter_t *waiter = table->buckets[index].head;
		     waiter; waiter = waiter->next)
			host_cond_broadcast(&waiter->cond);
	}
}

void guest_futex_broadcast_timed_locked(guest_futex_table_t *table)
{
	for (size_t index = 0; index < GUEST_FUTEX_BUCKET_COUNT; index++) {
		for (guest_futex_waiter_t *waiter = table->buckets[index].head;
		     waiter; waiter = waiter->next)
			if (waiter->has_deadline)
				host_cond_broadcast(&waiter->cond);
	}
}

void guest_futex_interrupt_all_locked(guest_futex_table_t *table)
{
	for (size_t index = 0; index < GUEST_FUTEX_BUCKET_COUNT; index++) {
		guest_futex_bucket_t *bucket = &table->buckets[index];
		guest_futex_waiter_t *waiter = bucket->head;
		bucket->head = NULL;
		bucket->tail = NULL;
		while (waiter) {
			guest_futex_waiter_t *next = waiter->next;
			waiter->next = NULL;
			waiter->queued = 0;
			waiter->interrupted = 1;
			host_cond_broadcast(&waiter->cond);
			waiter = next;
		}
	}
}
