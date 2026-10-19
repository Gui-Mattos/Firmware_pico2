#ifndef HAL_HX711_H
#define HAL_HX711_H
#include <stdbool.h>
#include <stdint.h>
/* ADC HX711 (canal A, ganho 128). O módulo amostra sozinho a 80 SPS (RATE fixo no módulo). */
void hal_hx711_init(void);
/* Sem bloquear: true se havia uma palavra nova de 24 bits (complemento de dois, nos 24 bits menos significativos). */
bool hal_hx711_read(uint32_t *word);
#endif
