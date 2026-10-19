#ifndef HAL_STEPPER_H
#define HAL_STEPPER_H
/*
 * Gerador de pulsos de STEP (DM542). A implementação (PIO) recebe períodos em microssegundos por um anel
 * e gera pulsos de 5 us em alto. DIR e ENA são GPIO. Em falha ou parada o STEP fica em nível baixo e o
 * ENA continua como está (garras e motor imóveis).
 */
#include <stdbool.h>
#include <stdint.h>

void hal_stepper_init(void);                    /* STEP baixo, DIR baixo, ENA habilitado (sem glitch) */
void hal_stepper_set_enable(bool enabled);      /* só por comando explícito (manutenção) */
void hal_stepper_set_enable_level(bool level);  /* nível elétrico bruto de GP12 (teste de polaridade do ENA, bancada) */

/* Prepara um movimento: só com o motor parado. Fixa o sentido, zera os contadores do movimento e esvazia o anel.
 * false se já houver movimento. */
bool hal_stepper_begin(bool forward);
bool hal_stepper_push(uint32_t period_us);      /* false se o anel está cheio; período mínimo STEP_PERIOD_MIN_US */
uint32_t hal_stepper_free(void);                /* posições livres no anel */
void hal_stepper_start(void);                   /* espera 20 us de DIR e libera os pulsos */
void hal_stepper_stop_immediate(void);          /* para na hora: STEP baixo, anel e FIFO esvaziados */

int32_t hal_stepper_position(void);             /* passos desde o boot, + = sentido positivo */
uint32_t hal_stepper_steps_done(void);          /* passos concluídos desde hal_stepper_begin */
bool hal_stepper_stalled(void);                 /* a PIO ficou sem período (FIFO vazia) desde o start */
bool hal_stepper_idle(void);                    /* nada pendente: anel e FIFO vazios, PIO parada esperando */

#endif
