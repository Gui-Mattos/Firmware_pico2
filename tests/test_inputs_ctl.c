#include "minunit.h"
#include "inputs_ctl.h"
#include "machine_config.h"

static inputs_raw_t ok_levels(void)
{   /* tudo em estado normal: referencia solta (alto), limites e emergencia fechados (baixo) */
    inputs_raw_t r = { .ref = true, .limit_min = false, .limit_max = false, .estop = false };
    return r;
}

static void test_polarity(void)
{
    inputs_ctl_t c; inputs_ctl_init(&c);
    inputs_raw_t r = ok_levels();
    inputs_ctl_tick(&c, r);                                  /* primeira leitura e adotada na hora */
    CHECK(!c.ref); CHECK(!c.safety.limit_min); CHECK(!c.safety.limit_max); CHECK(!c.safety.estop);
    r.ref = false; for (uint32_t i = 0; i < IN_DEBOUNCE_REF_MS; i++) { inputs_ctl_tick(&c, r); }
    CHECK(c.ref);                                            /* botao apertado = nivel baixo = detectado */
}

static void test_boot_with_open_limit_is_fault(void)
{
    inputs_ctl_t c; inputs_ctl_init(&c);
    inputs_raw_t r = ok_levels(); r.limit_min = true;        /* fio rompido / chave aberta no boot */
    inputs_ctl_tick(&c, r);
    CHECK(c.safety.limit_min); CHECK(!c.safety.limit_max); CHECK(!c.safety.estop);
}

static void test_boot_all_closed_no_false_fault(void)
{
    inputs_ctl_t c; inputs_ctl_init(&c);
    inputs_ctl_tick(&c, ok_levels());
    CHECK(!c.safety.limit_min && !c.safety.limit_max && !c.safety.estop);
}

static void test_limit_timing(void)
{
    inputs_ctl_t c; inputs_ctl_init(&c); inputs_raw_t r = ok_levels(); inputs_ctl_tick(&c, r);
    r.limit_max = true;
    for (uint32_t i = 1; i < IN_DEBOUNCE_LIMIT_MS; i++) { inputs_ctl_tick(&c, r); CHECK(!c.safety.limit_max); }
    inputs_ctl_tick(&c, r); CHECK(c.safety.limit_max);       /* aciona no 5o ciclo */
    r.limit_max = false;
    for (uint32_t i = 1; i < IN_DEBOUNCE_LIMIT_MS; i++) { inputs_ctl_tick(&c, r); CHECK(c.safety.limit_max); }
    inputs_ctl_tick(&c, r); CHECK(!c.safety.limit_max);
}

static void test_estop_faster_than_limits(void)
{
    inputs_ctl_t c; inputs_ctl_init(&c); inputs_raw_t r = ok_levels(); inputs_ctl_tick(&c, r);
    r.estop = true; r.limit_min = true;
    for (uint32_t i = 0; i < IN_DEBOUNCE_ESTOP_MS; i++) { inputs_ctl_tick(&c, r); }
    CHECK(c.safety.estop); CHECK(!c.safety.limit_min);       /* 2 ms contra 5 ms */
}

static void test_independent_channels(void)
{
    inputs_ctl_t c; inputs_ctl_init(&c); inputs_raw_t r = ok_levels(); inputs_ctl_tick(&c, r);
    r.limit_min = true;
    for (int i = 0; i < 20; i++) { inputs_ctl_tick(&c, r); }
    CHECK(c.safety.limit_min); CHECK(!c.safety.limit_max); CHECK(!c.safety.estop); CHECK(!c.ref);
}

int main(void)
{
    RUN(test_polarity); RUN(test_boot_with_open_limit_is_fault); RUN(test_boot_all_closed_no_false_fault);
    RUN(test_limit_timing); RUN(test_estop_faster_than_limits); RUN(test_independent_channels);
    MU_DONE();
}
