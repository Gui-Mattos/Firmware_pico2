#ifndef HAL_TIME_H
#define HAL_TIME_H
#include <stdint.h>
/* Microssegundos desde o boot, 64 bits (não dá a volta). */
uint64_t hal_time_us(void);
#endif
