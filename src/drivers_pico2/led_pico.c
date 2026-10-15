#include "hal_led.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"

/* LED da placa (GPIO25 na Pico 2). O LED de RUN do painel (PIN_LED_RUN) entra no passo de segurança. */
void hal_led_init(void)
{
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    gpio_put(PICO_DEFAULT_LED_PIN, 0);
}

void hal_led_set(bool on)
{
    gpio_put(PICO_DEFAULT_LED_PIN, on);
}
