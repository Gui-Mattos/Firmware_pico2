#include "period_ring.h"

#define MASK (STEP_RING_SIZE - 1u)
_Static_assert((STEP_RING_SIZE & (STEP_RING_SIZE - 1u)) == 0u, "STEP_RING_SIZE deve ser potencia de 2");

void ring_init(period_ring_t *r)
{
    r->head = 0u;
    r->tail = 0u;
}

uint32_t ring_count(const period_ring_t *r)
{
    return r->head - r->tail;
}

uint32_t ring_free(const period_ring_t *r)
{
    return STEP_RING_SIZE - ring_count(r);
}

bool ring_push(period_ring_t *r, uint32_t v)
{
    if (ring_count(r) >= STEP_RING_SIZE) {
        return false;
    }
    r->buf[r->head & MASK] = v;
    r->head = r->head + 1u;
    return true;
}

bool ring_pop(period_ring_t *r, uint32_t *v)
{
    if (ring_count(r) == 0u) {
        return false;
    }
    *v = r->buf[r->tail & MASK];
    r->tail = r->tail + 1u;
    return true;
}

void ring_clear(period_ring_t *r)
{
    r->tail = r->head;
}
