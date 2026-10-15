#include "crc16.h"
#include "minunit.h"

static void test_vectors(void)
{
    const uint8_t a[] = { 0x01, 0x03, 0x00, 0x00, 0x00, 0x01 };   /* quadro RTU: ... 84 0A */
    CHECK_EQ(crc16_modbus(a, sizeof a), 0x0A84);
    const uint8_t b[] = { 0x01, 0x03, 0x00, 0x00, 0x00, 0x0A };   /* ... C5 CD */
    CHECK_EQ(crc16_modbus(b, sizeof b), 0xCDC5);
    CHECK_EQ(crc16_modbus(NULL, 0), 0xFFFF);
}

static void test_frame_with_crc_checks_to_zero(void)
{
    uint8_t f[] = { 0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x84, 0x0A };
    CHECK_EQ(crc16_modbus(f, sizeof f), 0);   /* propriedade do CRC-16/MODBUS */
}

int main(void)
{
    RUN(test_vectors);
    RUN(test_frame_with_crc_checks_to_zero);
    MU_DONE();
}
