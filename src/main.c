/*
 * tracao-fw: firmware do nó de tempo real (Raspberry Pi Pico 2 / RP2350).
 * Esqueleto v0.1: laço de 1 ms, LED de vida, log por USB. Sem movimento e sem hardware externo.
 * Passos seguintes: Seção 12 do plano de arquitetura.
 */
#include <inttypes.h>
#include "chip_info.h"
#include "fw_version.h"
#include "hal_led.h"
#include "hal_log.h"
#include "hal_time.h"
#include "machine_fsm.h"

#define TICK_US          1000u
#define HEARTBEAT_TICKS  500u
#define IDENTITY_HEARTBEATS 20u   /* repete a identificacao a cada 20 x 500 ms = 10 s */

/* Versao e revisao do chip. Repetida no laco para o terminal serial que abre depois do boot. */
static void print_identity(void)
{
    const uint8_t rev = chip_revision();
    hal_log("\ntracao-fw %s (protocolo Modbus 1, fw %d.%d)\n", FW_VERSION_STRING, FW_VERSION_MAJOR, FW_VERSION_MINOR);
    hal_log("RP2350 revisao %u%s\n", (unsigned)rev,
            chip_has_errata_e9(rev) ? " (errata E9: nao usar pull-down interno)" : "");
}

int main(void)
{
    hal_log_init();
    hal_led_init();
    hal_log_wait_connection(3000);

    print_identity();

    machine_state_t state = ST_INIT;
    machine_inputs_t in = { .selftest_ok = true };
    state = machine_step(state, &in).state;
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
        if ((ticks % HEARTBEAT_TICKS) == 0u) {
            led = !led;
            hal_led_set(led);
            if ((ticks % (HEARTBEAT_TICKS * IDENTITY_HEARTBEATS)) == 0u) {
                print_identity();
            }
            hal_log("t=%" PRIu32 " ms estado=%d\n", ticks, (int)state);
        }
    }
}
