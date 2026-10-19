#include "step_gen.h"
#include <math.h>
#include "machine_config.h"

static float freq_up(const step_gen_t *g, uint32_t n)
{
    return sqrtf(g->fs2 + 2.0f * g->a * (float)n);
}

static float freq_down(const step_gen_t *g, uint32_t n)
{
    return sqrtf(g->fs2 + 2.0f * g->a * (float)(g->total - 1u - n));
}

sg_result_t step_gen_start_hz(step_gen_t *g, uint32_t steps, float cruise_hz, uint32_t accel_steps_s2, uint32_t start_hz)
{
    *g = (step_gen_t){ 0 };
    if (steps > 0x7FFFFFFFu || !(cruise_hz >= (float)STEP_MIN_HZ)) {
        return SG_BAD_PARAM;
    }
    /* período de cruzeiro tem que respeitar pulso alto + baixo mínimos */
    if (1.0e6f / cruise_hz < (float)STEP_PERIOD_MIN_US) {
        return SG_BAD_PARAM;
    }
    float fs = (float)start_hz;
    if (fs < (float)STEP_MIN_HZ) {
        fs = (float)STEP_MIN_HZ;
    }
    if (fs > cruise_hz) {
        fs = cruise_hz;
    }
    if (fs < cruise_hz && accel_steps_s2 == 0u) {
        return SG_BAD_PARAM;
    }
    g->total = steps;
    g->fs = fs;
    g->fs2 = fs * fs;
    g->fc = cruise_hz;
    g->a = (float)accel_steps_s2;
    return SG_OK;
}

sg_result_t step_gen_start_speed(step_gen_t *g, uint32_t steps, uint32_t speed_mm_min_x100, uint32_t accel_steps_s2, uint32_t start_hz)
{
    /* f[Hz] = v[mm/min] / 60 * passos/mm = v_x100 * STEPS_PER_MM / 6000 */
    const float hz = (float)speed_mm_min_x100 * (float)STEPS_PER_MM / 6000.0f;
    return step_gen_start_hz(g, steps, hz, accel_steps_s2, start_hz);
}

uint32_t step_gen_remaining(const step_gen_t *g)
{
    return g->total - g->n;
}

sg_phase_t step_gen_phase(const step_gen_t *g)
{
    if (g->n >= g->total) {
        return SG_PHASE_IDLE;
    }
    const float up = freq_up(g, g->n);
    const float down = freq_down(g, g->n);
    if (up >= g->fc && down >= g->fc) {
        return SG_PHASE_CRUISE;
    }
    return (up <= down) ? SG_PHASE_ACCEL : SG_PHASE_DECEL;
}

uint32_t step_gen_next(step_gen_t *g)
{
    if (g->n >= g->total) {
        return 0u;
    }
    float f = g->fc;
    const float up = freq_up(g, g->n);
    const float down = freq_down(g, g->n);
    if (up < f) { f = up; }
    if (down < f) { f = down; }
    g->n++;

    const float p_us = 1.0e6f / f;                               /* <= 62500 us, cabe em Q16 de 32 bits */
    g->carry_q16 += (uint32_t)(p_us * 65536.0f + 0.5f);
    uint32_t out = g->carry_q16 >> 16;
    g->carry_q16 &= 0xFFFFu;
    if (out < STEP_PERIOD_MIN_US) {
        out = STEP_PERIOD_MIN_US;
    }
    return out;
}
