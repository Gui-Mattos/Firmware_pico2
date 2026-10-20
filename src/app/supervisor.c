#include "supervisor.h"

void sup_init(supervisor_t *u)
{
    *u = (supervisor_t){ 0 };
    stepper_ctl_init(&u->mv);
    inputs_ctl_init(&u->inp);
    safety_init(&u->sf);
    seq_init(&u->sq, &u->mv, &u->sf);
    u->state = ST_INIT;
    u->prev_state = ST_INIT;
    u->prev_mv = MV_IDLE;
}

void sup_tick(supervisor_t *u, const sup_env_t *env)
{
    stepper_ctl_tick(&u->mv);
    inputs_ctl_tick(&u->inp, env->raw);

    const seq_env_t se = { env->now_ms, u->inp.ref, env->force_valid, env->force_n, env->new_sample, env->sample_t_us };
    machine_inputs_t in = { .cmd = env->cmd, .selftest_ok = true, .sample_id_ok = env->sample_id_ok };
    seq_update(&u->sq, u->state, &se, &in);

    safety_inputs_t si = u->inp.safety;
    si.underflow = (u->mv.state == MV_UNDERFLOW) && (u->prev_mv != MV_UNDERFLOW);
    si.no_sample = u->sq.no_sample_event;
    u->prev_mv = u->mv.state;
    u->fresh = safety_update(&u->sf, &si);
    if (u->fresh != 0u) {
        stepper_ctl_stop(&u->mv);
    }

    in.limits_ok = !(si.limit_min || si.limit_max);
    u->ack = 0;
    if (env->cmd == CMD_ACK) {
        in.fault_cleared = safety_try_ack(&u->sf, &si);
        u->ack = in.fault_cleared ? 1 : 2;
    }
    in.critical_fault = safety_critical(&u->sf);

    const machine_out_t mo = machine_step(u->state, &in);
    u->prev_state = u->state;
    u->state = mo.state;
    u->last_cmd = env->cmd;
    u->cmd_result = mo.result;
    seq_apply(&u->sq, mo.actions);
    u->jog = JOG_OK;
    if ((env->cmd == CMD_JOG_POS || env->cmd == CMD_JOG_NEG) && mo.result == RES_ACCEPTED) {
        u->jog = seq_jog(&u->sq, u->state, env->cmd == CMD_JOG_POS, env->jog_speed_x100);
        switch (u->jog) {
        case JOG_OK:        break;
        case JOG_BAD_SPEED: u->cmd_result = RES_BAD_PARAM; break;
        case JOG_BUSY:      u->cmd_result = RES_BUSY; break;
        default:            u->cmd_result = RES_REJECTED_STATE; break;
        }
    }
}
