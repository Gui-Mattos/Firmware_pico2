#ifndef SEQUENCER_H
#define SEQUENCER_H
/*
 * Sequenciador: executa, com o motor e as garras, as ações pedidas pela máquina de estados (referenciar, fixar,
 * ensaiar, retornar) e devolve a ela os eventos (referência feita/falhou, garras fechadas, pré-carga, fim do ensaio).
 * C puro: usa só stepper_ctl, safety, test_end e hal_stepper/hal_grips. Chamar a cada 1 ms (ver supervisor).
 *
 * Referenciamento (decisão do usuário, 19/10/2026): vai no sentido + a REF_SEARCH até o sensor; recua devagar até soltar o
 * sensor e mais REF_CLEAR; volta a REF_SLOW até o sensor; a posição em que o sensor fecha é a coordenada ZERO.
 */
#include <stdbool.h>
#include <stdint.h>
#include "machine_fsm.h"
#include "safety.h"
#include "stepper_ctl.h"
#include "test_end.h"

typedef enum {
    SQ_IDLE = 0,
    SQ_REF_SEARCH,      /* + rápido até o sensor */
    SQ_REF_BACKOFF,     /* - devagar até soltar o sensor */
    SQ_REF_CLEAR,       /* - mais REF_CLEAR */
    SQ_REF_APPROACH,    /* + devagar até o sensor: define o zero */
    SQ_REF_GOTO_READY,  /* vai à posição de PRONTO (se diferente do zero) */
    SQ_REF_DONE,
    SQ_REF_FAILED,
    SQ_TEST_RUN,
    SQ_TEST_ENDED,
    SQ_RETURN_RUN,
    SQ_RETURN_DONE,
    SQ_POSITION,        /* reposicionamento em PRONTO */
    SQ_JOG              /* jog com homem-morto (PRONTO ou FALHA) */
} seq_phase_t;

typedef struct {
    test_end_t end;
    float fmax_n;
    float pos_fmax_mm;    /* deslocamento desde o início do ensaio até o máximo */
    float pos_drop_mm;    /* deslocamento quando a queda (confirmada) começou */
    float travel_mm;      /* deslocamento total até o fim */
} seq_result_t;

typedef struct {
    uint32_t now_ms;
    bool     ref_active;        /* sensor de referência, filtrado */
    bool     force_valid;       /* célula calibrada e HX711 OK */
    float    force_n;           /* última força filtrada */
    bool     new_sample;        /* houve amostra filtrada nova neste ciclo */
    uint64_t sample_t_us;
} seq_env_t;

typedef struct {
    stepper_ctl_t *mv;
    const safety_t *sf;
    seq_phase_t phase;
    bool     referenced;
    int32_t  zero_steps;        /* posição absoluta (passos) do sensor */
    int32_t  clear_target;
    int32_t  goto_target;       /* posição de PRONTO (passos absolutos) */
    uint32_t gap_mm;            /* abertura entre as garras escolhida pelo operador */
    int32_t  test_start;
    bool     grips_closed;      /* comando enviado à válvula */
    uint32_t grips_t_ms;
    uint32_t now_ms;
    bool     ref_active_now;    /* cópia do sensor no último seq_update */
    rupture_t rup;
    bool     was_dropping;
    int32_t  pos_fmax_steps, pos_drop_steps;
    float    last_fmax;
    bool     jog_fwd;
    uint32_t jog_t_ms;          /* instante da ultima renovacao do jog */
    bool     no_sample_event;   /* true por um ciclo: ensaio andou NO_SAMPLE_MM sem força */
    bool     no_sample_sent;
    seq_result_t result;
    const char *err;            /* último erro, para o log (nulo = nenhum) */
} sequencer_t;

void seq_init(sequencer_t *s, stepper_ctl_t *mv, const safety_t *sf);
/* Preenche os campos de machine_inputs_t que dependem do sequenciador (não mexe em cmd, limits_ok, critical_fault...). */
void seq_update(sequencer_t *s, machine_state_t state, const seq_env_t *env, machine_inputs_t *in);
/* Executa as ações pedidas pela máquina de estados (ACT_*). Chamar logo depois de machine_step. */
void seq_apply(sequencer_t *s, uint32_t actions);

/* Abertura de ensaio (GAP_MIN_MM..GAP_MAX_MM). Vale a partir da próxima referência ou retorno. false se fora da faixa ou se
 * o sequenciador estiver ocupado. */
typedef enum { JOG_OK = 0, JOG_BAD_STATE, JOG_BAD_SPEED, JOG_BLOCKED, JOG_BUSY } jog_result_t;
/* Inicia ou renova o jog (comando JOG_POS/NEG aceito pela maquina de estados). A velocidade vale na partida; renovar com a
 * mesma direcao so renova o homem-morto. Direcao oposta: para e parte na nova direcao. */
jog_result_t seq_jog(sequencer_t *s, machine_state_t state, bool forward, uint32_t speed_mm_min_x100);
int32_t seq_ready_target(const sequencer_t *s);   /* posicao absoluta (passos) da abertura de ensaio atual */
bool seq_set_gap_mm(sequencer_t *s, uint32_t mm);
float seq_position_mm(const sequencer_t *s);   /* posição em mm em relação ao zero do sensor */
const char *seq_phase_name(seq_phase_t p);

#endif
