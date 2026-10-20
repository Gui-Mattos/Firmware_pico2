/*
 * tracao-fw: firmware do nó de tempo real (Raspberry Pi Pico 2 / RP2350).
 * v0.5: sequenciador (referenciar, fixar, ensaiar, retornar) sob a máquina de estados. v0.4: laço de 1 ms, LED de vida, log por USB, célula de carga (HX711 por PIO), calibração por comandos USB,
 * gerador de pulsos de passo (PIO1), entradas (referência, limites, emergência) e segurança com falhas travadas.
 * A máquina de estados roda a cada ciclo; falha crítica para os pulsos na hora. O movimento só é comandado pelos
 * comandos de bancada (config/bench_config.h, desligados por padrão).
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

static void load_saved_settings(void)
{
    cal_data_t d;
    if (cal_store_load(&g_store, &d) == CAL_LOAD_OK) {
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
#if TRACAO_BENCH_COMMANDS
    hal_pulse_meter_init();
    bench_cli_init(&g_bench, &g_sup.mv, &g_sup.sf, &g_sup.inp, &g_sup.sq);
    cal_cli_set_ext(&g_cli, bench_cli_command, &g_bench);
    hal_log("*** BANCADA: comandos mov/stop/pos/meter/ref/clamp/test ativos (TRACAO_BENCH_COMMANDS=1) ***\n");
#endif

    hal_log("estado inicial: %d\n", (int)g_sup.state);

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
            if (lc_push(&g_lc, hal_time_us(), word, &s) && s.has_force) {
                g_force_n = s.force_n;
                new_sample = true;
                sample_t = s.t_us;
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
        sup_tick(&g_sup, &env);

        if (g_sup.fresh != 0u) {
            for (uint32_t bit = 1u; bit <= SAFE_F_NO_SAMPLE; bit <<= 1) {
                if ((g_sup.fresh & bit) != 0u) {
                    hal_log("FALHA: %s\n", safety_fault_name(bit));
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
        const machine_state_t state = g_sup.state;
        if (state != g_sup.prev_state) {
            hal_log("estado %d -> %d\n", (int)g_sup.prev_state, (int)state);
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
#if TRACAO_BENCH_COMMANDS
        bench_cli_set_state(&g_bench, state);
        bench_cli_tick(&g_bench);
#endif
        for (uint32_t i = 0u; i < CLI_CHARS_PER_TICK; i++) {
            const int ch = hal_log_getchar();
            if (ch < 0) {
                break;
            }
            cal_cli_char(&g_cli, (char)ch);
        }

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
