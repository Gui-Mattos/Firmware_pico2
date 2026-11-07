#include "cal_store.h"
#include <string.h>
#include "crc32.h"

#define MAGIC 0x4C414354u   /* "TCAL" em little-endian: 54 43 41 4C */

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void cal_record_encode(uint8_t page[HAL_FLASH_PAGE_BYTES], uint32_t seq, const cal_data_t *d)
{
    memset(page, 0xFF, HAL_FLASH_PAGE_BYTES);
    put_u32(&page[0], MAGIC);
    put_u32(&page[4], CAL_STORE_VERSION);
    put_u32(&page[8], seq);
    put_u32(&page[12], d->capacity_g);
    page[16] = d->decim;
    page[17] = d->cal_valid ? 1u : 0u;
    page[18] = (uint8_t)(d->gap_mm & 0xFFu);
    page[19] = (uint8_t)((d->gap_mm >> 8) & 0xFFu);
    put_u32(&page[20], d->cal_mass_g);
    put_u32(&page[24], (uint32_t)d->zero_raw);
    put_u32(&page[28], (uint32_t)d->span_raw);
    put_u32(&page[32], d->cal_count);
    for (uint32_t i = 0u; i < CAL_HISTORY; i++) {
        put_u32(&page[36u + 4u * i], d->cal_ts[i]);
    }
    put_u32(&page[48], crc32_ieee(page, 48u));
}

void cal_data_note_calibration(cal_data_t *d, uint32_t unix_s)
{
    d->cal_count++;
    for (uint32_t i = CAL_HISTORY - 1u; i > 0u; i--) {
        d->cal_ts[i] = d->cal_ts[i - 1u];
    }
    d->cal_ts[0] = unix_s;
}

bool cal_record_decode(const uint8_t page[HAL_FLASH_PAGE_BYTES], uint32_t *seq, cal_data_t *d)
{
    if (get_u32(&page[0]) != MAGIC) {
        return false;
    }
    const uint32_t ver = get_u32(&page[4]);
    if (ver == 1u) {
        if (get_u32(&page[32]) != crc32_ieee(page, 32u)) {
            return false;
        }
    } else if (ver == CAL_STORE_VERSION) {
        if (get_u32(&page[48]) != crc32_ieee(page, 48u)) {
            return false;
        }
    } else {
        return false;
    }
    if (page[17] > 1u) {
        return false;
    }
    *seq = get_u32(&page[8]);
    d->capacity_g = get_u32(&page[12]);
    d->decim = page[16];
    d->cal_valid = (page[17] == 1u);
    d->gap_mm = (uint16_t)(page[18] | (page[19] << 8));
    d->cal_mass_g = get_u32(&page[20]);
    d->zero_raw = (int32_t)get_u32(&page[24]);
    d->span_raw = (int32_t)get_u32(&page[28]);
    d->cal_count = 0u;
    for (uint32_t i = 0u; i < CAL_HISTORY; i++) {
        d->cal_ts[i] = 0u;
    }
    if (ver == CAL_STORE_VERSION) {
        d->cal_count = get_u32(&page[32]);
        for (uint32_t i = 0u; i < CAL_HISTORY; i++) {
            d->cal_ts[i] = get_u32(&page[36u + 4u * i]);
        }
    }
    return true;
}

void cal_store_init(cal_store_t *st, const hal_flash_ops_t *ops)
{
    st->ops = ops;
    st->last_idx = -1;
    st->seq = 0u;
    st->has_cur = false;
}

/* a mais nova: diferença com sinal, para o contador poder dar a volta */
static bool newer(uint32_t a, uint32_t b)
{
    return (int32_t)(a - b) > 0;
}

cal_load_t cal_store_load(cal_store_t *st, cal_data_t *out)
{
    bool have = false;
    st->last_idx = -1;
    st->seq = 0u;
    for (uint8_t idx = 0u; idx < 2u; idx++) {
        uint8_t page[HAL_FLASH_PAGE_BYTES];
        cal_data_t d;
        uint32_t seq;
        if (!st->ops->read_page(st->ops->ctx, idx, page)) {
            continue;
        }
        if (!cal_record_decode(page, &seq, &d)) {
            continue;
        }
        if (!have || newer(seq, st->seq)) {
            have = true;
            st->seq = seq;
            st->last_idx = (int8_t)idx;
            *out = d;
        }
    }
    st->has_cur = have;
    if (have) {
        st->cur = *out;
    }
    return have ? CAL_LOAD_OK : CAL_LOAD_EMPTY;
}

bool cal_store_save(cal_store_t *st, const cal_data_t *d)
{
    const uint8_t target = (st->last_idx == 0) ? 1u : 0u;
    const uint32_t seq = st->seq + 1u;
    uint8_t page[HAL_FLASH_PAGE_BYTES];
    uint8_t back[HAL_FLASH_PAGE_BYTES];
    cal_data_t chk;
    uint32_t chk_seq;

    cal_record_encode(page, seq, d);
    if (!st->ops->erase_sector(st->ops->ctx, target)) {
        return false;
    }
    if (!st->ops->write_page(st->ops->ctx, target, page)) {
        return false;
    }
    if (!st->ops->read_page(st->ops->ctx, target, back)) {
        return false;
    }
    if (memcmp(page, back, HAL_FLASH_PAGE_BYTES) != 0 || !cal_record_decode(back, &chk_seq, &chk) || chk_seq != seq) {
        return false;
    }
    st->last_idx = (int8_t)target;
    st->seq = seq;
    st->has_cur = true;
    st->cur = *d;
    return true;
}

bool cal_store_save_gap(cal_store_t *st, uint16_t gap_mm, const cal_data_t *base)
{
    cal_data_t d = st->has_cur ? st->cur : *base;
    d.gap_mm = gap_mm;
    return cal_store_save(st, &d);
}

uint16_t cal_store_gap_mm(const cal_store_t *st)
{
    return st->has_cur ? st->cur.gap_mm : 0u;
}

bool cal_store_erase(cal_store_t *st)
{
    const bool a = st->ops->erase_sector(st->ops->ctx, 0u);
    const bool b = st->ops->erase_sector(st->ops->ctx, 1u);
    st->last_idx = -1;
    st->seq = 0u;
    st->has_cur = false;
    return a && b;
}
