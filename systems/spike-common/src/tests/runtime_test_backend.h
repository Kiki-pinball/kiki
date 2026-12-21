#ifndef KIKI_TESTS_RUNTIME_TEST_BACKEND_H
#define KIKI_TESTS_RUNTIME_TEST_BACKEND_H

#include <kiki/kiki_runtime.h>

/* Use the same platform selection as the public API. */
static inline int32_t test_runtime_create(
	const kiki_runtime_config_t *config, kiki_runtime_t **out_runtime)
{
	return kiki_spike_create(config, out_runtime);
}

#endif
