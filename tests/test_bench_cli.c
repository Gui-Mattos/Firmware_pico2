#include "minunit.h"
#include "bench_cli.h"
#include "cal_cli.h"
#include "hal_log.h"
#include "hal_pulse_meter.h"
#include "hal_stepper.h"
#include "inputs_ctl.h"
#include "safety.h"
#include "machine_config.h"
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
static bool g_ena_level; static int g_ena_calls;
static int g_begin_calls, g_stop_calls, g_meter_resets; static bool g_begin_ok = true;
static pulse_stats_t g_stats; static int32_t g_pos; static uint32_t g_done_steps;
void hal_stepper_init(void) {}
void hal_stepper_set_enable(bool e) { (void)e; }
void hal_stepper_set_enable_level(bool l) { g_ena_level = l; g_ena_calls++; }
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

static safety_t g_sf; static inputs_ctl_t g_inp;

static void setup(cal_cli_t *c, load_cell_t *lc, cal_store_t *st, stepper_ctl_t *mv, bench_cli_t *b)
{
    safety_init(&g_sf); inputs_ctl_init(&g_inp);
    g_inp.safety.limit_min = g_inp.safety.limit_max = g_inp.safety.estop = false;
    lc_init(lc, 0); memset(st, 0, sizeof *st);
    cal_cli_init(c, lc, st);
    stepper_ctl_init(mv); bench_cli_init(b, mv, &g_sf, &g_inp, 0);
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

static void test_pos_shows_opening_when_referenced(void)
{
    cal_cli_t c; load_cell_t lc; cal_store_t st; stepper_ctl_t mv; bench_cli_t b; sequencer_t sq;
    setup(&c, &lc, &st, &mv, &b);
    seq_init(&sq, &mv, &g_sf); b.sq = &sq;
    g_pos = 500; send(&c, "pos"); CHECK(strstr(g_out, "posicao 500 passos") != 0);     /* nao referenciado: como antes */
    sq.referenced = true; sq.zero_steps = 1000;
    g_pos = 1000 - (int32_t)(REF_OPENING_MM - 100u) * (int32_t)STEPS_PER_MM;            /* 150 mm antes do sensor */
    send(&c, "pos"); CHECK(strstr(g_out, "abertura 100.000 mm") != 0);
    g_pos = 1000; send(&c, "pos"); CHECK(strstr(g_out, "abertura 250.000 mm") != 0);
    g_pos = 1000 + 1280; send(&c, "pos"); CHECK(strstr(g_out, "abertura 251.000 mm") != 0);
    g_pos = 1000 - (int32_t)(REF_OPENING_MM - 40u) * (int32_t)STEPS_PER_MM; send(&c, "pos"); CHECK(strstr(g_out, "abertura 40.000 mm") != 0);
}

static void test_jog_command(void)
{
    cal_cli_t c; load_cell_t lc; cal_store_t st; stepper_ctl_t mv; bench_cli_t b;
    setup(&c, &lc, &st, &mv, &b);
    CHECK_EQ(bench_cli_take_cmd(&b), CMD_NONE);
    send(&c, "jog + 60");
    CHECK_EQ(bench_cli_take_cmd(&b), CMD_JOG_POS); CHECK_EQ(bench_cli_take_cmd(&b), CMD_JOG_POS);   /* renova a cada ciclo */
    CHECK_EQ(bench_cli_jog_speed(&b), 6000u);
    send(&c, "jog - 2.5");
    CHECK_EQ(bench_cli_take_cmd(&b), CMD_JOG_NEG); CHECK_EQ(bench_cli_jog_speed(&b), 250u);
    send(&c, "ack"); CHECK_EQ(bench_cli_take_cmd(&b), CMD_ACK); CHECK_EQ(bench_cli_take_cmd(&b), CMD_JOG_NEG);
    bench_cli_jog_cancel(&b); CHECK_EQ(bench_cli_take_cmd(&b), CMD_NONE);
    send(&c, "jog + 60"); send(&c, "stop"); CHECK_EQ(bench_cli_take_cmd(&b), CMD_NONE);
    send(&c, "jog + 60"); send(&c, "jog 0"); CHECK_EQ(bench_cli_take_cmd(&b), CMD_NONE);
    send(&c, "jog * 60"); CHECK(strstr(g_out, "uso: jog") != 0); CHECK_EQ(bench_cli_take_cmd(&b), CMD_NONE);
    send(&c, "jog + 400hz"); CHECK(strstr(g_out, "uso: jog") != 0); CHECK_EQ(bench_cli_take_cmd(&b), CMD_NONE);
    send(&c, "jog + 60mm/min"); CHECK(strstr(g_out, "uso: jog") != 0); CHECK_EQ(bench_cli_take_cmd(&b), CMD_NONE);
    uint32_t x; CHECK(bench_parse_mmmin("120", &x) && x == 12000u); CHECK(bench_parse_mmmin("0.5", &x) && x == 50u);
    CHECK(!bench_parse_mmmin("", &x)); CHECK(!bench_parse_mmmin("5x", &x)); CHECK(!bench_parse_mmmin("-5", &x));
    send(&c, "jog +"); CHECK(strstr(g_out, "uso: jog") != 0);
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

static void test_safety_gating_and_in_ack(void)
{
    cal_cli_t c; load_cell_t lc; cal_store_t st; stepper_ctl_t mv; bench_cli_t b; setup(&c, &lc, &st, &mv, &b);
    /* limite maximo acionado: nao anda para + */
    g_inp.safety.limit_max = true; (void)safety_update(&g_sf, &g_inp.safety);
    send(&c, "mov 100 400hz");  CHECK(strstr(g_out, "bloqueado pela seguranca") != 0); CHECK_EQ(g_begin_calls, 0);
    send(&c, "in");             CHECK(strstr(g_out, "limite max 1") != 0); CHECK(strstr(g_out, "limite maximo") != 0);
    /* em FALHA: so o sentido que libera, a ate 60 mm/min (1280 Hz) */
    bench_cli_set_state(&b, ST_FAULT);
    send(&c, "mov -100 400hz"); CHECK(strstr(g_out, "mov: -100") != 0); CHECK_EQ(g_begin_calls, 1);
    stepper_ctl_stop(&mv);
    send(&c, "mov -100 2000hz"); CHECK(strstr(g_out, "em FALHA so ate 60 mm/min") != 0); CHECK_EQ(g_begin_calls, 1);
    send(&c, "mov -100 60mm/min"); CHECK(strstr(g_out, "mov: -100") != 0);
    stepper_ctl_stop(&mv);
    /* ack */
    CHECK_EQ(bench_cli_take_cmd(&b), CMD_NONE);
    send(&c, "ack"); CHECK(strstr(g_out, "reconhecimento pedido") != 0);
    CHECK_EQ(bench_cli_take_cmd(&b), CMD_ACK); CHECK_EQ(bench_cli_take_cmd(&b), CMD_NONE);
}

static void test_ena_command(void)
{
    cal_cli_t c; load_cell_t lc; cal_store_t st; stepper_ctl_t mv; bench_cli_t b; setup(&c, &lc, &st, &mv, &b);
    g_ena_calls = 0;
    send(&c, "ena 1"); CHECK_EQ(g_ena_calls, 1); CHECK(g_ena_level); CHECK(strstr(g_out, "ALTO") != 0);
    send(&c, "ena 0"); CHECK_EQ(g_ena_calls, 2); CHECK(!g_ena_level); CHECK(strstr(g_out, "BAIXO") != 0);
    send(&c, "ena 2"); CHECK_EQ(g_ena_calls, 2); CHECK(strstr(g_out, "uso: ena") != 0);
    send(&c, "ena");   CHECK_EQ(g_ena_calls, 2);
    send(&c, "mov 1000 400hz");
    send(&c, "ena 1"); CHECK_EQ(g_ena_calls, 2); CHECK(strstr(g_out, "motor em movimento") != 0);
}

static void test_unknown_still_help(void)
{
    cal_cli_t c; load_cell_t lc; cal_store_t st; stepper_ctl_t mv; bench_cli_t b; setup(&c, &lc, &st, &mv, &b);
    send(&c, "xyz"); CHECK(strstr(g_out, "comandos:") != 0);
    send(&c, "show"); CHECK(strstr(g_out, "celula:") != 0);
}

int main(void)
{
    RUN(test_parsers); RUN(test_mov_ok); RUN(test_mov_rejections); RUN(test_pos_and_meter); RUN(test_jog_command); RUN(test_pos_shows_opening_when_referenced); RUN(test_safety_gating_and_in_ack); RUN(test_ena_command); RUN(test_unknown_still_help);
    MU_DONE();
}
