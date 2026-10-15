#ifndef MOTION_PROFILE_H
#define MOTION_PROFILE_H
#include <stdbool.h>
#include <stdint.h>

/* Conversões entre mm, passos e período de passo (STEPS_PER_MM em machine_config.h). */

/* Período entre passos, em microssegundos, para uma velocidade em centésimos de mm/min.
 * Arredondado ao inteiro mais próximo. Devolve 0 se a velocidade é zero ou se o período
 * resultaria menor que pulso alto + pulso baixo mínimos (frequência acima do limite do driver). */
uint32_t mp_step_period_us(uint32_t speed_mm_min_x100);

/* Micrômetros <-> passos, arredondando ao mais próximo (0,5 afasta de zero). */
int32_t mp_um_to_steps(int32_t um);
int32_t mp_steps_to_um(int32_t steps);

#endif
