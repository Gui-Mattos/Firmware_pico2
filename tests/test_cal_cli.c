#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "cal_cli.h"
#include "fake_flash.h"
#include "hal_log.h"
#include "machine_config.h"
#include "minunit.h"

/* hal_log falso: guarda a saída para os testes conferirem */
static char g_out[16384];
static size_t g_len;

void hal_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    if (g_len < sizeof g_out - 1) {
        g_len += (size_t)vsnprintf(&g_out[g_len], sizeof g_out - g_len, fmt, ap);
    }
    va_end(ap);
}
bool hal_log_wait_connection(uint32_t t) { (void)t; return true; }
void hal_log_init(void) {}

static void out_clear(void) { g_len = 0; g_out[0] = '\0'; }
static bool out_has(const char *s) { return strstr(g_out, s) != NULL; }

typedef struct {
    load_cell_t lc;
    cal_store_t store;
    cal_cli_t cli;
    fake_flash_t flash;
    hal_flash_ops_t ops;
    uint64_t t;
} rig_t;

static void rig_init(rig_t *r)
{
    ff_init(&r->flash, &r->ops);
    cal_store_init(&r->store, &r->ops);
    lc_init(&r->lc, 0);
    cal_cli_init(&r->cli, &r->lc, &r->store);
    cal_cli_set_state(&r->cli, ST_NOT_REF);
    r->t = 0;
    out_clear();
}

static void send(rig_t *r, const char *line)
{
    out_clear();
    for (const char *p = line; *p; p++) { cal_cli_char(&r->cli, *p); }
    cal_cli_char(&r->cli, '\n');
}

/* uma amostra do ADC: vai ao filtro e à captura, como no main */
static void sample(rig_t *r, int32_t v)
{
    lc_sample_t s;
    (void)lc_push(&r->lc, r->t, (uint32_t)v & 0xFFFFFFu, &s);
    cal_cli_on_raw(&r->cli, lc_sign_extend24((uint32_t)v & 0xFFFFFFu));
    r->t += 12500u;
}

static void feed(rig_t *r, int n, int32_t base, int32_t noise)
{
    for (int i = 0; i < n; i++) { sample(r, base + ((i & 1) ? noise : -noise)); }
}

static void test_parsing(void)
{
    rig_t r; rig_init(&r);
    send(&r, "cap 10kg");            CHECK_EQ(r.lc.capacity_g, 10000); CHECK(out_has("8.33 kgf"));
    send(&r, "CAP 36KG");            CHECK_EQ(r.lc.capacity_g, 36000);          /* maiúsculas valem */
    CHECK(out_has("30.00 kgf"));
    send(&r, "cap 10.5kg");          CHECK_EQ(r.lc.capacity_g, 10500);
    send(&r, "cap 2500g");           CHECK_EQ(r.lc.capacity_g, 2500);
    send(&r, "cap 36");              CHECK_EQ(r.lc.capacity_g, 2500); CHECK(out_has("uso:"));   /* sem unidade: recusa */
    send(&r, "cap 0.5kg");           CHECK_EQ(r.lc.capacity_g, 2500);           /* abaixo do mínimo */
    send(&r, "cap 500kg");           CHECK_EQ(r.lc.capacity_g, 2500);
    send(&r, "cap 1.2345kg");        CHECK_EQ(r.lc.capacity_g, 2500);           /* 4 casas */
    send(&r, "cap abc");             CHECK_EQ(r.lc.capacity_g, 2500);
    send(&r, "cap 1.5g");            CHECK_EQ(r.lc.capacity_g, 2500);           /* decimal em g não */
    send(&r, "cap");                 CHECK_EQ(r.lc.capacity_g, 2500);
    send(&r, "rate 40");             CHECK_EQ(lc_rate_sps(&r.lc), 40);
    send(&r, "rate 10");             CHECK_EQ(lc_rate_sps(&r.lc), 10);
    send(&r, "rate 7");              CHECK_EQ(lc_rate_sps(&r.lc), 10); CHECK(out_has("uso:"));
    send(&r, "rate 160");            CHECK_EQ(lc_rate_sps(&r.lc), 10);          /* o módulo é de 80 SPS */
    send(&r, "rate 0");              CHECK_EQ(lc_rate_sps(&r.lc), 10);
    send(&r, "rate 80");             CHECK_EQ(lc_rate_sps(&r.lc), 80);
    send(&r, "banana");              CHECK(out_has("comandos:"));
    send(&r, "cal");                 CHECK(out_has("comandos:"));
    send(&r, "");                    CHECK_EQ(g_len, 0);                        /* linha vazia: silêncio */
    send(&r, "show");                CHECK(out_has("NAO CALIBRADA")); CHECK(out_has("sobrecarga"));
}

static void test_line_edit(void)
{
    rig_t r; rig_init(&r);
    out_clear();
    for (const char *p = "cap 9xx"; *p; p++) { cal_cli_char(&r.cli, *p); }
    cal_cli_char(&r.cli, 0x7F); cal_cli_char(&r.cli, 0x08);                      /* apaga os dois x */
    for (const char *p = "kg\r"; *p; p++) { cal_cli_char(&r.cli, *p); }
    CHECK_EQ(r.lc.capacity_g, 9000);
    out_clear();
    for (int i = 0; i < 100; i++) { cal_cli_char(&r.cli, 'a'); }                  /* linha longa demais */
    cal_cli_char(&r.cli, '\n');
    CHECK(out_has("longa demais"));
    send(&r, "cap 8kg");             CHECK_EQ(r.lc.capacity_g, 8000);             /* e volta ao normal */
}

static void test_flow_requires_mass_first(void)
{
    rig_t r; rig_init(&r);
    feed(&r, 10, 1000, 2);
    send(&r, "cal span");            CHECK(out_has("capture antes o zero"));
    send(&r, "cap 10kg");
    send(&r, "cal mass 500g");       CHECK(out_has("entre 10%"));                 /* < 10% de 10 kg */
    send(&r, "cal mass 11kg");       CHECK(out_has("entre 10%"));
    send(&r, "cal mass 2");          CHECK(out_has("uso:"));
    CHECK(!r.cli.mass_set);
    send(&r, "cal mass 2kg");        CHECK(r.cli.mass_set); CHECK_EQ(r.cli.mass_g, 2000);
    send(&r, "cal span");            CHECK(out_has("capture antes o zero"));      /* falta o zero */
    send(&r, "cap 36kg");            CHECK(!r.cli.mass_set);                      /* mudar a capacidade descarta a massa */
}

/* v0.6.2: zero primeiro, a massa (força de referência lida no indicador) só logo antes do span */
static void test_zero_before_mass(void)
{
    rig_t r; rig_init(&r);
    send(&r, "cap 10kg");
    feed(&r, 5, 1000, 3);
    send(&r, "cal zero");            CHECK(out_has("capturando"));                /* sem massa definida: aceito */
    feed(&r, (int)CAL_CAPTURE_SAMPLES, 1000, 3);
    CHECK(r.cli.zero_done); CHECK(out_has("informe o valor"));
    send(&r, "cal span");            CHECK(out_has("informe antes a massa"));     /* zero ok, falta o valor */
    send(&r, "cal mass 2.153kg");    CHECK(r.cli.zero_done);                      /* não apaga o zero */
    CHECK(out_has("envie 'cal span'"));
    send(&r, "cal span");            CHECK(out_has("capturando"));
    feed(&r, (int)CAL_CAPTURE_SAMPLES, 1000 + 2153 * 430, 3);
    CHECK(out_has("calibrado"));
    CHECK_NEAR(r.lc.counts_per_kgf, 430000.0, 5.0);
    CHECK_EQ(r.lc.cal.cal_mass_g, 2153);
}

static void test_full_calibration_and_save(void)
{
    rig_t r; rig_init(&r);
    send(&r, "cap 10kg");
    send(&r, "rate 20");
    send(&r, "cal mass 2kg");
    feed(&r, 5, 1000, 3);                                                         /* HX711 respondendo */
    send(&r, "cal zero");
    CHECK(out_has("capturando"));
    feed(&r, (int)CAL_CAPTURE_SAMPLES, 1000, 3);
    CHECK(out_has("zero = 1000"));
    CHECK(r.cli.zero_done);
    send(&r, "cal span");
    feed(&r, (int)CAL_CAPTURE_SAMPLES, 861000, 3);
    CHECK(out_has("calibrado"));
    CHECK(lc_force_valid(&r.lc));
    CHECK_NEAR(r.lc.counts_per_kgf, 430000.0, 1.0);
    CHECK_NEAR(lc_raw_force_n(&r.lc, 431000), KGF_TO_N, 1e-3);                    /* 1 kgf */

    send(&r, "show");
    CHECK(out_has("massa 2000 g")); CHECK(out_has("taxa 20 SPS")); CHECK(out_has("capacidade 10000 g"));

    send(&r, "cal save");            CHECK(out_has("calibracao numero 1 gravada")); CHECK(out_has("sem data"));
    send(&r, "cal save");            CHECK(out_has("gravado na flash (contador 2)"));   /* nada novo: não conta */

    /* "reinicia": nova célula e nova CLI, carrega da flash */
    load_cell_t lc2; lc_init(&lc2, 0);
    cal_store_t st2; cal_store_init(&st2, &r.ops);
    cal_data_t d;
    CHECK_EQ(cal_store_load(&st2, &d), CAL_LOAD_OK);
    cal_cli_apply_data(&lc2, &d);
    CHECK_EQ(lc2.capacity_g, 10000); CHECK_EQ(lc2.decim, 4);
    CHECK(lc_force_valid(&lc2));
    CHECK_NEAR(lc_raw_force_n(&lc2, 861000), 2.0 * KGF_TO_N, 1e-3);

    send(&r, "cal erase");           CHECK(out_has("flash apagada")); CHECK(!lc_force_valid(&r.lc));
    cal_store_t st3; cal_store_init(&st3, &r.ops);
    CHECK_EQ(cal_store_load(&st3, &d), CAL_LOAD_EMPTY);
}

static void test_rejections(void)
{
    rig_t r; rig_init(&r);
    send(&r, "cap 10kg"); send(&r, "cal mass 2kg");
    feed(&r, 5, 1000, 3);
    /* zero instável */
    send(&r, "cal zero");
    feed(&r, (int)CAL_CAPTURE_SAMPLES, 1000, 3000);
    CHECK(out_has("instavel")); CHECK(!r.cli.zero_done);
    /* zero saturado */
    send(&r, "cal zero");
    for (int i = 0; i < (int)CAL_CAPTURE_SAMPLES; i++) { sample(&r, LC_RAW_MAX); }
    CHECK(out_has("SATURADA")); CHECK(!r.cli.zero_done);
    feed(&r, 3, 1000, 1);                                                          /* volta a ler normal */
    /* zero bom, span igual ao zero: "sem massa" */
    send(&r, "cal zero"); feed(&r, (int)CAL_CAPTURE_SAMPLES, 1000, 2); CHECK(r.cli.zero_done);
    send(&r, "cal span"); feed(&r, (int)CAL_CAPTURE_SAMPLES, 1500, 2);
    CHECK(out_has("pequena demais")); CHECK(!lc_force_valid(&r.lc));
    /* sinal invertido */
    send(&r, "cal span"); feed(&r, (int)CAL_CAPTURE_SAMPLES, -500000, 2);
    CHECK(out_has("sinal invertido")); CHECK(!lc_force_valid(&r.lc));
    /* e o caso bom depois dos ruins */
    send(&r, "cal span"); feed(&r, (int)CAL_CAPTURE_SAMPLES, 861000, 2);
    CHECK(out_has("calibrado")); CHECK(lc_force_valid(&r.lc));
}

static void test_state_gating(void)
{
    static const machine_state_t blocked[] = { ST_REFERENCING, ST_CLAMPING, ST_TEST, ST_RETURN };
    static const machine_state_t allowed[] = { ST_INIT, ST_NOT_REF, ST_READY, ST_DONE, ST_FAULT };
    rig_t r; rig_init(&r);
    feed(&r, 10, 1000, 2);
    for (size_t i = 0; i < sizeof blocked / sizeof blocked[0]; i++) {
        cal_cli_set_state(&r.cli, blocked[i]);
        send(&r, "tare");        CHECK(out_has("recusado")); CHECK_EQ(r.lc.tare_counts, 0);
        send(&r, "cal mass 20kg"); CHECK(out_has("recusado"));
        send(&r, "cal save");    CHECK(out_has("recusado")); CHECK_EQ(r.flash.erases, 0);
        send(&r, "cal erase");   CHECK(out_has("recusado")); CHECK_EQ(r.flash.erases, 0);
        send(&r, "show");        CHECK(out_has("celula:"));                        /* consulta sempre vale */
        send(&r, "cap 10kg");    CHECK_EQ(r.lc.capacity_g, 10000);                 /* só RAM: vale */
        send(&r, "cap 36kg");
    }
    for (size_t i = 0; i < sizeof allowed / sizeof allowed[0]; i++) {
        cal_cli_set_state(&r.cli, allowed[i]);
        send(&r, "tare");        CHECK(out_has("tara feita"));
    }
    /* a máquina sai do estado permitido no meio da captura: cancela */
    cal_cli_set_state(&r.cli, ST_READY);
    send(&r, "cap 10kg"); send(&r, "cal mass 2kg"); send(&r, "cal zero");
    feed(&r, 20, 1000, 2);
    cal_cli_set_state(&r.cli, ST_TEST);
    out_clear(); cal_cli_tick(&r.cli);
    CHECK(out_has("mudou de estado")); CHECK(!r.cli.cap.active);
}

static void test_module_lost_cancels_capture(void)
{
    rig_t r; rig_init(&r);
    send(&r, "cal zero");            CHECK(out_has("recusado"));                  /* sem massa */
    send(&r, "cap 10kg"); send(&r, "cal mass 2kg");
    send(&r, "cal zero");            CHECK(out_has("nao esta ok"));               /* nunca chegou amostra */
    feed(&r, 5, 1000, 1);
    send(&r, "cal zero");            CHECK(out_has("capturando"));
    feed(&r, 10, 1000, 1);
    (void)lc_check(&r.lc, r.t + 2000000u);                                       /* 2 s sem amostra */
    out_clear(); cal_cli_tick(&r.cli);
    CHECK(out_has("parou de responder")); CHECK(!r.cli.cap.active);
    send(&r, "cal abort");           CHECK(out_has("cancelada"));
}

static void test_flash_failure_reported(void)
{
    rig_t r; rig_init(&r);
    r.flash.fail_write_idx = 0; r.flash.write_partial_bytes = 10;
    send(&r, "cal save");            CHECK(out_has("ERRO ao gravar"));
    r.flash.fail_write_idx = -1;
    send(&r, "cal save");            CHECK(out_has("gravado na flash")); CHECK(out_has("SEM calibracao valida"));
}

static void test_apply_stored_data_is_revalidated(void)
{
    load_cell_t lc; lc_init(&lc, 0);
    cal_data_t d = { 10000u, 1u, true, 0u, 0, 500000 };                           /* massa 0: absurdo com CRC certo */
    cal_cli_apply_data(&lc, &d);
    CHECK(!lc_force_valid(&lc));
    d.cal_mass_g = 2000u; d.span_raw = -10;                                       /* span negativo */
    cal_cli_apply_data(&lc, &d);
    CHECK(!lc_force_valid(&lc));
    d.span_raw = 860000; d.capacity_g = 5u; d.decim = 3u;                         /* capacidade e decimação inválidas: padrão */
    cal_cli_apply_data(&lc, &d);
    CHECK_EQ(lc.capacity_g, LC_CAPACITY_DEFAULT_G); CHECK_EQ(lc.decim, 1);
    CHECK(!lc_force_valid(&lc));                                                  /* 2 kg de 36 kg: ok. mas span 860000 vale */
}

/* v0.6.2: contador de calibrações, data enviada pela GUI e linha vinda do JSON */
static void calibrate(rig_t *r, int32_t span)
{
    cal_cli_exec(&r->cli, "cal mass 2kg");
    feed(r, 5, 1000, 3);
    cal_cli_exec(&r->cli, "CAL ZERO");                 /* maiúsculas viram minúsculas, como no terminal */
    feed(r, (int)CAL_CAPTURE_SAMPLES, 1000, 3);
    cal_cli_exec(&r->cli, "cal span");
    feed(r, (int)CAL_CAPTURE_SAMPLES, span, 3);
}

static void test_counter_dates_and_exec(void)
{
    rig_t r; rig_init(&r);
    CHECK(cal_cli_exec(&r.cli, "cap 10kg"));
    CHECK(!cal_cli_exec(&r.cli, "mov 100"));            /* comando de bancada: nunca pela GUI */
    CHECK(!cal_cli_exec(&r.cli, "capx"));
    CHECK(!cal_cli_exec(&r.cli, ""));
    CHECK(cal_cli_line_allowed("  cal zero"));
    CHECK(cal_cli_line_allowed("show"));
    CHECK(!cal_cli_line_allowed("help"));

    calibrate(&r, 861000);
    CHECK(r.cli.cal_new);
    out_clear(); cal_cli_exec(&r.cli, "show"); CHECK(out_has("NAO gravada"));
    cal_cli_set_save_time(&r.cli, 1794000000u);
    cal_cli_exec(&r.cli, "cal save");
    CHECK(out_has("calibracao numero 1 gravada")); CHECK(!out_has("sem data"));
    CHECK(!r.cli.cal_new);
    CHECK_EQ(r.store.cur.cal_count, 1); CHECK_EQ(r.store.cur.cal_ts[0], 1794000000u);

    /* gravar de novo sem calibrar: não conta e não muda as datas; a data enviada vale uma vez só */
    cal_cli_set_save_time(&r.cli, 1794000500u);
    cal_cli_exec(&r.cli, "rate 40");
    cal_cli_exec(&r.cli, "cal save");
    CHECK_EQ(r.store.cur.cal_count, 1); CHECK_EQ(r.store.cur.cal_ts[0], 1794000000u);
    CHECK_EQ(r.cli.save_ts, 0);

    calibrate(&r, 862000);
    cal_cli_set_save_time(&r.cli, 1794100000u);
    cal_cli_exec(&r.cli, "cal save");
    calibrate(&r, 863000);
    cal_cli_set_save_time(&r.cli, 1794200000u);
    cal_cli_exec(&r.cli, "cal save");
    calibrate(&r, 864000);
    cal_cli_set_save_time(&r.cli, 1794300000u);
    cal_cli_exec(&r.cli, "cal save");
    CHECK_EQ(r.store.cur.cal_count, 4);
    CHECK_EQ(r.store.cur.cal_ts[0], 1794300000u); CHECK_EQ(r.store.cur.cal_ts[2], 1794100000u);

    /* a abertura gravada não mexe no histórico e vice-versa */
    cal_data_t base; cal_cli_data_from_lc(&r.lc, &base);
    CHECK(cal_store_save_gap(&r.store, 180u, &base));
    cal_store_t st2; cal_store_init(&st2, &r.ops); cal_data_t d;
    CHECK_EQ(cal_store_load(&st2, &d), CAL_LOAD_OK);
    CHECK_EQ(d.cal_count, 4); CHECK_EQ(d.gap_mm, 180); CHECK_EQ(d.cal_ts[1], 1794200000u);
    calibrate(&r, 865000);
    cal_cli_exec(&r.cli, "cal save");                  /* pelo terminal, sem data */
    CHECK_EQ(r.store.cur.cal_count, 5); CHECK_EQ(r.store.cur.cal_ts[0], 0); CHECK_EQ(r.store.cur.gap_mm, 180);

    /* calibração recusada (span negativo) não deixa "nova" pendente */
    cal_cli_exec(&r.cli, "cal mass 2kg");
    feed(&r, 5, 1000, 3);
    cal_cli_exec(&r.cli, "cal zero"); feed(&r, (int)CAL_CAPTURE_SAMPLES, 1000, 3);
    cal_cli_exec(&r.cli, "cal span"); feed(&r, (int)CAL_CAPTURE_SAMPLES, -500000, 3);
    CHECK(!r.cli.cal_new);
}

int main(void)
{
    RUN(test_parsing);
    RUN(test_line_edit);
    RUN(test_flow_requires_mass_first);
    RUN(test_full_calibration_and_save);
    RUN(test_rejections);
    RUN(test_state_gating);
    RUN(test_module_lost_cancels_capture);
    RUN(test_flash_failure_reported);
    RUN(test_apply_stored_data_is_revalidated);
    RUN(test_counter_dates_and_exec);
    RUN(test_zero_before_mass);
    MU_DONE();
}
