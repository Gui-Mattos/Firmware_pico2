/*
 * tracao-fw: firmware do nó de tempo real (Raspberry Pi Pico 2 / RP2350).
 * v0.5: sequenciador (referenciar, fixar, ensaiar, retornar) sob a máquina de estados. v0.4: laço de 1 ms, LED de vida, log por USB, célula de carga (HX711 por PIO), calibração por comandos USB,
 * gerador de pulsos de passo (PIO1), entradas (referência, limites, emergência) e segurança com falhas travadas.
 * A máquina de estados roda a cada ciclo; falha crítica para os pulsos na hora. O movimento só é comandado pelos
 * comandos de bancada (config/bench_config.h, desligados por padrão).
 * v0.6: protocolo JSON v1 pela USB (telemetria a 80 Hz, estado a 10 Hz, eventos e comandos da GUI), em
 * app/proto_json.c e config/proto_config.h. Especificação: docs/protocolo-json-v1.md.
 * Passos seguintes: Seção 12 do plano de arquitetura.
 */
#include <inttypes.h>
#include "chip_info.h"
#include "fw_version.h"
#include "hal_led.h"
#include "cal_cli.h"
#include "cal_store.h"
#include "flash_pico.h"
#include "hal_hx711.h"
#include "hal_log.h"
#include "load_cell.h"
#include "hal_time.h"
#include "machine_fsm.h"
#include "bench_config.h"
#include "hal_stepper.h"
#include "hal_inputs.h"
#include "hal_grips.h"
#include "safety.h"
#include "supervisor.h"
#include "proto_config.h"
#if TRACAO_JSON_PROTOCOL
#include "machine_config.h"
#include "proto_json.h"
#include "tare_guard.h"
#endif
#if TRACAO_BENCH_COMMANDS
#include "bench_cli.h"
#include "hal_pulse_meter.h"
#endif

#define TICK_US          1000u
#define HEARTBEAT_TICKS  500u
#define CLI_CHARS_PER_TICK  32u   /* limite de caracteres lidos por ciclo, para o laço não passar de 1 ms */
#define IDENTITY_HEARTBEATS 20u   /* repete a identificacao a cada 20 x 500 ms = 10 s */

/* Versao e revisao do chip. Repetida no laco para o terminal serial que abre depois do boot. */
static void print_identity(void)
{
    const uint8_t rev = chip_revision();
    hal_log("\ntracao-fw %s (protocolo Modbus 1, fw %d.%d)\n", FW_VERSION_STRING, FW_VERSION_MAJOR, FW_VERSION_MINOR);
    hal_log("RP2350 revisao %u%s\n", (unsigned)rev,
            chip_has_errata_e9(rev) ? " (errata E9: nao usar pull-down interno)" : "");
}

static load_cell_t g_lc;
static cal_store_t g_store;
static cal_cli_t   g_cli;
static supervisor_t g_sup;
static float g_force_n;   /* última força filtrada */
#if TRACAO_BENCH_COMMANDS
static bench_cli_t g_bench;
#endif
#if TRACAO_JSON_PROTOCOL
static proto_t  g_proto;
static uint32_t g_sample_seq;
static uint32_t g_test_start_ms;   /* instante em que o estado ENSAIO começou */
static int      g_jog_acked;       /* sentido do último jog confirmado à GUI (0 = nenhum): a renovação não gera ack */

static void jsend(int n, const char *b)
{
    if (n > 0) {
        hal_log("%s\n", b);
    }
}

static void proto_send_hello(void)
{
    char b[PROTO_OUT_MAX];
    jsend(proto_fmt_hello(b, sizeof b, FW_VERSION_STRING, g_lc.capacity_g, lc_rate_sps(&g_lc), (uint32_t)STEPS_PER_MM), b);
}

static void proto_send_ack(const proto_cmd_t *c, bool ok, int res, const char *why)
{
    char b[PROTO_OUT_MAX];
    jsend(proto_fmt_ack(b, sizeof b, c->id, c->name, ok, res, why), b);
}

/* Deslocamento desde o início do ensaio (mm). Só tem sentido em ENSAIO e CONCLUÍDO. */
static float test_displacement_mm(void)
{
    return (float)(hal_stepper_position() - g_sup.sq.test_start) / (float)STEPS_PER_MM;
}

static void proto_send_sample(const lc_sample_t *s)
{
    const bool in_test = (g_sup.state == ST_TEST || g_sup.state == ST_DONE);
    const proto_sample_t ps = {
        .seq = g_sample_seq++,
        .t_us = s->t_us,
        .has_force = s->has_force,
        .force_n = s->force_n,
        .raw = s->raw,
        .has_x = g_sup.sq.referenced,
        .x_mm = seq_position_mm(&g_sup.sq),
        .has_d = in_test,
        .d_mm = in_test ? test_displacement_mm() : 0.0f,
    };
    char b[PROTO_OUT_MAX];
    jsend(proto_fmt_sample(b, sizeof b, &ps), b);
}

/* Estado da calibração para a guia "Calibração" da GUI (v0.6.2). */
static void proto_send_cal(void)
{
    const cal_data_t *cur = g_store.has_cur ? &g_store.cur : NULL;
    const proto_cal_info_t ci = {
        .capacity_g = g_lc.capacity_g,
        .sps = lc_rate_sps(&g_lc),
        .valid = lc_force_valid(&g_lc),
        .mass_g = g_lc.cal.cal_mass_g,
        .zero_raw = g_lc.cal.zero_raw,
        .span_raw = g_lc.cal.span_raw,
        .counts_per_kgf = g_lc.counts_per_kgf,
        .tare_n = tare_offset_n(&g_lc),
        .stored = cur != NULL,
        .unsaved = g_cli.cal_new,
        .count = cur != NULL ? cur->cal_count : 0u,
        .ts = { cur != NULL ? cur->cal_ts[0] : 0u, cur != NULL ? cur->cal_ts[1] : 0u, cur != NULL ? cur->cal_ts[2] : 0u },
        .busy = g_cli.kind == CLI_CAP_ZERO ? "zero" : g_cli.kind == CLI_CAP_SPAN ? "span" : NULL,
        .prog = g_cli.kind != CLI_CAP_NONE ? g_cli.cap.n : 0u,
        .of = g_cli.kind != CLI_CAP_NONE ? g_cli.cap.target : (uint32_t)CAL_CAPTURE_SAMPLES,
        .mass_set = g_cli.mass_set,
        .mass_sel_g = g_cli.mass_g,
        .zero_ok = g_cli.zero_done,
    };
    char b[PROTO_OUT_MAX];
    jsend(proto_fmt_cal(b, sizeof b, &ci), b);
}

static void proto_send_status(uint32_t now_ms)
{
    const float x = seq_position_mm(&g_sup.sq);
    const proto_status_t st = {
        .ms = now_ms,
        .state = (uint8_t)g_sup.state,
        .phase = seq_phase_name(g_sup.sq.phase),
        .moving = stepper_ctl_busy(&g_sup.mv),
        .referenced = g_sup.sq.referenced,
        .gap_mm = (float)REF_OPENING_MM + x,
        .gap_set_mm = g_sup.sq.gap_mm,
        .grips_closed = hal_grips_get(),
        .in_ref = g_sup.inp.ref,
        .in_lmin = g_sup.inp.safety.limit_min,
        .in_lmax = g_sup.inp.safety.limit_max,
        .in_estop = g_sup.inp.safety.estop,
        .faults = g_sup.sf.latched,
        .lc_status = (uint8_t)g_lc.status,
        .cal_ok = lc_force_valid(&g_lc),
        .has_force = lc_force_valid(&g_lc) && g_lc.status == LC_OK,
        .force_n = g_force_n,
        .tare_n = tare_offset_n(&g_lc),
        .link = proto_link_ok(&g_proto, now_ms),
        .tx_dropped = hal_log_tx_dropped(),
        .has_test_ms = (g_sup.state == ST_TEST),
        .test_ms = now_ms - g_test_start_ms,
    };
    char b[PROTO_OUT_MAX];
    jsend(proto_fmt_status(b, sizeof b, &st), b);
}

static const char *jog_why(jog_result_t j)
{
    switch (j) {
    case JOG_BAD_SPEED: return "velocidade_fora_da_faixa";
    case JOG_BUSY:      return "carro_ocupado";
    default:            return "estado_ou_sentido_bloqueado";
    }
}
#endif

/* Abertura de ensaio gravada na flash (v0.6.1): lida no boot, aplicada depois do sup_init. */
static uint16_t g_boot_gap_mm;
static uint32_t g_gap_saved_mm;   /* valor que já está na flash (ou o padrão, se nunca foi gravado) */

static void load_saved_settings(void)
{
    cal_data_t d;
    g_boot_gap_mm = 0u;
    if (cal_store_load(&g_store, &d) == CAL_LOAD_OK) {
        g_boot_gap_mm = d.gap_mm;
        cal_cli_apply_data(&g_lc, &d);
        hal_log("config da flash (contador %lu): capacidade %lu g, %lu SPS, %s\n", (unsigned long)g_store.seq,
                (unsigned long)g_lc.capacity_g, (unsigned long)lc_rate_sps(&g_lc),
                lc_force_valid(&g_lc) ? "calibrada" : "SEM calibracao valida");
    } else {
        hal_log("flash sem configuracao: padrao %lu g, %lu SPS, NAO CALIBRADA. Digite help\n",
                (unsigned long)g_lc.capacity_g, (unsigned long)lc_rate_sps(&g_lc));
    }
}

int main(void)
{
    hal_log_init();
    hal_led_init();
    hal_log_wait_connection(3000);

    print_identity();

    hal_hx711_init();
    lc_init(&g_lc, hal_time_us());
    cal_store_init(&g_store, flash_pico_ops());
    cal_cli_init(&g_cli, &g_lc, &g_store);
    load_saved_settings();

    hal_stepper_init();
    hal_grips_init();
    hal_inputs_init();
    sup_init(&g_sup);
    if (g_boot_gap_mm != 0u && seq_set_gap_mm(&g_sup.sq, g_boot_gap_mm)) {
        hal_log("abertura de ensaio da flash: %u mm\n", (unsigned)g_boot_gap_mm);
    } else if (g_boot_gap_mm != 0u) {
        hal_log("abertura gravada (%u mm) fora da faixa %u..%u: usando %u mm\n", (unsigned)g_boot_gap_mm, GAP_MIN_MM,
                GAP_MAX_MM, (unsigned)g_sup.sq.gap_mm);
    }
    g_gap_saved_mm = g_boot_gap_mm != 0u ? g_boot_gap_mm : g_sup.sq.gap_mm;
#if TRACAO_BENCH_COMMANDS
    hal_pulse_meter_init();
    bench_cli_init(&g_bench, &g_sup.mv, &g_sup.sf, &g_sup.inp, &g_sup.sq);
    cal_cli_set_ext(&g_cli, bench_cli_command, &g_bench);
    hal_log("*** BANCADA: comandos mov/stop/pos/meter/ref/clamp/test ativos (TRACAO_BENCH_COMMANDS=1) ***\n");
#endif

    hal_log("estado inicial: %d\n", (int)g_sup.state);
#if TRACAO_JSON_PROTOCOL
    proto_init(&g_proto);
    proto_send_hello();
#endif

    uint64_t next_tick = hal_time_us() + TICK_US;
    uint32_t ticks = 0u;
    bool led = false;

    for (;;) {
        while ((int64_t)(hal_time_us() - next_tick) < 0) {
            /* espera ativa curta: o tick é de 1 ms */
        }
        next_tick += TICK_US;
        ticks++;

        uint32_t word;
        bool new_sample = false;
        uint64_t sample_t = 0u;
        while (hal_hx711_read(&word)) {          /* o HX711 entrega ~1 amostra a cada 12,5 ms */
            lc_sample_t s;
            if (lc_push(&g_lc, hal_time_us(), word, &s)) {
                if (s.has_force) {
                    g_force_n = s.force_n;
                    new_sample = true;
                    sample_t = s.t_us;
                }
#if TRACAO_JSON_PROTOCOL
                proto_send_sample(&s);
#endif
            }
            cal_cli_on_raw(&g_cli, lc_sign_extend24(word));
            /* sobrecarga: força da amostra BRUTA, sem filtro (2 seguidas acima do limite) */
            safety_force_sample(&g_sup.sf, lc_raw_force_n(&g_lc, lc_sign_extend24(word)),
                                lc_force_valid(&g_lc) ? lc_overload_limit_n(&g_lc) : 0.0f);
        }
        (void)lc_check(&g_lc, hal_time_us());

        sup_env_t env = {
            .now_ms = ticks,
            .raw = hal_inputs_read(),
            .force_valid = lc_force_valid(&g_lc) && g_lc.status == LC_OK,
            .force_n = g_force_n,
            .new_sample = new_sample,
            .sample_t_us = sample_t,
            .sample_id_ok = true,       /* identificação da amostra chega com o Modbus (passo seguinte) */
            .cmd = CMD_NONE,
        };
#if TRACAO_BENCH_COMMANDS
        env.cmd = bench_cli_take_cmd(&g_bench);
        env.jog_speed_x100 = bench_cli_jog_speed(&g_bench);
#endif
#if TRACAO_JSON_PROTOCOL
        /* Comandos da GUI. No máximo UM comando da máquina por ciclo (o resto espera o próximo); os demais são
         * tratados aqui. Quem aceita ou recusa é a máquina de estados, como nos comandos de texto. */
        proto_cmd_t pcmd = { .kind = PK_NONE };
        bool want_status = false;
        if (g_sup.sq.phase != SQ_JOG) {
            g_jog_acked = 0;
        }
        for (const proto_cmd_t *pc = proto_peek(&g_proto); pc != NULL; pc = proto_peek(&g_proto)) {
            if (pc->kind == PK_MACHINE || pc->kind == PK_JOG) {
                if (env.cmd != CMD_NONE) {
                    break;
                }
                pcmd = *pc;
                env.cmd = pc->mcmd;
                if (pc->kind == PK_JOG) {
                    env.jog_speed_x100 = pc->speed_x100;
                }
                proto_drop(&g_proto);
                break;
            }
            switch (pc->kind) {
            case PK_GAP: {
                const bool ok = seq_set_gap_mm(&g_sup.sq, pc->gap_mm);
                proto_send_ack(pc, ok, ok ? (int)RES_ACCEPTED : (int)RES_BAD_PARAM, ok ? NULL : "fora_da_faixa_ou_ocupado");
                break;
            }
            case PK_JOG_STOP:
                if (g_sup.sq.phase == SQ_JOG) {
                    stepper_ctl_stop(&g_sup.mv);   /* parar é sempre permitido */
                }
                g_jog_acked = 0;
                proto_send_ack(pc, true, (int)RES_ACCEPTED, NULL);
                break;
            case PK_HELLO:
                proto_send_hello();
                break;
            case PK_STATUS:
                want_status = true;
                break;
            case PK_TARE: {
                /* a tara mexe na força usada pela sobrecarga: só com carro parado, garras abertas e leitura perto
                 * do zero da calibração (app/tare_guard.h) */
                const tare_check_t tr = tare_apply(g_sup.state, stepper_ctl_busy(&g_sup.mv), hal_grips_get(), &g_lc);
                proto_send_ack(pc, tr == TARE_OK, tr == TARE_OK ? (int)RES_ACCEPTED : (int)RES_REJECTED_STATE, tare_why(tr));
                if (tr == TARE_OK) {
                    hal_log("tara feita pela GUI: %ld contagens\n", (long)g_lc.tare_counts);
                    want_status = true;
                }
                break;
            }
            case PK_CAL:
                /* a resposta em texto do CLI sai pelo log (a GUI mostra); o estado sai na mensagem "cal" */
                if (pc->ts != 0u) {
                    cal_cli_set_save_time(&g_cli, pc->ts);
                }
                proto_send_ack(pc, cal_cli_exec(&g_cli, pc->line), (int)RES_ACCEPTED, NULL);
                proto_send_cal();
                break;
            case PK_CAL_INFO:
                proto_send_cal();
                break;
            case PK_INVALID:
                proto_send_ack(pc, false, (int)RES_BAD_PARAM, pc->why);
                break;
            default:
                break;
            }
            proto_drop(&g_proto);
        }
#endif
        sup_tick(&g_sup, &env);

        if (g_sup.fresh != 0u) {
            for (uint32_t bit = 1u; bit <= SAFE_F_NO_SAMPLE; bit <<= 1) {
                if ((g_sup.fresh & bit) != 0u) {
                    hal_log("FALHA: %s\n", safety_fault_name(bit));
#if TRACAO_JSON_PROTOCOL
                    char jb[PROTO_OUT_MAX];
                    jsend(proto_fmt_fault(jb, sizeof jb, ticks, safety_fault_name(bit), bit), jb);
#endif
                }
            }
        }
        if (env.cmd == CMD_ACK) {
            hal_log(g_sup.ack == 1 ? "falha reconhecida\n" : "reconhecimento recusado: a causa ainda esta presente\n");
        }
        if (env.cmd == CMD_JOG_POS || env.cmd == CMD_JOG_NEG) {
            if (g_sup.cmd_result != RES_ACCEPTED) {
                hal_log("jog recusado (%s)\n", g_sup.jog == JOG_BAD_SPEED ? "velocidade fora da faixa" :
                                              g_sup.jog == JOG_BUSY ? "carro ocupado" : "estado ou sentido bloqueado");
#if TRACAO_BENCH_COMMANDS
                bench_cli_jog_cancel(&g_bench);
#endif
            }
        } else if (env.cmd != CMD_NONE && env.cmd != CMD_ACK) {
            hal_log("comando %d: %s\n", (int)env.cmd, g_sup.cmd_result == RES_ACCEPTED ? "aceito" : "RECUSADO neste estado");
        }
#if TRACAO_JSON_PROTOCOL
        if (pcmd.kind == PK_JOG) {
            const int dir = (pcmd.mcmd == CMD_JOG_POS) ? 1 : -1;
            if (g_sup.cmd_result != RES_ACCEPTED) {
                proto_send_ack(&pcmd, false, (int)g_sup.cmd_result,
                               g_sup.jog != JOG_OK ? jog_why(g_sup.jog) : proto_result_why(g_sup.cmd_result));
                g_jog_acked = 0;
            } else if (dir != g_jog_acked) {
                proto_send_ack(&pcmd, true, (int)RES_ACCEPTED, NULL);   /* a renovação no mesmo sentido não gera ack */
                g_jog_acked = dir;
            }
        } else if (pcmd.kind == PK_MACHINE && pcmd.mcmd == CMD_ACK) {
            proto_send_ack(&pcmd, g_sup.ack == 1, g_sup.ack == 1 ? (int)RES_ACCEPTED : (int)RES_REJECTED_STATE,
                           g_sup.ack == 1 ? NULL : "causa_ainda_presente");
        } else if (pcmd.kind == PK_MACHINE) {
            proto_send_ack(&pcmd, g_sup.cmd_result == RES_ACCEPTED, (int)g_sup.cmd_result, proto_result_why(g_sup.cmd_result));
        }
#endif
        const machine_state_t state = g_sup.state;
        if (state != g_sup.prev_state) {
            hal_log("estado %d -> %d\n", (int)g_sup.prev_state, (int)state);
#if TRACAO_JSON_PROTOCOL
            {
                char jb[PROTO_OUT_MAX];
                jsend(proto_fmt_state(jb, sizeof jb, ticks, (int)g_sup.prev_state, (int)state), jb);
                if (state == ST_TEST) {
                    g_test_start_ms = ticks;
                }
                if (g_sup.prev_state == ST_TEST && state == ST_DONE) {
                    const seq_result_t *r = &g_sup.sq.result;
                    const proto_result_t pr = {
                        .end = r->end == END_RUPTURE ? "ruptura" : "curso_maximo",
                        .fmax_n = r->fmax_n,
                        .x_fmax_mm = r->pos_fmax_mm,
                        .x_drop_mm = r->pos_drop_mm,
                        .travel_mm = r->travel_mm,
                        .dur_ms = ticks - g_test_start_ms,
                        .gap_mm = g_sup.sq.gap_mm,
                    };
                    jsend(proto_fmt_result(jb, sizeof jb, ticks, &pr), jb);
                }
            }
#endif
            if (g_sup.prev_state == ST_TEST && state == ST_DONE) {
                const seq_result_t *r = &g_sup.sq.result;
                hal_log("ENSAIO CONCLUIDO: %s, Fmax %.3f N (%.3f kgf), em %.3f mm, queda em %.3f mm, curso %.3f mm\n",
                        r->end == END_RUPTURE ? "ruptura" : "curso maximo (sem ruptura)", (double)r->fmax_n,
                        (double)(r->fmax_n / 9.80665f), (double)r->pos_fmax_mm, (double)r->pos_drop_mm,
                        (double)r->travel_mm);
            }
            if (g_sup.sq.err != 0 && state == ST_FAULT) {
                hal_log("motivo: %s\n", g_sup.sq.err);
            }
        }
        /* durante o movimento a flash não pode ser apagada (trava o processador): o cal_cli vê ST_TEST */
        cal_cli_set_state(&g_cli, stepper_ctl_busy(&g_sup.mv) ? ST_TEST : state);
        cal_cli_tick(&g_cli);

        /* Abertura de ensaio mudou (GUI ou bancada): grava na flash quando a flash pode ser usada (sem ensaio e com o
         * carro parado). Uma tentativa por mudança; se falhar, o valor continua valendo até religar. */
        if (g_sup.sq.gap_mm != g_gap_saved_mm && !stepper_ctl_busy(&g_sup.mv) && cal_cli_flash_allowed(state)) {
            cal_data_t base;
            cal_cli_data_from_lc(&g_lc, &base);
            base.cal_valid = false;   /* flash vazia: só 'cal save' grava calibração */
            const bool ok = cal_store_save_gap(&g_store, (uint16_t)g_sup.sq.gap_mm, &base);
            hal_log(ok ? "abertura de ensaio %lu mm gravada na flash\n" : "ERRO ao gravar a abertura %lu mm na flash\n",
                    (unsigned long)g_sup.sq.gap_mm);
            g_gap_saved_mm = g_sup.sq.gap_mm;
        }
#if TRACAO_BENCH_COMMANDS
        bench_cli_set_state(&g_bench, state);
        bench_cli_tick(&g_bench);
#endif
        for (uint32_t i = 0u; i < CLI_CHARS_PER_TICK; i++) {
            const int ch = hal_log_getchar();
            if (ch < 0) {
                break;
            }
#if TRACAO_JSON_PROTOCOL
            if (proto_rx_char(&g_proto, (char)ch, ticks)) {
                continue;   /* linha JSON: fica com o protocolo */
            }
#endif
            cal_cli_char(&g_cli, (char)ch);
        }

#if TRACAO_JSON_PROTOCOL
        if (want_status || (ticks % PROTO_STATUS_PERIOD_MS) == 0u) {
            proto_send_status(ticks);
        }
#endif
        if ((ticks % HEARTBEAT_TICKS) == 0u) {
            led = !led;
            hal_led_set(led);
            if ((ticks % (HEARTBEAT_TICKS * IDENTITY_HEARTBEATS)) == 0u) {
                //print_identity();
            }
            if (g_lc.has_counts && lc_force_valid(&g_lc)) {
                hal_log("t=%" PRIu32 " ms estado=%d hx711=%d bruto=%ld F=%.3f kgf\n", ticks, (int)g_sup.state, (int)g_lc.status,
                        (long)g_lc.last_raw, (double)lc_force_kgf_from_counts(&g_lc, g_lc.last_counts));
            } else {
                hal_log("t=%" PRIu32 " ms estado=%d hx711=%d bruto=%ld\n", ticks, (int)g_sup.state, (int)g_lc.status,
                        (long)g_lc.last_raw);
            }
        }
    }
}
