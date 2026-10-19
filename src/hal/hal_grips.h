#ifndef HAL_GRIPS_H
#define HAL_GRIPS_H
/* Válvula única das garras (D26): energizada = fechadas; sem energia (reset, queda) = abertas. */
#include <stdbool.h>

void hal_grips_init(void);               /* sai em nível baixo = válvula desenergizada = garras abertas */
void hal_grips_set(bool closed);
bool hal_grips_get(void);

#endif
