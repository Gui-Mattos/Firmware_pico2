#include "cal_cli.h"
#include <string.h>
#include "hal_log.h"
#include "machine_config.h"

bool cal_cli_flash_allowed(machine_state_t s)
{
    return s == ST_INIT || s == ST_NOT_REF || s == ST_READY || s == ST_DONE || s == ST_FAULT;
}

static bool state_allows_changes(machine_state_t s)
{
    return cal_cli_flash_allowed(s);
}

static const char *status_name(lc_status_t s)
{
    switch (s) {
    case LC_OK:        return "ok";
    case LC_NO_DATA:   return "sem dados";
    case LC_TIMEOUT:   return "SEM RESPOSTA (modulo ausente ou travado)";
    case LC_SATURATED: return "SATURADO";
    case LC_FROZEN:    return "CONGELADO";
    }
    return "?";
}

/* "500g", "2kg", "0.5kg" -> gramas. Unidade obrigatória; no máximo 3 casas decimais em kg. */
static bool parse_mass_g(const char *s, uint32_t *grams)
{
    uint64_t whole = 0u, frac = 0u;
    uint8_t frac_digits = 0u;
    bool any = false, dot = false;
    const char *p = s;
    for (; *p != '\0'; p++) {
        if (*p >= '0' && *p <= '9') {
            any = true;
            if (!dot) {
                whole = whole * 10u + (uint64_t)(*p - '0');
                if (whole > 1000000u) { return false; }
            } else {
                if (frac_digits >= 3u) { return false; }
                frac = frac * 10u + (uint64_t)(*p - '0');
                frac_digits++;
            }
        } else if (*p == '.' && !dot) {
            dot = true;
        } else {
            break;
        }
    }
    if (!any) {
        return false;
    }
    if (strcmp(p, "kg") == 0) {
        while (frac_digits < 3u) { frac *= 10u; frac_digits++; }
        *grams = (uint32_t)(whole * 1000u + frac);
        return true;
    }
    if (strcmp(p, "g") == 0 && !dot) {
        *grams = (uint32_t)whole;
        return true;
    }
    return false;
}

static void print_overload(const load_cell_t *lc)
{
    const float n = lc_overload_limit_n(lc);
    hal_log("limite de sobrecarga: %.2f kgf (%.1f N)\n", (double)(n / KGF_TO_N), (double)n);
}

void cal_cli_data_from_lc(const load_cell_t *lc, cal_data_t *d)
{
    d->capacity_g = lc->capacity_g;
    d->decim = lc->decim;
    d->cal_valid = lc->cal.valid;
    d->cal_mass_g = lc->cal.cal_mass_g;
    d->zero_raw = lc->cal.zero_raw;
    d->span_raw = lc->cal.span_raw;
    d->gap_mm = 0u;   /* a abertura de ensaio é do sequenciador; quem grava decide (cal_store_gap_mm) */
    d->cal_count = 0u;
    for (uint32_t i = 0u; i < CAL_HISTORY; i++) {
        d->cal_ts[i] = 0u;
    }
}

void cal_cli_apply_data(load_cell_t *lc, const cal_data_t *d)
{
    if (!lc_set_capacity_g(lc, d->capacity_g)) {
        (void)lc_set_capacity_g(lc, LC_CAPACITY_DEFAULT_G);
    }
    if (!lc_set_decim(lc, d->decim)) {
        (void)lc_set_decim(lc, 1u);
    }
    lc_cal_t cal = { 0 };
    if (d->cal_valid) {
        /* revalida: um registro com CRC certo mas valores absurdos não pode virar calibração */
        if (lc_cal_compute(lc->capacity_g, d->cal_mass_g, d->zero_raw, d->span_raw, &cal) != LC_CAL_OK) {
            cal.valid = false;
        }
    }
    (void)lc_apply_cal(lc, &cal);
}

void cal_cli_init(cal_cli_t *c, load_cell_t *lc, cal_store_t *store)
{
    memset(c, 0, sizeof(*c));
    c->lc = lc;
    c->store = store;
    c->state = ST_INIT;
}

void cal_cli_set_ext(cal_cli_t *c, bool (*fn)(void *, int, char **), void *ctx)
{
    c->ext_fn = fn;
    c->ext_ctx = ctx;
}

void cal_cli_set_state(cal_cli_t *c, machine_state_t s)
{
    c->state = s;
}

static void cmd_help(void)
{
    hal_log("comandos: show | cap <v> | rate <80|40|20|10> | tare | cal mass <v> | cal zero | cal span |\n"
            "          cal abort | cal save | cal erase.  Valores com unidade: 500g, 2kg, 36kg\n");
}

static void cmd_show(cal_cli_t *c)
{
    const load_cell_t *lc = c->lc;
    hal_log("celula: capacidade %lu g, taxa %lu SPS (decimacao %u), estado %s\n", (unsigned long)lc->capacity_g,
            (unsigned long)lc_rate_sps(lc), (unsigned)lc->decim, status_name(lc->status));
    if (lc->cal.valid) {
        hal_log("calibracao: massa %lu g, zero %ld, span %ld, %.1f contagens/kgf, tara %ld\n",
                (unsigned long)lc->cal.cal_mass_g, (long)lc->cal.zero_raw, (long)lc->cal.span_raw,
                (double)lc->counts_per_kgf, (long)lc->tare_counts);
    } else {
        hal_log("calibracao: NAO CALIBRADA\n");
    }
    hal_log("calibracoes gravadas: %lu%s\n", (unsigned long)(c->store->has_cur ? c->store->cur.cal_count : 0u),
            c->cal_new ? " (ha uma calibracao nova ainda NAO gravada: 'cal save')" : "");
    if (lc->has_counts) {
        if (lc_force_valid(lc)) {
            const float kgf = lc_force_kgf_from_counts(lc, lc->last_counts);
            hal_log("leitura: bruto %ld, filtrado %.1f, forca %.3f kgf (%.2f N)\n", (long)lc->last_raw,
                    (double)lc->last_counts, (double)kgf, (double)(kgf * KGF_TO_N));
        } else {
            hal_log("leitura: bruto %ld, filtrado %.1f\n", (long)lc->last_raw, (double)lc->last_counts);
        }
    }
    print_overload(lc);
}

static bool require_changes_allowed(cal_cli_t *c)
{
    if (!state_allows_changes(c->state)) {
        hal_log("recusado: nao permitido neste estado da maquina (%d)\n", (int)c->state);
        return false;
    }
    return true;
}

static void cmd_cap(cal_cli_t *c, const char *arg)
{
    uint32_t g;
    if (arg == 0 || !parse_mass_g(arg, &g) || !lc_set_capacity_g(c->lc, g)) {
        hal_log("uso: cap <valor> entre %lu g e %lu g, ex.: cap 36kg\n", (unsigned long)LC_CAPACITY_MIN_G,
                (unsigned long)LC_CAPACITY_MAX_G);
        return;
    }
    hal_log("capacidade: %lu g (use 'cal save' para guardar)\n", (unsigned long)c->lc->capacity_g);
    print_overload(c->lc);
    if (c->mass_set) {
        c->mass_set = false;
        c->zero_done = false;
        hal_log("a massa de calibracao escolhida foi descartada: escolha de novo com 'cal mass'\n");
    }
}

static void cmd_rate(cal_cli_t *c, const char *arg)
{
    uint32_t sps = 0u;
    if (arg != 0) {
        for (const char *p = arg; *p >= '0' && *p <= '9'; p++) {
            sps = sps * 10u + (uint32_t)(*p - '0');
            if (sps > 1000u) { break; }
        }
    }
    if (sps == 0u || (LC_ADC_SPS_HW % sps) != 0u || !lc_set_decim(c->lc, (uint8_t)(LC_ADC_SPS_HW / sps))) {
        hal_log("uso: rate 80 | 40 | 20 | 10 (o modulo amostra a 80 SPS; as taxas menores usam media)\n");
        return;
    }
    hal_log("taxa: %lu SPS (use 'cal save' para guardar)\n", (unsigned long)lc_rate_sps(c->lc));
}

static void cmd_tare(cal_cli_t *c)
{
    if (!require_changes_allowed(c)) {
        return;
    }
    if (!lc_tare(c->lc)) {
        hal_log("recusado: ainda sem leitura\n");
        return;
    }
    hal_log("tara feita: %ld contagens\n", (long)c->lc->tare_counts);
}

static void cmd_cal_mass(cal_cli_t *c, const char *arg)
{
    uint32_t g;
    if (!require_changes_allowed(c)) {
        return;
    }
    if (arg == 0 || !parse_mass_g(arg, &g)) {
        hal_log("uso: cal mass <valor>, ex.: cal mass 2kg\n");
        return;
    }
    if (g > c->lc->capacity_g || (uint64_t)g * 100u < (uint64_t)c->lc->capacity_g * CAL_MASS_MIN_PERCENT) {
        hal_log("recusado: a massa deve estar entre %u%% e 100%% da capacidade (%lu g a %lu g)\n",
                (unsigned)CAL_MASS_MIN_PERCENT, (unsigned long)((c->lc->capacity_g * CAL_MASS_MIN_PERCENT) / 100u),
                (unsigned long)c->lc->capacity_g);
        return;
    }
    /* v0.6.2: a massa (ou a força de referência lida no indicador, em kgf) pode ser definida antes ou depois do zero.
     * Definir a massa não apaga o zero já capturado: com uma célula de referência entre as garras, o valor só é
     * conhecido com a carga aplicada, logo antes do 'cal span'. */
    c->mass_g = g;
    c->mass_set = true;
    hal_log(c->zero_done ? "massa de calibracao: %lu g. Proximo: com essa carga aplicada, envie 'cal span'\n"
                         : "massa de calibracao: %lu g. Proximo: retire toda a carga e envie 'cal zero'\n",
            (unsigned long)g);
}

static void start_capture(cal_cli_t *c, cli_capture_kind_t kind)
{
    if (c->lc->status != LC_OK) {
        hal_log("recusado: leitura do HX711 nao esta ok (%s)\n", status_name(c->lc->status));
        return;
    }
    c->kind = kind;
    lc_capture_start(&c->cap, (uint16_t)CAL_CAPTURE_SAMPLES);
    hal_log("capturando %u amostras, mantenha a celula parada...\n", (unsigned)CAL_CAPTURE_SAMPLES);
}

static void cmd_cal_zero(cal_cli_t *c)
{
    if (!require_changes_allowed(c)) {
        return;
    }
    start_capture(c, CLI_CAP_ZERO);
}

static void cmd_cal_span(cal_cli_t *c)
{
    if (!require_changes_allowed(c)) {
        return;
    }
    if (!c->zero_done) {
        hal_log("recusado: capture antes o zero, sem carga ('cal zero')\n");
        return;
    }
    if (!c->mass_set) {
        hal_log("recusado: informe antes a massa ou a forca de referencia aplicada ('cal mass <valor>', ex.: 12.345kg)\n");
        return;
    }
    start_capture(c, CLI_CAP_SPAN);
}

static void cmd_cal_save(cal_cli_t *c)
{
    cal_data_t d;
    if (!require_changes_allowed(c)) {
        return;
    }
    cal_cli_data_from_lc(c->lc, &d);
    if (c->store->has_cur) {
        /* 'cal save' não mexe na abertura de ensaio nem no histórico já gravados */
        d.gap_mm = c->store->cur.gap_mm;
        d.cal_count = c->store->cur.cal_count;
        for (uint32_t i = 0u; i < CAL_HISTORY; i++) {
            d.cal_ts[i] = c->store->cur.cal_ts[i];
        }
    }
    const uint32_t ts = c->save_ts;
    c->save_ts = 0u;   /* a data vale só para esta gravação */
    const bool counts = c->cal_new && d.cal_valid;
    if (counts) {
        cal_data_note_calibration(&d, ts);
    }
    if (cal_store_save(c->store, &d)) {
        if (counts) {
            c->cal_new = false;
            hal_log("calibracao numero %lu gravada na flash%s\n", (unsigned long)d.cal_count,
                    ts != 0u ? "" : " (sem data: grave pela GUI para registrar a data e a hora)");
        } else {
            hal_log("gravado na flash (contador %lu)%s\n", (unsigned long)c->store->seq,
                    d.cal_valid ? "" : ", mas SEM calibracao valida");
        }
    } else {
        hal_log("ERRO ao gravar na flash; o registro anterior foi mantido\n");
    }
}

static void cmd_cal_erase(cal_cli_t *c)
{
    if (!require_changes_allowed(c)) {
        return;
    }
    const bool ok = cal_store_erase(c->store);
    lc_cal_t none = { 0 };
    (void)lc_apply_cal(c->lc, &none);
    c->zero_done = false;
    c->kind = CLI_CAP_NONE;
    c->cal_new = false;
    hal_log(ok ? "flash apagada; calibracao removida\n" : "ERRO ao apagar a flash; calibracao removida so da RAM\n");
}

static void run_line(cal_cli_t *c, char *line)
{
    char *tok[4] = { 0, 0, 0, 0 };
    uint8_t n = 0u;
    char *p = line;
    while (*p != '\0' && n < 4u) {
        while (*p == ' ') { *p++ = '\0'; }
        if (*p == '\0') { break; }
        tok[n++] = p;
        while (*p != ' ' && *p != '\0') { p++; }
    }
    if (n == 0u) {
        return;
    }
    if (strcmp(tok[0], "help") == 0) {
        cmd_help();
    } else if (strcmp(tok[0], "show") == 0) {
        cmd_show(c);
    } else if (strcmp(tok[0], "cap") == 0) {
        cmd_cap(c, tok[1]);
    } else if (strcmp(tok[0], "rate") == 0) {
        cmd_rate(c, tok[1]);
    } else if (strcmp(tok[0], "tare") == 0) {
        cmd_tare(c);
    } else if (strcmp(tok[0], "cal") == 0 && tok[1] != 0) {
        if (strcmp(tok[1], "mass") == 0) {
            cmd_cal_mass(c, tok[2]);
        } else if (strcmp(tok[1], "zero") == 0) {
            cmd_cal_zero(c);
        } else if (strcmp(tok[1], "span") == 0) {
            cmd_cal_span(c);
        } else if (strcmp(tok[1], "abort") == 0) {
            c->kind = CLI_CAP_NONE;
            c->cap.active = false;
            hal_log("captura cancelada\n");
        } else if (strcmp(tok[1], "save") == 0) {
            cmd_cal_save(c);
        } else if (strcmp(tok[1], "erase") == 0) {
            cmd_cal_erase(c);
        } else {
            cmd_help();
        }
    } else if (c->ext_fn != 0 && c->ext_fn(c->ext_ctx, (int)n, tok)) {
        /* tratado pelo gancho (comandos de bancada) */
    } else {
        cmd_help();
    }
}

void cal_cli_char(cal_cli_t *c, char ch)
{
    if (ch == '\r' || ch == '\n') {
        if (c->overflow) {
            hal_log("linha longa demais, descartada\n");
        } else if (c->len > 0u) {
            c->line[c->len] = '\0';
            run_line(c, c->line);
        }
        c->len = 0u;
        c->overflow = false;
        return;
    }
    if (ch == 0x08 || ch == 0x7F) {
        if (c->len > 0u) { c->len--; }
        return;
    }
    if (c->len + 1u >= CAL_CLI_LINE_MAX) {
        c->overflow = true;
        return;
    }
    if (ch >= 'A' && ch <= 'Z') {
        ch = (char)(ch - 'A' + 'a');
    }
    c->line[c->len++] = ch;
}

static void finish_capture(cal_cli_t *c)
{
    int32_t mean = 0;
    const lc_cap_result_t r = lc_capture_result(&c->cap, &mean);
    const cli_capture_kind_t kind = c->kind;
    c->kind = CLI_CAP_NONE;
    if (r == LC_CAP_SATURATED) {
        hal_log("captura recusada: leitura SATURADA (carga alem da faixa ou ligacao errada)\n");
        return;
    }
    if (r == LC_CAP_UNSTABLE) {
        hal_log("captura recusada: leitura instavel (variacao %ld contagens, maximo %d). Pare vibracoes e repita\n",
                (long)(c->cap.max - c->cap.min), (int)CAL_MAX_SPREAD_COUNTS);
        return;
    }
    if (kind == CLI_CAP_ZERO) {
        c->zero_raw = mean;
        c->zero_done = true;
        if (c->mass_set) {
            hal_log("zero = %ld contagens. Aplique a carga de %lu g (ou corrija com 'cal mass') e envie 'cal span'\n",
                    (long)mean, (unsigned long)c->mass_g);
        } else {
            hal_log("zero = %ld contagens. Aplique a carga, informe o valor com 'cal mass <valor>' e envie 'cal span'\n",
                    (long)mean);
        }
        return;
    }
    lc_cal_t cal;
    switch (lc_cal_compute(c->lc->capacity_g, c->mass_g, c->zero_raw, mean, &cal)) {
    case LC_CAL_OK:
        (void)lc_apply_cal(c->lc, &cal);
        c->cal_new = true;
        hal_log("calibrado: zero %ld, span %ld, %.1f contagens/kgf. Confira com 'show' e grave com 'cal save'\n",
                (long)cal.zero_raw, (long)cal.span_raw, (double)c->lc->counts_per_kgf);
        break;
    case LC_CAL_MASS_RANGE:
        hal_log("recusado: massa fora de 10%% a 100%% da capacidade\n");
        break;
    case LC_CAL_SPAN_SMALL:
        hal_log("recusado: resposta pequena demais (span %ld). A massa esta na celula? Ligacao correta?\n",
                (long)(mean - c->zero_raw));
        break;
    case LC_CAL_SPAN_NEGATIVE:
        hal_log("recusado: sinal invertido (span negativo). Troque os fios A+ e A- da celula e repita\n");
        break;
    }
}

void cal_cli_on_raw(cal_cli_t *c, int32_t raw)
{
    if (c->kind == CLI_CAP_NONE || !c->cap.active) {
        return;
    }
    if (lc_capture_add(&c->cap, raw)) {
        finish_capture(c);
    }
}

void cal_cli_tick(cal_cli_t *c)
{
    if (c->kind == CLI_CAP_NONE || !c->cap.active) {
        return;
    }
    if (c->lc->status == LC_TIMEOUT) {
        c->kind = CLI_CAP_NONE;
        c->cap.active = false;
        hal_log("captura cancelada: o HX711 parou de responder\n");
    } else if (!state_allows_changes(c->state)) {
        c->kind = CLI_CAP_NONE;
        c->cap.active = false;
        hal_log("captura cancelada: a maquina mudou de estado\n");
    }
}

bool cal_cli_exec(cal_cli_t *c, const char *line)
{
    char buf[CAL_CLI_LINE_MAX];
    size_t n = 0u;
    for (; line[n] != '\0' && n + 1u < sizeof buf; n++) {
        const char ch = line[n];
        buf[n] = (ch >= 'A' && ch <= 'Z') ? (char)(ch - 'A' + 'a') : ch;
    }
    buf[n] = '\0';
    if (line[n] != '\0' || !cal_cli_line_allowed(buf)) {
        return false;
    }
    run_line(c, buf);
    return true;
}

void cal_cli_set_save_time(cal_cli_t *c, uint32_t unix_s)
{
    c->save_ts = unix_s;
}
