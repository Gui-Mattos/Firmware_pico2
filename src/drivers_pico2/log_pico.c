#include "hal_log.h"
#include <stdarg.h>
#include <stdio.h>
#include "pico/stdio.h"
#include "pico/stdlib.h"
#include "pico/stdio_usb.h"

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
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}

int hal_log_getchar(void)
{
    const int c = getchar_timeout_us(0);
    return (c == PICO_ERROR_TIMEOUT) ? -1 : c;
}
