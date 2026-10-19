#ifndef HAL_INPUTS_H
#define HAL_INPUTS_H
/* Entradas digitais: referência, limites e monitor de emergência. Devolve o NÍVEL ELÉTRICO (true = alto); a polaridade
 * e o filtro ficam em app/inputs_ctl. Pull-up interno ligado (as chaves vão ao GND). */
#include <stdbool.h>

typedef struct {
    bool ref;
    bool limit_min;
    bool limit_max;
    bool estop;
} inputs_raw_t;

void hal_inputs_init(void);
inputs_raw_t hal_inputs_read(void);

#endif
