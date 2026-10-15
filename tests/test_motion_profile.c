#include "machine_config.h"
#include "minunit.h"
#include "motion_profile.h"

static void test_steps_per_mm(void)
{
    CHECK_EQ(STEPS_PER_MM, 1280);
}

static void test_period(void)
{
    CHECK_EQ(mp_step_period_us(2000), 2344);    /* 20,00 mm/min -> 426,7 Hz */
    CHECK_EQ(mp_step_period_us(1500), 3125);    /* 15 mm/min */
    CHECK_EQ(mp_step_period_us(2500), 1875);    /* 25 mm/min */
    CHECK_EQ(mp_step_period_us(30000), 156);    /* 300 mm/min -> 6,4 kHz */
    CHECK_EQ(mp_step_period_us(0), 0);
    CHECK_EQ(mp_step_period_us(60000000u), 0);  /* acima do limite do driver */
}

static void test_period_error_small(void)
{
    /* erro de arredondamento do período a 20 mm/min: < 0,03% (decisão D7) */
    const double exact = 6e9 / (2000.0 * 1280.0);
    CHECK_NEAR((double)mp_step_period_us(2000), exact, exact * 0.0003);
}

static void test_conversions(void)
{
    CHECK_EQ(mp_um_to_steps(180000), 230400);   /* 180 mm entre garras */
    CHECK_EQ(mp_steps_to_um(230400), 180000);
    CHECK_EQ(mp_um_to_steps(0), 0);
    CHECK_EQ(mp_um_to_steps(-1000), -1280);
    CHECK_EQ(mp_steps_to_um(1), 1);             /* 0,78 um arredonda a 1 */
    CHECK_EQ(mp_steps_to_um(-1), -1);
    for (int32_t um = -5000; um <= 5000; um += 137) {
        CHECK(abs(mp_steps_to_um(mp_um_to_steps(um)) - um) <= 1);
    }
}

int main(void)
{
    RUN(test_steps_per_mm);
    RUN(test_period);
    RUN(test_period_error_small);
    RUN(test_conversions);
    MU_DONE();
}
