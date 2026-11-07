#ifndef CAL_STORE_H
#define CAL_STORE_H
/*
 * Configuração e calibração da célula de carga na flash, em dois setores alternados.
 * Cada gravação vai para o setor MAIS ANTIGO, com contador crescente e CRC-32. Se faltar energia no meio,
 * o outro setor continua válido. Na leitura vale o setor válido com o maior contador.
 * Registro versão 2 (52 bytes, little-endian, resto da página em 0xFF), firmware v0.6.2:
 *   0 magic "TCAL" | 4 versão u32 | 8 contador de gravações u32 | 12 capacidade g u32 |
 *   16 decim u8, cal_valid u8, abertura u16 | 20 massa g u32 | 24 zero i32 | 28 span i32 |
 *   32 número de calibrações u32 | 36, 40, 44 data/hora das 3 últimas calibrações (s desde 1970, UTC; a mais recente
 *   primeiro; 0 = sem data) | 48 CRC-32 dos bytes 0..47
 * Versão 1 (até a v0.6.1): os mesmos campos até o byte 31 e o CRC no byte 32. Continua sendo lida (sem contador e sem
 * datas); a próxima gravação já sai na versão 2.
 * Abertura de ensaio (v0.6.1): 0 = não definida (usa o padrão).
 */
#include <stdbool.h>
#include <stdint.h>
#include "hal_flash.h"

#define CAL_STORE_VERSION 2u
#define CAL_RECORD_BYTES  52u
#define CAL_HISTORY       3u   /* datas guardadas das últimas calibrações */

typedef struct {
    uint32_t capacity_g;
    uint8_t  decim;
    bool     cal_valid;
    uint32_t cal_mass_g;
    int32_t  zero_raw;
    int32_t  span_raw;
    uint16_t gap_mm;     /* abertura de ensaio; 0 = não definida */
    uint32_t cal_count;  /* quantas calibrações já foram gravadas */
    uint32_t cal_ts[CAL_HISTORY];   /* data/hora (s desde 1970, UTC) das últimas, a mais recente em [0]; 0 = sem data */
} cal_data_t;

typedef struct {
    const hal_flash_ops_t *ops;
    int8_t   last_idx;   /* setor do registro mais novo; -1 se não há */
    uint32_t seq;        /* contador do registro mais novo */
    bool       has_cur;  /* cur = cópia do registro mais novo (carregado ou gravado) */
    cal_data_t cur;
} cal_store_t;

typedef enum { CAL_LOAD_OK = 0, CAL_LOAD_EMPTY } cal_load_t;

void cal_store_init(cal_store_t *st, const hal_flash_ops_t *ops);
/* Lê os dois setores. CAL_LOAD_EMPTY: nenhum registro válido (flash vazia, CRC ruim ou versão desconhecida). */
cal_load_t cal_store_load(cal_store_t *st, cal_data_t *out);
/* Grava no setor mais antigo e confere lendo de volta. false se algo falhou (o registro antigo continua válido). */
bool cal_store_save(cal_store_t *st, const cal_data_t *d);
/* Grava só a abertura de ensaio: parte do registro atual (ou de *base se a flash está vazia) e troca a abertura.
 * A calibração gravada não muda. */
bool cal_store_save_gap(cal_store_t *st, uint16_t gap_mm, const cal_data_t *base);
/* Registra uma calibração nova em *d: soma 1 ao contador e põe a data em cal_ts[0] (as anteriores descem). */
void cal_data_note_calibration(cal_data_t *d, uint32_t unix_s);
/* Abertura gravada (0 se não há registro ou não foi definida). */
uint16_t cal_store_gap_mm(const cal_store_t *st);
/* Apaga os dois setores. */
bool cal_store_erase(cal_store_t *st);

/* Exposto para teste */
void cal_record_encode(uint8_t page[HAL_FLASH_PAGE_BYTES], uint32_t seq, const cal_data_t *d);
bool cal_record_decode(const uint8_t page[HAL_FLASH_PAGE_BYTES], uint32_t *seq, cal_data_t *d);

#endif
