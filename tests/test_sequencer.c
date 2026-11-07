/* Sequenciador + supervisor + máquina de estados num MUNDO SIMULADO: sensor de referência, limites, amostra e célula de carga. */
#include "minunit.h"
#include "supervisor.h"
#include "fake_stepper.h"
#include "hal_grips.h"
#include <math.h>
#include <stdio.h>

/* ---- mundo ---- */
static supervisor_t U;
static uint32_t now_ms;
static uint64_t t_us;
static int32_t S0;                 /* início da zona do sensor (passos) */
static bool sensor_exists;
static int32_t limit_max_pos, limit_min_pos;
static float k_n_per_mm, f_break, contact_mm_pos_steps, f_base;
static bool broken, specimen;
static float g_force;
static bool sample_id = true;
static float f_override; static bool use_override;

static void world_init(void)
{
    sup_init(&U);
    hal_stepper_init(); hal_grips_init();
    fs_pos = 0; now_ms = 0; t_us = 0;
    S0 = 50 * (int32_t)STEPS_PER_MM; sensor_exists = true;
    limit_max_pos = 400 * (int32_t)STEPS_PER_MM; limit_min_pos = -400 * (int32_t)STEPS_PER_MM;
    k_n_per_mm = 2.0f; f_break = 40.0f; f_base = 0.0f; broken = false; specimen = false; sample_id = true;
    use_override = false; g_force = 0.0f;
    contact_mm_pos_steps = 0;
}

static float world_force(void)
{
    if (use_override) { return f_override; }
    float f = f_base;
    if (specimen && U.sq.grips_closed && !broken) {
        const float mm = (float)(fs_pos - (int32_t)contact_mm_pos_steps) / (float)STEPS_PER_MM;
        if (mm > 0.0f) { f += k_n_per_mm * mm; }
        if (f >= f_break) { broken = true; }
    }
    if (broken) { return 0.0f; }
    return f;
}

static void tick(machine_cmd_t cmd)
{
    sim_advance_us(1000);
    now_ms++; t_us += 1000;
    const bool ref_active = sensor_exists && fs_pos >= S0 && fs_pos <= S0 + 8 * (int32_t)STEPS_PER_MM;
    sup_env_t e = { 0 };
    e.now_ms = now_ms;
    e.raw.ref = !ref_active;                       /* ativo = nível baixo */
    e.raw.limit_max = fs_pos >= limit_max_pos;     /* NF: alto = aberto = acionado */
    e.raw.limit_min = fs_pos <= limit_min_pos;
    e.raw.estop = false;
    e.force_valid = true;
    e.new_sample = (now_ms % 12u) == 0u;
    if (e.new_sample) { g_force = world_force(); }
    e.force_n = g_force; e.sample_t_us = t_us;
    e.sample_id_ok = sample_id;
    e.cmd = cmd;
    sup_tick(&U, &e);
}

static bool run_until_state(machine_state_t s, uint32_t max_ms)
{
    for (uint32_t i = 0; i < max_ms; i++) { if (U.state == s) { return true; } tick(CMD_NONE); }
    return U.state == s;
}
static bool run_until_phase(seq_phase_t p, uint32_t max_ms)
{
    for (uint32_t i = 0; i < max_ms; i++) { if (U.sq.phase == p) { return true; } tick(CMD_NONE); }
    return U.sq.phase == p;
}
static void run(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { tick(CMD_NONE); } }

static void to_not_ref(void) { world_init(); run(3); }
static void do_ref(void)
{
    tick(CMD_REF);
    CHECK_EQ(U.state, ST_REFERENCING);
    CHECK(run_until_state(ST_READY, 120000));
}

/* ---- cenários ---- */
static void test_ref_normal_and_repeatable(void)
{
    to_not_ref();
    CHECK_EQ(U.state, ST_NOT_REF);
    do_ref();
    CHECK(U.sq.referenced);
    CHECK(U.sq.zero_steps >= S0 && U.sq.zero_steps <= S0 + 40);       /* parou logo depois de fechar o sensor */
    CHECK_EQ(U.sf.latched, 0u);
    CHECK_EQ(U.sq.goto_target, U.sq.zero_steps - (int32_t)(REF_OPENING_MM - GAP_DEFAULT_MM) * (int32_t)STEPS_PER_MM);   /* abertura padrão 100 mm = 150 mm do sensor */
    CHECK(abs(fs_pos - U.sq.goto_target) <= SEQ_POS_TOL_STEPS);
    CHECK(!stepper_ctl_busy(&U.mv));
    const int32_t z1 = U.sq.zero_steps;
    tick(CMD_REF);                                   /* de PRONTO também pode referenciar */
    CHECK_EQ(U.state, ST_REFERENCING);
    CHECK(run_until_state(ST_READY, 120000));
    CHECK(abs(U.sq.zero_steps - z1) <= 2);           /* repetibilidade da aproximação lenta */
}

static void test_ref_starting_on_sensor(void)
{
    to_not_ref();
    fs_pos = S0 + 3 * (int32_t)STEPS_PER_MM;
    do_ref();
    CHECK(U.sq.referenced);
    CHECK(U.sq.zero_steps >= S0 && U.sq.zero_steps <= S0 + 40);
}

static void test_ref_sensor_missing(void)
{
    to_not_ref();
    sensor_exists = false; limit_max_pos = 600 * (int32_t)STEPS_PER_MM;   /* limite além do curso de busca */
    tick(CMD_REF);
    CHECK(run_until_state(ST_FAULT, 200000));
    CHECK(!U.sq.referenced);
    CHECK(U.sq.err != 0);
    CHECK(!stepper_ctl_busy(&U.mv));
    CHECK_EQ(U.sq.phase, SQ_IDLE);
    tick(CMD_ACK);
    CHECK_EQ(U.state, ST_NOT_REF);
}

static void test_limit_during_search(void)
{
    to_not_ref();
    limit_max_pos = 20 * (int32_t)STEPS_PER_MM; sensor_exists = false;
    tick(CMD_REF);
    CHECK(run_until_state(ST_FAULT, 60000));
    CHECK((U.sf.latched & SAFE_F_LIMIT_MAX) != 0u);
    CHECK(!stepper_ctl_busy(&U.mv));
    const int32_t p = fs_pos; run(100); CHECK_EQ(fs_pos, p);
    tick(CMD_ACK); CHECK_EQ(U.state, ST_FAULT);      /* limite ainda acionado: recusa */
}

static void test_abort_referencing(void)
{
    to_not_ref();
    tick(CMD_REF); run(2000);
    CHECK(stepper_ctl_busy(&U.mv));
    tick(CMD_ABORT);
    CHECK_EQ(U.state, ST_NOT_REF);
    CHECK(!stepper_ctl_busy(&U.mv));
    const int32_t p = fs_pos; run(50); CHECK_EQ(fs_pos, p);
    CHECK_EQ(U.sq.phase, SQ_IDLE);
}

static void test_clamp_preconditions(void)
{
    to_not_ref(); do_ref();
    f_base = 1.0f;                                   /* força em repouso acima da tolerância */
    run(100);
    tick(CMD_CLAMP); CHECK_EQ(U.state, ST_READY); CHECK(!U.sq.grips_closed);
    f_base = 0.0f; run(100); sample_id = false;
    tick(CMD_CLAMP); CHECK_EQ(U.state, ST_READY); CHECK_EQ(U.cmd_result, RES_REJECTED_STATE);
    sample_id = true; specimen = true; contact_mm_pos_steps = (float)(fs_pos + 100 * (int32_t)STEPS_PER_MM);
    tick(CMD_CLAMP);
    CHECK_EQ(U.state, ST_CLAMPING); CHECK(U.sq.grips_closed); CHECK(hal_grips_get());
    run(100);                                        /* antes do tempo das garras: ensaio recusado */
    tick(CMD_TEST); CHECK_EQ(U.state, ST_CLAMPING); CHECK_EQ(U.cmd_result, RES_REJECTED_STATE);
    run(GRIPS_SETTLE_MS);
    f_base = 5.0f; run(30);                          /* pré-carga fora da faixa */
    tick(CMD_TEST); CHECK_EQ(U.state, ST_CLAMPING);
    f_base = 0.5f; run(30);
    tick(CMD_TEST); CHECK_EQ(U.state, ST_TEST);
    CHECK(stepper_ctl_busy(&U.mv));
    /* abortar a fixação: reabre as garras */
    tick(CMD_ABORT);                                 /* TESTE -> RETORNO */
    CHECK_EQ(U.state, ST_RETURN);
}

static void prepare_test(void)
{
    to_not_ref(); do_ref();
    specimen = true; f_base = 0.0f;
    contact_mm_pos_steps = (float)(U.sq.goto_target + 2 * (int32_t)STEPS_PER_MM);   /* contato 2 mm adiante da posição de ensaio */
    run(100);
    tick(CMD_CLAMP); CHECK_EQ(U.state, ST_CLAMPING);
    run(GRIPS_SETTLE_MS + 50);
    tick(CMD_TEST); CHECK_EQ(U.state, ST_TEST);
}

static void test_full_test_with_rupture_and_return(void)
{
    prepare_test();
    const int32_t start = fs_pos;
    CHECK(run_until_state(ST_DONE, 120000));
    const seq_result_t *r = &U.sq.result;
    CHECK_EQ(r->end, END_RUPTURE);
    CHECK_NEAR(r->fmax_n, f_break, 1.0);              /* amostragem de 12 ms a 0,33 mm/s: erro < 0,1 N */
    CHECK_NEAR(r->pos_fmax_mm, 2.0 + f_break / k_n_per_mm, 0.1);
    CHECK(r->pos_drop_mm >= r->pos_fmax_mm && r->pos_drop_mm < r->pos_fmax_mm + 0.2);
    CHECK(r->travel_mm > r->pos_drop_mm && r->travel_mm < r->pos_drop_mm + 1.0);   /* confirmou 2 s depois */
    CHECK(!stepper_ctl_busy(&U.mv));
    CHECK(U.sq.grips_closed);                         /* garras só abrem ao chegar no repouso */
    CHECK(fs_pos > start);
    run(100);
    tick(CMD_RETURN); CHECK_EQ(U.state, ST_RETURN);
    CHECK(run_until_state(ST_READY, 60000));
    CHECK(!U.sq.grips_closed); CHECK(!hal_grips_get());
    CHECK(abs(fs_pos - U.sq.goto_target) <= SEQ_POS_TOL_STEPS);
    CHECK_EQ(U.sf.latched, 0u);
}

static void test_abort_in_test(void)
{
    prepare_test();
    run(20000);
    CHECK(stepper_ctl_busy(&U.mv));
    tick(CMD_ABORT);
    CHECK_EQ(U.state, ST_RETURN);
    CHECK(run_until_state(ST_READY, 60000));
    CHECK(!hal_grips_get());
    CHECK(abs(fs_pos - U.sq.goto_target) <= SEQ_POS_TOL_STEPS);
}

static void test_abort_in_return_completes_and_opens_grips(void)
{
    prepare_test();
    CHECK(run_until_state(ST_DONE, 120000));
    tick(CMD_RETURN); run(500);
    CHECK_EQ(U.state, ST_RETURN);
    tick(CMD_ABORT);
    CHECK_EQ(U.state, ST_RETURN);                     /* abortar o retorno não o interrompe */
    CHECK(stepper_ctl_busy(&U.mv));
    CHECK(hal_grips_get());
    CHECK(run_until_state(ST_READY, 60000));
    CHECK(abs(fs_pos - U.sq.goto_target) <= SEQ_POS_TOL_STEPS);
    CHECK(!hal_grips_get());                          /* chegou e abriu as garras sozinho */
}

static void test_recover_grips_after_fault(void)
{
    to_not_ref(); do_ref();
    specimen = false; f_base = 0.0f; run(100);
    tick(CMD_CLAMP); run(GRIPS_SETTLE_MS + 50);
    tick(CMD_TEST);
    CHECK(run_until_state(ST_FAULT, 120000));
    tick(CMD_ACK); CHECK_EQ(U.state, ST_NOT_REF);
    CHECK(hal_grips_get());                           /* garras continuam fechadas */
    tick(CMD_REF); CHECK_EQ(U.state, ST_NOT_REF);     /* recusado com as garras fechadas */
    CHECK(!stepper_ctl_busy(&U.mv));
    tick(CMD_OPEN_GRIPS); CHECK(!hal_grips_get()); CHECK_EQ(U.state, ST_NOT_REF);
    tick(CMD_REF); CHECK_EQ(U.state, ST_REFERENCING);
    CHECK(run_until_state(ST_READY, 200000));
    CHECK(abs(fs_pos - U.sq.goto_target) <= SEQ_POS_TOL_STEPS);   /* voltou a posicao de ensaio */
}

static void test_return_after_fault_without_ref(void)
{
    to_not_ref(); do_ref();
    specimen = false; f_base = 0.0f; run(100);
    tick(CMD_CLAMP); run(GRIPS_SETTLE_MS + 50);
    tick(CMD_TEST);
    CHECK(run_until_state(ST_FAULT, 120000));
    tick(CMD_ACK); CHECK_EQ(U.state, ST_NOT_REF);
    CHECK(fs_pos > U.sq.goto_target + 10 * (int32_t)STEPS_PER_MM);   /* carro longe da posicao de ensaio */
    tick(CMD_RETURN); CHECK_EQ(U.state, ST_RETURN);                  /* sem ref, com as garras fechadas */
    CHECK(run_until_state(ST_READY, 100000));
    CHECK(abs(fs_pos - U.sq.goto_target) <= SEQ_POS_TOL_STEPS);
    CHECK(!hal_grips_get());                                         /* abriu ao chegar */
    CHECK(U.sq.referenced);
}

static void test_return_refused_when_ref_was_lost(void)
{
    to_not_ref();
    CHECK(!U.sq.referenced);
    tick(CMD_RETURN); CHECK_EQ(U.state, ST_NOT_REF);                 /* nunca referenciou */
    sensor_exists = false; limit_max_pos = 600 * (int32_t)STEPS_PER_MM;
    tick(CMD_REF);
    CHECK(run_until_state(ST_FAULT, 200000));                        /* referencia falhou: zero invalidado */
    tick(CMD_ACK); CHECK_EQ(U.state, ST_NOT_REF);
    tick(CMD_RETURN); CHECK_EQ(U.state, ST_NOT_REF);
}

static void test_no_sample_fault(void)
{
    to_not_ref(); do_ref();
    specimen = false; f_base = 0.0f; run(100);        /* sem amostra: força não sobe */
    tick(CMD_CLAMP); run(GRIPS_SETTLE_MS + 50);
    tick(CMD_TEST); CHECK_EQ(U.state, ST_TEST);
    CHECK(run_until_state(ST_FAULT, 120000));
    CHECK((U.sf.latched & SAFE_F_NO_SAMPLE) != 0u);
    CHECK(!stepper_ctl_busy(&U.mv));
    const int32_t start_to_here = fs_pos - U.sq.goto_target;
    CHECK(start_to_here >= 20 * (int32_t)STEPS_PER_MM - 100);
    CHECK(start_to_here < 21 * (int32_t)STEPS_PER_MM);
    CHECK(hal_grips_get());                           /* falha não solta a amostra */
}

static void test_max_travel_without_rupture(void)
{
    to_not_ref(); do_ref();
    specimen = true; k_n_per_mm = 0.1f; f_break = 1000.0f; contact_mm_pos_steps = (float)U.sq.goto_target;
    run(100);
    tick(CMD_CLAMP); run(GRIPS_SETTLE_MS + 50);
    tick(CMD_TEST); CHECK_EQ(U.state, ST_TEST);
    CHECK(run_until_state(ST_DONE, 120000));
    CHECK_EQ(U.sq.result.end, END_MAX_TRAVEL);
    CHECK_NEAR(U.sq.result.travel_mm, TEST_MAX_TRAVEL_MM, 0.01);
    CHECK_NEAR(U.sq.result.fmax_n, 3.0, 0.2);
    CHECK_EQ(U.sf.latched, 0u);
}

static void test_estop_during_test_stops_motor(void)
{
    prepare_test(); run(5000);
    CHECK(stepper_ctl_busy(&U.mv));
    sup_env_t e = { 0 };
    e.now_ms = ++now_ms; e.raw.ref = true; e.raw.estop = true; e.force_valid = true; e.sample_id_ok = true;
    for (int i = 0; i < 10; i++) { sim_advance_us(1000); e.now_ms = ++now_ms; sup_tick(&U, &e); }
    CHECK_EQ(U.state, ST_FAULT);
    CHECK(!stepper_ctl_busy(&U.mv));
    CHECK(hal_grips_get());                           /* D14: falha não altera as garras */
    CHECK_EQ(U.sq.phase, SQ_IDLE);
}

static void test_gap_setting(void)
{
    to_not_ref();
    CHECK_EQ(U.sq.gap_mm, GAP_DEFAULT_MM);
    CHECK(!seq_set_gap_mm(&U.sq, 39)); CHECK(!seq_set_gap_mm(&U.sq, GAP_MAX_MM + 1)); CHECK(!seq_set_gap_mm(&U.sq, 0));
    CHECK(!seq_set_gap_mm(&U.sq, 250));               /* v0.6.1: 250 mm é a abertura no sensor; o máximo de ensaio é 210 */
    CHECK_EQ(U.sq.gap_mm, GAP_DEFAULT_MM);
    CHECK(seq_set_gap_mm(&U.sq, 40)); CHECK(seq_set_gap_mm(&U.sq, GAP_MAX_MM));
    CHECK(seq_set_gap_mm(&U.sq, 180));
    do_ref();
    CHECK_EQ(U.sq.goto_target, U.sq.zero_steps - (int32_t)(REF_OPENING_MM - 180u) * (int32_t)STEPS_PER_MM);
    CHECK(abs(fs_pos - U.sq.goto_target) <= SEQ_POS_TOL_STEPS);
    CHECK(seq_set_gap_mm(&U.sq, GAP_MAX_MM));          /* ocioso: aceito; o carro nao se mexe */
    run(2);
    CHECK_EQ(U.state, ST_READY);
    tick(CMD_GOTO_GAP);
    CHECK_EQ(U.state, ST_READY); CHECK_EQ(U.sq.phase, SQ_POSITION);
    CHECK(!seq_set_gap_mm(&U.sq, 100));                /* ocupado */
    CHECK(run_until_phase(SQ_IDLE, 200000));
    CHECK_EQ(U.sq.goto_target, U.sq.zero_steps - (int32_t)(REF_OPENING_MM - GAP_MAX_MM) * (int32_t)STEPS_PER_MM);
    CHECK(abs(fs_pos - U.sq.goto_target) <= SEQ_POS_TOL_STEPS);
    CHECK_EQ(U.state, ST_READY);
    CHECK(seq_set_gap_mm(&U.sq, 40));
    tick(CMD_GOTO_GAP); CHECK(run_until_phase(SQ_IDLE, 300000));
    CHECK_EQ(U.sq.goto_target, U.sq.zero_steps - (int32_t)(REF_OPENING_MM - 40u) * (int32_t)STEPS_PER_MM);
    CHECK_EQ(U.sf.latched, 0u);
}

static void test_clamp_refused_off_gap_then_goto(void)
{
    to_not_ref(); do_ref();
    specimen = true; run(50);
    CHECK(seq_set_gap_mm(&U.sq, 60));                  /* muda a abertura com o carro ja referenciado */
    run(2);
    tick(CMD_CLAMP);
    CHECK_EQ(U.state, ST_READY); CHECK(!hal_grips_get());   /* fora da abertura: nao fixa */
    tick(CMD_GOTO_GAP);
    tick(CMD_CLAMP);                                   /* durante o reposicionamento: recusado */
    CHECK_EQ(U.state, ST_READY); CHECK(!hal_grips_get());
    tick(CMD_REF); CHECK_EQ(U.state, ST_READY);        /* ref tambem recusada enquanto reposiciona */
    run(3000);
    tick(CMD_ABORT);                                   /* aborta o reposicionamento no meio */
    CHECK(!stepper_ctl_busy(&U.mv));
    const int32_t p = fs_pos; run(50); CHECK_EQ(fs_pos, p);
    tick(CMD_CLAMP); CHECK_EQ(U.state, ST_READY);      /* parado no meio do caminho: ainda fora */
    tick(CMD_GOTO_GAP);
    CHECK(run_until_phase(SQ_IDLE, 200000));
    CHECK(abs(fs_pos - U.sq.goto_target) <= SEQ_POS_TOL_STEPS);
    contact_mm_pos_steps = (float)(fs_pos + 100 * (int32_t)STEPS_PER_MM);
    tick(CMD_CLAMP); CHECK_EQ(U.state, ST_CLAMPING); CHECK(hal_grips_get());   /* na abertura: fixa */
}

/* ---- jog ---- */
static jog_result_t jog(machine_cmd_t c, uint32_t v)
{
    sup_env_t e = { 0 };
    e.cmd = c; e.jog_speed_x100 = v;
    sim_advance_us(1000); now_ms++; t_us += 1000;
    e.now_ms = now_ms; e.force_valid = true; e.sample_id_ok = true;
    e.raw.ref = !(sensor_exists && fs_pos >= S0 && fs_pos <= S0 + 8 * (int32_t)STEPS_PER_MM);
    e.raw.limit_max = fs_pos >= limit_max_pos; e.raw.limit_min = fs_pos <= limit_min_pos;
    sup_tick(&U, &e);
    return U.jog;
}

static void test_jog_deadman_and_speed(void)
{
    to_not_ref(); do_ref();
    run(10);
    const int32_t p0 = fs_pos;
    CHECK_EQ(jog(CMD_JOG_NEG, 6000), JOG_OK);
    CHECK_EQ(U.sq.phase, SQ_JOG);
    CHECK_EQ(U.state, ST_READY);
    for (int i = 0; i < 2000; i++) { CHECK_EQ(jog(CMD_JOG_NEG, 6000), JOG_OK); }    /* renovando por 2 s */
    CHECK(stepper_ctl_busy(&U.mv));
    const double mm = (double)(p0 - fs_pos) / (double)STEPS_PER_MM;               /* 60 mm/min ~ 2 mm em 2 s */
    CHECK(mm > 1.5 && mm < 2.1);
    /* novo comando de outro tipo durante o jog: recusado pela maquina (positioning) */
    tick(CMD_REF); CHECK_EQ(U.state, ST_READY);
    for (uint32_t i = 0; i < JOG_TIMEOUT_MS + 5; i++) { tick(CMD_NONE); }                 /* sem renovar: para */
    CHECK(!stepper_ctl_busy(&U.mv));
    CHECK_EQ(U.sq.phase, SQ_IDLE);
    const int32_t p1 = fs_pos; run(100); CHECK_EQ(fs_pos, p1);
    /* o carro saiu da abertura de ensaio: fixar recusado ate o goto */
    tick(CMD_CLAMP); CHECK_EQ(U.state, ST_READY);
    /* jog para o outro lado, rapido */
    for (int i = 0; i < 1000; i++) { CHECK_EQ(jog(CMD_JOG_POS, 30000), JOG_OK); }
    CHECK(fs_pos > p1 + 3 * (int32_t)STEPS_PER_MM);                                  /* 300 mm/min = 5 mm/s, menos a rampa */
    /* inversao com o carro em movimento */
    const int32_t pi = fs_pos;
    CHECK_EQ(jog(CMD_JOG_NEG, 3000), JOG_OK);
    CHECK_EQ(U.sq.phase, SQ_JOG);
    for (int i = 0; i < 1500; i++) { jog(CMD_JOG_NEG, 3000); }
    CHECK(fs_pos < pi);                                                              /* inverteu de verdade */
    run(JOG_TIMEOUT_MS + 5);
    CHECK_EQ(U.sq.phase, SQ_IDLE);
}

static void test_jog_speed_limits_and_states(void)
{
    to_not_ref();
    CHECK_EQ(jog(CMD_JOG_POS, 6000), JOG_OK);                    /* NAO_REF: a maquina recusa antes de chegar ao sequenciador */
    CHECK_EQ(U.cmd_result, RES_REJECTED_STATE); CHECK(!stepper_ctl_busy(&U.mv));
    do_ref(); run(10);
    CHECK_EQ(jog(CMD_JOG_NEG, 99), JOG_BAD_SPEED); CHECK_EQ(U.cmd_result, RES_BAD_PARAM);
    CHECK_EQ(jog(CMD_JOG_NEG, 30001), JOG_BAD_SPEED);
    CHECK_EQ(jog(CMD_JOG_NEG, 0), JOG_BAD_SPEED);
    CHECK(!stepper_ctl_busy(&U.mv));
    CHECK_EQ(jog(CMD_JOG_NEG, JOG_MIN_MM_MIN_X100), JOG_OK);       /* 1 mm/min: a mais lenta */
    run(300);
    CHECK(stepper_ctl_busy(&U.mv));
    tick(CMD_ABORT);                                              /* abortar encerra o jog */
    CHECK(!stepper_ctl_busy(&U.mv));
    CHECK_EQ(U.sq.phase, SQ_IDLE);
    /* durante o reposicionamento o jog e recusado */
    CHECK(seq_set_gap_mm(&U.sq, 60));
    tick(CMD_GOTO_GAP); run(10);
    CHECK_EQ(jog(CMD_JOG_POS, 6000), JOG_BUSY); CHECK_EQ(U.cmd_result, RES_BUSY);
    tick(CMD_ABORT);
}

static void test_jog_limit_then_release_in_fault(void)
{
    to_not_ref(); do_ref(); run(10);
    limit_min_pos = fs_pos - 3 * (int32_t)STEPS_PER_MM;
    for (int i = 0; i < 20000 && U.state != ST_FAULT; i++) { jog(CMD_JOG_NEG, 30000); }
    CHECK_EQ(U.state, ST_FAULT);
    CHECK((U.sf.latched & SAFE_F_LIMIT_MIN) != 0u);
    CHECK(!stepper_ctl_busy(&U.mv));
    run(5);
    CHECK_EQ(jog(CMD_JOG_NEG, 3000), JOG_BLOCKED);                 /* para o limite nao */
    CHECK_EQ(jog(CMD_JOG_POS, 6001), JOG_BAD_SPEED);               /* em FALHA ate 60 mm/min */
    const int32_t p = fs_pos;
    for (int i = 0; i < 3000; i++) { CHECK_EQ(jog(CMD_JOG_POS, 6000), JOG_OK); }   /* sentido que libera */
    CHECK(fs_pos > p + 2 * (int32_t)STEPS_PER_MM);
    CHECK_EQ(U.state, ST_FAULT);
}

int main(void)
{
    RUN(test_jog_deadman_and_speed);
    RUN(test_jog_speed_limits_and_states);
    RUN(test_jog_limit_then_release_in_fault);
    RUN(test_clamp_refused_off_gap_then_goto);
    RUN(test_gap_setting);
    RUN(test_ref_normal_and_repeatable);
    RUN(test_ref_starting_on_sensor);
    RUN(test_ref_sensor_missing);
    RUN(test_limit_during_search);
    RUN(test_abort_referencing);
    RUN(test_clamp_preconditions);
    RUN(test_full_test_with_rupture_and_return);
    RUN(test_abort_in_test);
    RUN(test_abort_in_return_completes_and_opens_grips);
    RUN(test_no_sample_fault);
    RUN(test_recover_grips_after_fault);
    RUN(test_return_after_fault_without_ref);
    RUN(test_return_refused_when_ref_was_lost);
    RUN(test_max_travel_without_rupture);
    RUN(test_estop_during_test_stops_motor);
    MU_DONE();
}
