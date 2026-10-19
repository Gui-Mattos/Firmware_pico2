/* Medidor de pulsos (bancada): PIO0 SM1 mede o pino STEP gerado pela PIO1. Veja pulse_meter.pio. */
#include "hal_pulse_meter.h"
#include "board_pins.h"
#include "hardware/clocks.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "pico/time.h"
#include "pico/platform.h"
#include "pulse_meter.pio.h"

#define METER_PIO   pio0
#define METER_SM    1u
#define METER_IRQ   PIO0_IRQ_0
#define METER_HZ    50000000.0f       /* 20 ns por ciclo; 2 ciclos por contagem = 40 ns */
#define LOW_SANE_MAX 0x80000000u      /* baixo maior que isto (>85 s) = estouro do contador, ignorado */

static pio_sm_config g_cfg;
static uint32_t g_offset;
static volatile pulse_stats_t g_st;
static volatile bool g_have_high;
static volatile uint32_t g_high;

static void stats_clear(void)
{
    g_st.pulses = 0u; g_st.high_min = 0xFFFFFFFFu; g_st.high_max = 0u; g_st.high_sum = 0u;
    g_st.per_min = 0xFFFFFFFFu; g_st.per_max = 0u; g_st.per_sum = 0u; g_st.t_first_us = 0u; g_st.t_last_us = 0u;
    g_have_high = false;
}

static void __not_in_flash_func(meter_irq)(void)
{
    while (!pio_sm_is_rx_fifo_empty(METER_PIO, METER_SM)) {
        const uint32_t w = pio_sm_get(METER_PIO, METER_SM);
        if (!g_have_high) {
            g_high = w;
            g_have_high = true;
            continue;
        }
        g_have_high = false;
        if (w >= LOW_SANE_MAX) {
            continue;
        }
        const uint32_t now = time_us_32();
        const uint32_t per = g_high + w;
        if (g_st.pulses == 0u) { g_st.t_first_us = now; }
        g_st.t_last_us = now;
        g_st.pulses++;
        if (g_high < g_st.high_min) { g_st.high_min = g_high; }
        if (g_high > g_st.high_max) { g_st.high_max = g_high; }
        g_st.high_sum += g_high;
        if (per < g_st.per_min) { g_st.per_min = per; }
        if (per > g_st.per_max) { g_st.per_max = per; }
        g_st.per_sum += per;
    }
}

void hal_pulse_meter_init(void)
{
    g_offset = (uint32_t)pio_add_program(METER_PIO, &pulse_meter_program);
    g_cfg = pulse_meter_program_get_default_config(g_offset);
    sm_config_set_in_pins(&g_cfg, PIN_DRV_STEP);          /* só leitura: NÃO chamar pio_gpio_init aqui */
    sm_config_set_jmp_pin(&g_cfg, PIN_DRV_STEP);
    sm_config_set_clkdiv(&g_cfg, (float)clock_get_hz(clk_sys) / METER_HZ);
    stats_clear();
    irq_set_exclusive_handler(METER_IRQ, meter_irq);
    pio_set_irq0_source_enabled(METER_PIO, pis_sm1_rx_fifo_not_empty, true);
    hal_pulse_meter_reset();
    irq_set_enabled(METER_IRQ, true);
}

void hal_pulse_meter_reset(void)
{
    irq_set_enabled(METER_IRQ, false);
    pio_sm_set_enabled(METER_PIO, METER_SM, false);
    pio_sm_init(METER_PIO, METER_SM, g_offset, &g_cfg);   /* limpa FIFOs e volta ao início do programa */
    stats_clear();
    pio_sm_set_enabled(METER_PIO, METER_SM, true);
    irq_set_enabled(METER_IRQ, true);
}

void hal_pulse_meter_get(pulse_stats_t *out)
{
    irq_set_enabled(METER_IRQ, false);
    out->pulses = g_st.pulses; out->high_min = g_st.high_min; out->high_max = g_st.high_max;
    out->high_sum = g_st.high_sum; out->per_min = g_st.per_min; out->per_max = g_st.per_max;
    out->per_sum = g_st.per_sum; out->t_first_us = g_st.t_first_us; out->t_last_us = g_st.t_last_us;
    irq_set_enabled(METER_IRQ, true);
}
