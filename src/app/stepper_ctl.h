#ifndef STEPPER_CTL_H
#define STEPPER_CTL_H
/*
 * Controle de um movimento do motor: usa o perfil (step_gen) e o gerador de pulsos (hal_stepper).
 * Chamar stepper_ctl_tick() a cada 1 ms. Sem bloqueio: só abastece o anel.
 * Subfluxo (a PIO ficou sem período com passos ainda pendentes) para na hora e vira MV_UNDERFLOW.
 */
#include <stdbool.h>
#include <stdint.h>
#include "step_gen.h"

typedef enum { MV_IDLE = 0, MV_RUNNING, MV_DONE, MV_STOPPED, MV_UNDERFLOW } mv_state_t;
typedef enum { MV_OK = 0, MV_BAD_PARAM, MV_BUSY } mv_result_t;

typedef struct {
    step_gen_t gen;
    mv_state_t state;
    uint32_t planned;
    bool     forward;
} stepper_ctl_t;

void stepper_ctl_init(stepper_ctl_t *c);
/* steps: com sinal (positivo = sentido positivo). */
mv_result_t stepper_ctl_move_hz(stepper_ctl_t *c, int32_t steps, float cruise_hz, uint32_t accel_steps_s2);
mv_result_t stepper_ctl_move_speed(stepper_ctl_t *c, int32_t steps, uint32_t speed_mm_min_x100, uint32_t accel_steps_s2);
void stepper_ctl_tick(stepper_ctl_t *c);
void stepper_ctl_stop(stepper_ctl_t *c);               /* parada imediata, a qualquer momento */
bool stepper_ctl_busy(const stepper_ctl_t *c);

#endif
