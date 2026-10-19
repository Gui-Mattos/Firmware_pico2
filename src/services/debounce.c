#include "debounce.h"

void deb_init(debounce_t *d, uint16_t need_ticks, bool initial)
{
    d->need = need_ticks == 0u ? 1u : need_ticks;
    d->cnt = 0u;
    d->state = initial;
}

void deb_force(debounce_t *d, bool state)
{
    d->state = state;
    d->cnt = 0u;
}

bool deb_update(debounce_t *d, bool raw)
{
    if (raw == d->state) {
        d->cnt = 0u;
    } else if (++d->cnt >= d->need) {
        d->state = raw;
        d->cnt = 0u;
    }
    return d->state;
}
