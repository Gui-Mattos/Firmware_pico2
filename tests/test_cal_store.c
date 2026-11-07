#include <string.h>
#include "cal_store.h"
#include "crc32.h"
#include "fake_flash.h"
#include "minunit.h"

static cal_data_t sample(uint32_t cap, int32_t span)
{
    cal_data_t d = { cap, 2u, true, 2000u, -1234, span };
    return d;
}

static bool same(const cal_data_t *a, const cal_data_t *b)
{
    return a->capacity_g == b->capacity_g && a->decim == b->decim && a->cal_valid == b->cal_valid &&
           a->cal_mass_g == b->cal_mass_g && a->zero_raw == b->zero_raw && a->span_raw == b->span_raw &&
           a->gap_mm == b->gap_mm && a->cal_count == b->cal_count && a->cal_ts[0] == b->cal_ts[0] &&
           a->cal_ts[1] == b->cal_ts[1] && a->cal_ts[2] == b->cal_ts[2];
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* v0.6.2: registro versão 2 com contador e datas; o registro versão 1 continua sendo lido */
static void test_v2_history_and_v1_compat(void)
{
    uint8_t page[HAL_FLASH_PAGE_BYTES];
    uint32_t seq;
    cal_data_t d = sample(36000u, 500000), r;
    d.gap_mm = 180u;
    cal_data_note_calibration(&d, 1794000000u);
    cal_data_note_calibration(&d, 1794100000u);
    cal_data_note_calibration(&d, 1794200000u);
    cal_data_note_calibration(&d, 1794300000u);   /* a mais antiga sai */
    CHECK_EQ(d.cal_count, 4);
    CHECK_EQ(d.cal_ts[0], 1794300000u); CHECK_EQ(d.cal_ts[1], 1794200000u); CHECK_EQ(d.cal_ts[2], 1794100000u);
    cal_record_encode(page, 9u, &d);
    CHECK_EQ(page[4], 2);
    CHECK_EQ(page[52], 0xFF);
    CHECK(cal_record_decode(page, &seq, &r));
    CHECK(same(&d, &r));

    /* o mesmo registro como a v0.6.1 gravaria: versão 1, CRC no byte 32, resto em 0xFF */
    page[4] = 1;
    memset(&page[36], 0xFF, 16);
    put32(&page[32], crc32_ieee(page, 32u));
    CHECK(cal_record_decode(page, &seq, &r));
    CHECK_EQ(seq, 9);
    CHECK(r.cal_valid); CHECK_EQ(r.span_raw, 500000); CHECK_EQ(r.gap_mm, 180);
    CHECK_EQ(r.cal_count, 0); CHECK_EQ(r.cal_ts[0], 0);
    page[33] ^= 1u;                                 /* CRC v1 errado */
    CHECK(!cal_record_decode(page, &seq, &r));
}

/* v0.6.1: abertura de ensaio nos 2 bytes que eram reservados */
static void test_gap_field(void)
{
    uint8_t page[HAL_FLASH_PAGE_BYTES];
    uint32_t seq;
    cal_data_t d = sample(36000u, 500000), r;
    d.gap_mm = 0x01B4u;   /* 436: confere os dois bytes */
    cal_record_encode(page, 5u, &d);
    CHECK_EQ(page[18], 0xB4);
    CHECK_EQ(page[19], 0x01);
    CHECK(cal_record_decode(page, &seq, &r));
    CHECK_EQ(r.gap_mm, 436);

    /* registro gravado pela v0.6.0 ou anterior: bytes 18 e 19 em 0 -> abertura não definida, calibração vale */
    d.gap_mm = 0u;
    cal_record_encode(page, 6u, &d);
    CHECK(cal_record_decode(page, &seq, &r));
    CHECK_EQ(r.gap_mm, 0);
    CHECK(r.cal_valid);
    CHECK_EQ(r.span_raw, 500000);
}

static void test_save_gap_keeps_calibration(void)
{
    fake_flash_t f; hal_flash_ops_t ops; cal_store_t st; cal_data_t d, r, base = sample(10000u, 7), lc_now;
    ff_init(&f, &ops);
    cal_store_init(&st, &ops);
    CHECK_EQ(cal_store_load(&st, &r), CAL_LOAD_EMPTY);
    CHECK_EQ(cal_store_gap_mm(&st), 0);

    /* flash vazia: parte da base */
    base.cal_valid = false;
    CHECK(cal_store_save_gap(&st, 180u, &base));
    CHECK_EQ(cal_store_gap_mm(&st), 180);
    cal_store_init(&st, &ops);
    CHECK_EQ(cal_store_load(&st, &r), CAL_LOAD_OK);
    CHECK_EQ(r.gap_mm, 180);
    CHECK(!r.cal_valid);

    /* calibração gravada; mudar a abertura não mexe nela, mesmo com outra "base" */
    d = sample(36000u, 900000);
    d.gap_mm = cal_store_gap_mm(&st);   /* como faz o 'cal save' */
    CHECK(cal_store_save(&st, &d));
    lc_now = sample(1000u, 1);
    CHECK(cal_store_save_gap(&st, 120u, &lc_now));
    cal_store_init(&st, &ops);
    CHECK_EQ(cal_store_load(&st, &r), CAL_LOAD_OK);
    CHECK_EQ(r.gap_mm, 120);
    CHECK(r.cal_valid);
    CHECK_EQ(r.capacity_g, 36000);
    CHECK_EQ(r.span_raw, 900000);

    /* apagar tudo apaga também a abertura */
    CHECK(cal_store_erase(&st));
    CHECK_EQ(cal_store_gap_mm(&st), 0);
    CHECK_EQ(cal_store_load(&st, &r), CAL_LOAD_EMPTY);
}

static void test_record_roundtrip_and_corruption(void)
{
    uint8_t page[HAL_FLASH_PAGE_BYTES];
    cal_data_t d = sample(10000u, 860000), r;
    uint32_t seq = 0;
    cal_record_encode(page, 77u, &d);
    CHECK(cal_record_decode(page, &seq, &r));
    CHECK_EQ(seq, 77);
    CHECK(same(&d, &r));
    CHECK_EQ(page[CAL_RECORD_BYTES], 0xFF);         /* resto da página fica em 0xFF */
    CHECK_EQ(page[0], 'T');
    CHECK_EQ(page[3], 'L');
    /* qualquer bit trocado nos 36 bytes úteis derruba o registro */
    for (size_t i = 0; i < CAL_RECORD_BYTES; i++) {
        for (int b = 0; b < 8; b++) {
            uint8_t bad[HAL_FLASH_PAGE_BYTES];
            memcpy(bad, page, sizeof bad);
            bad[i] ^= (uint8_t)(1u << b);
            CHECK(!cal_record_decode(bad, &seq, &r));
        }
    }
    /* flash vazia */
    memset(page, 0xFF, sizeof page);
    CHECK(!cal_record_decode(page, &seq, &r));
}

static void test_version_and_flag_checked(void)
{
    uint8_t page[HAL_FLASH_PAGE_BYTES];
    cal_data_t d = sample(36000u, 500000), r;
    uint32_t seq;
    cal_record_encode(page, 1u, &d);
    page[4] = 3;                                    /* versão desconhecida, CRC refeito de propósito */
    {
        const uint32_t c = crc32_ieee(page, 48u);
        page[48] = (uint8_t)c; page[49] = (uint8_t)(c >> 8); page[50] = (uint8_t)(c >> 16); page[51] = (uint8_t)(c >> 24);
    }
    CHECK(!cal_record_decode(page, &seq, &r));
}

static void test_empty_save_load_alternate(void)
{
    fake_flash_t f; hal_flash_ops_t ops; cal_store_t st; cal_data_t d, r;
    ff_init(&f, &ops);
    cal_store_init(&st, &ops);
    CHECK_EQ(cal_store_load(&st, &r), CAL_LOAD_EMPTY);

    d = sample(36000u, 1000000);
    CHECK(cal_store_save(&st, &d));
    CHECK_EQ(st.last_idx, 0); CHECK_EQ(st.seq, 1);
    d.span_raw = 1000001;
    CHECK(cal_store_save(&st, &d));
    CHECK_EQ(st.last_idx, 1); CHECK_EQ(st.seq, 2);
    d.span_raw = 1000002;
    CHECK(cal_store_save(&st, &d));
    CHECK_EQ(st.last_idx, 0); CHECK_EQ(st.seq, 3);

    cal_store_t st2; cal_store_init(&st2, &ops);
    CHECK_EQ(cal_store_load(&st2, &r), CAL_LOAD_OK);
    CHECK(same(&d, &r));
    CHECK_EQ(st2.seq, 3); CHECK_EQ(st2.last_idx, 0);
}

static void test_power_loss_during_write_keeps_old(void)
{
    fake_flash_t f; hal_flash_ops_t ops; cal_store_t st; cal_data_t a = sample(36000u, 1000), b = sample(10000u, 2000), r;
    ff_init(&f, &ops); cal_store_init(&st, &ops);
    CHECK(cal_store_save(&st, &a));                  /* setor 0, seq 1 */
    for (int partial = 0; partial <= 36; partial += 5) {
        f.fail_write_idx = 1; f.write_partial_bytes = partial;
        CHECK(!cal_store_save(&st, &b));             /* "queda" no setor 1 */
        cal_store_t boot; cal_store_init(&boot, &ops);
        CHECK_EQ(cal_store_load(&boot, &r), CAL_LOAD_OK);
        CHECK(same(&a, &r));                         /* continua o registro antigo */
        CHECK_EQ(boot.seq, 1);
    }
    f.fail_write_idx = -1;
    CHECK(cal_store_save(&st, &b));                  /* depois da queda, a gravação normal volta a funcionar */
    cal_store_t boot; cal_store_init(&boot, &ops);
    CHECK_EQ(cal_store_load(&boot, &r), CAL_LOAD_OK);
    CHECK(same(&b, &r));
    CHECK_EQ(boot.seq, 2);
}

/* a gravação "dá certo" mas a flash guardou um bit errado: a conferência de leitura tem que pegar */
static void test_silent_corruption_detected(void)
{
    fake_flash_t f; hal_flash_ops_t ops; cal_store_t st; cal_data_t a = sample(36000u, 1000), b = sample(10000u, 2000), r;
    ff_init(&f, &ops); cal_store_init(&st, &ops);
    CHECK(cal_store_save(&st, &a));
    f.silent_corrupt_idx = 1;
    CHECK(!cal_store_save(&st, &b));
    CHECK_EQ(st.last_idx, 0); CHECK_EQ(st.seq, 1);       /* o estado em RAM não avança */
    cal_store_t boot; cal_store_init(&boot, &ops);
    CHECK_EQ(cal_store_load(&boot, &r), CAL_LOAD_OK);
    CHECK(same(&a, &r));
}

static void test_erase_failure_keeps_old(void)
{
    fake_flash_t f; hal_flash_ops_t ops; cal_store_t st; cal_data_t a = sample(36000u, 1000), b = sample(10000u, 2000), r;
    ff_init(&f, &ops); cal_store_init(&st, &ops);
    CHECK(cal_store_save(&st, &a));
    f.fail_erase_idx = 1;
    CHECK(!cal_store_save(&st, &b));
    cal_store_t boot; cal_store_init(&boot, &ops);
    CHECK_EQ(cal_store_load(&boot, &r), CAL_LOAD_OK);
    CHECK(same(&a, &r));
}

static void test_bit_rot_in_newest_falls_back(void)
{
    fake_flash_t f; hal_flash_ops_t ops; cal_store_t st; cal_data_t a = sample(36000u, 1000), b = sample(10000u, 2000), r;
    ff_init(&f, &ops); cal_store_init(&st, &ops);
    CHECK(cal_store_save(&st, &a));   /* setor 0 */
    CHECK(cal_store_save(&st, &b));   /* setor 1 (mais novo) */
    f.sector[1][12] ^= 0x01;          /* corrompe o mais novo */
    cal_store_t boot; cal_store_init(&boot, &ops);
    CHECK_EQ(cal_store_load(&boot, &r), CAL_LOAD_OK);
    CHECK(same(&a, &r));
    CHECK_EQ(boot.last_idx, 0);
    f.sector[0][12] ^= 0x01;          /* e o outro também */
    CHECK_EQ(cal_store_load(&boot, &r), CAL_LOAD_EMPTY);
}

static void test_sequence_wraparound(void)
{
    fake_flash_t f; hal_flash_ops_t ops; cal_data_t a = sample(36000u, 1), b = sample(10000u, 2), r;
    ff_init(&f, &ops);
    cal_record_encode(f.sector[0], 0xFFFFFFFFu, &a);
    cal_record_encode(f.sector[1], 0u, &b);          /* 0 vem depois de 0xFFFFFFFF */
    cal_store_t st; cal_store_init(&st, &ops);
    CHECK_EQ(cal_store_load(&st, &r), CAL_LOAD_OK);
    CHECK(same(&b, &r));
    CHECK_EQ(st.last_idx, 1);
}

static void test_erase_all(void)
{
    fake_flash_t f; hal_flash_ops_t ops; cal_store_t st; cal_data_t a = sample(36000u, 1000), r;
    ff_init(&f, &ops); cal_store_init(&st, &ops);
    CHECK(cal_store_save(&st, &a));
    CHECK(cal_store_save(&st, &a));
    CHECK(cal_store_erase(&st));
    CHECK_EQ(cal_store_load(&st, &r), CAL_LOAD_EMPTY);
}

int main(void)
{
    RUN(test_record_roundtrip_and_corruption);
    RUN(test_version_and_flag_checked);
    RUN(test_empty_save_load_alternate);
    RUN(test_power_loss_during_write_keeps_old);
    RUN(test_silent_corruption_detected);
    RUN(test_erase_failure_keeps_old);
    RUN(test_bit_rot_in_newest_falls_back);
    RUN(test_sequence_wraparound);
    RUN(test_erase_all);
    RUN(test_gap_field);
    RUN(test_v2_history_and_v1_compat);
    RUN(test_save_gap_keeps_calibration);
    MU_DONE();
}
