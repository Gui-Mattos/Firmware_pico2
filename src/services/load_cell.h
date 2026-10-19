#ifndef LOAD_CELL_H
#define LOAD_CELL_H
/*
 * Célula de carga com HX711 (serviço de C puro, sem Pico SDK).
 * Entrada: palavra de 24 bits do ADC (complemento de dois) e o carimbo de tempo da amostra.
 * Filtro: mediana de 3 amostras (tira picos isolados) e média de "decim" medianas (taxa de saída = 80 / decim).
 * Força: (contagens - zero - tara) / contagens_por_kgf. Só vale com calibração válida.
 */
#include <stdbool.h>
#include <stdint.h>

#define LC_RAW_MIN (-8388608)
#define LC_RAW_MAX 8388607

typedef enum { LC_OK = 0, LC_NO_DATA, LC_TIMEOUT, LC_SATURATED, LC_FROZEN } lc_status_t;

typedef struct {
    bool     valid;
    uint32_t cal_mass_g;   /* massa de referência usada */
    int32_t  zero_raw;     /* leitura sem carga */
    int32_t  span_raw;     /* leitura com a massa de referência */
} lc_cal_t;

typedef struct {
    uint64_t t_us;         /* carimbo da última amostra bruta que formou esta saída */
    int32_t  raw;          /* última amostra bruta */
    float    counts;       /* contagens filtradas (sem descontar zero e tara) */
    bool     has_force;
    float    force_n;
    float    force_kgf;
} lc_sample_t;

typedef struct {
    uint32_t capacity_g;
    uint8_t  decim;                 /* 1, 2, 4 ou 8 */
    lc_cal_t cal;
    float    counts_per_kgf;        /* derivado da calibração; 0 se inválida */
    int32_t  tare_counts;
    /* filtro */
    int32_t  med[3];
    uint8_t  med_n;
    int32_t  acc;
    uint8_t  acc_n;
    float    last_counts;
    bool     has_counts;
    /* saúde */
    uint64_t t_last_us;
    int32_t  last_raw;
    uint16_t same_count;
    lc_status_t status;
} load_cell_t;

void lc_init(load_cell_t *lc, uint64_t now_us);

/* Extensão de sinal de 24 para 32 bits (só os 24 bits menos significativos importam). */
int32_t lc_sign_extend24(uint32_t word);

bool lc_set_capacity_g(load_cell_t *lc, uint32_t capacity_g);   /* false se fora de LC_CAPACITY_MIN_G..MAX_G */
bool lc_set_decim(load_cell_t *lc, uint8_t decim);              /* false se não for 1, 2, 4 ou 8 */
uint32_t lc_rate_sps(const load_cell_t *lc);                    /* 80 / decim */

/* Alimentar com cada palavra do HX711. Devolve true quando há uma amostra de saída filtrada em *out. */
bool lc_push(load_cell_t *lc, uint64_t t_us, uint32_t word, lc_sample_t *out);

/* Chamar com frequência (ex.: todo ciclo). Marca LC_TIMEOUT se passou LC_TIMEOUT_US sem amostra. */
lc_status_t lc_check(load_cell_t *lc, uint64_t now_us);

/* Calibração aplicada (em RAM). false se inválida. */
bool lc_apply_cal(load_cell_t *lc, const lc_cal_t *cal);
bool lc_force_valid(const load_cell_t *lc);
float lc_force_n_from_counts(const load_cell_t *lc, float counts);
float lc_force_kgf_from_counts(const load_cell_t *lc, float counts);
/* Força de uma amostra BRUTA (para a sobrecarga, sem filtro). 0 se não calibrada. */
float lc_raw_force_n(const load_cell_t *lc, int32_t raw);
/* Tara: zera a força na última leitura filtrada. false se ainda não há leitura. */
bool lc_tare(load_cell_t *lc);
/* Limite de sobrecarga para a capacidade atual: 5/6 da capacidade (30 kgf para 36 kg). */
float lc_overload_limit_n(const load_cell_t *lc);

/* --- Cálculo da calibração de dois pontos --- */
typedef enum {
    LC_CAL_OK = 0,
    LC_CAL_MASS_RANGE,     /* massa < 10% da capacidade, ou maior que a capacidade */
    LC_CAL_SPAN_SMALL,     /* resposta entre zero e massa pequena demais */
    LC_CAL_SPAN_NEGATIVE   /* sinal invertido: troque A+ e A- */
} lc_cal_result_t;

lc_cal_result_t lc_cal_compute(uint32_t capacity_g, uint32_t mass_g, int32_t zero_raw, int32_t span_raw, lc_cal_t *out);

/* --- Captura de N amostras brutas para zero ou span --- */
typedef enum { LC_CAP_OK = 0, LC_CAP_UNSTABLE, LC_CAP_SATURATED } lc_cap_result_t;

typedef struct {
    bool     active;
    uint16_t n;
    uint16_t target;
    int64_t  sum;
    int32_t  min;
    int32_t  max;
    bool     saturated;
} lc_capture_t;

void lc_capture_start(lc_capture_t *c, uint16_t target);
bool lc_capture_add(lc_capture_t *c, int32_t raw);   /* true quando completou */
lc_cap_result_t lc_capture_result(const lc_capture_t *c, int32_t *mean_raw);

#endif
