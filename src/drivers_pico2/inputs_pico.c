#include "hal_inputs.h"
#include "board_pins.h"
#include "hardware/gpio.h"

static void in_pin(uint pin)
{
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);       /* pull-up interno funciona no A2 (só o pull-down falha, errata E9) */
}

void hal_inputs_init(void)
{
    in_pin(PIN_IN_REF);
    in_pin(PIN_IN_LIMIT_MIN);
    in_pin(PIN_IN_LIMIT_MAX);
    in_pin(PIN_IN_ESTOP_MON);
}

inputs_raw_t hal_inputs_read(void)
{
    const uint32_t v = gpio_get_all();
    inputs_raw_t r;
    r.ref = ((v >> PIN_IN_REF) & 1u) != 0u;
    r.limit_min = ((v >> PIN_IN_LIMIT_MIN) & 1u) != 0u;
    r.limit_max = ((v >> PIN_IN_LIMIT_MAX) & 1u) != 0u;
    r.estop = ((v >> PIN_IN_ESTOP_MON) & 1u) != 0u;
    return r;
}
