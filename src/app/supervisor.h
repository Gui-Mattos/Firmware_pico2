#ifndef SUPERVISOR_H
#define SUPERVISOR_H
/* Orquestra um ciclo de 1 ms: movimento -> entradas -> sequenciador -> segurança -> máquina de estados -> ações.
 * Extraído do main para poder ser testado no PC com um mundo simulado. */
#include <stdbool.h>
#include <stdint.h>
#include "inputs_ctl.h"
#include "machine_fsm.h"
#include "safety.h"
#include "sequencer.h"
#include "stepper_ctl.h"

typedef struct {
    uint32_t     now_ms;
    inputs_raw_t raw;
    bool         force_valid;
    float        force_n;
    bool         new_sample;
    uint64_t     sample_t_us;
    bool         sample_id_ok;
    machine_cmd_t cmd;
    uint32_t     jog_speed_x100;   /* mm/min x100 do jog, junto com CMD_JOG_POS/NEG */
} sup_env_t;

typedef struct {
    stepper_ctl_t mv;
    safety_t      sf;
    inputs_ctl_t  inp;
    sequencer_t   sq;
    machine_state_t state;
    machine_state_t prev_state;
    mv_state_t    prev_mv;
    uint32_t      fresh;       /* falhas que travaram neste ciclo */
    int           ack;         /* 0 = nenhum pedido, 1 = reconhecida, 2 = recusada */
    cmd_result_t  cmd_result;
    machine_cmd_t last_cmd;
    jog_result_t  jog;         /* resultado do jog neste ciclo (so com CMD_JOG_*) */
} supervisor_t;

void sup_init(supervisor_t *u);
void sup_tick(supervisor_t *u, const sup_env_t *env);

#endif
