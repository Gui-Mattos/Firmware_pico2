#include "proto_json.h"
#include "cal_cli.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "machine_config.h"

enum { M_START = 0, M_JSON, M_TEXT };

void proto_init(proto_t *p)
{
    memset(p, 0, sizeof *p);
}

static void queue_push(proto_t *p, const proto_cmd_t *c)
{
    if (p->count >= PROTO_QUEUE_LEN) {
        p->dropped++;
        return;
    }
    const uint8_t tail = (uint8_t)((p->head + p->count) % PROTO_QUEUE_LEN);
    p->q[tail] = *c;
    p->count++;
}

const proto_cmd_t *proto_peek(const proto_t *p)
{
    return (p->count == 0u) ? NULL : &p->q[p->head];
}

void proto_drop(proto_t *p)
{
    if (p->count == 0u) {
        return;
    }
    p->head = (uint8_t)((p->head + 1u) % PROTO_QUEUE_LEN);
    p->count--;
}

bool proto_link_ok(const proto_t *p, uint32_t now_ms)
{
    return p->ever_rx && (uint32_t)(now_ms - p->last_rx_ms) <= PROTO_LINK_TIMEOUT_MS;
}

/* Fim de linha: '\n' ou '\r'. Depois de uma linha JSON, o '\n' de um "\r\n" também é consumido aqui. */
bool proto_rx_char(proto_t *p, char ch, uint32_t now_ms)
{
    const bool eol = (ch == '\n' || ch == '\r');
    if (p->after_json) {
        p->after_json = false;
        if (ch == '\n') {
            return true;
        }
    }
    switch (p->mode) {
    case M_START:
        if (ch == '{') {
            p->mode = M_JSON;
            p->len = 0u;
            p->overflow = false;
            p->buf[p->len++] = ch;
            return true;
        }
        if (eol) {
            return false;
        }
        p->mode = M_TEXT;
        return false;

    case M_JSON:
        if (eol) {
            p->buf[p->len] = '\0';
            proto_cmd_t c;
            if (p->overflow) {
                c = (proto_cmd_t){ .kind = PK_INVALID, .name = "?", .why = "linha_longa" };
            } else {
                (void)proto_parse_line(p->buf, &c);
            }
            if (c.kind == PK_INVALID) {
                p->lines_bad++;
            } else {
                p->lines_ok++;
                p->ever_rx = true;
                p->last_rx_ms = now_ms;
            }
            if (c.kind != PK_HB) {
                queue_push(p, &c);
            }
            p->mode = M_START;
            p->after_json = (ch == '\r');
            return true;
        }
        if (p->len < PROTO_LINE_MAX - 1u) {
            p->buf[p->len++] = ch;
        } else {
            p->overflow = true;
        }
        return true;

    default:
        if (eol) {
            p->mode = M_START;
        }
        return false;
    }
}

/* ---------------- análise de UMA linha JSON (objeto plano) ---------------- */

static void copy_trunc(char *dst, size_t n, const char *src)
{
    size_t i = 0u;
    while (src[i] != '\0' && i + 1u < n) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void skip_ws(const char **s)
{
    while (**s == ' ' || **s == '\t') {
        (*s)++;
    }
}

/* Cadeia sem escapes (o v1 não precisa deles). Copia até n-1 caracteres; o resto é descartado. */
static bool parse_str(const char **s, char *out, size_t n)
{
    if (**s != '"') {
        return false;
    }
    (*s)++;
    size_t i = 0u;
    while (**s != '\0' && **s != '"') {
        if (**s == '\\') {
            return false;
        }
        if (i + 1u < n) {
            out[i++] = **s;
        }
        (*s)++;
    }
    if (**s != '"') {
        return false;
    }
    (*s)++;
    out[i] = '\0';
    return true;
}

/* Número decimal simples, em milésimos: "-12.5" -> -12500. Sem expoente; casas além da terceira são ignoradas. */
static bool parse_num(const char **s, int64_t *x1000)
{
    bool neg = false;
    if (**s == '-') {
        neg = true;
        (*s)++;
    }
    if (**s < '0' || **s > '9') {
        return false;
    }
    int64_t ip = 0;
    int digits = 0;
    while (**s >= '0' && **s <= '9') {
        if (++digits > 10) {
            return false;
        }
        ip = ip * 10 + (int64_t)(**s - '0');
        (*s)++;
    }
    int64_t frac = 0;
    int fd = 0;
    if (**s == '.') {
        (*s)++;
        if (**s < '0' || **s > '9') {
            return false;
        }
        while (**s >= '0' && **s <= '9') {
            if (fd < 3) {
                frac = frac * 10 + (int64_t)(**s - '0');
                fd++;
            }
            (*s)++;
        }
    }
    while (fd < 3) {
        frac *= 10;
        fd++;
    }
    if (**s == 'e' || **s == 'E') {
        return false;
    }
    const int64_t v = ip * 1000 + frac;
    *x1000 = neg ? -v : v;
    return true;
}

typedef struct {
    const char   *name;
    proto_kind_t  kind;
    machine_cmd_t cmd;
} cmd_entry_t;

static const cmd_entry_t k_cmds[] = {
    { "ref",      PK_MACHINE,  CMD_REF },
    { "clamp",    PK_MACHINE,  CMD_CLAMP },
    { "test",     PK_MACHINE,  CMD_TEST },
    { "abort",    PK_MACHINE,  CMD_ABORT },
    { "return",   PK_MACHINE,  CMD_RETURN },
    { "ack",      PK_MACHINE,  CMD_ACK },
    { "open",     PK_MACHINE,  CMD_OPEN_GRIPS },
    { "goto",     PK_MACHINE,  CMD_GOTO_GAP },
    { "jog",      PK_JOG,      CMD_NONE },
    { "jog_stop", PK_JOG_STOP, CMD_NONE },
    { "gap",      PK_GAP,      CMD_NONE },
    { "hello",    PK_HELLO,    CMD_NONE },
    { "status",   PK_STATUS,   CMD_NONE },
    { "tare",     PK_TARE,     CMD_NONE },
    { "cal",      PK_CAL,      CMD_NONE },
    { "cal_info", PK_CAL_INFO, CMD_NONE },
};

static bool invalid(proto_cmd_t *out, const char *why)
{
    out->kind = PK_INVALID;
    out->why = why;
    return false;
}

bool proto_parse_line(const char *line, proto_cmd_t *out)
{
    *out = (proto_cmd_t){ .kind = PK_INVALID, .name = "?", .why = "json_invalido" };
    char t[8] = "";
    char c[12] = "";
    char cal_line[PROTO_CAL_LINE_MAX] = "";
    bool has_id = false, has_dir = false, has_v = false, has_mm = false, has_line = false, line_long = false;
    int64_t id = 0, dir = 0, v = 0, mm = 0, ts = 0;

    const char *s = line;
    skip_ws(&s);
    if (*s != '{') {
        return false;
    }
    s++;
    skip_ws(&s);
    if (*s == '}') {
        s++;
    } else {
        for (;;) {
            char key[12];
            skip_ws(&s);
            if (!parse_str(&s, key, sizeof key)) {
                return false;
            }
            skip_ws(&s);
            if (*s != ':') {
                return false;
            }
            s++;
            skip_ws(&s);
            if (*s == '"') {
                char val[PROTO_CAL_LINE_MAX + 8u];
                if (!parse_str(&s, val, sizeof val)) {
                    return false;
                }
                if (strcmp(key, "line") == 0) {
                    has_line = true;
                    line_long = strlen(val) >= sizeof cal_line;
                    copy_trunc(cal_line, sizeof cal_line, val);
                } else if (strcmp(key, "t") == 0) {
                    copy_trunc(t, sizeof t, val);
                } else if (strcmp(key, "c") == 0) {
                    copy_trunc(c, sizeof c, val);
                }
            } else if (strncmp(s, "true", 4) == 0) {
                s += 4;
            } else if (strncmp(s, "false", 5) == 0) {
                s += 5;
            } else if (strncmp(s, "null", 4) == 0) {
                s += 4;
            } else {
                int64_t x;
                if (!parse_num(&s, &x)) {
                    return false;
                }
                if (strcmp(key, "id") == 0) {
                    id = x;
                    has_id = true;
                } else if (strcmp(key, "dir") == 0) {
                    dir = x;
                    has_dir = true;
                } else if (strcmp(key, "v") == 0) {
                    v = x;
                    has_v = true;
                } else if (strcmp(key, "mm") == 0) {
                    mm = x;
                    has_mm = true;
                } else if (strcmp(key, "ts") == 0) {
                    ts = x;
                }
            }
            skip_ws(&s);
            if (*s == ',') {
                s++;
                continue;
            }
            if (*s == '}') {
                s++;
                break;
            }
            return false;
        }
    }
    skip_ws(&s);
    if (*s != '\0') {
        return false;
    }

    if (has_id) {
        if (id < 0 || (id % 1000) != 0 || id / 1000 > (int64_t)UINT32_MAX) {
            return invalid(out, "id_invalido");
        }
        out->id = (uint32_t)(id / 1000);
    }

    if (strcmp(t, "hb") == 0) {
        out->kind = PK_HB;
        out->name = "hb";
        out->why = NULL;
        return true;
    }
    if (strcmp(t, "cmd") != 0) {
        return invalid(out, "tipo_desconhecido");
    }

    const cmd_entry_t *e = NULL;
    for (size_t i = 0u; i < sizeof k_cmds / sizeof k_cmds[0]; i++) {
        if (strcmp(c, k_cmds[i].name) == 0) {
            e = &k_cmds[i];
            break;
        }
    }
    if (e == NULL) {
        return invalid(out, "comando_desconhecido");
    }
    out->name = e->name;
    out->mcmd = e->cmd;

    if (e->kind == PK_JOG) {
        if (!has_dir || (dir != 1000 && dir != -1000)) {
            return invalid(out, "dir_invalido");
        }
        if (!has_v || v <= 0 || v / 10 > (int64_t)PROTO_JOG_MAX_X100) {
            return invalid(out, "velocidade_invalida");
        }
        out->mcmd = (dir > 0) ? CMD_JOG_POS : CMD_JOG_NEG;
        out->speed_x100 = (uint32_t)(v / 10);
    } else if (e->kind == PK_CAL) {
        if (!has_line || cal_line[0] == '\0' || line_long) {
            return invalid(out, "linha_invalida");
        }
        if (!cal_cli_line_allowed(cal_line)) {
            return invalid(out, "comando_de_calibracao_invalido");
        }
        if (ts < 0 || (ts % 1000) != 0 || ts / 1000 > (int64_t)UINT32_MAX) {
            return invalid(out, "data_invalida");
        }
        copy_trunc(out->line, sizeof out->line, cal_line);
        out->ts = (uint32_t)(ts / 1000);
    } else if (e->kind == PK_GAP) {
        if (!has_mm || mm <= 0 || (mm % 1000) != 0 || mm / 1000 > 10000) {
            return invalid(out, "abertura_invalida");
        }
        out->gap_mm = (uint32_t)(mm / 1000);
    }
    out->kind = e->kind;
    out->why = NULL;
    return true;
}

/* ---------------- montagem das linhas enviadas ---------------- */

static int done(int r, size_t n)
{
    return (r < 0 || (size_t)r >= n) ? -1 : r;
}

/* número com casas fixas ou "null" */
static const char *fnum(char *tmp, size_t n, bool has, float v, int prec)
{
    if (!has || v != v) {   /* v != v: NaN */
        snprintf(tmp, n, "null");
    } else {
        snprintf(tmp, n, "%.*f", prec, (double)v);
    }
    return tmp;
}

static const char *jbool(bool b)
{
    return b ? "true" : "false";
}

int proto_fmt_hello(char *b, size_t n, const char *fw, uint32_t capacity_g, uint32_t sps, uint32_t steps_per_mm)
{
    const int r = snprintf(b, n,
                           "{\"t\":\"hello\",\"proto\":%u,\"dev\":\"tracao-fw\",\"fw\":\"%s\",\"cap_g\":%" PRIu32
                           ",\"sps\":%" PRIu32 ",\"steps_mm\":%" PRIu32 ",\"ref_open_mm\":%u,\"gap_min\":%u,\"gap_max\":%u}",
                           (unsigned)PROTO_VERSION, fw, capacity_g, sps, steps_per_mm, (unsigned)REF_OPENING_MM,
                           (unsigned)GAP_MIN_MM, (unsigned)GAP_MAX_MM);
    return done(r, n);
}

int proto_fmt_sample(char *b, size_t n, const proto_sample_t *s)
{
    char f[24], x[24], d[24];
    const int r = snprintf(b, n,
                           "{\"t\":\"s\",\"seq\":%" PRIu32 ",\"us\":%" PRIu64 ",\"f\":%s,\"raw\":%" PRId32 ",\"x\":%s,\"d\":%s}",
                           s->seq, s->t_us, fnum(f, sizeof f, s->has_force, s->force_n, 3), s->raw,
                           fnum(x, sizeof x, s->has_x, s->x_mm, 4), fnum(d, sizeof d, s->has_d, s->d_mm, 4));
    return done(r, n);
}

int proto_fmt_status(char *b, size_t n, const proto_status_t *s)
{
    char gap[24], f[24], tr[24], tt[16];
    if (s->has_test_ms) {
        snprintf(tt, sizeof tt, "%" PRIu32, s->test_ms);
    } else {
        snprintf(tt, sizeof tt, "null");
    }
    const int r = snprintf(
        b, n,
        "{\"t\":\"st\",\"ms\":%" PRIu32 ",\"state\":%u,\"phase\":\"%s\",\"mv\":%s,\"ref\":%s,\"gap\":%s,\"gap_set\":%" PRIu32
        ",\"grips\":%s,\"in\":{\"ref\":%s,\"lmin\":%s,\"lmax\":%s,\"estop\":%s},\"flt\":%" PRIu32
        ",\"lc\":%u,\"cal\":%s,\"f\":%s,\"tare\":%s,\"link\":%s,\"txdrop\":%" PRIu32 ",\"t_test\":%s}",
        s->ms, (unsigned)s->state, s->phase != NULL ? s->phase : "?", jbool(s->moving), jbool(s->referenced),
        fnum(gap, sizeof gap, s->referenced, s->gap_mm, 3), s->gap_set_mm, jbool(s->grips_closed), jbool(s->in_ref),
        jbool(s->in_lmin), jbool(s->in_lmax), jbool(s->in_estop), s->faults, (unsigned)s->lc_status, jbool(s->cal_ok),
        fnum(f, sizeof f, s->has_force, s->force_n, 3), fnum(tr, sizeof tr, s->cal_ok, s->tare_n, 3), jbool(s->link), s->tx_dropped, tt);
    return done(r, n);
}

int proto_fmt_ack(char *b, size_t n, uint32_t id, const char *name, bool ok, int res, const char *why)
{
    char w[40];
    if (why == NULL) {
        snprintf(w, sizeof w, "null");
    } else {
        snprintf(w, sizeof w, "\"%s\"", why);
    }
    const int r = snprintf(b, n, "{\"t\":\"ack\",\"id\":%" PRIu32 ",\"c\":\"%s\",\"ok\":%s,\"res\":%d,\"why\":%s}", id,
                           name != NULL ? name : "?", jbool(ok), res, w);
    return done(r, n);
}

int proto_fmt_state(char *b, size_t n, uint32_t ms, int from, int to)
{
    const int r = snprintf(b, n, "{\"t\":\"evt\",\"e\":\"state\",\"ms\":%" PRIu32 ",\"from\":%d,\"to\":%d}", ms, from, to);
    return done(r, n);
}

int proto_fmt_fault(char *b, size_t n, uint32_t ms, const char *name, uint32_t bit)
{
    const int r = snprintf(b, n, "{\"t\":\"evt\",\"e\":\"fault\",\"ms\":%" PRIu32 ",\"code\":\"%s\",\"bit\":%" PRIu32 "}",
                           ms, name != NULL ? name : "?", bit);
    return done(r, n);
}

int proto_fmt_result(char *b, size_t n, uint32_t ms, const proto_result_t *r0)
{
    const int r = snprintf(b, n,
                           "{\"t\":\"res\",\"ms\":%" PRIu32 ",\"end\":\"%s\",\"fmax\":%.3f,\"x_fmax\":%.4f,\"x_drop\":%.4f"
                           ",\"travel\":%.4f,\"dur_ms\":%" PRIu32 ",\"gap\":%" PRIu32 "}",
                           ms, r0->end != NULL ? r0->end : "?", (double)r0->fmax_n, (double)r0->x_fmax_mm,
                           (double)r0->x_drop_mm, (double)r0->travel_mm, r0->dur_ms, r0->gap_mm);
    return done(r, n);
}

int proto_fmt_cal(char *b, size_t n, const proto_cal_info_t *c)
{
    const int r = snprintf(
        b, n,
        "{\"t\":\"cal\",\"cap_g\":%" PRIu32 ",\"sps\":%" PRIu32 ",\"valid\":%s,\"mass_g\":%" PRIu32 ",\"zero\":%" PRId32
        ",\"span\":%" PRId32 ",\"cpk\":%.1f,\"tare\":%.3f,\"stored\":%s,\"unsaved\":%s,\"n\":%" PRIu32
        ",\"ts\":[%" PRIu32 ",%" PRIu32 ",%" PRIu32 "],\"busy\":%s%s%s,\"prog\":%" PRIu32 ",\"of\":%" PRIu32
        ",\"mass_set\":%s,\"mass_sel_g\":%" PRIu32 ",\"zero_ok\":%s}",
        c->capacity_g, c->sps, jbool(c->valid), c->mass_g, c->zero_raw, c->span_raw, (double)c->counts_per_kgf,
        (double)c->tare_n, jbool(c->stored), jbool(c->unsaved), c->count, c->ts[0], c->ts[1], c->ts[2],
        c->busy != NULL ? "\"" : "", c->busy != NULL ? c->busy : "null", c->busy != NULL ? "\"" : "", c->prog, c->of,
        jbool(c->mass_set), c->mass_sel_g, jbool(c->zero_ok));
    return done(r, n);
}

const char *proto_result_why(cmd_result_t r)
{
    switch (r) {
    case RES_ACCEPTED:       return NULL;
    case RES_REJECTED_STATE: return "recusado_no_estado";
    case RES_BAD_PARAM:      return "parametro_invalido";
    case RES_BUSY:           return "ocupado";
    default:                 return "desconhecido";
    }
}
