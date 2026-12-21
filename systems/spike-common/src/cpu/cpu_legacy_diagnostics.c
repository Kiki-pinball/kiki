#include "cpu/cpu_legacy_diagnostics.h"

uint32_t kiki_cpu_legacy_diagnostic_error(kiki_cpu_status_t status)
{
    switch (status) {
    case KIKI_CPU_OK: return 0;
    case KIKI_CPU_NO_MEMORY: return 1;
    case KIKI_CPU_NOT_SUPPORTED: return 2;
    case KIKI_CPU_READ_UNMAPPED: return 6;
    case KIKI_CPU_WRITE_UNMAPPED: return 7;
    case KIKI_CPU_FETCH_UNMAPPED: return 8;
    case KIKI_CPU_INVALID_INSTRUCTION: return 10;
    case KIKI_CPU_MAP_ERROR: return 11;
    case KIKI_CPU_WRITE_PROTECTED: return 12;
    case KIKI_CPU_READ_PROTECTED: return 13;
    case KIKI_CPU_FETCH_PROTECTED: return 14;
    case KIKI_CPU_INVALID_ARGUMENT:
    case KIKI_CPU_BUSY: return 15;
    case KIKI_CPU_UNALIGNED: return 16;
    case KIKI_CPU_EXCEPTION: return 21;
    default: return 20;
    }
}
