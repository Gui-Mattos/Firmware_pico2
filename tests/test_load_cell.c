#include "load_cell.h"
#include "machine_config.h"
#include "minunit.h"

#define DT_US 12500u

static uint32_t word(int32_t v) { return (uint32_t)v & 0x00FFFFFFu; }

static void test_sign_extend(void)
{
    CHECK_EQ(lc_sign_extend24(0x000000u), 0);
    CHECK_EQ(lc_sign_extend24(0x000001u), 1);
    CHECK_EQ(lc_sign_extend24(0x7FFFFFu), 8388607);
    CHECK_EQ(lc_sign_extend24(0x800000u), -8388608);
    CHECK_EQ(lc_sign_extend24(0xFFFFFFu), -1);
    CHECK_EQ(lc_sign_extend24(0xFF000001u), 1);          /* bits acima de 24 são ignorados */
    CHECK_EQ(lc_sign_extend24(0x01800000u), -8388608);
}

static void test_setters(void)
{
    load_cell_t lc; lc_init(&lc, 0);
    CHECK_EQ(lc.capacity_g, LC_CAPACITY_DEFAULT_G);
    CHECK_EQ(lc.capacity_g, 36000);
    CHECK(lc_set_capacity_g(&lc, 10000u)); CHECK_EQ(lc.capacity_g, 10000);
    CHECK(!lc_set_capacity_g(&lc, 999u)); CHECK(!lc_set_capacity_g(&lc, 200001u)); CHECK_EQ(lc.capacity_g, 10000);
    CHECK(lc_set_capacity_g(&lc, LC_CAPACITY_MIN_G)); CHECK(lc_set_capacity_g(&lc, LC_CAPACITY_MAX_G));
    CHECK_EQ(lc_rate_sps(&lc), 80);
    CHECK(lc_set_decim(&lc, 2)); CHECK_EQ(lc_rate_sps(&lc), 40);
    CHECK(lc_set_decim(&lc, 4)); CHECK_EQ(lc_rate_sps(&lc), 20);
    CHECK(lc_set_decim(&lc, 8)); CHECK_EQ(lc_rate_sps(&lc), 10);
    CHECK(!lc_set_decim(&lc, 3)); CHECK(!lc_set_decim(&lc, 0)); CHECK(!lc_set_decim(&lc, 16)); CHECK_EQ(lc.decim, 8);
}

/* um pico isolado não passa pela mediana de 3 */
static void test_median_removes_spike(void)
{
    load_cell_t lc; lc_init(&lc, 0);
    lc_sample_t s; uint64_t t = 0; int outs = 0;
    for (int i = 0; i < 30; i++, t += DT_US) {
        const int32_t v = (i == 10 || i == 20) ? 5000000 : 1000;
        if (lc_push(&lc, t, word(v), &s)) {
            outs++;
            CHECK_NEAR(s.counts, 1000.0, 1e-3);
        }
    }
    CHECK_EQ(outs, 28);                                   /* as 2 primeiras só enchem a janela */
}

static void test_decimation_averages(void)
{
    load_cell_t lc; lc_init(&lc, 0);
    CHECK(lc_set_decim(&lc, 4));
    lc_sample_t s; uint64_t t = 0; int outs = 0;
    for (int i = 0; i < 2 + 8; i++, t += DT_US) {         /* rampa: mediana de 3 vira a amostra do meio */
        if (lc_push(&lc, t, word(i * 100), &s)) {
            outs++;
            if (outs == 1) { CHECK_NEAR(s.counts, 250.0, 1e-3); }   /* medianas 100,200,300,400 */
            if (outs == 2) { CHECK_NEAR(s.counts, 650.0, 1e-3); }   /* 500..800 */
        }
    }
    CHECK_EQ(outs, 2);
}

static void test_cal_compute(void)
{
    lc_cal_t c;
    CHECK_EQ(lc_cal_compute(10000u, 2000u, 1000, 861000, &c), LC_CAL_OK);
    CHECK(c.valid); CHECK_EQ(c.cal_mass_g, 2000); CHECK_EQ(c.zero_raw, 1000); CHECK_EQ(c.span_raw, 861000);
    CHECK_EQ(lc_cal_compute(10000u, 999u, 0, 500000, &c), LC_CAL_MASS_RANGE);     /* < 10% */
    CHECK(!c.valid);
    CHECK_EQ(lc_cal_compute(10000u, 1000u, 0, 500000, &c), LC_CAL_OK);            /* exatamente 10% */
    CHECK_EQ(lc_cal_compute(10000u, 10001u, 0, 500000, &c), LC_CAL_MASS_RANGE);   /* > capacidade */
    CHECK_EQ(lc_cal_compute(10000u, 10000u, 0, 500000, &c), LC_CAL_OK);
    CHECK_EQ(lc_cal_compute(10000u, 2000u, 5000, 4000, &c), LC_CAL_SPAN_NEGATIVE);
    CHECK_EQ(lc_cal_compute(10000u, 2000u, 5000, 5000, &c), LC_CAL_SPAN_SMALL);
    CHECK_EQ(lc_cal_compute(10000u, 2000u, 0, CAL_MIN_SPAN_COUNTS - 1, &c), LC_CAL_SPAN_SMALL);
    CHECK_EQ(lc_cal_compute(10000u, 2000u, 0, CAL_MIN_SPAN_COUNTS, &c), LC_CAL_OK);
    /* extremos do ADC não estouram o int32 */
    CHECK_EQ(lc_cal_compute(10000u, 2000u, LC_RAW_MIN, LC_RAW_MAX, &c), LC_CAL_OK);
}

static void cal_10kg(load_cell_t *lc)
{
    lc_cal_t c;
    CHECK(lc_set_capacity_g(lc, 10000u));
    CHECK_EQ(lc_cal_compute(10000u, 2000u, 1000, 861000, &c), LC_CAL_OK);   /* 430000 contagens/kgf */
    CHECK(lc_apply_cal(lc, &c));
}

static void test_force_and_tare(void)
{
    load_cell_t lc; lc_init(&lc, 0);
    CHECK(!lc_force_valid(&lc));
    CHECK_NEAR(lc_raw_force_n(&lc, 12345), 0.0, 1e-9);
    cal_10kg(&lc);
    CHECK(lc_force_valid(&lc));
    CHECK_NEAR(lc.counts_per_kgf, 430000.0, 1e-2);
    CHECK_NEAR(lc_force_kgf_from_counts(&lc, 1000.0f), 0.0, 1e-6);
    CHECK_NEAR(lc_force_kgf_from_counts(&lc, 861000.0f), 2.0, 1e-5);
    CHECK_NEAR(lc_force_n_from_counts(&lc, 861000.0f), 2.0 * 9.80665, 1e-4);
    CHECK_NEAR(lc_raw_force_n(&lc, 431000), 9.80665, 1e-4);
    CHECK_NEAR(lc_force_kgf_from_counts(&lc, -429000.0f), -1.0, 1e-5);        /* força negativa (compressão) */

    /* tara: só depois de haver leitura */
    CHECK(!lc_tare(&lc));
    lc_sample_t s; uint64_t t = 0;
    for (int i = 0; i < 5; i++, t += DT_US) { (void)lc_push(&lc, t, word(216000 + i % 2), &s); }
    CHECK(s.has_force);
    CHECK_NEAR(s.force_kgf, 0.5, 1e-3);                                       /* (216000-1000)/430000 */
    CHECK(lc_tare(&lc));
    CHECK_NEAR(lc_force_kgf_from_counts(&lc, lc.last_counts), 0.0, 1e-6);
    CHECK_NEAR(lc_force_kgf_from_counts(&lc, lc.last_counts + 430000.0f), 1.0, 1e-5);
    /* nova calibração zera a tara */
    cal_10kg(&lc);
    CHECK_EQ(lc.tare_counts, 0);
}

static void test_invalid_cal_not_applied(void)
{
    load_cell_t lc; lc_init(&lc, 0);
    lc_cal_t bad = { true, 2000u, 5000, 4000 };           /* span negativo */
    CHECK(!lc_apply_cal(&lc, &bad));
    CHECK(!lc_force_valid(&lc));
    lc_cal_t zero_mass = { true, 0u, 0, 100000 };
    CHECK(!lc_apply_cal(&lc, &zero_mass));
    lc_cal_t off = { false, 2000u, 0, 100000 };
    CHECK(!lc_apply_cal(&lc, &off));
    CHECK(!lc_force_valid(&lc));
}

static void test_overload_limit(void)
{
    load_cell_t lc; lc_init(&lc, 0);
    CHECK_NEAR(lc_overload_limit_n(&lc), OVERLOAD_N, 0.01);                   /* 36 kg: 30 kgf */
    CHECK_NEAR(lc_overload_limit_n(&lc), 294.2, 0.01);
    CHECK(lc_set_capacity_g(&lc, 10000u));
    CHECK_NEAR(lc_overload_limit_n(&lc) / KGF_TO_N, 8.3333, 1e-3);            /* 10 kg: ~8,3 kgf */
}

static void test_health(void)
{
    load_cell_t lc; lc_init(&lc, 0);
    lc_sample_t s; uint64_t t = 0;
    CHECK_EQ(lc.status, LC_NO_DATA);
    CHECK_EQ(lc_check(&lc, 400000u), LC_NO_DATA);
    CHECK_EQ(lc_check(&lc, 600000u), LC_TIMEOUT);                             /* módulo ausente desde o início */
    (void)lc_push(&lc, 700000u, word(1000), &s);
    CHECK_EQ(lc.status, LC_OK);                                               /* voltou */
    /* saturação nos dois extremos */
    (void)lc_push(&lc, 710000u, 0x7FFFFFu, &s); CHECK_EQ(lc.status, LC_SATURATED);
    (void)lc_push(&lc, 720000u, word(1001), &s); CHECK_EQ(lc.status, LC_OK);
    (void)lc_push(&lc, 730000u, 0x800000u, &s); CHECK_EQ(lc.status, LC_SATURATED);
    /* congelado: valores idênticos demais */
    lc_init(&lc, 0); t = 0;
    for (unsigned i = 0; i < LC_FROZEN_SAMPLES; i++, t += DT_US) { (void)lc_push(&lc, t, word(5000), &s); }
    CHECK_EQ(lc.status, LC_OK);                                               /* 1 + 39 repetições */
    (void)lc_push(&lc, t, word(5000), &s);
    CHECK_EQ(lc.status, LC_FROZEN);
    (void)lc_push(&lc, t + DT_US, word(5003), &s);
    CHECK_EQ(lc.status, LC_OK);
    /* ruído normal nunca congela */
    lc_init(&lc, 0); t = 0;
    for (int i = 0; i < 1000; i++, t += DT_US) { (void)lc_push(&lc, t, word(5000 + (i * 7) % 5), &s); CHECK(lc.status == LC_OK); }
    /* sem timeout enquanto chegam amostras */
    CHECK_EQ(lc_check(&lc, t), LC_OK);
}

static void test_capture(void)
{
    lc_capture_t c; int32_t m = 0;
    lc_capture_start(&c, 4);
    CHECK(!lc_capture_add(&c, 100)); CHECK(!lc_capture_add(&c, 101)); CHECK(!lc_capture_add(&c, 102));
    CHECK(lc_capture_add(&c, 103));
    CHECK_EQ(lc_capture_result(&c, &m), LC_CAP_OK);
    CHECK_EQ(m, 102);                                                          /* 101,5 arredonda para cima */
    CHECK(!lc_capture_add(&c, 5));                                             /* encerrada: ignora */
    /* média negativa arredonda simétrico */
    lc_capture_start(&c, 2); (void)lc_capture_add(&c, -100); (void)lc_capture_add(&c, -101);
    CHECK_EQ(lc_capture_result(&c, &m), LC_CAP_OK); CHECK_EQ(m, -101);
    /* instável */
    lc_capture_start(&c, 3); (void)lc_capture_add(&c, 0); (void)lc_capture_add(&c, CAL_MAX_SPREAD_COUNTS + 1); (void)lc_capture_add(&c, 0);
    CHECK_EQ(lc_capture_result(&c, &m), LC_CAP_UNSTABLE);
    lc_capture_start(&c, 3); (void)lc_capture_add(&c, 0); (void)lc_capture_add(&c, CAL_MAX_SPREAD_COUNTS); (void)lc_capture_add(&c, 0);
    CHECK_EQ(lc_capture_result(&c, &m), LC_CAP_OK);                            /* no limite passa */
    /* saturado */
    lc_capture_start(&c, 2); (void)lc_capture_add(&c, LC_RAW_MAX); (void)lc_capture_add(&c, LC_RAW_MAX);
    CHECK_EQ(lc_capture_result(&c, &m), LC_CAP_SATURATED);
    /* sem amostras */
    lc_capture_start(&c, 2);
    CHECK_EQ(lc_capture_result(&c, &m), LC_CAP_UNSTABLE);
}

int main(void)
{
    RUN(test_sign_extend);
    RUN(test_setters);
    RUN(test_median_removes_spike);
    RUN(test_decimation_averages);
    RUN(test_cal_compute);
    RUN(test_force_and_tare);
    RUN(test_invalid_cal_not_applied);
    RUN(test_overload_limit);
    RUN(test_health);
    RUN(test_capture);
    MU_DONE();
}
