#ifndef CAL_STORE_H
#define CAL_STORE_H
/*
 * Configuração e calibração da célula de carga na flash, em dois setores alternados.
 * Cada gravação vai para o setor MAIS ANTIGO, com contador crescente e CRC-32. Se faltar energia no meio,
 * o outro setor continua válido. Na leitura vale o setor válido com o maior contador.
 * Registro (36 bytes, little-endian, resto da página em 0xFF):
 *   0 magic "TCAL" | 4 versão u16 + 0 | 8 contador u32 | 12 capacidade g u32 | 16 decim u8, cal_valid u8, 0 u16 |
 *   20 massa g u32 | 24 zero i32 | 28 span i32 | 32 CRC-32 dos bytes 0..31
 */
#include <stdbool.h>
#include <stdint.h>
#include "hal_flash.h"

#define CAL_STORE_VERSION 1u
#define CAL_RECORD_BYTES  36u

typedef struct {
    uint32_t capacity_g;
    uint8_t  decim;
    bool     cal_valid;
    uint32_t cal_mass_g;
    int32_t  zero_raw;
    int32_t  span_raw;
} cal_data_t;

typedef struct {
    const hal_flash_ops_t *ops;
    int8_t   last_idx;   /* setor do registro mais novo; -1 se não há */
    uint32_t seq;        /* contador do registro mais novo */
} cal_store_t;

typedef enum { CAL_LOAD_OK = 0, CAL_LOAD_EMPTY } cal_load_t;

void cal_store_init(cal_store_t *st, const hal_flash_ops_t *ops);
/* Lê os dois setores. CAL_LOAD_EMPTY: nenhum registro válido (flash vazia, CRC ruim ou versão desconhecida). */
cal_load_t cal_store_load(cal_store_t *st, cal_data_t *out);
/* Grava no setor mais antigo e confere lendo de volta. false se algo falhou (o registro antigo continua válido). */
bool cal_store_save(cal_store_t *st, const cal_data_t *d);
/* Apaga os dois setores. */
bool cal_store_erase(cal_store_t *st);

/* Exposto para teste */
void cal_record_encode(uint8_t page[HAL_FLASH_PAGE_BYTES], uint32_t seq, const cal_data_t *d);
bool cal_record_decode(const uint8_t page[HAL_FLASH_PAGE_BYTES], uint32_t *seq, cal_data_t *d);

#endif
