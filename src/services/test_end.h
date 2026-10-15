#ifndef TEST_END_H
#define TEST_END_H
#include <stdbool.h>
#include <stdint.h>

/* --- Detecção de ruptura (decisão do usuário, 15/10/2026) ---
 * Ruptura = força abaixo de (1 - drop_fraction) * máximo, mantida de forma contínua por confirm_us.
 * Um novo máximo, ou qualquer amostra acima do limiar, zera a contagem.
 * Só vale depois que o máximo ultrapassa min_force_n (ignora ruído). */
typedef struct {
    float    drop_fraction;
    uint32_t confirm_us;
    float    min_force_n;
} rupture_cfg_t;

typedef struct {
    rupture_cfg_t cfg;
    float    fmax_n;
    uint64_t t_fmax_us;
    bool     dropping;
    uint64_t t_drop_us;   /* instante da primeira amostra abaixo do limiar */
} rupture_t;

void rupture_init(rupture_t *r, const rupture_cfg_t *cfg);
/* Alimentar com a força FILTRADA e o carimbo de tempo da amostra. Devolve true quando a ruptura é confirmada. */
bool rupture_update(rupture_t *r, uint64_t t_us, float force_n);
float rupture_fmax(const rupture_t *r);
/* Instante em que a queda começou (use este para o deslocamento na ruptura, não o da confirmação). */
uint64_t rupture_drop_start_us(const rupture_t *r);

/* --- Sobrecarga: N amostras BRUTAS seguidas acima do limite --- */
typedef struct {
    float   limit_n;
    uint8_t needed;
    uint8_t count;
} overload_t;

void overload_init(overload_t *o, float limit_n, uint8_t needed);
bool overload_update(overload_t *o, float raw_force_n);

#endif
