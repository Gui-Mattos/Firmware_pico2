#ifndef CRC16_H
#define CRC16_H
#include <stddef.h>
#include <stdint.h>

/* CRC-16/MODBUS (poli 0xA001 refletido, inicial 0xFFFF). Em quadros RTU vai no fim, byte menos significativo primeiro. */
uint16_t crc16_modbus(const uint8_t *data, size_t len);

#endif
