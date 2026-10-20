#include "sequencer.h"
#include <math.h>
#include "hal_grips.h"
#include "hal_stepper.h"
#include "machine_config.h"

#define TEST_DIR_SIGN (DIR_POSITIVE_INCREASES_FORCE ? 1 : -1)

static int32_t mm_to_steps(uint32_t mm) { return (int32_t)(mm * STEPS_PER_MM); }
static int32_t mmx100_to_steps(uint32_t v) { return (int32_t)(((uint64_t)v * STEPS_PER_MM) / 100u); }
static int32_t iabs(int32_t v) { return v < 0 ? -v : v; }
static float steps_to_mm(int32_t st) { return (float)st / (float)STEPS_PER_MM; }

void seq_init(sequencer_t *s, stepper_ctl_t *mv, const safety_t *sf)
{
    *s = (sequencer_t){ 0 };
    s->mv = mv;
    s->sf = sf;
    s->phase = SQ_IDLE;
    s->gap_mm = GAP_DEFAULT_MM;
}

static int32_t ready_offset_steps(const sequencer_t *s)
{
    return -(int32_t)((REF_OPENING_MM - s->gap_mm) * STEPS_PER_MM);
}

int32_t seq_ready_target(const sequencer_t *s)
{
    return s->zero_steps + ready_offset_steps(s);
}

bool seq_set_gap_mm(sequencer_t *s, uint32_t mm)
{
    const bool running = (s->phase >= SQ_REF_SEARCH && s->phase <= SQ_REF_GOTO_READY) || s->phase == SQ_TEST_RUN ||
                         s->phase == SQ_RETURN_RUN || s->phase == SQ_POSITION || s->phase == SQ_JOG;
    if (mm < GAP_MIN_MM || mm > GAP_MAX_MM || running) {
        return false;
    }
    s->gap_mm = mm;
    return true;
}

static bool start_move(sequencer_t *s, int32_t steps, uint32_t speed_x100)
{
    if (steps != 0 && !safety_jog_allowed(s->sf, steps > 0)) {
        s->err = "sentido bloqueado pela seguranca";
        return false;
    }
    if (stepper_ctl_move_speed(s->mv, steps, speed_x100, STEP_ACCEL_DEFAULT_STEPS_S2) != MV_OK) {
        s->err = "movimento recusado";
        return false;
    }
    return true;
}

static void ref_fail(sequencer_t *s, const char *why)
{
    stepper_ctl_stop(s->mv);
    s->err = why;
    s->referenced = false;
    s->phase = SQ_REF_FAILED;
}

static void ref_start(sequencer_t *s, bool ref_active)
{
    s->referenced = false;
    s->err = 0;
    if (ref_active) {
        /* já sobre o sensor: só recua */
        if (start_move(s, -mm_to_steps(REF_BACKOFF_MAX_MM), REF_SLOW_MM_MIN_X100)) {
            s->phase = SQ_REF_BACKOFF;
        } else {
            s->phase = SQ_REF_FAILED;
        }
        return;
    }
    if (start_move(s, mm_to_steps(REF_SEARCH_MAX_MM), REF_SEARCH_MM_MIN_X100)) {
        s->phase = SQ_REF_SEARCH;
    } else {
        s->phase = SQ_REF_FAILED;
    }
}

static void ref_update(sequencer_t *s, const seq_env_t *env)
{
    const bool moving = stepper_ctl_busy(s->mv);
    switch (s->phase) {
    case SQ_REF_SEARCH:
        if (env->ref_active) {
            stepper_ctl_stop(s->mv);
            if (start_move(s, -mm_to_steps(REF_BACKOFF_MAX_MM), REF_SLOW_MM_MIN_X100)) {
                s->phase = SQ_REF_BACKOFF;
            } else {
                ref_fail(s, "referencia: nao conseguiu recuar");
            }
        } else if (!moving) {
            ref_fail(s, "referencia: sensor nao encontrado");
        }
        break;
    case SQ_REF_BACKOFF:
        if (!env->ref_active) {
            stepper_ctl_stop(s->mv);
            if (start_move(s, -mmx100_to_steps(REF_CLEAR_MM_X100), REF_SLOW_MM_MIN_X100)) {
                s->phase = SQ_REF_CLEAR;
            } else {
                ref_fail(s, "referencia: nao conseguiu afastar");
            }
        } else if (!moving) {
            ref_fail(s, "referencia: sensor nao soltou");
        }
        break;
    case SQ_REF_CLEAR:
        if (!moving) {
            if (s->mv->state != MV_DONE || env->ref_active) {
                ref_fail(s, "referencia: afastamento falhou");
            } else if (start_move(s, mm_to_steps(REF_APPROACH_MAX_MM), REF_SLOW_MM_MIN_X100)) {
                s->phase = SQ_REF_APPROACH;
            } else {
                ref_fail(s, "referencia: nao conseguiu aproximar");
            }
        }
        break;
    case SQ_REF_APPROACH:
        if (env->ref_active) {
            stepper_ctl_stop(s->mv);
            s->zero_steps = hal_stepper_position();
            s->referenced = true;
            s->goto_target = s->zero_steps + ready_offset_steps(s);
            const int32_t d = s->goto_target - s->zero_steps;
            if (d == 0) {
                s->phase = SQ_REF_DONE;
            } else if (start_move(s, d, REF_SEARCH_MM_MIN_X100)) {
                s->phase = SQ_REF_GOTO_READY;
            } else {
                ref_fail(s, "referencia: nao conseguiu ir a posicao de pronto");
            }
        } else if (!moving) {
            ref_fail(s, "referencia: sensor nao encontrado na aproximacao");
        }
        break;
    case SQ_REF_GOTO_READY:
        if (!moving) {
            if (s->mv->state == MV_DONE) {
                s->phase = SQ_REF_DONE;
            } else {
                ref_fail(s, "referencia: ida a posicao de pronto falhou");
            }
        }
        break;
    default:
        break;
    }
}

static void test_update(sequencer_t *s, const seq_env_t *env)
{
    const int32_t travel = iabs(hal_stepper_position() - s->test_start);
    if (env->new_sample && env->force_valid) {
        const bool rupture = rupture_update(&s->rup, env->sample_t_us, env->force_n);
        const int32_t pos = hal_stepper_position();
        if (rupture_fmax(&s->rup) > s->last_fmax) {
            s->last_fmax = rupture_fmax(&s->rup);
            s->pos_fmax_steps = pos;
        }
        if (s->rup.dropping && !s->was_dropping) {
            s->pos_drop_steps = pos;
        }
        s->was_dropping = s->rup.dropping;
        if (rupture) {
            stepper_ctl_stop(s->mv);
            s->result.end = END_RUPTURE;
            s->phase = SQ_TEST_ENDED;
        }
    }
    if (s->phase == SQ_TEST_RUN && !stepper_ctl_busy(s->mv)) {
        if (s->mv->state == MV_DONE) {
            s->result.end = END_MAX_TRAVEL;
            s->phase = SQ_TEST_ENDED;
        }
        /* STOPPED/UNDERFLOW: a segurança já tratou; a máquina sai de TESTE e o sequenciador abandona a fase */
    }
    if (s->phase == SQ_TEST_RUN && !s->no_sample_sent && travel >= mm_to_steps(NO_SAMPLE_MM) &&
        rupture_fmax(&s->rup) < RUPTURE_MIN_FORCE_N) {
        s->no_sample_event = true;
        s->no_sample_sent = true;
    }
    if (s->phase == SQ_TEST_ENDED) {
        s->result.fmax_n = rupture_fmax(&s->rup);
        s->result.pos_fmax_mm = steps_to_mm(iabs(s->pos_fmax_steps - s->test_start));
        s->result.pos_drop_mm = steps_to_mm(iabs((s->rup.dropping ? s->pos_drop_steps : hal_stepper_position()) - s->test_start));
        s->result.travel_mm = steps_to_mm(travel);
    }
}

void seq_update(sequencer_t *s, machine_state_t state, const seq_env_t *env, machine_inputs_t *in)
{
    s->now_ms = env->now_ms;
    s->ref_active_now = env->ref_active;
    s->no_sample_event = false;
    /* a fase só vale se a máquina de estados continua no estado correspondente */
    const bool ref_phase = (s->phase >= SQ_REF_SEARCH && s->phase <= SQ_REF_FAILED);
    const bool test_phase = (s->phase == SQ_TEST_RUN || s->phase == SQ_TEST_ENDED);
    const bool ret_phase = (s->phase == SQ_RETURN_RUN || s->phase == SQ_RETURN_DONE);
    if ((ref_phase && state != ST_REFERENCING) || (test_phase && state != ST_TEST) || (ret_phase && state != ST_RETURN) ||
        (s->phase == SQ_POSITION && state != ST_READY) ||
        (s->phase == SQ_JOG && state != ST_READY && state != ST_FAULT)) {
        if (s->phase == SQ_JOG) {
            stepper_ctl_stop(s->mv);
        }
        s->phase = SQ_IDLE;
    }
    ref_update(s, env);
    if (s->phase == SQ_TEST_RUN || s->phase == SQ_TEST_ENDED) {
        test_update(s, env);
    }
    if (s->phase == SQ_RETURN_RUN && !stepper_ctl_busy(s->mv)) {
        if (s->mv->state == MV_DONE && iabs(hal_stepper_position() - s->goto_target) <= SEQ_POS_TOL_STEPS) {
            s->phase = SQ_RETURN_DONE;
        }
    }

    if (s->phase == SQ_POSITION && !stepper_ctl_busy(s->mv)) {
        s->phase = SQ_IDLE;          /* terminou (ou parou): at_gap_pos diz se chegou */
    }
    if (s->phase == SQ_JOG &&
        (!stepper_ctl_busy(s->mv) || (uint32_t)(env->now_ms - s->jog_t_ms) > JOG_TIMEOUT_MS)) {
        stepper_ctl_stop(s->mv);     /* soltou o comando, chegou ao fim do curso planejado ou foi interrompido */
        s->phase = SQ_IDLE;
    }
    in->positioning = (s->phase == SQ_POSITION || s->phase == SQ_JOG);
    in->grips_cmd_closed = s->grips_closed;
    in->referenced = s->referenced;
    in->at_gap_pos = s->referenced && !stepper_ctl_busy(s->mv) &&
                     iabs(hal_stepper_position() - seq_ready_target(s)) <= SEQ_POS_TOL_STEPS;
    in->ref_done = (s->phase == SQ_REF_DONE);
    in->ref_failed = (s->phase == SQ_REF_FAILED);
    in->zero_ok = env->force_valid && fabsf(env->force_n) <= ZERO_TOL_N;
    in->grips_closed = s->grips_closed && (uint32_t)(env->now_ms - s->grips_t_ms) >= GRIPS_SETTLE_MS;
    in->preload_ok = env->force_valid && env->force_n >= PRELOAD_MIN_N && env->force_n <= PRELOAD_MAX_N;
    in->end = (s->phase == SQ_TEST_ENDED) ? s->result.end : END_NONE;
    in->at_rest_pos = (s->phase == SQ_RETURN_DONE);
}

void seq_apply(sequencer_t *s, uint32_t actions)
{
    if ((actions & ACT_STOP_PULSES) != 0u) {
        stepper_ctl_stop(s->mv);
        s->phase = SQ_IDLE;
    }
    if ((actions & ACT_START_REF) != 0u) {
        ref_start(s, s->ref_active_now);
    }
    if ((actions & ACT_CLOSE_GRIPS) != 0u) {
        hal_grips_set(true);
        s->grips_closed = true;
        s->grips_t_ms = s->now_ms;
    }
    if ((actions & ACT_OPEN_GRIPS) != 0u) {
        hal_grips_set(false);
        s->grips_closed = false;
    }
    if ((actions & ACT_START_TEST) != 0u) {
        const rupture_cfg_t cfg = { RUPTURE_DROP_FRACTION, RUPTURE_CONFIRM_US, RUPTURE_MIN_FORCE_N };
        rupture_init(&s->rup, &cfg);
        s->result = (seq_result_t){ 0 };
        s->test_start = hal_stepper_position();
        s->pos_fmax_steps = s->test_start;
        s->pos_drop_steps = s->test_start;
        s->last_fmax = 0.0f;
        s->was_dropping = false;
        s->no_sample_sent = false;
        s->err = 0;
        if (start_move(s, TEST_DIR_SIGN * mm_to_steps(TEST_MAX_TRAVEL_MM), TEST_SPEED_MM_MIN_X100)) {
            s->phase = SQ_TEST_RUN;
        } else {
            s->phase = SQ_IDLE;
            s->no_sample_event = true;   /* sem movimento não há ensaio: força a falha para o operador ver */
        }
    }
    if ((actions & ACT_START_POSITION) != 0u) {
        s->goto_target = seq_ready_target(s);
        s->err = 0;
        const int32_t d = s->goto_target - hal_stepper_position();
        if (s->referenced && iabs(d) > SEQ_POS_TOL_STEPS && start_move(s, d, REF_SEARCH_MM_MIN_X100)) {
            s->phase = SQ_POSITION;
        }
    }
    if ((actions & ACT_START_RETURN) != 0u) {
        s->goto_target = s->zero_steps + ready_offset_steps(s);
        const int32_t d = s->goto_target - hal_stepper_position();
        s->err = 0;
        if (!s->referenced || iabs(d) <= SEQ_POS_TOL_STEPS) {
            s->phase = SQ_RETURN_DONE;
        } else if (start_move(s, d, REF_SEARCH_MM_MIN_X100)) {
            s->phase = SQ_RETURN_RUN;
        } else {
            s->phase = SQ_IDLE;
        }
    }
}

jog_result_t seq_jog(sequencer_t *s, machine_state_t state, bool forward, uint32_t speed_mm_min_x100)
{
    if (!machine_jog_allowed(state)) {
        return JOG_BAD_STATE;
    }
    const uint32_t vmax = (state == ST_FAULT) ? JOG_MAX_MM_MIN_X100 : JOG_MAX_READY_MM_MIN_X100;
    if (speed_mm_min_x100 < JOG_MIN_MM_MIN_X100 || speed_mm_min_x100 > vmax) {
        return JOG_BAD_SPEED;
    }
    if (s->phase == SQ_JOG && stepper_ctl_busy(s->mv)) {
        if (s->jog_fwd == forward) {
            s->jog_t_ms = s->now_ms;          /* renovacao do homem-morto */
            return JOG_OK;
        }
        stepper_ctl_stop(s->mv);              /* inversao: para e parte no outro sentido */
        s->phase = SQ_IDLE;
    }
    if (s->phase != SQ_IDLE || stepper_ctl_busy(s->mv)) {
        return JOG_BUSY;
    }
    if (!safety_jog_allowed(s->sf, forward)) {
        return JOG_BLOCKED;
    }
    const int32_t n = mm_to_steps(JOG_RUN_MM);
    if (!start_move(s, forward ? n : -n, speed_mm_min_x100)) {
        return JOG_BLOCKED;
    }
    s->phase = SQ_JOG;
    s->jog_fwd = forward;
    s->jog_t_ms = s->now_ms;
    return JOG_OK;
}

float seq_position_mm(const sequencer_t *s)
{
    return steps_to_mm(hal_stepper_position() - s->zero_steps);
}

const char *seq_phase_name(seq_phase_t p)
{
    switch (p) {
    case SQ_IDLE:           return "ocioso";
    case SQ_REF_SEARCH:     return "ref: busca";
    case SQ_REF_BACKOFF:    return "ref: recuo";
    case SQ_REF_CLEAR:      return "ref: afasta";
    case SQ_REF_APPROACH:   return "ref: aproxima";
    case SQ_REF_GOTO_READY: return "ref: vai a pronto";
    case SQ_REF_DONE:       return "ref: concluida";
    case SQ_REF_FAILED:     return "ref: FALHOU";
    case SQ_TEST_RUN:       return "ensaio";
    case SQ_TEST_ENDED:     return "ensaio: fim";
    case SQ_RETURN_RUN:     return "retorno";
    case SQ_RETURN_DONE:    return "retorno: chegou";
    case SQ_POSITION:       return "reposicionando";
    case SQ_JOG:            return "jog";
    default:                return "?";
    }
}
