#include <math.h>
#include <stdlib.h>
#include "machine_config.h"
#include "minunit.h"
#include "step_gen.h"

/* soma os períodos de um movimento inteiro; devolve o número de passos e guarda os extremos */
typedef struct { uint32_t steps; double time_us; uint32_t pmin, pmax; } run_t;

static run_t run_all(step_gen_t *g, uint32_t *buf, uint32_t cap)
{
    run_t r = { 0, 0.0, 0xFFFFFFFFu, 0 };
    uint32_t p;
    while ((p = step_gen_next(g)) != 0u) {
        if (buf && r.steps < cap) { buf[r.steps] = p; }
        r.steps++; r.time_us += (double)p;
        if (p < r.pmin) { r.pmin = p; }
        if (p > r.pmax) { r.pmax = p; }
    }
    return r;
}

static void test_exact_step_count_and_limits(void)
{
    static const uint32_t counts[] = { 0, 1, 2, 3, 10, 99, 1000, 25600 };
    for (size_t i = 0; i < sizeof counts / sizeof counts[0]; i++) {
        step_gen_t g;
        CHECK_EQ(step_gen_start_speed(&g, counts[i], 30000u, STEP_ACCEL_DEFAULT_STEPS_S2, STEP_START_HZ), SG_OK);
        CHECK_EQ(step_gen_remaining(&g), counts[i]);
        run_t r = run_all(&g, 0, 0);
        CHECK_EQ(r.steps, counts[i]);                               /* exatamente os passos pedidos */
        CHECK_EQ(step_gen_next(&g), 0);                             /* e depois, nada */
        CHECK_EQ(step_gen_remaining(&g), 0);
        if (r.steps) {
            CHECK(r.pmin >= STEP_PERIOD_MIN_US);
            CHECK(r.pmin >= 156);                                   /* 6,4 kHz = 156,25 us: nunca mais rápido que o cruzeiro */
        }
    }
}

static void test_ramp_shape_and_symmetry(void)
{
    static uint32_t p[20000];
    step_gen_t g;
    CHECK_EQ(step_gen_start_speed(&g, 20000u, 30000u, STEP_ACCEL_DEFAULT_STEPS_S2, STEP_START_HZ), SG_OK);
    CHECK_EQ(step_gen_phase(&g), SG_PHASE_ACCEL);
    run_t r = run_all(&g, p, 20000);
    CHECK_EQ(r.steps, 20000);
    /* partida a ~50 Hz (20 ms), cruzeiro a 6,4 kHz (156 us) */
    CHECK_EQ(p[0], 20000);                                          /* 1o e último intervalo = 1/50 Hz */
    CHECK_EQ(p[19999], 20000);
    CHECK_NEAR(p[10000], 156.25, 1.0);
    /* só desce na subida, só sobe na descida (tolerância de 1 us da fração) */
    for (int i = 1; i < 3000; i++) { CHECK(p[i] <= p[i - 1] + 1); }
    for (int i = 17000; i < 19999; i++) { CHECK(p[i + 1] + 1 >= p[i]); }
    /* simetria */
    for (int i = 0; i < 20000; i++) { CHECK(abs((int)p[i] - (int)p[19999 - i]) <= 1); }
    /* conferência pontual da fórmula na rampa: f(n) = sqrt(50^2 + 2*12800*n) e cruzeiro de 6,4 kHz depois de ~1599 passos */
    for (int n = 100; n < 1500; n += 100) {
        CHECK_NEAR((double)p[n], 1e6 / sqrt(50.0 * 50.0 + 2.0 * 12800.0 * (double)n), 1.0);
    }
    for (int n = 1700; n < 18000; n += 500) { CHECK(p[n] >= 156 && p[n] <= 157); }
}

static void test_triangular_when_short(void)
{
    static uint32_t p[2000];
    step_gen_t g;
    CHECK_EQ(step_gen_start_speed(&g, 1000u, 30000u, STEP_ACCEL_DEFAULT_STEPS_S2, STEP_START_HZ), SG_OK);
    run_t r = run_all(&g, p, 2000);
    CHECK_EQ(r.steps, 1000);
    CHECK(r.pmin > 156);                                            /* nunca chega a 6,4 kHz */
    CHECK(abs((int)p[499] - (int)p[500]) <= 1);                     /* pico no meio */
    for (int i = 0; i < 1000; i++) { CHECK(abs((int)p[i] - (int)p[999 - i]) <= 1); }
    /* o pico é sqrt(fs^2 + 2*a*500): confere */
    const double fpk = sqrt(50.0 * 50.0 + 2.0 * 12800.0 * 499.0);
    CHECK_NEAR(1e6 / fpk, p[499], 1.0);
    CHECK_NEAR(1e6 / fpk, p[500], 1.0);
}

/* ensaio: 20 mm/min = 426,67 Hz = 2343,75 us. A média no cruzeiro tem que ser exata (fração acumulada). */
static void test_cruise_average_exact(void)
{
    static uint32_t p[30000];
    step_gen_t g;
    CHECK_EQ(step_gen_start_speed(&g, 25600u, 2000u, STEP_ACCEL_DEFAULT_STEPS_S2, STEP_START_HZ), SG_OK);
    run_t r = run_all(&g, p, 30000);
    CHECK_EQ(r.steps, 25600);
    CHECK(r.pmin == 2343 || r.pmin == 2344 || r.pmin < 2343);
    double sum = 0; for (int i = 2000; i < 23000; i++) { sum += (double)p[i]; }
    CHECK_NEAR(sum / 21000.0, 2343.75, 0.005);                      /* erro < 0,0003% */
    /* e o tempo de 60 s de ensaio fica em 60 s */
    CHECK_NEAR(r.time_us / 1e6, 60.0, 0.1);
    CHECK_EQ(p[5000] >= 2343 && p[5000] <= 2344, 1);
}

static void test_speed_error_under_limit(void)
{
    /* velocidades do ensaio e do jog: erro da média < 0,03% (D7) */
    static const uint32_t speeds_x100[] = { 1500, 2000, 2500, 6000, 12000, 30000 };
    for (size_t k = 0; k < sizeof speeds_x100 / sizeof speeds_x100[0]; k++) {
        static uint32_t p[40000];
        step_gen_t g;
        CHECK_EQ(step_gen_start_speed(&g, 40000u, speeds_x100[k], STEP_ACCEL_DEFAULT_STEPS_S2, STEP_START_HZ), SG_OK);
        (void)run_all(&g, p, 40000);
        const double f_ideal = (double)speeds_x100[k] * (double)STEPS_PER_MM / 6000.0;
        double sum = 0; for (int i = 5000; i < 35000; i++) { sum += (double)p[i]; }
        const double f_meas = 1e6 / (sum / 30000.0);
        CHECK(fabs(f_meas - f_ideal) / f_ideal < 0.0003);
    }
}

static void test_param_validation(void)
{
    step_gen_t g;
    CHECK_EQ(step_gen_start_hz(&g, 100, 15.0f, 1000, 50), SG_BAD_PARAM);          /* abaixo de STEP_MIN_HZ */
    CHECK_EQ(step_gen_start_hz(&g, 100, 100001.0f, 1000, 50), SG_BAD_PARAM);      /* período < 10 us */
    CHECK_EQ(step_gen_start_hz(&g, 100, 100000.0f, 1000, 50), SG_OK);             /* exatamente 10 us */
    CHECK_EQ(step_gen_start_hz(&g, 100, 1000.0f, 0, 50), SG_BAD_PARAM);           /* rampa sem aceleração */
    CHECK_EQ(step_gen_start_hz(&g, 100, 50.0f, 0, 50), SG_OK);                    /* sem rampa: partida = cruzeiro */
    CHECK_EQ(step_gen_start_hz(&g, 100, 40.0f, 0, 50), SG_OK);                    /* partida acima do cruzeiro vira cruzeiro */
    uint32_t p = step_gen_next(&g); CHECK(p >= 24999 && p <= 25001);
    CHECK_EQ(step_gen_start_hz(&g, 0x80000000u, 1000.0f, 1000, 50), SG_BAD_PARAM);
    CHECK_EQ(step_gen_start_speed(&g, 100, 0u, 1000, 50), SG_BAD_PARAM);          /* velocidade zero */
    CHECK_EQ(step_gen_start_hz(&g, 100, NAN, 1000, 50), SG_BAD_PARAM);
}

static void test_no_ramp_constant(void)
{
    step_gen_t g;
    CHECK_EQ(step_gen_start_hz(&g, 5, 1000.0f, 0, 1000), SG_OK);                  /* fs == fc: sem aceleração */
    for (int i = 0; i < 5; i++) { CHECK_EQ(step_gen_next(&g), 1000); CHECK_EQ(step_gen_phase(&g) == SG_PHASE_CRUISE || i == 4, 1); }
    CHECK_EQ(step_gen_next(&g), 0);
    CHECK_EQ(step_gen_phase(&g), SG_PHASE_IDLE);
}

int main(void)
{
    RUN(test_exact_step_count_and_limits);
    RUN(test_ramp_shape_and_symmetry);
    RUN(test_triangular_when_short);
    RUN(test_cruise_average_exact);
    RUN(test_speed_error_under_limit);
    RUN(test_param_validation);
    RUN(test_no_ramp_constant);
    MU_DONE();
}
