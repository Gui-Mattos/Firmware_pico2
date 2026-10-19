#include "hal_grips.h"
#include "board_pins.h"
#include "hardware/gpio.h"

static bool g_closed;

void hal_grips_init(void)
{
    gpio_init(PIN_OUT_GRIPS);
    gpio_put(PIN_OUT_GRIPS, 0);          /* nível definido ANTES de virar saída: sem pulso espúrio */
    gpio_set_dir(PIN_OUT_GRIPS, GPIO_OUT);
    g_closed = false;
}

void hal_grips_set(bool closed)
{
    g_closed = closed;
    gpio_put(PIN_OUT_GRIPS, closed ? 1 : 0);
}

bool hal_grips_get(void)
{
    return g_closed;
}
