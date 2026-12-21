#ifndef KIKI_CPU_DYNARMIC_H
#define KIKI_CPU_DYNARMIC_H

#include "cpu/cpu.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Experimental A32 recompiler backend (ARMv7 and ARMv5TE). AArch64 domains
 * return NOT_SUPPORTED. See DYNARMIC.md for its contract differences. */
const kiki_cpu_backend_t *kiki_cpu_dynarmic_backend(void);

#ifdef __cplusplus
}
#endif

#endif
