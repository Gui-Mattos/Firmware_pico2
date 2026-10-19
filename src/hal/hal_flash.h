#ifndef HAL_FLASH_H
#define HAL_FLASH_H
/*
 * Armazenamento persistente em DOIS setores de flash (índices 0 e 1), de 4 KB cada.
 * Cada operação trabalha com UMA página de 256 bytes no início do setor.
 * Apagar um setor trava o processador por dezenas de ms: só chamar fora de ensaio.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HAL_FLASH_PAGE_BYTES 256u

typedef struct {
    void *ctx;
    bool (*erase_sector)(void *ctx, uint8_t idx);
    bool (*write_page)(void *ctx, uint8_t idx, const uint8_t page[HAL_FLASH_PAGE_BYTES]);
    bool (*read_page)(void *ctx, uint8_t idx, uint8_t page[HAL_FLASH_PAGE_BYTES]);
} hal_flash_ops_t;

#endif
