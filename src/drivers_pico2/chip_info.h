#ifndef CHIP_INFO_H
#define CHIP_INFO_H
#include <stdbool.h>
#include <stdint.h>

/* Revisão lida do registrador SYSINFO CHIP_ID (rp2350_chip_version()).
 * O usuário informou stepping A2, que corresponde à revisão 2 (conferir no datasheet, SYSINFO). */
uint8_t chip_revision(void);

/* Errata RP2350-E9 (pull-down interno falha com a entrada habilitada): afeta só o A2. */
static inline bool chip_has_errata_e9(uint8_t revision) { return revision <= 2u; }

#endif
