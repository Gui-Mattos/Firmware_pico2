#include "minunit.h"
#include "safety.h"
#include "machine_config.h"

static safety_inputs_t none(void) { safety_inputs_t i = { false, false, false, false, false }; return i; }

static void test_no_fault_by_default(void)
{
    safety_t s; safety_init(&s); safety_inputs_t i = none();
    CHECK_EQ(safety_update(&s, &i), 0); CHECK(!safety_critical(&s));
    CHECK(safety_jog_allowed(&s, true)); CHECK(safety_jog_allowed(&s, false));
}

static void test_each_input_latches_and_reports_once(void)
{
    const uint32_t bits[3] = { SAFE_F_LIMIT_MIN, SAFE_F_LIMIT_MAX, SAFE_F_ESTOP };
    for (int k = 0; k < 3; k++) {
        safety_t s; safety_init(&s); safety_inputs_t i = none();
        if (k == 0) { i.limit_min = true; } else if (k == 1) { i.limit_max = true; } else { i.estop = true; }
        CHECK_EQ(safety_update(&s, &i), bits[k]);
        CHECK_EQ(safety_update(&s, &i), 0);                     /* ja travada: nao repete o aviso */
        CHECK(safety_critical(&s));
        i = none();
        CHECK_EQ(safety_update(&s, &i), 0);
        CHECK(safety_critical(&s));                             /* continua travada depois que a causa some */
        CHECK(safety_try_ack(&s, &i)); CHECK(!safety_critical(&s));
    }
}

static void test_ack_refused_while_cause_present(void)
{
    safety_t s; safety_init(&s); safety_inputs_t i = none(); i.limit_max = true;
    (void)safety_update(&s, &i);
    CHECK(!safety_try_ack(&s, &i)); CHECK(safety_critical(&s));
    i.limit_max = false;
    CHECK(safety_try_ack(&s, &i)); CHECK_EQ(s.latched, 0);
}

static void test_underflow_is_an_event(void)
{
    safety_t s; safety_init(&s); safety_inputs_t i = none(); i.underflow = true;
    CHECK_EQ(safety_update(&s, &i), SAFE_F_UNDERFLOW); CHECK(safety_critical(&s));
    i.underflow = false;
    CHECK(safety_try_ack(&s, &i));                              /* nao ha causa persistente */
    safety_t t; safety_init(&t); i.underflow = true; (void)safety_update(&t, &i);
    CHECK(safety_jog_allowed(&t, true) && safety_jog_allowed(&t, false));
}

static void test_overload_needs_consecutive_samples(void)
{
    safety_t s; safety_init(&s); safety_inputs_t i = none();
    const float lim = 100.0f;
    safety_force_sample(&s, 150.0f, lim); CHECK_EQ(safety_update(&s, &i), 0);          /* 1 amostra: nao */
    safety_force_sample(&s, 50.0f, lim);  safety_force_sample(&s, 150.0f, lim);          /* quebrou a sequencia */
    CHECK_EQ(safety_update(&s, &i), 0);
    safety_force_sample(&s, 100.0f, lim);                                                 /* exatamente no limite conta */
    CHECK_EQ(OVERLOAD_SAMPLES, 2);
    CHECK_EQ(safety_update(&s, &i), SAFE_F_OVERLOAD);
    CHECK(!safety_try_ack(&s, &i));                                                       /* causa presente */
    safety_force_sample(&s, 10.0f, lim);
    CHECK(safety_try_ack(&s, &i));
    safety_t d; safety_init(&d);                                                          /* limite <= 0: desligada */
    for (int k = 0; k < 10; k++) { safety_force_sample(&d, 1e9f, 0.0f); }
    CHECK_EQ(safety_update(&d, &i), 0);
}

static void test_jog_rules(void)
{
    safety_t s; safety_init(&s); safety_inputs_t i = none();
    /* limite max acionado agora: nao vai para + ; em falha libera so o - */
    i.limit_max = true; (void)safety_update(&s, &i);
    CHECK(!safety_jog_allowed(&s, true)); CHECK(safety_jog_allowed(&s, false));
    i.limit_max = false; (void)safety_update(&s, &i);                       /* limite solto, ainda travada */
    CHECK(!safety_jog_allowed(&s, true)); CHECK(safety_jog_allowed(&s, false));
    CHECK(safety_try_ack(&s, &i)); CHECK(safety_jog_allowed(&s, true));
    /* limite min: o contrario */
    i.limit_min = true; (void)safety_update(&s, &i);
    CHECK(safety_jog_allowed(&s, true)); CHECK(!safety_jog_allowed(&s, false));
    /* os dois: sem JOG */
    i.limit_max = true; (void)safety_update(&s, &i);
    CHECK(!safety_jog_allowed(&s, true)); CHECK(!safety_jog_allowed(&s, false));
    /* emergencia: sem JOG nenhum */
    safety_t e; safety_init(&e); i = none(); i.estop = true; (void)safety_update(&e, &i);
    CHECK(!safety_jog_allowed(&e, true)); CHECK(!safety_jog_allowed(&e, false));
    i.estop = false; (void)safety_update(&e, &i);                           /* mesmo solta, travada: sem JOG */
    CHECK(!safety_jog_allowed(&e, true)); CHECK(!safety_jog_allowed(&e, false));
}

static void test_overload_jog_only_relieves(void)
{
    safety_t s; safety_init(&s); safety_inputs_t i = none();
    safety_force_sample(&s, 200.0f, 100.0f); safety_force_sample(&s, 200.0f, 100.0f);
    (void)safety_update(&s, &i);
    CHECK_EQ(s.latched, SAFE_F_OVERLOAD);
    const bool relief_forward = (DIR_POSITIVE_INCREASES_FORCE == 0);
    CHECK(safety_jog_allowed(&s, relief_forward)); CHECK(!safety_jog_allowed(&s, !relief_forward));
    /* sobrecarga junto com limite: vale a interseccao das regras */
    safety_t m; safety_init(&m); i = none(); i.limit_max = true;
    safety_force_sample(&m, 200.0f, 100.0f); safety_force_sample(&m, 200.0f, 100.0f);
    (void)safety_update(&m, &i);
    CHECK(!safety_jog_allowed(&m, true)); CHECK(safety_jog_allowed(&m, false) == (DIR_POSITIVE_INCREASES_FORCE != 0));
}

static void test_fault_names(void)
{
    const uint32_t b[6] = { SAFE_F_LIMIT_MIN, SAFE_F_LIMIT_MAX, SAFE_F_ESTOP, SAFE_F_OVERLOAD, SAFE_F_UNDERFLOW, SAFE_F_NO_SAMPLE };
    for (int k = 0; k < 6; k++) { CHECK(safety_fault_name(b[k])[0] != '?'); }
    CHECK(safety_fault_name(1u << 9)[0] == '?');
}

int main(void)
{
    RUN(test_no_fault_by_default); RUN(test_each_input_latches_and_reports_once); RUN(test_ack_refused_while_cause_present);
    RUN(test_underflow_is_an_event); RUN(test_overload_needs_consecutive_samples); RUN(test_jog_rules);
    RUN(test_overload_jog_only_relieves); RUN(test_fault_names);
    MU_DONE();
}
