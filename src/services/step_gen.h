#ifndef STEP_GEN_H
#define STEP_GEN_H
/*
 * Gerador do perfil de velocidade (C puro). Devolve o período de cada passo, em microssegundos inteiros.
 *
 * Forma fechada, sem acúmulo de erro: a frequência do passo n (0 a N-1) é
 *     f(n) = min( f_cruzeiro,
 *                 sqrt(f_partida^2 + 2*a*n),                    // rampa de subida: o 1o intervalo é 1/f_partida
 *                 sqrt(f_partida^2 + 2*a*(N - 1 - n)) )         // rampa de descida, simétrica: o último também
 * Se o percurso é curto demais para atingir a velocidade de cruzeiro o perfil vira triangular sozinho.
 * Período = 1e6 / f. A parte fracionária do período é acumulada (Q16) e distribuída entre os passos seguintes,
 * então 426,67 Hz (2343,75 us) sai como a sequência 2344, 2344, 2344, 2343 ... e a média é exata.
 */
#include <stdbool.h>
#include <stdint.h>

typedef enum { SG_PHASE_IDLE = 0, SG_PHASE_ACCEL, SG_PHASE_CRUISE, SG_PHASE_DECEL } sg_phase_t;
typedef enum { SG_OK = 0, SG_BAD_PARAM } sg_result_t;

typedef struct {
    uint32_t total;       /* passos do movimento */
    uint32_t n;           /* passos já entregues */
    uint32_t carry_q16;   /* fração de microssegundo acumulada */
    float    fs;          /* frequência de partida (Hz) */
    float    fc;          /* frequência de cruzeiro (Hz) */
    float    a;           /* aceleração (passos/s^2) */
    float    fs2;
} step_gen_t;

/* Velocidade em Hz. Falha (SG_BAD_PARAM) se: aceleração nula com rampa necessária, cruzeiro abaixo de STEP_MIN_HZ,
 * período de cruzeiro menor que STEP_PERIOD_MIN_US ou mais de 2^31 passos. Partida acima do cruzeiro vira cruzeiro. */
sg_result_t step_gen_start_hz(step_gen_t *g, uint32_t steps, float cruise_hz, uint32_t accel_steps_s2, uint32_t start_hz);
/* Velocidade em centésimos de mm/min (como motion_profile). */
sg_result_t step_gen_start_speed(step_gen_t *g, uint32_t steps, uint32_t speed_mm_min_x100, uint32_t accel_steps_s2, uint32_t start_hz);

/* Período do próximo passo em us; 0 quando acabou. */
uint32_t step_gen_next(step_gen_t *g);
uint32_t step_gen_remaining(const step_gen_t *g);
/* Fase do PRÓXIMO passo (informativo). */
sg_phase_t step_gen_phase(const step_gen_t *g);

#endif
