#ifndef INPUTS_CTL_H
#define INPUTS_CTL_H
/* Converte o nível elétrico das entradas em "acionado" (polaridade da machine_config.h) e filtra.
 * A primeira leitura depois do boot é adotada na hora (sem filtro): limite aberto ou fio rompido no boot já aparece como acionado,
 * e entrada fechada não gera falha falsa. Depois disso vale o tempo do filtro. */
#include <stdbool.h>
#include "debounce.h"
#include "hal_inputs.h"
#include "safety.h"

typedef struct {
    debounce_t d_ref, d_min, d_max, d_estop;
    bool seeded;
    bool ref;                 /* sensor de referência detectado (filtrado) */
    safety_inputs_t safety;   /* limites e emergência filtrados (a flag underflow é preenchida por quem chama) */
} inputs_ctl_t;

void inputs_ctl_init(inputs_ctl_t *c);
void inputs_ctl_tick(inputs_ctl_t *c, inputs_raw_t raw);   /* a cada 1 ms */

#endif
