#include "hal_log.h"
#include <stdarg.h>
#include <stdio.h>
#include "pico/stdio.h"
#include "pico/stdlib.h"
#include "pico/stdio_usb.h"
#include "tusb.h"

#define HAL_LOG_LINE_MAX 400u   /* maior que PROTO_OUT_MAX (320) e que as linhas de texto do CLI */

static uint32_t s_dropped;
static uint32_t s_fifo_cap;     /* capacidade do FIFO de saída (o maior "disponível" já visto = FIFO vazio) */

void hal_log_init(void)
{
    stdio_init_all();
}

bool hal_log_wait_connection(uint32_t timeout_ms)
{
    const absolute_time_t end = make_timeout_time_ms(timeout_ms);
    while (!stdio_usb_connected()) {
        if (absolute_time_diff_us(get_absolute_time(), end) <= 0) {
            return false;
        }
        sleep_ms(10);
    }
    return true;
}

void hal_log(const char *fmt, ...)
{
    char buf[HAL_LOG_LINE_MAX];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) {
        return;
    }
    if ((size_t)n >= sizeof buf) {
        n = (int)sizeof buf - 1;   /* cortada: só texto de log chega a isso (JSON cabe em PROTO_OUT_MAX) */
        buf[n - 1] = '\n';
    }
    if (!stdio_usb_connected()) {
        return;                    /* ninguém com a porta aberta */
    }
    /* Inteira ou nada: com o FIFO sem espaço para a linha toda, o PC não está acompanhando. Esperar travaria o laço
     * de controle (fins de curso, passos); cortar a linha emendaria duas mensagens JSON. A leitura do FIFO é feita
     * fora do mutex do stdio, mas o USB em segundo plano só ESVAZIA o FIFO: o espaço visto aqui só pode crescer. */
    const uint32_t avail = tud_cdc_write_available();
    if (avail > s_fifo_cap) {
        s_fifo_cap = avail;
    }
    if (avail < (uint32_t)n && avail < s_fifo_cap) {
        s_dropped++;
        return;
    }
    (void)stdio_put_string(buf, n, false, false);   /* sem "\r\n": a GUI e o script aceitam "\n" */
}

uint32_t hal_log_tx_dropped(void)
{
    return s_dropped;
}

int hal_log_getchar(void)
{
    const int c = getchar_timeout_us(0);
    return (c == PICO_ERROR_TIMEOUT) ? -1 : c;
}
