#ifndef TARE_GUARD_H
#define TARE_GUARD_H
/*
 * Regras da TARA pedida pela GUI (comando JSON "tare"). C puro, sem Pico SDK.
 *
 * A tara também desloca a força bruta usada na detecção de SOBRECARGA (lc_raw_force_n desconta a tara). Uma tara
 * feita com carga real (amostra presa, carro puxando) esconderia força e subiria o limite efetivo de sobrecarga.
 * Por isso a tara só é aceita:
 *   - em NAO_REF, PRONTO ou CONCLUIDO;
 *   - com o carro parado e as garras ABERTAS;
 *   - com a célula calibrada e o leitor OK;
 *   - se a leitura atual (sem tara) estiver dentro de +/- TARE_MAX_PERCENT da capacidade em relação ao zero da
 *     calibração. Um desvio maior indica carga real ou calibração errada: recalibrar, não tarar.
 * A tara fica só na RAM (volta a zero ao religar a placa e ao aplicar nova calibração).
 */
#include <stdbool.h>
#include "load_cell.h"
#include "machine_fsm.h"

typedef enum {
    TARE_OK = 0,
    TARE_BAD_STATE,     /* fora de NAO_REF, PRONTO ou CONCLUIDO */
    TARE_MOVING,        /* carro em movimento */
    TARE_GRIPS_CLOSED,  /* garras fechadas: pode haver amostra presa */
    TARE_NO_CAL,        /* célula sem calibração válida */
    TARE_LC_FAULT,      /* leitor sem dados, sem resposta, saturado ou congelado */
    TARE_RANGE          /* leitura longe demais do zero da calibração */
} tare_check_t;

tare_check_t tare_check(machine_state_t state, bool moving, bool grips_closed, const load_cell_t *lc);

/* Aplica a tara se tare_check() permitir. Devolve o resultado da verificação. */
tare_check_t tare_apply(machine_state_t state, bool moving, bool grips_closed, load_cell_t *lc);

/* Motivo em ASCII para o "ack" (NULL para TARE_OK). */
const char *tare_why(tare_check_t r);

/* Força (N) que a tara atual desconta; 0 sem calibração. */
float tare_offset_n(const load_cell_t *lc);

#endif
