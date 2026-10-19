#include "flash_pico.h"
#include <string.h>
#include "hardware/address_mapped.h"
#include "hardware/flash.h"
#include "pico/flash.h"
#include "pico/stdlib.h"

#define NUM_SECTORS 2u
#define FLASH_LOCK_TIMEOUT_MS 100u

extern char __flash_binary_end;   /* símbolo do linker: fim da imagem na flash */

static uint32_t sector_offset(uint8_t idx)
{
    return (uint32_t)PICO_FLASH_SIZE_BYTES - (NUM_SECTORS - idx) * FLASH_SECTOR_SIZE;
}

static bool region_ok(uint8_t idx)
{
    if (idx >= NUM_SECTORS) {
        return false;
    }
    /* a imagem não pode encostar nos setores de dados */
    return (uintptr_t)&__flash_binary_end <= (uintptr_t)(XIP_BASE + sector_offset(0));
}

typedef struct {
    uint32_t offset;
    const uint8_t *data;
} flash_job_t;

static void job_erase(void *p)
{
    const flash_job_t *j = p;
    flash_range_erase(j->offset, FLASH_SECTOR_SIZE);
}

static void job_write(void *p)
{
    const flash_job_t *j = p;
    flash_range_program(j->offset, j->data, FLASH_PAGE_SIZE);
}

static bool op_erase(void *ctx, uint8_t idx)
{
    (void)ctx;
    if (!region_ok(idx)) {
        return false;
    }
    flash_job_t j = { sector_offset(idx), NULL };
    return flash_safe_execute(job_erase, &j, FLASH_LOCK_TIMEOUT_MS) == PICO_OK;
}

static bool op_write(void *ctx, uint8_t idx, const uint8_t page[HAL_FLASH_PAGE_BYTES])
{
    (void)ctx;
    if (!region_ok(idx)) {
        return false;
    }
    flash_job_t j = { sector_offset(idx), page };
    return flash_safe_execute(job_write, &j, FLASH_LOCK_TIMEOUT_MS) == PICO_OK;
}

static bool op_read(void *ctx, uint8_t idx, uint8_t page[HAL_FLASH_PAGE_BYTES])
{
    (void)ctx;
    if (!region_ok(idx)) {
        return false;
    }
    memcpy(page, (const void *)(XIP_BASE + sector_offset(idx)), HAL_FLASH_PAGE_BYTES);
    return true;
}

const hal_flash_ops_t *flash_pico_ops(void)
{
    static const hal_flash_ops_t ops = { NULL, op_erase, op_write, op_read };
    return &ops;
}
