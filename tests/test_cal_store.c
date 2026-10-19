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
           a->cal_mass_g == b->cal_mass_g && a->zero_raw == b->zero_raw && a->span_raw == b->span_raw;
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
    CHECK_EQ(page[36], 0xFF);                       /* resto da página fica em 0xFF */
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
    page[4] = 2;                                    /* versão desconhecida, CRC refeito de propósito */
    {
        const uint32_t c = crc32_ieee(page, 32u);
        page[32] = (uint8_t)c; page[33] = (uint8_t)(c >> 8); page[34] = (uint8_t)(c >> 16); page[35] = (uint8_t)(c >> 24);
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
    MU_DONE();
}
