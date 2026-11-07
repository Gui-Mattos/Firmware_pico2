#ifndef BENCH_CLI_H
#define BENCH_CLI_H
/*
 * Comandos de bancada do motor (só compilados com TRACAO_BENCH_COMMANDS=1):
 *   mov <passos> <vel> [acc]  passos com sinal; vel = 400hz ou 20mm/min; acc em passos/s2 (padrão 10 mm/s2)
 *   stop                      parada imediata
 *   pos                       referenciado: abertura entre as garras (REF_OPENING_MM + posição em relação ao zero); senão, passos
 *   meter                     estatísticas do medidor de pulsos (zerado a cada mov)
 *   in                        estado das entradas (referência, limites, emergência) e falhas travadas
 *   ack                       reconhece a falha (só limpa se a causa sumiu)
 *   ref | clamp | test | abort | return   comandos da máquina de estados (referenciar, fixar, ensaiar, abortar, retornar)
 *   gap [mm]                 abertura entre as garras do ensaio (40..250, padrão 100)
 *   return                   (também em NAO_REF/PRONTO com zero válido) volta à abertura de ensaio sem nova referência e abre as garras
 *   jog + <mm/min> | jog - <mm/min> | jog 0   (ex.: jog - 60, jog + 120)   jog continuo (a bancada renova o comando a cada ciclo); `stop` e `jog 0` encerram
 *   open                     abre as garras (estados NAO_REF, PRONTO e FIM); ref e goto exigem garras abertas
 *   goto                     reposiciona o carro na abertura de ensaio (em PRONTO); fixar e ensaiar exigem estar nela
 *   st                        estado, fase do sequenciador, posição relativa ao zero, garras
 *   ena 0|1                   nível elétrico de GP12 (ENA) para o teste de polaridade; recusado com o motor em movimento
 * O mov respeita a segurança: nunca em direção a um limite acionado; em FALHA só no sentido que libera, a no máximo 60 mm/min.
 * Só aceitos nos estados em que mudanças são permitidas. Frequência máxima de bancada: 6400 Hz.
 */
#include <stdbool.h>
#include <stdint.h>
#include "machine_fsm.h"
#include "inputs_ctl.h"
#include "safety.h"
#include "sequencer.h"
#include "stepper_ctl.h"

typedef struct {
    stepper_ctl_t *mv;
    const safety_t *sf;
    const inputs_ctl_t *inp;
    sequencer_t *sq;            /* pode ser nulo */
    machine_cmd_t pending;
    int jog_dir;                /* 0 = sem jog; +1 / -1 = renova o jog a cada ciclo (so na bancada, no lugar do mestre) */
    uint32_t jog_speed_x100;
    machine_state_t state;
    mv_state_t last;
    uint32_t planned;
} bench_cli_t;

void bench_cli_init(bench_cli_t *b, stepper_ctl_t *mv, const safety_t *sf, const inputs_ctl_t *inp, sequencer_t *sq);
uint32_t bench_cli_jog_speed(const bench_cli_t *b);
void bench_cli_jog_cancel(bench_cli_t *b);                  /* a maquina recusou o jog */
machine_cmd_t bench_cli_take_cmd(bench_cli_t *b);          /* comando pedido pela bancada (CMD_ACK) e limpa */
void bench_cli_set_state(bench_cli_t *b, machine_state_t s);
bool bench_cli_command(void *ctx, int argc, char **argv);   /* gancho do cal_cli: true se tratou o comando */
void bench_cli_tick(bench_cli_t *b);                        /* avisa o fim do movimento */

/* analisadores expostos para teste */
bool bench_parse_steps(const char *s, int32_t *out);
bool bench_parse_mmmin(const char *s, uint32_t *value_x100);   /* numero simples em mm/min (ate 2 casas), sem unidade */
bool bench_parse_speed(const char *s, bool *is_hz, uint32_t *value_x100);   /* hz*100 ou mm/min*100 */

#endif
