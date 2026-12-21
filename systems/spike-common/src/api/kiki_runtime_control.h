#ifndef KIKI_RUNTIME_CONTROL_H
#define KIKI_RUNTIME_CONTROL_H

#include "api/kiki_runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Private adapter boundary for the optional ControlProtocol server. Public
 * runtime setters are always the embedder source; these calls manage one
 * session-scoped attachment source without expanding the public C ABI. */
int32_t kiki_runtime_control_acquire_switches(kiki_runtime_t *runtime);
int32_t kiki_runtime_control_release_switches(kiki_runtime_t *runtime);
int32_t kiki_runtime_control_set_switch_id(
	kiki_runtime_t *runtime, const char *manual_id_utf8, int32_t closed);
int32_t kiki_runtime_control_set_switch_batch(
	kiki_runtime_t *runtime, const char *const *manual_ids_utf8,
	const int32_t *closed, size_t count);
int32_t kiki_runtime_control_owns_switches(const kiki_runtime_t *runtime);

#ifdef __cplusplus
}
#endif

#endif
