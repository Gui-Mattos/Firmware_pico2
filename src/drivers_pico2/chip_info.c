#include "chip_info.h"
#include "pico.h"

uint8_t chip_revision(void)
{
    return rp2350_chip_version();
}
