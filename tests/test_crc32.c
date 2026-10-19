#include <string.h>
#include "crc32.h"
#include "minunit.h"

static void test_vectors(void)
{
    CHECK_EQ(crc32_ieee((const uint8_t *)"123456789", 9), 0xCBF43926u);
    CHECK_EQ(crc32_ieee((const uint8_t *)"", 0), 0u);
    const uint8_t zeros[4] = { 0, 0, 0, 0 };
    CHECK_EQ(crc32_ieee(zeros, 4), 0x2144DF1Cu);
}

int main(void)
{
    RUN(test_vectors);
    MU_DONE();
}
