#include "machine_fsm.h"
#include "minunit.h"

static machine_inputs_t base(void)
{
    machine_inputs_t i = { 0 };
    i.selftest_ok = true;
    i.limits_ok = true;
    i.sample_id_ok = true;
    i.zero_ok = true;
    i.at_gap_pos = true;
    return i;
}

typedef struct {
    const char *name;
    machine_state_t from;
    machine_cmd_t cmd;
    void (*setup)(machine_inputs_t *);
    machine_state_t to;
    uint32_t actions;
    cmd_result_t result;
} row_t;

static void s_none(machine_inputs_t *i) { (void)i; }
static void s_ref_done(machine_inputs_t *i) { i->ref_done = true; }
static void s_ref_failed(machine_inputs_t *i) { i->ref_failed = true; }
static void s_selftest_bad(machine_inputs_t *i) { i->selftest_ok = false; }
static void s_limits_bad(machine_inputs_t *i) { i->limits_ok = false; }
static void s_clamp_ready(machine_inputs_t *i) { i->grips_closed = true; i->preload_ok = true; }
static void s_rupture(machine_inputs_t *i) { i->end = END_RUPTURE; }
static void s_travel(machine_inputs_t *i) { i->end = END_MAX_TRAVEL; }
static void s_at_rest(machine_inputs_t *i) { i->at_rest_pos = true; }
static void s_cleared(machine_inputs_t *i) { i->fault_cleared = true; }
static void s_no_sample(machine_inputs_t *i) { i->sample_id_ok = false; }
static void s_no_zero(machine_inputs_t *i) { i->zero_ok = false; }
static void s_off_gap(machine_inputs_t *i) { i->at_gap_pos = false; }
static void s_off_gap_clamp(machine_inputs_t *i) { i->at_gap_pos = false; i->grips_closed = true; i->preload_ok = true; }
static void s_positioning(machine_inputs_t *i) { i->positioning = true; }
static void s_grips_cmd(machine_inputs_t *i) { i->grips_cmd_closed = true; }
static void s_referenced(machine_inputs_t *i) { i->referenced = true; }
static void s_ref_and_grips(machine_inputs_t *i) { i->referenced = true; i->grips_cmd_closed = true; }
static void s_ref_nolim(machine_inputs_t *i) { i->referenced = true; i->limits_ok = false; }
static void s_abort_and_done(machine_inputs_t *i) { i->ref_done = true; }

static const row_t rows[] = {
    /* nome, de, comando, ajuste, para, ações, resultado */
    { "init ok",              ST_INIT,        CMD_NONE,  s_none,         ST_NOT_REF,     ACT_NONE, RES_ACCEPTED },
    { "init autodiag falhou", ST_INIT,        CMD_NONE,  s_selftest_bad, ST_FAULT,       ACT_STOP_PULSES, RES_ACCEPTED },
    { "referenciar",          ST_NOT_REF,     CMD_REF,   s_none,         ST_REFERENCING, ACT_START_REF, RES_ACCEPTED },
    { "referenciar sem limites", ST_NOT_REF,  CMD_REF,   s_limits_bad,   ST_NOT_REF,     ACT_NONE, RES_REJECTED_STATE },
    { "ensaiar sem referencia", ST_NOT_REF,   CMD_TEST,  s_clamp_ready,  ST_NOT_REF,     ACT_NONE, RES_REJECTED_STATE },
    { "referencia concluida", ST_REFERENCING, CMD_NONE,  s_ref_done,     ST_READY,       ACT_NONE, RES_ACCEPTED },
    { "referencia falhou",    ST_REFERENCING, CMD_NONE,  s_ref_failed,   ST_FAULT,       ACT_STOP_PULSES, RES_ACCEPTED },
    { "abortar referenciando", ST_REFERENCING, CMD_ABORT, s_none,        ST_NOT_REF,     ACT_STOP_PULSES, RES_ACCEPTED },
    { "abortar tem prioridade sobre referencia concluida", ST_REFERENCING, CMD_ABORT, s_abort_and_done, ST_NOT_REF, ACT_STOP_PULSES, RES_ACCEPTED },
    { "pronto: re-referenciar", ST_READY,     CMD_REF,   s_none,         ST_REFERENCING, ACT_START_REF, RES_ACCEPTED },
    { "fixar",                ST_READY,       CMD_CLAMP, s_none,         ST_CLAMPING,    ACT_CLOSE_GRIPS, RES_ACCEPTED },
    { "fixar sem amostra",    ST_READY,       CMD_CLAMP, s_no_sample,    ST_READY,       ACT_NONE, RES_REJECTED_STATE },
    { "fixar fora da abertura", ST_READY,     CMD_CLAMP, s_off_gap,      ST_READY,       ACT_NONE, RES_REJECTED_STATE },
    { "reposicionar",         ST_READY,       CMD_GOTO_GAP, s_none,      ST_READY,       ACT_START_POSITION, RES_ACCEPTED },
    { "reposicionar sem limites", ST_READY,   CMD_GOTO_GAP, s_limits_bad, ST_READY,      ACT_NONE, RES_REJECTED_STATE },
    { "reposicionar sem referencia", ST_NOT_REF, CMD_GOTO_GAP, s_none,   ST_NOT_REF,     ACT_NONE, RES_REJECTED_STATE },
    { "reposicionar fixado",  ST_CLAMPING,    CMD_GOTO_GAP, s_none,      ST_CLAMPING,    ACT_NONE, RES_REJECTED_STATE },
    { "reposicionando: nao aceita ref", ST_READY, CMD_REF, s_positioning, ST_READY,      ACT_NONE, RES_REJECTED_STATE },
    { "reposicionando: nao aceita fixar", ST_READY, CMD_CLAMP, s_positioning, ST_READY,  ACT_NONE, RES_REJECTED_STATE },
    { "ensaiar fora da abertura", ST_CLAMPING, CMD_TEST, s_off_gap_clamp, ST_CLAMPING,   ACT_NONE, RES_REJECTED_STATE },
    { "abrir garras em pronto", ST_READY,     CMD_OPEN_GRIPS, s_none,    ST_READY,       ACT_OPEN_GRIPS, RES_ACCEPTED },
    { "abrir garras sem referencia", ST_NOT_REF, CMD_OPEN_GRIPS, s_none, ST_NOT_REF,     ACT_OPEN_GRIPS, RES_ACCEPTED },
    { "abrir garras no fim",  ST_DONE,        CMD_OPEN_GRIPS, s_none,    ST_DONE,        ACT_OPEN_GRIPS, RES_ACCEPTED },
    { "abrir garras no ensaio recusado", ST_TEST, CMD_OPEN_GRIPS, s_none, ST_TEST,       ACT_NONE, RES_REJECTED_STATE },
    { "abrir garras em falha recusado", ST_FAULT, CMD_OPEN_GRIPS, s_none, ST_FAULT,      ACT_NONE, RES_REJECTED_STATE },
    { "referenciar com garras fechadas", ST_NOT_REF, CMD_REF, s_grips_cmd, ST_NOT_REF,   ACT_NONE, RES_REJECTED_STATE },
    { "re-referenciar com garras fechadas", ST_READY, CMD_REF, s_grips_cmd, ST_READY,    ACT_NONE, RES_REJECTED_STATE },
    { "reposicionar com garras fechadas", ST_READY, CMD_GOTO_GAP, s_grips_cmd, ST_READY, ACT_NONE, RES_REJECTED_STATE },
    { "retornar de NAO_REF com zero valido", ST_NOT_REF, CMD_RETURN, s_referenced, ST_RETURN, ACT_START_RETURN, RES_ACCEPTED },
    { "retornar de NAO_REF com garras fechadas", ST_NOT_REF, CMD_RETURN, s_ref_and_grips, ST_RETURN, ACT_START_RETURN, RES_ACCEPTED },
    { "retornar de NAO_REF sem zero", ST_NOT_REF, CMD_RETURN, s_none,    ST_NOT_REF,     ACT_NONE, RES_REJECTED_STATE },
    { "retornar de NAO_REF com limite", ST_NOT_REF, CMD_RETURN, s_ref_nolim, ST_NOT_REF, ACT_NONE, RES_REJECTED_STATE },
    { "retornar de PRONTO",   ST_READY,       CMD_RETURN, s_referenced,  ST_RETURN,      ACT_START_RETURN, RES_ACCEPTED },
    { "retornar de PRONTO sem zero", ST_READY, CMD_RETURN, s_none,       ST_READY,       ACT_NONE, RES_REJECTED_STATE },
    { "fixar sem zero",       ST_READY,       CMD_CLAMP, s_no_zero,      ST_READY,       ACT_NONE, RES_REJECTED_STATE },
    { "ensaiar sem fixar",    ST_READY,       CMD_TEST,  s_clamp_ready,  ST_READY,       ACT_NONE, RES_REJECTED_STATE },
    { "abortar fixando",      ST_CLAMPING,    CMD_ABORT, s_none,         ST_READY,       ACT_OPEN_GRIPS, RES_ACCEPTED },
    { "ensaiar",              ST_CLAMPING,    CMD_TEST,  s_clamp_ready,  ST_TEST,        ACT_START_TEST, RES_ACCEPTED },
    { "ensaiar sem pre-carga", ST_CLAMPING,   CMD_TEST,  s_none,         ST_CLAMPING,    ACT_NONE, RES_REJECTED_STATE },
    { "ruptura",              ST_TEST,        CMD_NONE,  s_rupture,      ST_DONE,        ACT_STOP_PULSES, RES_ACCEPTED },
    { "curso maximo",         ST_TEST,        CMD_NONE,  s_travel,       ST_DONE,        ACT_STOP_PULSES, RES_ACCEPTED },
    { "abortar ensaio",       ST_TEST,        CMD_ABORT, s_none,         ST_RETURN,      ACT_STOP_PULSES | ACT_START_RETURN, RES_ACCEPTED },
    { "retornar",             ST_DONE,        CMD_RETURN, s_none,        ST_RETURN,      ACT_START_RETURN, RES_ACCEPTED },
    { "retorno chegou",       ST_RETURN,      CMD_NONE,  s_at_rest,      ST_READY,       ACT_OPEN_GRIPS, RES_ACCEPTED },
    /* Decisão do usuário (15/10/2026): abortar durante o retorno PARA o retorno e vai a PRONTO,
     * sem acionar a válvula: as garras ficam como estão. */
    { "abortar retornando: o retorno continua", ST_RETURN, CMD_ABORT, s_none, ST_RETURN, ACT_NONE, RES_ACCEPTED },
    { "abortar retornando ja no repouso: chega e abre as garras no ciclo seguinte", ST_RETURN, CMD_ABORT, s_at_rest, ST_RETURN, ACT_NONE, RES_ACCEPTED },
    { "reconhecer falha",     ST_FAULT,       CMD_ACK,   s_cleared,      ST_NOT_REF,     ACT_NONE, RES_ACCEPTED },
    { "reconhecer sem causa removida", ST_FAULT, CMD_ACK, s_none,        ST_FAULT,       ACT_NONE, RES_REJECTED_STATE },
    { "falha recusa referenciar", ST_FAULT,   CMD_REF,   s_cleared,      ST_FAULT,       ACT_NONE, RES_REJECTED_STATE },
    { "falha recusa fixar",   ST_FAULT,       CMD_CLAMP, s_cleared,      ST_FAULT,       ACT_NONE, RES_REJECTED_STATE },
    { "abortar em pronto para o reposicionamento", ST_READY, CMD_ABORT, s_none, ST_READY, ACT_STOP_PULSES, RES_ACCEPTED },
};

static void test_table(void)
{
    for (size_t k = 0; k < sizeof rows / sizeof rows[0]; k++) {
        machine_inputs_t in = base();
        in.cmd = rows[k].cmd;
        rows[k].setup(&in);
        const machine_out_t o = machine_step(rows[k].from, &in);
        if (o.state != rows[k].to || o.actions != rows[k].actions || o.result != rows[k].result) {
            printf("  linha \"%s\": estado %d (esp. %d), acoes %u (esp. %u), resultado %d (esp. %d)\n",
                   rows[k].name, (int)o.state, (int)rows[k].to, (unsigned)o.actions,
                   (unsigned)rows[k].actions, (int)o.result, (int)rows[k].result);
        }
        CHECK(o.state == rows[k].to);
        CHECK(o.actions == rows[k].actions);
        CHECK(o.result == rows[k].result);
    }
}

/* Falha crítica leva a FALHA a partir de qualquer estado, pára os pulsos e NÃO abre as garras */
static void test_fault_from_every_state(void)
{
    for (int s = ST_INIT; s < ST_COUNT; s++) {
        machine_inputs_t in = base();
        in.critical_fault = true;
        const machine_out_t o = machine_step((machine_state_t)s, &in);
        CHECK_EQ(o.state, ST_FAULT);
        if (s != ST_FAULT) {
            CHECK(o.actions & ACT_STOP_PULSES);
        }
        CHECK(!(o.actions & ACT_OPEN_GRIPS));
        CHECK(!(o.actions & ACT_CLOSE_GRIPS));
    }
}

/* Falha crítica prevalece sobre abortar e sobre qualquer comando */
static void test_fault_beats_commands(void)
{
    for (int c = CMD_NONE; c <= CMD_OPEN_GRIPS; c++) {
        machine_inputs_t in = base();
        in.critical_fault = true;
        in.cmd = (machine_cmd_t)c;
        const machine_out_t o = machine_step(ST_TEST, &in);
        CHECK_EQ(o.state, ST_FAULT);
        CHECK(!(o.actions & ACT_OPEN_GRIPS));
    }
}

/* Jog: só em PRONTO e FALHA; não muda o estado */
static void test_jog(void)
{
    for (int s = ST_INIT; s < ST_COUNT; s++) {
        for (int c = CMD_JOG_POS; c <= CMD_JOG_NEG; c++) {
            machine_inputs_t in = base();
            in.cmd = (machine_cmd_t)c;
            const machine_out_t o = machine_step((machine_state_t)s, &in);
            const bool ok = (s == ST_READY || s == ST_FAULT);
            CHECK_EQ(o.state, s);
            CHECK_EQ(o.actions, ACT_NONE);
            CHECK_EQ(o.result, ok ? RES_ACCEPTED : RES_REJECTED_STATE);
            CHECK(machine_jog_allowed((machine_state_t)s) == ok);
        }
    }
}

/* Na FALHA, só reconhecer (com causa removida) e jog; nenhum outro comando sai do estado */
static void test_fault_is_sticky(void)
{
    const machine_cmd_t cmds[] = { CMD_REF, CMD_CLAMP, CMD_TEST, CMD_RETURN };
    for (size_t k = 0; k < sizeof cmds / sizeof cmds[0]; k++) {
        machine_inputs_t in = base();
        in.cmd = cmds[k];
        in.fault_cleared = true;
        in.ref_done = true;
        in.at_rest_pos = true;
        in.grips_closed = true;
        in.preload_ok = true;
        in.end = END_RUPTURE;
        const machine_out_t o = machine_step(ST_FAULT, &in);
        CHECK_EQ(o.state, ST_FAULT);
        CHECK_EQ(o.actions, ACT_NONE);
    }
}

/* Abortar é aceito em todos os estados; muda o estado só em REFERENCIANDO, FIXANDO, ENSAIO e RETORNO */
static void test_abort_effects(void)
{
    static const struct { machine_state_t to; uint32_t actions; } want[ST_COUNT] = {
        [ST_INIT]        = { ST_INIT,    ACT_NONE },
        [ST_NOT_REF]     = { ST_NOT_REF, ACT_NONE },
        [ST_REFERENCING] = { ST_NOT_REF, ACT_STOP_PULSES },
        [ST_READY]       = { ST_READY,   ACT_STOP_PULSES },
        [ST_CLAMPING]    = { ST_READY,   ACT_OPEN_GRIPS },
        [ST_TEST]        = { ST_RETURN,  ACT_STOP_PULSES | ACT_START_RETURN },
        [ST_DONE]        = { ST_DONE,    ACT_NONE },
        [ST_RETURN]      = { ST_RETURN,  ACT_NONE },
        [ST_FAULT]       = { ST_FAULT,   ACT_NONE },
    };
    for (int s = ST_INIT; s < ST_COUNT; s++) {
        machine_inputs_t in = base();
        in.cmd = CMD_ABORT;
        const machine_out_t o = machine_step((machine_state_t)s, &in);
        CHECK_EQ(o.result, RES_ACCEPTED);
        CHECK_EQ(o.state, want[s].to);
        CHECK_EQ(o.actions, want[s].actions);
    }
}

/* Abortar o retorno não para o motor, não inicia outro movimento nem mexe na válvula: o retorno segue até o repouso */
static void test_abort_return_is_ignored(void)
{
    machine_inputs_t in = base();
    in.cmd = CMD_ABORT;
    in.at_rest_pos = true;
    const machine_out_t o = machine_step(ST_RETURN, &in);
    CHECK(!(o.actions & ACT_STOP_PULSES));
    CHECK(!(o.actions & (ACT_OPEN_GRIPS | ACT_CLOSE_GRIPS | ACT_START_RETURN | ACT_START_TEST
                         | ACT_START_REF)));
}

int main(void)
{
    RUN(test_table);
    RUN(test_fault_from_every_state);
    RUN(test_fault_beats_commands);
    RUN(test_jog);
    RUN(test_fault_is_sticky);
    RUN(test_abort_effects);
    RUN(test_abort_return_is_ignored);
    MU_DONE();
}
