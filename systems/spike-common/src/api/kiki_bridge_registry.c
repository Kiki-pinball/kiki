#include "api/kiki_runtime_internal.h"

const kiki_bridge_ops_t *kiki_linked_bridge(const machine_profile_t *profile)
{
	if (!profile || !profile->platform) return NULL;
	/* Generated: each adapter's bridge in key order; the first that supports
	 * the profile owns it. */
#include "spike_bridges.inc"
	return NULL;
}
