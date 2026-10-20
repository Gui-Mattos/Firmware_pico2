#ifndef MACHINE_FSM_H
#define MACHINE_FSM_H
#include <stdbool.h>
#include <stdint.h>

/* Máquina de estados de supervisão (plano v0.3, Seção 7.1). Função pura: não toca hardware.
 * Os valores numéricos dos estados e comandos SÃO os códigos Modbus aprovados (registrador 100 e 2). */
typedef enum {
    ST_INIT = 0,
    ST_NOT_REF = 1,
    ST_REFERENCING = 2,
    ST_READY = 3,
    ST_CLAMPING = 4,
    ST_TEST = 5,
    ST_DONE = 6,
    ST_RETURN = 7,
    ST_FAULT = 8,
    ST_COUNT
} machine_state_t;

typedef enum {
    CMD_NONE = 0,
    CMD_REF = 1,
    CMD_CLAMP = 2,
    CMD_TEST = 3,
    CMD_ABORT = 4,
    CMD_RETURN = 5,
    CMD_JOG_POS = 6,
    CMD_JOG_NEG = 7,
    CMD_ACK = 8,
    CMD_OPEN_GRIPS = 10,      /* v0.5.2: abre as garras (NAO_REF, PRONTO, FIM). Extensao do registrador 2: APROVADA pelo usuario em 19/10/2026 */
    CMD_GOTO_GAP = 9          /* v0.5.1: reposiciona o carro na abertura de ensaio (PRONTO). Extensao do registrador 2: aprovada pelo usuario em 19/10/2026 */
} machine_cmd_t;

typedef enum { END_NONE = 0, END_RUPTURE, END_MAX_TRAVEL } test_end_t;

/* Valores do registrador 112 (aprovado) */
typedef enum { RES_ACCEPTED = 0, RES_REJECTED_STATE = 1, RES_BAD_PARAM = 2, RES_BUSY = 3 } cmd_result_t;

typedef struct {
    machine_cmd_t cmd;        /* comando novo neste ciclo (já filtrado por número de sequência) */
    bool selftest_ok;
    bool limits_ok;           /* chaves NF fechadas e sem fio rompido */
    bool ref_done;
    bool ref_failed;
    bool sample_id_ok;
    bool zero_ok;             /* força em zero dentro da tolerância */
    bool grips_closed;        /* garras fechadas e pressão OK */
    bool preload_ok;          /* pré-carga na faixa */
    bool at_rest_pos;
    bool at_gap_pos;          /* carro na posicao da abertura de ensaio escolhida, parado */
    bool grips_cmd_closed;    /* a valvula esta energizada (garras fechadas ou fechando) */
    bool referenced;          /* ha um zero valido (referencia concluida e nao invalidada) */
    bool positioning;         /* reposicionamento em andamento */
    bool fault_cleared;       /* causa da falha removida */
    bool critical_fault;      /* falha crítica ativa neste ciclo */
    test_end_t end;
} machine_inputs_t;

/* Ações pedidas à camada de baixo (máscara de bits) */
enum {
    ACT_NONE = 0,
    ACT_STOP_PULSES = 1u << 0,
    ACT_START_REF = 1u << 1,
    ACT_CLOSE_GRIPS = 1u << 2,   /* energiza a válvula */
    ACT_OPEN_GRIPS = 1u << 3,    /* desenergiza a válvula */
    ACT_START_TEST = 1u << 4,
    ACT_START_RETURN = 1u << 5,
    ACT_START_POSITION = 1u << 6   /* vai para a abertura de ensaio sem trocar de estado */
};

typedef struct {
    machine_state_t state;
    uint32_t actions;
    cmd_result_t result;      /* só significativo se in->cmd != CMD_NONE */
} machine_out_t;

machine_out_t machine_step(machine_state_t s, const machine_inputs_t *in);

/* Jog é aceito em PRONTO e em FALHA; os limites e o sentido permitido são conferidos pelo módulo de segurança. */
bool machine_jog_allowed(machine_state_t s);

#endif
