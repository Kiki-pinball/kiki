#pragma once
#include "kiki_runtime.h"

/* Optional runtime extension. A missing symbol means no advertised ROM-set
 * support. Hosts must query the format instead of inferring it from the ABI. */
#define KIKI_GAME_FORMAT_EXTRACTED (1u << 0)
#define KIKI_GAME_FORMAT_ROM_SET (1u << 1)
#ifdef __cplusplus
extern "C" {
#endif
KIKI_API uint32_t KIKI_CALL kiki_runtime_game_formats(uint32_t platform);
#ifdef __cplusplus
}
#endif
