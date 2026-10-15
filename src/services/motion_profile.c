#include "motion_profile.h"
#include "machine_config.h"

uint32_t mp_step_period_us(uint32_t speed_mm_min_x100)
{
    if (speed_mm_min_x100 == 0u) {
        return 0u;
    }
    /* período[us] = 60e6 us/min / (v[mm/min] * passos/mm) = 6e9 / (v_x100 * passos/mm) */
    const uint64_t num = 6000000000ull;
    const uint64_t den = (uint64_t)speed_mm_min_x100 * (uint64_t)STEPS_PER_MM;
    const uint64_t period = (num + den / 2u) / den;
    if (period < (uint64_t)(STEP_PULSE_HIGH_US + STEP_PULSE_LOW_MIN_US) || period > 0xFFFFFFFFull) {
        return 0u;
    }
    return (uint32_t)period;
}

static int32_t div_round(int64_t num, int64_t den)
{
    if (num >= 0) {
        return (int32_t)((num + den / 2) / den);
    }
    return (int32_t)(-((-num + den / 2) / den));
}

int32_t mp_um_to_steps(int32_t um)
{
    return div_round((int64_t)um * (int64_t)STEPS_PER_MM, 1000);
}

int32_t mp_steps_to_um(int32_t steps)
{
    return div_round((int64_t)steps * 1000, (int64_t)STEPS_PER_MM);
}
