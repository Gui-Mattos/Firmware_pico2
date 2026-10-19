#ifndef FAKE_FLASH_H
#define FAKE_FLASH_H
/* Flash falsa em RAM: 2 setores de 4 KB. Gravar só apaga bits (AND), como a flash de verdade.
 * Falhas injetáveis para simular queda de energia. */
#include <string.h>
#include "hal_flash.h"

typedef struct {
    uint8_t sector[2][4096];
    int  fail_erase_idx;       /* -1: sem falha; senão o setor cuja apagada falha (sem apagar nada) */
    int  fail_write_idx;       /* setor cuja gravação falha */
    int  write_partial_bytes;  /* quantos bytes chegam a ser gravados antes da "queda" */
    int  silent_corrupt_idx;   /* setor onde a gravação "dá certo" mas um bit sai errado */
    int  erases, writes;
} fake_flash_t;

static bool ff_erase(void *ctx, uint8_t idx)
{
    fake_flash_t *f = ctx;
    f->erases++;
    if (f->fail_erase_idx == (int)idx) {
        return false;
    }
    memset(f->sector[idx], 0xFF, sizeof f->sector[idx]);
    return true;
}

static bool ff_write(void *ctx, uint8_t idx, const uint8_t page[HAL_FLASH_PAGE_BYTES])
{
    fake_flash_t *f = ctx;
    f->writes++;
    size_t n = HAL_FLASH_PAGE_BYTES;
    const bool fail = (f->fail_write_idx == (int)idx);
    if (fail) {
        n = (size_t)f->write_partial_bytes;
    }
    for (size_t i = 0; i < n; i++) {
        f->sector[idx][i] &= page[i];
    }
    if (f->silent_corrupt_idx == (int)idx) {
        f->sector[idx][9] ^= 0x10;
    }
    return !fail;
}

static bool ff_read(void *ctx, uint8_t idx, uint8_t page[HAL_FLASH_PAGE_BYTES])
{
    const fake_flash_t *f = ctx;
    memcpy(page, f->sector[idx], HAL_FLASH_PAGE_BYTES);
    return true;
}

static void ff_init(fake_flash_t *f, hal_flash_ops_t *ops)
{
    memset(f->sector, 0xFF, sizeof f->sector);
    f->fail_erase_idx = -1;
    f->fail_write_idx = -1;
    f->write_partial_bytes = 0;
    f->silent_corrupt_idx = -1;
    f->erases = 0;
    f->writes = 0;
    ops->ctx = f;
    ops->erase_sector = ff_erase;
    ops->write_page = ff_write;
    ops->read_page = ff_read;
}
#endif
