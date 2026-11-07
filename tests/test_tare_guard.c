#include "minunit.h"
#include "tare_guard.h"
#include "machine_config.h"

/* Calibração de teste: zero em 1000 contagens, 100 000 contagens por kgf (massa de 10 kg). */
#define ZERO_RAW 1000
#define CPK      100000

static uint32_t word(int32_t v) { return (uint32_t)v & 0x00FFFFFFu; }

static void make_cell(load_cell_t *lc)
{
    lc_init(lc, 0);
    lc_set_capacity_g(lc, 36000u);
    lc_cal_t cal;
    CHECK_EQ(lc_cal_compute(36000u, 10000u, ZERO_RAW, ZERO_RAW + 10 * CPK, &cal), LC_CAL_OK);
    CHECK(lc_apply_cal(lc, &cal));
}

/* Alimenta a célula com uma leitura constante de "kgf" (sem tara) e devolve a última força filtrada em N. */
static float feed_kgf(load_cell_t *lc, double kgf)
{
    static uint64_t t = 0;
    lc_sample_t s = { 0 };
    float f = 0.0f;
    for (int i = 0; i < 12; i++) {
        t += 12500u;
        if (lc_push(lc, t, word(ZERO_RAW + (int32_t)(kgf * CPK)), &s)) {
            f = s.force_n;
        }
    }
    lc_check(lc, t);
    return f;
}

static void test_tare_ok_zeroes_force(void)
{
    load_cell_t lc;
    make_cell(&lc);
    CHECK_NEAR(feed_kgf(&lc, 0.5), 0.5 * KGF_TO_N, 1e-3);
    CHECK_EQ(lc.status, LC_OK);
    CHECK_EQ(tare_apply(ST_READY, false, false, &lc), TARE_OK);
    CHECK_NEAR(tare_offset_n(&lc), 0.5 * KGF_TO_N, 1e-3);
    CHECK_NEAR(feed_kgf(&lc, 0.5), 0.0, 1e-3);
    /* depois da tara, 1 kgf de carga aparece como 0,5 kgf */
    CHECK_NEAR(feed_kgf(&lc, 1.0), 0.5 * KGF_TO_N, 1e-3);
    /* tara negativa (deriva para baixo) também vale */
    feed_kgf(&lc, -0.3);
    CHECK_EQ(tare_apply(ST_NOT_REF, false, false, &lc), TARE_OK);
    CHECK_NEAR(feed_kgf(&lc, -0.3), 0.0, 1e-3);
    CHECK_EQ(tare_apply(ST_DONE, false, false, &lc), TARE_OK);
}

static void test_states(void)
{
    load_cell_t lc;
    make_cell(&lc);
    feed_kgf(&lc, 0.1);
    for (int s = 0; s < (int)ST_COUNT; s++) {
        const bool allowed = (s == ST_NOT_REF || s == ST_READY || s == ST_DONE);
        CHECK_EQ(tare_check((machine_state_t)s, false, false, &lc), allowed ? TARE_OK : TARE_BAD_STATE);
    }
}

static void test_refusals_keep_tare(void)
{
    load_cell_t lc;
    make_cell(&lc);
    feed_kgf(&lc, 0.2);
    CHECK_EQ(tare_apply(ST_READY, false, false, &lc), TARE_OK);
    const int32_t before = lc.tare_counts;

    feed_kgf(&lc, 0.4);
    CHECK_EQ(tare_apply(ST_READY, true, false, &lc), TARE_MOVING);
    CHECK_EQ(tare_apply(ST_READY, false, true, &lc), TARE_GRIPS_CLOSED);
    CHECK_EQ(tare_apply(ST_TEST, false, true, &lc), TARE_BAD_STATE);
    CHECK_EQ(tare_apply(ST_FAULT, false, false, &lc), TARE_BAD_STATE);
    CHECK_EQ(lc.tare_counts, before);   /* recusa não mexe na tara */
}

static void test_range_limit(void)
{
    load_cell_t lc;
    make_cell(&lc);
    const double lim = 36.0 * TARE_MAX_PERCENT / 100.0;   /* 1,44 kgf */
    feed_kgf(&lc, lim - 0.01);
    CHECK_EQ(tare_check(ST_READY, false, false, &lc), TARE_OK);
    feed_kgf(&lc, lim + 0.01);
    CHECK_EQ(tare_check(ST_READY, false, false, &lc), TARE_RANGE);
    feed_kgf(&lc, -(lim + 0.01));
    CHECK_EQ(tare_check(ST_READY, false, false, &lc), TARE_RANGE);
    /* a faixa é medida SEM a tara: tarar várias vezes não "anda" o zero além do limite */
    feed_kgf(&lc, 1.0);
    CHECK_EQ(tare_apply(ST_READY, false, false, &lc), TARE_OK);
    feed_kgf(&lc, 2.0);
    CHECK_EQ(tare_apply(ST_READY, false, false, &lc), TARE_RANGE);
}

static void test_cell_problems(void)
{
    load_cell_t lc;
    lc_init(&lc, 0);
    lc_set_capacity_g(&lc, 36000u);
    CHECK_EQ(tare_check(ST_READY, false, false, &lc), TARE_NO_CAL);
    CHECK_NEAR(tare_offset_n(&lc), 0.0, 1e-9);

    make_cell(&lc);
    CHECK_EQ(tare_check(ST_READY, false, false, &lc), TARE_LC_FAULT);   /* ainda sem leitura */
    feed_kgf(&lc, 0.0);
    lc.status = LC_SATURATED;
    CHECK_EQ(tare_apply(ST_READY, false, false, &lc), TARE_LC_FAULT);
    lc.status = LC_TIMEOUT;
    CHECK_EQ(tare_check(ST_READY, false, false, &lc), TARE_LC_FAULT);
}

static void test_why(void)
{
    CHECK(tare_why(TARE_OK) == NULL);
    for (int r = TARE_BAD_STATE; r <= TARE_RANGE; r++) {
        const char *w = tare_why((tare_check_t)r);
        CHECK(w != NULL && w[0] != '\0' && w[0] != '?');
    }
}

int main(void)
{
    RUN(test_tare_ok_zeroes_force);
    RUN(test_states);
    RUN(test_refusals_keep_tare);
    RUN(test_range_limit);
    RUN(test_cell_problems);
    RUN(test_why);
    MU_DONE();
}
