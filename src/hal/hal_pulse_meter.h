#ifndef HAL_PULSE_METER_H
#define HAL_PULSE_METER_H
/*
 * Medidor de pulsos no pino STEP, só para a bancada (autoteste sem osciloscópio).
 * Resolução 40 ns por contagem. A média do período vem dos instantes (us) do primeiro e do último pulso;
 * mínimo e máximo vêm da medição por hardware (jitter).
 */
#include <stdint.h>

#define PULSE_METER_NS_PER_COUNT 40u

typedef struct {
    uint32_t pulses;
    uint32_t high_min, high_max;   /* contagens (40 ns) */
    uint64_t high_sum;
    uint32_t per_min, per_max;     /* contagens: alto + baixo */
    uint64_t per_sum;
    uint32_t t_first_us, t_last_us;
} pulse_stats_t;

void hal_pulse_meter_init(void);
void hal_pulse_meter_reset(void);                    /* zera as estatísticas e re-sincroniza */
void hal_pulse_meter_get(pulse_stats_t *out);        /* cópia consistente */

#endif
