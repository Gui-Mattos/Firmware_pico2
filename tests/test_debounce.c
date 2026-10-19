#include "minunit.h"
#include "debounce.h"

static void test_filters_short_glitches(void)
{
    debounce_t d; deb_init(&d, 5, false);
    for (int i = 0; i < 4; i++) { CHECK(!deb_update(&d, true)); }      /* 4 ciclos: ainda nao muda */
    CHECK(!deb_update(&d, false));                                     /* glitch acaba: zera a contagem */
    for (int i = 0; i < 4; i++) { CHECK(!deb_update(&d, true)); }
    CHECK(deb_update(&d, true));                                       /* 5o ciclo seguido: muda */
}

static void test_exact_ticks_both_directions(void)
{
    debounce_t d; deb_init(&d, 3, true);
    CHECK(deb_update(&d, false)); CHECK(deb_update(&d, false)); CHECK(!deb_update(&d, false));
    CHECK(!deb_update(&d, true)); CHECK(!deb_update(&d, true)); CHECK(deb_update(&d, true));
}

static void test_zero_and_force(void)
{
    debounce_t d; deb_init(&d, 0, false);                              /* 0 vira 1: muda no primeiro ciclo */
    CHECK(deb_update(&d, true));
    deb_force(&d, false); CHECK(!d.state); CHECK_EQ(d.cnt, 0);
    deb_init(&d, 5, true); (void)deb_update(&d, false); deb_force(&d, true);
    for (int i = 0; i < 4; i++) { CHECK(deb_update(&d, false)); }      /* force zerou a contagem */
}

int main(void)
{
    RUN(test_filters_short_glitches); RUN(test_exact_ticks_both_directions); RUN(test_zero_and_force);
    MU_DONE();
}
