#ifndef KIKI_NODEBUS_SERVICE_SCOPE_H
#define KIKI_NODEBUS_SERVICE_SCOPE_H

#include <stdint.h>
#include <stddef.h>

/* Internal producer coordination. enter always retains its scope, even when
 * preceding service is incomplete (zero), so consumers can drain queued work
 * without advancing the clock. Every enter must have a matching leave.
 * Nested entry must not service a mechanism's own uncommitted edge again.
 * Select current time only after acquisition when use_clock is nonzero. */
typedef struct {
	int (*enter)(void *user, uint64_t *time_ms, int use_clock);
	void (*leave)(void *user);
	void *user;
	/* A producer holds this scope while consuming its reserved callback batch.
	 * Storage is acquired before parser/output mutation. */
	int (*reserve_feedback)(void *user, size_t count);
	size_t (*pending_feedback)(void *user);
	void (*reset_feedback)(void *user);
	/* Native frames are serviced globally by enter, never by a slot's bulk
	 * catch-up. Internal generated inputs commit at that scheduler frontier. */
	int native_frames;
	int (*input_at_frontier)(void *user);
} nodebus_service_scope_t;

static inline int nodebus_service_scope_enter(const nodebus_service_scope_t *scope,
	uint64_t *time_ms, int use_clock)
{
	return !scope->enter || scope->enter(scope->user, time_ms, use_clock);
}

static inline void nodebus_service_scope_leave(const nodebus_service_scope_t *scope)
{
	if (scope->enter && scope->leave) scope->leave(scope->user);
}

static inline int nodebus_service_scope_reserve_feedback(const nodebus_service_scope_t *scope, size_t count)
{
	return !scope->reserve_feedback || scope->reserve_feedback(scope->user, count);
}

static inline size_t nodebus_service_scope_pending_feedback(const nodebus_service_scope_t *scope)
{
	return scope->pending_feedback ? scope->pending_feedback(scope->user) : 0;
}

static inline void nodebus_service_scope_reset_feedback(const nodebus_service_scope_t *scope)
{
	if (scope->reset_feedback) scope->reset_feedback(scope->user);
}

#endif
