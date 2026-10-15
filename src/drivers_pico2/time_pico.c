#include "hal_time.h"
#include "pico/time.h"

uint64_t hal_time_us(void)
{
    return time_us_64();
}
