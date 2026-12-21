#ifndef KIKI_EVENT_QUEUE_DIAGNOSTICS_H
#define KIKI_EVENT_QUEUE_DIAGNOSTICS_H

#include "api/kiki_runtime.h"
#include "api/kiki_runtime_profile.h"
#include "games/game_profile.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*kiki_event_queue_read_fn)(
	void *user, uint32_t address, void *destination, size_t length);

int kiki_event_queue_diagnostics_resolve_profile(
	const machine_event_queue_profile_t *profile,
	kiki_runtime_platform_t platform, uint32_t image_base,
	machine_event_queue_profile_t *resolved_profile);

int kiki_event_queue_diagnostics_snapshot(
	const machine_event_queue_profile_t *profile,
	kiki_event_queue_read_fn read_memory,
	void *read_user,
	kiki_runtime_event_queue_diagnostics_t *diagnostics);

#ifdef __cplusplus
}
#endif

#endif
