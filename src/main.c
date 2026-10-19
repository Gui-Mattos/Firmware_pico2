/*
 * tracao-fw: firmware do nó de tempo real (Raspberry Pi Pico 2 / RP2350).
 * v0.4: laço de 1 ms, LED de vida, log por USB, célula de carga (HX711 por PIO), calibração por comandos USB,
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
#include "stepper_ctl.h"
#include "inputs_ctl.h"
#include "hal_inputs.h"
#include "safety.h"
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
static stepper_ctl_t g_mv;
static inputs_ctl_t g_in;
static safety_t g_sf;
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
    stepper_ctl_init(&g_mv);
    hal_inputs_init();
    inputs_ctl_init(&g_in);
    safety_init(&g_sf);
#if TRACAO_BENCH_COMMANDS
    hal_pulse_meter_init();
    bench_cli_init(&g_bench, &g_mv, &g_sf, &g_in);
    cal_cli_set_ext(&g_cli, bench_cli_command, &g_bench);
    hal_log("*** BANCADA: comandos mov/stop/pos/meter ativos (TRACAO_BENCH_COMMANDS=1) ***\n");
#endif

    machine_state_t state = ST_INIT;
    mv_state_t prev_mv = MV_IDLE;
    machine_cmd_t cmd = CMD_NONE;
    hal_log("estado inicial: %d\n", (int)state);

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
        while (hal_hx711_read(&word)) {          /* o HX711 entrega ~1 amostra a cada 12,5 ms */
            lc_sample_t s;
            (void)lc_push(&g_lc, hal_time_us(), word, &s);
            cal_cli_on_raw(&g_cli, lc_sign_extend24(word));
            /* sobrecarga: força da amostra BRUTA, sem filtro (2 seguidas acima do limite) */
            safety_force_sample(&g_sf, lc_raw_force_n(&g_lc, lc_sign_extend24(word)),
                                lc_force_valid(&g_lc) ? lc_overload_limit_n(&g_lc) : 0.0f);
        }
        (void)lc_check(&g_lc, hal_time_us());
        stepper_ctl_tick(&g_mv);

        /* entradas e segurança: a falha crítica para os pulsos NESTE ciclo */
        inputs_ctl_tick(&g_in, hal_inputs_read());
        safety_inputs_t si = g_in.safety;
        si.underflow = (g_mv.state == MV_UNDERFLOW) && (prev_mv != MV_UNDERFLOW);
        prev_mv = g_mv.state;
        const uint32_t fresh = safety_update(&g_sf, &si);
        if (fresh != 0u) {
            stepper_ctl_stop(&g_mv);
            for (uint32_t bit = 1u; bit <= SAFE_F_UNDERFLOW; bit <<= 1) {
                if ((fresh & bit) != 0u) {
                    hal_log("FALHA: %s\n", safety_fault_name(bit));
                }
            }
        }
#if TRACAO_BENCH_COMMANDS
        cmd = bench_cli_take_cmd(&g_bench);
#endif
        machine_inputs_t in = { .cmd = cmd, .selftest_ok = true, .limits_ok = !(si.limit_min || si.limit_max) };
        if (cmd == CMD_ACK) {
            in.fault_cleared = safety_try_ack(&g_sf, &si);
            hal_log(in.fault_cleared ? "falha reconhecida\n" : "reconhecimento recusado: a causa ainda esta presente\n");
        }
        in.critical_fault = safety_critical(&g_sf);
        const machine_out_t mo = machine_step(state, &in);
        if (mo.state != state) {
            hal_log("estado %d -> %d\n", (int)state, (int)mo.state);
        }
        state = mo.state;
        if ((mo.actions & ACT_STOP_PULSES) != 0u) {
            stepper_ctl_stop(&g_mv);
        }
        cmd = CMD_NONE;
        /* durante o movimento a flash não pode ser apagada (trava o processador): o cal_cli vê ST_TEST */
        cal_cli_set_state(&g_cli, stepper_ctl_busy(&g_mv) ? ST_TEST : state);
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
                hal_log("t=%" PRIu32 " ms estado=%d hx711=%d bruto=%ld F=%.3f kgf\n", ticks, (int)state, (int)g_lc.status,
                        (long)g_lc.last_raw, (double)lc_force_kgf_from_counts(&g_lc, g_lc.last_counts));
            } else {
                hal_log("t=%" PRIu32 " ms estado=%d hx711=%d bruto=%ld\n", ticks, (int)state, (int)g_lc.status,
                        (long)g_lc.last_raw);
            }
        }
    }
}
