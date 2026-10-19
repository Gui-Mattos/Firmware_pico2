#include "stepper_ctl.h"
#include "hal_stepper.h"
#include "machine_config.h"

void stepper_ctl_init(stepper_ctl_t *c)
{
    *c = (stepper_ctl_t){ 0 };
    c->state = MV_IDLE;
}

bool stepper_ctl_busy(const stepper_ctl_t *c)
{
    return c->state == MV_RUNNING;
}

/* enche o anel com os próximos períodos */
static void fill_ring(stepper_ctl_t *c)
{
    while (step_gen_remaining(&c->gen) > 0u && hal_stepper_free() > 0u) {
        const uint32_t p = step_gen_next(&c->gen);
        if (p == 0u || !hal_stepper_push(p)) {
            break;
        }
    }
}

static mv_result_t begin_move(stepper_ctl_t *c, int32_t steps, sg_result_t planned)
{
    if (planned != SG_OK) {
        return MV_BAD_PARAM;
    }
    c->forward = (steps >= 0);
    c->planned = (uint32_t)(steps >= 0 ? steps : -steps);
    if (c->planned == 0u) {
        c->state = MV_DONE;
        return MV_OK;
    }
    if (!hal_stepper_begin(c->forward)) {
        return MV_BUSY;
    }
    fill_ring(c);
    hal_stepper_start();
    c->state = MV_RUNNING;
    return MV_OK;
}

mv_result_t stepper_ctl_move_hz(stepper_ctl_t *c, int32_t steps, float cruise_hz, uint32_t accel_steps_s2)
{
    if (c->state == MV_RUNNING) {
        return MV_BUSY;
    }
    const uint32_t n = (uint32_t)(steps >= 0 ? steps : -(int64_t)steps);
    return begin_move(c, steps, step_gen_start_hz(&c->gen, n, cruise_hz, accel_steps_s2, STEP_START_HZ));
}

mv_result_t stepper_ctl_move_speed(stepper_ctl_t *c, int32_t steps, uint32_t speed_mm_min_x100, uint32_t accel_steps_s2)
{
    if (c->state == MV_RUNNING) {
        return MV_BUSY;
    }
    const uint32_t n = (uint32_t)(steps >= 0 ? steps : -(int64_t)steps);
    return begin_move(c, steps, step_gen_start_speed(&c->gen, n, speed_mm_min_x100, accel_steps_s2, STEP_START_HZ));
}

void stepper_ctl_tick(stepper_ctl_t *c)
{
    if (c->state != MV_RUNNING) {
        return;
    }
    fill_ring(c);
    const bool pending = step_gen_remaining(&c->gen) > 0u || hal_stepper_free() < STEP_RING_SIZE;
    if (hal_stepper_stalled() && pending) {
        hal_stepper_stop_immediate();
        c->gen.n = c->gen.total;           /* descarta o resto */
        c->state = MV_UNDERFLOW;
        return;
    }
    if (step_gen_remaining(&c->gen) == 0u && hal_stepper_idle()) {
        c->state = MV_DONE;
    }
}

void stepper_ctl_stop(stepper_ctl_t *c)
{
    hal_stepper_stop_immediate();
    if (c->state == MV_RUNNING) {
        c->gen.n = c->gen.total;
        c->state = MV_STOPPED;
    }
}
