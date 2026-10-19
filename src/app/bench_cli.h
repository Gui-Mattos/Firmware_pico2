#ifndef BENCH_CLI_H
#define BENCH_CLI_H
/*
 * Comandos de bancada do motor (só compilados com TRACAO_BENCH_COMMANDS=1):
 *   mov <passos> <vel> [acc]  passos com sinal; vel = 400hz ou 20mm/min; acc em passos/s2 (padrão 10 mm/s2)
 *   stop                      parada imediata
 *   pos                       posição e estado do movimento
 *   meter                     estatísticas do medidor de pulsos (zerado a cada mov)
 * Só aceitos nos estados em que mudanças são permitidas. Frequência máxima de bancada: 6400 Hz.
 */
#include <stdbool.h>
#include <stdint.h>
#include "machine_fsm.h"
#include "stepper_ctl.h"

typedef struct {
    stepper_ctl_t *mv;
    machine_state_t state;
    mv_state_t last;
    uint32_t planned;
} bench_cli_t;

void bench_cli_init(bench_cli_t *b, stepper_ctl_t *mv);
void bench_cli_set_state(bench_cli_t *b, machine_state_t s);
bool bench_cli_command(void *ctx, int argc, char **argv);   /* gancho do cal_cli: true se tratou o comando */
void bench_cli_tick(bench_cli_t *b);                        /* avisa o fim do movimento */

/* analisadores expostos para teste */
bool bench_parse_steps(const char *s, int32_t *out);
bool bench_parse_speed(const char *s, bool *is_hz, uint32_t *value_x100);   /* hz*100 ou mm/min*100 */

#endif
