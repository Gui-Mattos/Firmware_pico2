#ifndef CRC32_H
#define CRC32_H
#include <stddef.h>
#include <stdint.h>

/* CRC-32/IEEE 802.3 (poli 0xEDB88320 refletido, inicial 0xFFFFFFFF, XOR final). Vetor: "123456789" -> 0xCBF43926. */
uint32_t crc32_ieee(const uint8_t *data, size_t len);

#endif
