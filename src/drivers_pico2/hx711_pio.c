#include "hal_hx711.h"
#include "board_pins.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "hx711.pio.h"

#define HX711_PIO pio0
#define HX711_SM  0u
#define HX711_PIO_HZ 2500000.0f   /* 1 ciclo = 0,4 us */

void hal_hx711_init(void)
{
    const uint offset = (uint)pio_add_program(HX711_PIO, &hx711_program);
    pio_sm_config c = hx711_program_get_default_config(offset);
    sm_config_set_in_pins(&c, PIN_HX711_DOUT);
    sm_config_set_sideset_pins(&c, PIN_HX711_SCK);
    sm_config_set_in_shift(&c, false, true, 24);          /* MSB primeiro, autopush com 24 bits */
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);        /* FIFO de recepção com 8 posições */
    sm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / HX711_PIO_HZ);

    pio_gpio_init(HX711_PIO, PIN_HX711_SCK);
    pio_gpio_init(HX711_PIO, PIN_HX711_DOUT);
    /* Pull-up interno em DOUT (errata E9: só o pull-down falha). Módulo ausente = DOUT alto = sem amostras. */
    gpio_pull_up(PIN_HX711_DOUT);

    pio_sm_init(HX711_PIO, HX711_SM, offset, &c);
    pio_sm_set_pins_with_mask(HX711_PIO, HX711_SM, 0u, 1u << PIN_HX711_SCK);                 /* SCK baixo */
    pio_sm_set_pindirs_with_mask(HX711_PIO, HX711_SM, 1u << PIN_HX711_SCK,
                                 (1u << PIN_HX711_SCK) | (1u << PIN_HX711_DOUT));            /* SCK saída, DOUT entrada */
    pio_sm_set_enabled(HX711_PIO, HX711_SM, true);
}

bool hal_hx711_read(uint32_t *word)
{
    if (pio_sm_is_rx_fifo_empty(HX711_PIO, HX711_SM)) {
        return false;
    }
    *word = pio_sm_get(HX711_PIO, HX711_SM);
    return true;
}
