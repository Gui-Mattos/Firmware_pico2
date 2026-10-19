#include "inputs_ctl.h"
#include "machine_config.h"

void inputs_ctl_init(inputs_ctl_t *c)
{
    deb_init(&c->d_ref, IN_DEBOUNCE_REF_MS, false);
    deb_init(&c->d_min, IN_DEBOUNCE_LIMIT_MS, true);
    deb_init(&c->d_max, IN_DEBOUNCE_LIMIT_MS, true);
    deb_init(&c->d_estop, IN_DEBOUNCE_ESTOP_MS, true);
    c->seeded = false;
    c->ref = false;
    c->safety.limit_min = true;
    c->safety.limit_max = true;
    c->safety.estop = true;
    c->safety.underflow = false;
}

void inputs_ctl_tick(inputs_ctl_t *c, inputs_raw_t raw)
{
    if (!c->seeded) {
        c->seeded = true;
        deb_force(&c->d_ref, raw.ref == (IN_REF_ACTIVE_LEVEL != 0));
        deb_force(&c->d_min, raw.limit_min == (IN_LIMIT_ACTIVE_LEVEL != 0));
        deb_force(&c->d_max, raw.limit_max == (IN_LIMIT_ACTIVE_LEVEL != 0));
        deb_force(&c->d_estop, raw.estop == (IN_ESTOP_ACTIVE_LEVEL != 0));
    }
    c->ref = deb_update(&c->d_ref, raw.ref == (IN_REF_ACTIVE_LEVEL != 0));
    c->safety.limit_min = deb_update(&c->d_min, raw.limit_min == (IN_LIMIT_ACTIVE_LEVEL != 0));
    c->safety.limit_max = deb_update(&c->d_max, raw.limit_max == (IN_LIMIT_ACTIVE_LEVEL != 0));
    c->safety.estop = deb_update(&c->d_estop, raw.estop == (IN_ESTOP_ACTIVE_LEVEL != 0));
}
