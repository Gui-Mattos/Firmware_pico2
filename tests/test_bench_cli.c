#include "minunit.h"
#include "bench_cli.h"
#include "cal_cli.h"
#include "hal_log.h"
#include "hal_pulse_meter.h"
#include "hal_stepper.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char g_out[4096];
void hal_log(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    size_t n = strlen(g_out);
    vsnprintf(g_out + n, sizeof g_out - n, fmt, ap);
    va_end(ap);
}
bool hal_log_wait_connection(uint32_t t) { (void)t; return true; }
void hal_log_init(void) {}
int hal_log_getchar(void) { return -1; }

/* HAL falsos mínimos */
static int g_begin_calls, g_stop_calls, g_meter_resets; static bool g_begin_ok = true;
static pulse_stats_t g_stats; static int32_t g_pos; static uint32_t g_done_steps;
void hal_stepper_init(void) {}
void hal_stepper_set_enable(bool e) { (void)e; }
bool hal_stepper_begin(bool f) { (void)f; g_begin_calls++; return g_begin_ok; }
bool hal_stepper_push(uint32_t p) { (void)p; return true; }
uint32_t hal_stepper_free(void) { return 128; }
void hal_stepper_start(void) {}
void hal_stepper_stop_immediate(void) { g_stop_calls++; }
int32_t hal_stepper_position(void) { return g_pos; }
uint32_t hal_stepper_steps_done(void) { return g_done_steps; }
bool hal_stepper_stalled(void) { return false; }
bool hal_stepper_idle(void) { return false; }
void hal_pulse_meter_init(void) {}
void hal_pulse_meter_reset(void) { g_meter_resets++; }
void hal_pulse_meter_get(pulse_stats_t *o) { *o = g_stats; }

static void send(cal_cli_t *c, const char *s) { g_out[0] = 0; for (; *s; s++) { cal_cli_char(c, *s); } cal_cli_char(c, '\n'); }

static void setup(cal_cli_t *c, load_cell_t *lc, cal_store_t *st, stepper_ctl_t *mv, bench_cli_t *b)
{
    lc_init(lc, 0); memset(st, 0, sizeof *st);
    cal_cli_init(c, lc, st);
    stepper_ctl_init(mv); bench_cli_init(b, mv);
    cal_cli_set_ext(c, bench_cli_command, b);
    g_begin_calls = g_stop_calls = g_meter_resets = 0; g_begin_ok = true; g_pos = 0; g_done_steps = 0;
    memset(&g_stats, 0, sizeof g_stats);
}

static void test_parsers(void)
{
    int32_t v; bool hz; uint32_t x;
    CHECK(bench_parse_steps("1000", &v) && v == 1000);
    CHECK(bench_parse_steps("-250", &v) && v == -250);
    CHECK(!bench_parse_steps("12a", &v)); CHECK(!bench_parse_steps("", &v)); CHECK(!bench_parse_steps("-", &v));
    CHECK(!bench_parse_steps("99999999999", &v)); CHECK(!bench_parse_steps(0, &v));
    CHECK(bench_parse_speed("400hz", &hz, &x) && hz && x == 40000);
    CHECK(bench_parse_speed("20mm/min", &hz, &x) && !hz && x == 2000);
    CHECK(bench_parse_speed("0.5mm/min", &hz, &x) && !hz && x == 50);
    CHECK(bench_parse_speed("12.25hz", &hz, &x) && hz && x == 1225);
    CHECK(!bench_parse_speed("400", &hz, &x)); CHECK(!bench_parse_speed("hz", &hz, &x)); CHECK(!bench_parse_speed("400kHz", &hz, &x));
}

static void test_mov_ok(void)
{
    cal_cli_t c; load_cell_t lc; cal_store_t st; stepper_ctl_t mv; bench_cli_t b; setup(&c, &lc, &st, &mv, &b);
    send(&c, "mov 1000 400hz");
    CHECK(strstr(g_out, "mov: 1000 passos") != 0);
    CHECK_EQ(mv.state, MV_RUNNING); CHECK_EQ(g_begin_calls, 1); CHECK_EQ(g_meter_resets, 1);
    send(&c, "mov 10 400hz");                               /* ocupado */
    CHECK(strstr(g_out, "motor em movimento") != 0); CHECK_EQ(g_begin_calls, 1);
    send(&c, "stop");
    CHECK_EQ(g_stop_calls, 1); CHECK_EQ(mv.state, MV_STOPPED);
    send(&c, "mov -300 20mm/min 5000");
    CHECK(strstr(g_out, "mov: -300 passos") != 0); CHECK_EQ(mv.state, MV_RUNNING);
}

static void test_mov_rejections(void)
{
    cal_cli_t c; load_cell_t lc; cal_store_t st; stepper_ctl_t mv; bench_cli_t b; setup(&c, &lc, &st, &mv, &b);
    send(&c, "mov 1000 7000hz");   CHECK(strstr(g_out, "limite de bancada") != 0);
    send(&c, "mov 1000 1hz");      CHECK(strstr(g_out, "parametros invalidos") != 0);
    send(&c, "mov 1000 300mm/min"); CHECK(strstr(g_out, "limite de bancada") == 0);   /* 6400 Hz: permitido */
    CHECK_EQ(mv.state, MV_RUNNING); stepper_ctl_stop(&mv);
    send(&c, "mov abc 400hz");     CHECK(strstr(g_out, "bancada:") != 0);
    send(&c, "mov 100");           CHECK(strstr(g_out, "bancada:") != 0);
    send(&c, "mov 100 400hz 0");   CHECK(strstr(g_out, "bancada:") != 0);
    CHECK_EQ(g_begin_calls, 1);
    bench_cli_set_state(&b, ST_TEST);
    send(&c, "mov 100 400hz");     CHECK(strstr(g_out, "estado da maquina") != 0); CHECK_EQ(g_begin_calls, 1);
    bench_cli_set_state(&b, ST_READY);
    g_begin_ok = false;
    send(&c, "mov 100 400hz");     CHECK(strstr(g_out, "motor ocupado") != 0);
}

static void test_pos_and_meter(void)
{
    cal_cli_t c; load_cell_t lc; cal_store_t st; stepper_ctl_t mv; bench_cli_t b; setup(&c, &lc, &st, &mv, &b);
    g_pos = 123; send(&c, "pos"); CHECK(strstr(g_out, "posicao 123 passos") != 0);
    send(&c, "meter"); CHECK(strstr(g_out, "nenhum pulso") != 0);
    send(&c, "mov 1000 400hz");
    g_done_steps = 1000; mv.state = MV_DONE; bench_cli_tick(&b); CHECK(strstr(g_out, "concluido") != 0);
    g_stats.pulses = 1000; g_stats.high_min = 124; g_stats.high_max = 126; g_stats.high_sum = 125000;   /* ~5 us */
    g_stats.per_min = 58590; g_stats.per_max = 58600; g_stats.per_sum = 58595000ull;
    g_stats.t_first_us = 4000000000u;                              /* o intervalo atravessa o fim de 2^32 */
    g_stats.t_last_us = 4000000000u + 999u * 2343u + 750u;
    send(&c, "meter");
    CHECK(strstr(g_out, "contagem OK") != 0); CHECK(strstr(g_out, "largura 5 us +-0,4 OK") != 0);
    g_stats.high_max = 160;     /* 6,4 us */
    send(&c, "meter"); CHECK(strstr(g_out, "FORA") != 0);
    g_stats.high_max = 126; g_stats.pulses = 999;           /* o medidor perde o último pulso: aceito */
    send(&c, "meter"); CHECK(strstr(g_out, "contagem OK") != 0);
    g_stats.pulses = 990;
    send(&c, "meter"); CHECK(strstr(g_out, "DIFERENTE") != 0);
    g_stats.pulses = 1000; g_done_steps = 998;              /* IRQ contou menos que o planejado em movimento concluído */
    send(&c, "meter"); CHECK(strstr(g_out, "DIFERENTE") != 0);
}

static void test_unknown_still_help(void)
{
    cal_cli_t c; load_cell_t lc; cal_store_t st; stepper_ctl_t mv; bench_cli_t b; setup(&c, &lc, &st, &mv, &b);
    send(&c, "xyz"); CHECK(strstr(g_out, "comandos:") != 0);
    send(&c, "show"); CHECK(strstr(g_out, "celula:") != 0);
}

int main(void)
{
    RUN(test_parsers); RUN(test_mov_ok); RUN(test_mov_rejections); RUN(test_pos_and_meter); RUN(test_unknown_still_help);
    MU_DONE();
}
