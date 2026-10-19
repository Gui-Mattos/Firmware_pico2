#ifndef PERIOD_RING_H
#define PERIOD_RING_H
/*
 * Anel de períodos de passo (SPSC: um produtor, um consumidor). O laço principal empurra, a interrupção da PIO retira.
 * Os índices só crescem (módulo 2^32) e o tamanho é potência de 2, então "cheio" e "vazio" não dependem de laço.
 * Em máquina de núcleo único isso basta, desde que cada índice seja escrito por um lado só.
 */
#include <stdbool.h>
#include <stdint.h>
#include "machine_config.h"

typedef struct {
    uint32_t buf[STEP_RING_SIZE];
    volatile uint32_t head;   /* só o produtor escreve */
    volatile uint32_t tail;   /* só o consumidor escreve */
} period_ring_t;

void ring_init(period_ring_t *r);
bool ring_push(period_ring_t *r, uint32_t v);          /* false se cheio */
bool ring_pop(period_ring_t *r, uint32_t *v);          /* false se vazio */
uint32_t ring_count(const period_ring_t *r);
uint32_t ring_free(const period_ring_t *r);
void ring_clear(period_ring_t *r);                     /* só com o consumidor parado */

#endif
