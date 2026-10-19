#ifndef FLASH_PICO_H
#define FLASH_PICO_H
#include "hal_flash.h"
/* Dois setores de 4 KB no FIM da flash (PICO_FLASH_SIZE_BYTES). O código recusa operar se o binário
 * chegar a esses setores. Apagar/gravar usa flash_safe_execute (interrupções desligadas, executa da RAM)
 * e trava o processador por dezenas de ms: só fora de ensaio. */
const hal_flash_ops_t *flash_pico_ops(void);
#endif
