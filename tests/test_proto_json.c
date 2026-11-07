#include "minunit.h"
#include "proto_json.h"
#include <string.h>

static proto_cmd_t parse(const char *s, bool *ok)
{
    proto_cmd_t c;
    *ok = proto_parse_line(s, &c);
    return c;
}

static void test_machine_commands(void)
{
    bool ok;
    proto_cmd_t c = parse("{\"t\":\"cmd\",\"id\":17,\"c\":\"clamp\"}", &ok);
    CHECK(ok);
    CHECK_EQ(c.kind, PK_MACHINE);
    CHECK_EQ(c.mcmd, CMD_CLAMP);
    CHECK_EQ(c.id, 17);
    CHECK(strcmp(c.name, "clamp") == 0);

    const struct { const char *n; machine_cmd_t m; } all[] = {
        { "ref", CMD_REF }, { "test", CMD_TEST }, { "abort", CMD_ABORT }, { "return", CMD_RETURN },
        { "ack", CMD_ACK }, { "open", CMD_OPEN_GRIPS }, { "goto", CMD_GOTO_GAP },
    };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        char line[64];
        snprintf(line, sizeof line, "{ \"c\" : \"%s\" , \"t\" : \"cmd\" }", all[i].n);
        c = parse(line, &ok);
        CHECK(ok);
        CHECK_EQ(c.mcmd, all[i].m);
        CHECK_EQ(c.id, 0);
    }
}

static void test_tare_command(void)
{
    bool ok;
    proto_cmd_t c = parse("{\"t\":\"cmd\",\"id\":9,\"c\":\"tare\"}", &ok);
    CHECK(ok);
    CHECK_EQ(c.kind, PK_TARE);
    CHECK_EQ(c.mcmd, CMD_NONE);
    CHECK_EQ(c.id, 9);
    CHECK(strcmp(c.name, "tare") == 0);
    c = parse("{\"t\":\"cmd\",\"c\":\"Tare\"}", &ok);   /* nome exato, sem variação de caixa */
    CHECK(!ok);
}

static void test_cal_commands(void)
{
    bool ok;
    proto_cmd_t c = parse("{\"t\":\"cmd\",\"id\":4,\"c\":\"cal\",\"line\":\"cal save\",\"ts\":1794000000}", &ok);
    CHECK(ok);
    CHECK_EQ(c.kind, PK_CAL);
    CHECK(strcmp(c.line, "cal save") == 0);
    CHECK_EQ(c.ts, 1794000000u);
    c = parse("{\"t\":\"cmd\",\"c\":\"cal\",\"line\":\"cal mass 20kg\"}", &ok);
    CHECK(ok); CHECK_EQ(c.ts, 0); CHECK(strcmp(c.line, "cal mass 20kg") == 0);
    c = parse("{\"t\":\"cmd\",\"c\":\"cal\",\"line\":\"mov 1000\"}", &ok);      /* bancada: recusado */
    CHECK(!ok); CHECK(strcmp(c.why, "comando_de_calibracao_invalido") == 0);
    c = parse("{\"t\":\"cmd\",\"c\":\"cal\"}", &ok);
    CHECK(!ok); CHECK(strcmp(c.why, "linha_invalida") == 0);
    c = parse("{\"t\":\"cmd\",\"c\":\"cal\",\"line\":\"cal span 1234567890123456789012345678901234\"}", &ok);
    CHECK(!ok); CHECK(strcmp(c.why, "linha_invalida") == 0);                 /* longa demais para o CLI */
    c = parse("{\"t\":\"cmd\",\"c\":\"cal\",\"line\":\"show\",\"ts\":-5}", &ok);
    CHECK(!ok);
    c = parse("{\"t\":\"cmd\",\"c\":\"cal_info\"}", &ok);
    CHECK(ok); CHECK_EQ(c.kind, PK_CAL_INFO);

    char b[PROTO_OUT_MAX];
    proto_cal_info_t ci = { .capacity_g = 36000, .sps = 80, .valid = true, .mass_g = 20000, .zero_raw = -33670,
                            .span_raw = -2147483647, .counts_per_kgf = 99999999.9f, .tare_n = -99999.9f,
                            .stored = true, .unsaved = true, .count = 4294967295u,
                            .ts = { 4294967295u, 4294967295u, 4294967295u }, .busy = "span", .prog = 65535,
                            .of = 65535, .mass_set = true, .mass_sel_g = 200000, .zero_ok = true };
    int n = proto_fmt_cal(b, sizeof b, &ci);
    CHECK(n > 0 && n < (int)PROTO_OUT_MAX);                               /* pior caso cabe */
    CHECK(strstr(b, "\"busy\":\"span\"") != NULL);
    CHECK(strstr(b, "\"ts\":[4294967295,4294967295,4294967295]") != NULL);
    ci.busy = NULL;
    n = proto_fmt_cal(b, sizeof b, &ci);
    CHECK(n > 0 && strstr(b, "\"busy\":null,") != NULL);
}

static void test_jog_gap_and_others(void)
{
    bool ok;
    proto_cmd_t c = parse("{\"t\":\"cmd\",\"id\":3,\"c\":\"jog\",\"dir\":-1,\"v\":60.5}", &ok);
    CHECK(ok);
    CHECK_EQ(c.kind, PK_JOG);
    CHECK_EQ(c.mcmd, CMD_JOG_NEG);
    CHECK_EQ(c.speed_x100, 6050);

    c = parse("{\"t\":\"cmd\",\"c\":\"jog\",\"dir\":1,\"v\":120}", &ok);
    CHECK(ok);
    CHECK_EQ(c.mcmd, CMD_JOG_POS);
    CHECK_EQ(c.speed_x100, 12000);

    c = parse("{\"t\":\"cmd\",\"c\":\"jog\",\"dir\":2,\"v\":60}", &ok);
    CHECK(!ok);
    CHECK(strcmp(c.why, "dir_invalido") == 0);
    c = parse("{\"t\":\"cmd\",\"c\":\"jog\",\"dir\":1}", &ok);
    CHECK(!ok);
    CHECK(strcmp(c.why, "velocidade_invalida") == 0);
    c = parse("{\"t\":\"cmd\",\"c\":\"jog\",\"dir\":1,\"v\":-5}", &ok);
    CHECK(!ok);

    c = parse("{\"t\":\"cmd\",\"c\":\"gap\",\"mm\":180}", &ok);
    CHECK(ok);
    CHECK_EQ(c.kind, PK_GAP);
    CHECK_EQ(c.gap_mm, 180);
    c = parse("{\"t\":\"cmd\",\"c\":\"gap\",\"mm\":180.5}", &ok);
    CHECK(!ok);
    CHECK(strcmp(c.why, "abertura_invalida") == 0);

    c = parse("{\"t\":\"cmd\",\"c\":\"jog_stop\"}", &ok);
    CHECK(ok);
    CHECK_EQ(c.kind, PK_JOG_STOP);
    c = parse("{\"t\":\"cmd\",\"c\":\"hello\"}", &ok);
    CHECK(ok);
    CHECK_EQ(c.kind, PK_HELLO);
    c = parse("{\"t\":\"cmd\",\"c\":\"status\"}", &ok);
    CHECK(ok);
    CHECK_EQ(c.kind, PK_STATUS);
    c = parse("{\"t\":\"hb\",\"id\":99}", &ok);
    CHECK(ok);
    CHECK_EQ(c.kind, PK_HB);
}

static void test_invalid_lines(void)
{
    bool ok;
    proto_cmd_t c = parse("{\"t\":\"cmd\",\"c\":\"explode\"}", &ok);
    CHECK(!ok);
    CHECK(strcmp(c.why, "comando_desconhecido") == 0);
    c = parse("{\"t\":\"xyz\"}", &ok);
    CHECK(!ok);
    CHECK(strcmp(c.why, "tipo_desconhecido") == 0);
    c = parse("{\"t\":\"cmd\",\"c\":\"ref\"} lixo", &ok);
    CHECK(!ok);
    c = parse("{\"t\":\"cmd\" \"c\":\"ref\"}", &ok);
    CHECK(!ok);
    c = parse("{\"t\":\"cmd\",\"c\":\"ref\",\"id\":1.5}", &ok);
    CHECK(!ok);
    CHECK(strcmp(c.why, "id_invalido") == 0);
    c = parse("{\"t\":\"cmd\",\"c\":\"ref\",\"id\":-1}", &ok);
    CHECK(!ok);
    c = parse("{\"t\":\"cmd\",\"c\":\"ref\",\"v\":1e3}", &ok);
    CHECK(!ok);
    c = parse("{\"t\":\"cmd\",\"c\":\"a\\\"b\"}", &ok);
    CHECK(!ok);
    c = parse("", &ok);
    CHECK(!ok);
    /* campos desconhecidos (texto longo, bool, null) são ignorados: compatibilidade com versões futuras */
    c = parse("{\"t\":\"cmd\",\"c\":\"ref\",\"operador\":\"Nome muito comprido para o buffer\",\"x\":true,\"y\":null}",
              &ok);
    CHECK(ok);
    CHECK_EQ(c.mcmd, CMD_REF);
}

static void feed(proto_t *p, const char *s, uint32_t now, char *passed, size_t n)
{
    size_t k = strlen(passed);
    for (; *s; s++) {
        if (!proto_rx_char(p, *s, now) && k + 1 < n) {
            passed[k++] = *s;
            passed[k] = '\0';
        }
    }
}

static void test_rx_routing(void)
{
    proto_t p;
    proto_init(&p);
    char passed[256] = "";
    feed(&p, "cal 1000\n{\"t\":\"cmd\",\"id\":1,\"c\":\"ref\"}\r\nst\n{\"t\":\"hb\"}\n", 100, passed, sizeof passed);
    CHECK(strcmp(passed, "cal 1000\nst\n") == 0);   /* o texto continua indo para o CLI; o \n do \r\n foi consumido */
    const proto_cmd_t *c = proto_peek(&p);
    CHECK(c != NULL);
    CHECK_EQ(c->mcmd, CMD_REF);
    CHECK_EQ(c->id, 1);
    proto_drop(&p);
    CHECK(proto_peek(&p) == NULL);   /* o hb não entra na fila */
    CHECK_EQ(p.lines_ok, 2);

    /* enlace: válido até 1 s depois da última linha boa */
    CHECK(proto_link_ok(&p, 100 + PROTO_LINK_TIMEOUT_MS));
    CHECK(!proto_link_ok(&p, 101 + PROTO_LINK_TIMEOUT_MS));

    /* linha longa demais: inválida, e a próxima volta ao normal */
    char longline[PROTO_LINE_MAX + 40];
    memset(longline, ' ', sizeof longline);
    longline[0] = '{';
    longline[sizeof longline - 2] = '\n';
    longline[sizeof longline - 1] = '\0';
    passed[0] = '\0';
    feed(&p, longline, 200, passed, sizeof passed);
    c = proto_peek(&p);
    CHECK(c != NULL && c->kind == PK_INVALID && strcmp(c->why, "linha_longa") == 0);
    proto_drop(&p);
    feed(&p, "{\"t\":\"cmd\",\"c\":\"abort\"}\n", 210, passed, sizeof passed);
    c = proto_peek(&p);
    CHECK(c != NULL && c->mcmd == CMD_ABORT);
    proto_drop(&p);
    CHECK_EQ(strlen(passed), 0);
}

static void test_queue_full(void)
{
    proto_t p;
    proto_init(&p);
    char passed[8] = "";
    for (unsigned i = 0; i < PROTO_QUEUE_LEN + 2u; i++) {
        feed(&p, "{\"t\":\"cmd\",\"c\":\"ref\"}\n", 1, passed, sizeof passed);
    }
    CHECK_EQ(p.count, PROTO_QUEUE_LEN);
    CHECK_EQ(p.dropped, 2);
}

static void test_formatting(void)
{
    char b[PROTO_OUT_MAX];
    proto_sample_t s = { .seq = 42, .t_us = 123456789ull, .has_force = true, .force_n = 12.3456f, .raw = -1234,
                         .has_x = false, .has_d = true, .d_mm = 1.25f };
    int n = proto_fmt_sample(b, sizeof b, &s);
    CHECK(n > 0);
    CHECK(strcmp(b, "{\"t\":\"s\",\"seq\":42,\"us\":123456789,\"f\":12.346,\"raw\":-1234,\"x\":null,\"d\":1.2500}") == 0);

    /* pior caso do "st": tudo preenchido, números grandes */
    proto_status_t st = { .ms = 4294967295u, .state = 8, .phase = "REF_GOTO_READY", .moving = true, .referenced = true,
                          .gap_mm = -12345.678f, .gap_set_mm = 250, .grips_closed = true, .in_ref = true, .in_lmin = true,
                          .in_lmax = true, .in_estop = true, .faults = 63, .lc_status = 4, .cal_ok = true,
                          .has_force = true, .force_n = -99999.999f, .tare_n = -99999.999f, .link = true, .tx_dropped = 4294967295u, .has_test_ms = true,
                          .test_ms = 4294967295u };
    n = proto_fmt_status(b, sizeof b, &st);
    CHECK(n > 0 && n < (int)PROTO_OUT_MAX);
    CHECK(strstr(b, "\"in\":{\"ref\":true,\"lmin\":true,\"lmax\":true,\"estop\":true}") != NULL);
    CHECK(strstr(b, "\"t_test\":4294967295}") != NULL);
    CHECK(strstr(b, "\"tare\":-100000.000,") != NULL);   /* float: -99999.999 arredonda */
    CHECK(strstr(b, "\"txdrop\":4294967295,") != NULL);
    st.referenced = false;
    st.has_test_ms = false;
    st.has_force = false;
    n = proto_fmt_status(b, sizeof b, &st);
    CHECK(n > 0);
    CHECK(strstr(b, "\"gap\":null") != NULL && strstr(b, "\"f\":null") != NULL && strstr(b, "\"t_test\":null") != NULL);
    st.cal_ok = false;   /* sem calibração a tara não tem valor em N */
    n = proto_fmt_status(b, sizeof b, &st);
    CHECK(n > 0 && strstr(b, "\"tare\":null") != NULL);

    n = proto_fmt_ack(b, sizeof b, 17, "clamp", false, RES_REJECTED_STATE, proto_result_why(RES_REJECTED_STATE));
    CHECK(n > 0);
    CHECK(strcmp(b, "{\"t\":\"ack\",\"id\":17,\"c\":\"clamp\",\"ok\":false,\"res\":1,\"why\":\"recusado_no_estado\"}") == 0);
    n = proto_fmt_ack(b, sizeof b, 2, "ref", true, RES_ACCEPTED, proto_result_why(RES_ACCEPTED));
    CHECK(strcmp(b, "{\"t\":\"ack\",\"id\":2,\"c\":\"ref\",\"ok\":true,\"res\":0,\"why\":null}") == 0);

    n = proto_fmt_state(b, sizeof b, 1000, 3, 4);
    CHECK(strcmp(b, "{\"t\":\"evt\",\"e\":\"state\",\"ms\":1000,\"from\":3,\"to\":4}") == 0);
    n = proto_fmt_fault(b, sizeof b, 5, "limite minimo", 1);
    CHECK(strcmp(b, "{\"t\":\"evt\",\"e\":\"fault\",\"ms\":5,\"code\":\"limite minimo\",\"bit\":1}") == 0);

    proto_result_t r = { .end = "ruptura", .fmax_n = 123.4567f, .x_fmax_mm = 2.5f, .x_drop_mm = 2.75f, .travel_mm = 3.0f,
                         .dur_ms = 9000, .gap_mm = 180 };
    n = proto_fmt_result(b, sizeof b, 99, &r);
    CHECK(strcmp(b, "{\"t\":\"res\",\"ms\":99,\"end\":\"ruptura\",\"fmax\":123.457,\"x_fmax\":2.5000,\"x_drop\":2.7500"
                    ",\"travel\":3.0000,\"dur_ms\":9000,\"gap\":180}") == 0);

    n = proto_fmt_hello(b, sizeof b, "v0.6.0", 36000, 80, 1280);
    CHECK(n > 0);
    CHECK(strstr(b, "\"proto\":1") != NULL && strstr(b, "\"fw\":\"v0.6.0\"") != NULL);

    char tiny[10];
    CHECK(proto_fmt_hello(tiny, sizeof tiny, "v0.6.0", 1, 1, 1) < 0);   /* não coube: erro, sem estourar */
}

int main(void)
{
    RUN(test_machine_commands);
    RUN(test_jog_gap_and_others);
    RUN(test_tare_command);
    RUN(test_cal_commands);
    RUN(test_invalid_lines);
    RUN(test_rx_routing);
    RUN(test_queue_full);
    RUN(test_formatting);
    MU_DONE();
}
