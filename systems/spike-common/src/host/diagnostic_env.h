#ifndef KIKI_HOST_DIAGNOSTIC_ENV_H
#define KIKI_HOST_DIAGNOSTIC_ENV_H

#include <stdlib.h>
#include <string.h>

/* Gadget Global Debug and VPX Debug both set this host flag. Cache it at
 * session start for hot paths. It does not enable developer overrides. */
static inline int kiki_debug_logs_enabled(void)
{
	const char *value = getenv("KIKI_LOG_NODEBUS");
	return value && value[0] && strcmp(value, "0") != 0;
}

/* Developer diagnostics and tuning read from the environment: traces,
 * profiles, pacing and backend overrides. They are honoured only when the
 * process also has KIKI_DIAGNOSTICS=1, so a variable left in a user's
 * environment cannot slow the engine or change its timing. Options a host
 * sets on purpose (the run directory, KIKI_RUNTIME_OPTIONS, the node-bus log
 * and the others listed in runtime/tests/environment_options.py) keep
 * reading getenv directly.
 *
 * Returns the value of name, or NULL when diagnostics are off. Costs one
 * getenv when they are off; call it where the plain getenv was. */
static inline int kiki_diagnostics_enabled(void)
{
	const char *value = getenv("KIKI_DIAGNOSTICS");
	return value && strcmp(value, "1") == 0;
}

static inline const char *kiki_diagnostic_getenv(const char *name)
{
	return kiki_diagnostics_enabled() ? getenv(name) : NULL;
}

#endif
