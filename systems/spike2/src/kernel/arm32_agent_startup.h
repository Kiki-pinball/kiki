#ifndef KIKI_ARM32_AGENT_STARTUP_H
#define KIKI_ARM32_AGENT_STARTUP_H

#include <stdint.h>

/* Spike 2 creates the agent listener on its controller thread. A separate
 * receiver queues the "listening" notification just before selecting it.
 * Processing that notification resets the CaPM parser. An already readable
 * synthetic peer can otherwise race that reset in the middle of frame one.
 *
 * Give the controller a complete dispatch turn after the receiver arrives.
 * A wait already in progress, a failed futex compare or a different thread
 * parking does not establish a turn. All transitions run under the BQL. */
typedef struct {
	uint32_t owner_tid;
	uint32_t wait_address;
	uint64_t deadline_ms;
} arm32_agent_startup_t;

static inline int arm32_agent_ready(arm32_agent_startup_t *startup, uint32_t tid, uint64_t now_ms)
{
	if (!startup->owner_tid || startup->owner_tid == tid)
		return 1;
	/* The receiver uses a 250 ms select cycle. Bound deferral for other
	 * implementations whose controller never parks on a recurring futex. */
	if (!startup->deadline_ms)
		startup->deadline_ms = now_ms + 1000u;
	else if (now_ms >= startup->deadline_ms) {
		*startup = (arm32_agent_startup_t){0};
		return 1;
	}
	return 0;
}

static inline void arm32_agent_park(arm32_agent_startup_t *startup,
	uint32_t tid, uint32_t address)
{
	if (startup->owner_tid != tid || !startup->deadline_ms || !address)
		return;
	if (startup->wait_address == address)
		*startup = (arm32_agent_startup_t){0};
	else
		startup->wait_address = address;
}

#endif
