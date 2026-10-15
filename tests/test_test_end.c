#include "machine_config.h"
#include "minunit.h"
#include "test_end.h"

#define DT_US 12500u   /* 80 amostras/s */

static rupture_cfg_t cfg(void)
{
    rupture_cfg_t c = { RUPTURE_DROP_FRACTION, RUPTURE_CONFIRM_US, RUPTURE_MIN_FORCE_N };
    return c;
}

/* rampa até 100 N em 8 s, depois 0 N: ruptura confirmada 2 s após o início da queda */
static void test_clean_rupture(void)
{
    rupture_t r;
    rupture_cfg_t c = cfg();
    rupture_init(&r, &c);
    uint64_t t = 0;
    bool det = false;
    for (int i = 0; i < 640; i++, t += DT_US) {                 /* 8 s de rampa */
        det = rupture_update(&r, t, 100.0f * (float)i / 639.0f);
        CHECK(!det);
    }
    const uint64_t t_drop = t;
    uint64_t t_det = 0;
    for (int i = 0; i < 400 && !det; i++, t += DT_US) {
        det = rupture_update(&r, t, 0.5f);
        if (det) {
            t_det = t;
        }
    }
    CHECK(det);
    CHECK_EQ((long long)rupture_drop_start_us(&r), (long long)t_drop);
    CHECK(t_det - t_drop >= RUPTURE_CONFIRM_US);
    CHECK(t_det - t_drop < RUPTURE_CONFIRM_US + DT_US);
    CHECK_NEAR(rupture_fmax(&r), 100.0f, 1e-3);
}

/* queda de 15% por só 1,5 s e volta: não é ruptura */
static void test_recovery_resets_timer(void)
{
    rupture_t r;
    rupture_cfg_t c = cfg();
    rupture_init(&r, &c);
    uint64_t t = 0;
    for (int i = 0; i < 100; i++, t += DT_US) {
        CHECK(!rupture_update(&r, t, 50.0f));
    }
    for (int i = 0; i < 120; i++, t += DT_US) {                 /* 1,5 s a 42,5 N */
        CHECK(!rupture_update(&r, t, 42.5f));
    }
    for (int i = 0; i < 200; i++, t += DT_US) {                 /* recupera a 48 N (acima de 45 N) */
        CHECK(!rupture_update(&r, t, 48.0f));
    }
    /* nova queda só conta a partir daqui */
    bool det = false;
    uint64_t t_start = t;
    for (int i = 0; i < 400 && !det; i++, t += DT_US) {
        det = rupture_update(&r, t, 40.0f);
    }
    CHECK(det);
    CHECK(rupture_drop_start_us(&r) == t_start);
}

/* queda de exatamente 10% (limiar): conta como queda (<=) */
static void test_threshold_inclusive(void)
{
    rupture_t r;
    rupture_cfg_t c = cfg();
    rupture_init(&r, &c);
    uint64_t t = 0;
    CHECK(!rupture_update(&r, t, 100.0f));
    bool det = false;
    for (int i = 1; i < 400 && !det; i++) {
        t = (uint64_t)i * DT_US;
        det = rupture_update(&r, t, 90.0f);
    }
    CHECK(det);
}

/* um novo máximo no meio da queda cancela a contagem */
static void test_new_max_cancels(void)
{
    rupture_t r;
    rupture_cfg_t c = cfg();
    rupture_init(&r, &c);
    uint64_t t = 0;
    CHECK(!rupture_update(&r, t, 100.0f));
    for (int i = 1; i <= 100; i++) {                            /* 1,25 s em queda */
        t = (uint64_t)i * DT_US;
        CHECK(!rupture_update(&r, t, 80.0f));
    }
    t += DT_US;
    CHECK(!rupture_update(&r, t, 101.0f));                      /* novo máximo */
    for (int i = 0; i < 100; i++) {                             /* 1,25 s abaixo do limiar novo */
        t += DT_US;
        CHECK(!rupture_update(&r, t, 80.0f));
    }
}

/* ruído com máximo menor que 1 N nunca dispara */
static void test_min_force_ignores_noise(void)
{
    rupture_t r;
    rupture_cfg_t c = cfg();
    rupture_init(&r, &c);
    for (int i = 0; i < 1000; i++) {
        const float f = (i % 2) ? 0.9f : 0.1f;
        CHECK(!rupture_update(&r, (uint64_t)i * DT_US, f));
    }
}

static void test_overload(void)
{
    overload_t o;
    overload_init(&o, OVERLOAD_N, OVERLOAD_SAMPLES);
    CHECK_NEAR(OVERLOAD_N, 294.2f, 0.01);
    CHECK(!overload_update(&o, 100.0f));
    CHECK(!overload_update(&o, 300.0f));      /* uma amostra isolada */
    CHECK(!overload_update(&o, 100.0f));      /* zera */
    CHECK(!overload_update(&o, 300.0f));
    CHECK(overload_update(&o, 301.0f));       /* duas seguidas */
    CHECK(overload_update(&o, 301.0f));       /* continua verdadeiro */
    CHECK(!overload_update(&o, 294.0f));      /* abaixo do limite */
}

int main(void)
{
    RUN(test_clean_rupture);
    RUN(test_recovery_resets_timer);
    RUN(test_threshold_inclusive);
    RUN(test_new_max_cancels);
    RUN(test_min_force_ignores_noise);
    RUN(test_overload);
    MU_DONE();
}
