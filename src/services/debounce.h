#ifndef DEBOUNCE_H
#define DEBOUNCE_H
/* Filtro de contato: a saída só muda depois de `need` ciclos seguidos com a entrada diferente. C puro. */
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t need;
    uint16_t cnt;
    bool state;
} debounce_t;

/* initial = estado assumido até a entrada provar o contrário (para chaves de segurança: o estado ACIONADO). */
void deb_init(debounce_t *d, uint16_t need_ticks, bool initial);
bool deb_update(debounce_t *d, bool raw);
void deb_force(debounce_t *d, bool state);   /* adota o estado já (na primeira leitura depois do boot) */

#endif
