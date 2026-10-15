#include "test_end.h"

void rupture_init(rupture_t *r, const rupture_cfg_t *cfg)
{
    r->cfg = *cfg;
    r->fmax_n = 0.0f;
    r->t_fmax_us = 0u;
    r->dropping = false;
    r->t_drop_us = 0u;
}

bool rupture_update(rupture_t *r, uint64_t t_us, float force_n)
{
    if (force_n > r->fmax_n) {
        r->fmax_n = force_n;
        r->t_fmax_us = t_us;
        r->dropping = false;
        return false;
    }
    if (r->fmax_n < r->cfg.min_force_n) {
        r->dropping = false;
        return false;
    }
    const float threshold = r->fmax_n * (1.0f - r->cfg.drop_fraction);
    if (force_n > threshold) {
        r->dropping = false;
        return false;
    }
    if (!r->dropping) {
        r->dropping = true;
        r->t_drop_us = t_us;
    }
    return (t_us - r->t_drop_us) >= (uint64_t)r->cfg.confirm_us;
}

float rupture_fmax(const rupture_t *r)
{
    return r->fmax_n;
}

uint64_t rupture_drop_start_us(const rupture_t *r)
{
    return r->t_drop_us;
}

void overload_init(overload_t *o, float limit_n, uint8_t needed)
{
    o->limit_n = limit_n;
    o->needed = needed;
    o->count = 0u;
}

bool overload_update(overload_t *o, float raw_force_n)
{
    if (raw_force_n > o->limit_n) {
        if (o->count < 255u) {
            o->count++;
        }
    } else {
        o->count = 0u;
    }
    return o->count >= o->needed;
}
