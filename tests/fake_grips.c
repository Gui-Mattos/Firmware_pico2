#include "hal_grips.h"
/* HAL falso das garras: só guarda o estado */
static bool g_grips;
void hal_grips_init(void) { g_grips = false; }
void hal_grips_set(bool closed) { g_grips = closed; }
bool hal_grips_get(void) { return g_grips; }
