#ifndef KIKI_CPU_LEGACY_DIAGNOSTICS_H
#define KIKI_CPU_LEGACY_DIAGNOSTICS_H

#include "cpu/cpu.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Frozen error encoding for existing kernel diagnostic records and logs.
 * These numbers are the historical Unicorn 2.1.4 categories, not CPU status
 * values. Preserve them even for a build without that backend. New diagnostics
 * should carry kiki_cpu_status_t; this lossy mapping is not reversible. */
uint32_t kiki_cpu_legacy_diagnostic_error(kiki_cpu_status_t status);

#ifdef __cplusplus
}
#endif
#endif
