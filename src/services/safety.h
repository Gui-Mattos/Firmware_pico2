#ifndef SAFETY_H
#define SAFETY_H
/*
 * Segurança: falhas críticas travadas (latched) e regras de JOG em falha. C puro, sem hardware.
 * Em falha crítica quem chama para os pulsos na hora; o driver segue habilitado e as garras ficam como estão (D14).
 * O reconhecimento só limpa a falha se a causa sumiu.
 */
#include <stdbool.h>
#include <stdint.h>

enum {
    SAFE_F_LIMIT_MIN = 1u << 0,
    SAFE_F_LIMIT_MAX = 1u << 1,
    SAFE_F_ESTOP     = 1u << 2,
    SAFE_F_OVERLOAD  = 1u << 3,
    SAFE_F_UNDERFLOW = 1u << 4,   /* evento: o gerador de passos ficou sem período */
    SAFE_F_NO_SAMPLE = 1u << 5    /* evento: deslocamento grande sem força (amostra ausente) */
};

typedef struct {
    bool limit_min;      /* já filtradas; true = acionado (inclui fio rompido) */
    bool limit_max;
    bool estop;
    bool underflow;      /* true só no ciclo em que o evento ocorreu */
    bool no_sample;      /* idem */
} safety_inputs_t;

typedef struct {
    uint32_t latched;    /* falhas travadas */
    uint32_t active;     /* causas presentes neste ciclo (menos o evento de subfluxo) */
    uint8_t  over_cnt;   /* amostras brutas seguidas acima do limite */
} safety_t;

void safety_init(safety_t *s);

/* A cada amostra BRUTA do HX711. limit_n <= 0: sobrecarga desligada (célula não calibrada). */
void safety_force_sample(safety_t *s, float force_n, float limit_n);

/* A cada ciclo. Devolve a máscara das falhas que travaram AGORA (0 = nada novo). */
uint32_t safety_update(safety_t *s, const safety_inputs_t *in);

bool safety_critical(const safety_t *s);                       /* há falha travada */
bool safety_try_ack(safety_t *s, const safety_inputs_t *in);   /* limpa se nenhuma causa persiste; true se ficou limpo */
bool safety_jog_allowed(const safety_t *s, bool forward);      /* regras de limites e de falha */
const char *safety_fault_name(uint32_t single_bit);

#endif
