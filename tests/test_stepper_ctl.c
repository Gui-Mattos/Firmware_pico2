#include "minunit.h"
#include "stepper_ctl.h"
#include "hal_stepper.h"
#include "period_ring.h"
#include <string.h>

/* HAL falso que imita a PIO: anel + FIFO de 8, IRQ de fim de pulso reabastece a FIFO, TXSTALL se faltar período */
#define FIFO_DEPTH 8u
static bool g_ena_level; static int g_ena_calls;
static period_ring_t g_ring;
static uint32_t g_fifo[FIFO_DEPTH]; static uint32_t g_fn;
static bool g_running, g_stall, g_fwd, g_begun;
static int32_t g_pos; static uint32_t g_done;
static uint32_t g_seq[200000]; static uint32_t g_seqn;

static void topup(void) { uint32_t v; while (g_fn < FIFO_DEPTH && ring_pop(&g_ring, &v)) { g_fifo[g_fn++] = v; } }

void hal_stepper_init(void) { ring_init(&g_ring); g_fn = 0; g_running = false; }
void hal_stepper_set_enable(bool e) { (void)e; }
void hal_stepper_set_enable_level(bool l) { g_ena_level = l; g_ena_calls++; }
bool hal_stepper_begin(bool fwd)
{
    if (g_running) { return false; }
    ring_clear(&g_ring); g_fn = 0; g_fwd = fwd; g_done = 0; g_stall = false; g_begun = true; g_seqn = 0;
    return true;
}
bool hal_stepper_push(uint32_t p) { if (p < STEP_PERIOD_MIN_US) { return false; } bool ok = ring_push(&g_ring, p); topup(); return ok; }
uint32_t hal_stepper_free(void) { return ring_free(&g_ring); }
void hal_stepper_start(void) { g_running = true; topup(); }
void hal_stepper_stop_immediate(void) { g_running = false; g_fn = 0; ring_clear(&g_ring); }
int32_t hal_stepper_position(void) { return g_pos; }
uint32_t hal_stepper_steps_done(void) { return g_done; }
bool hal_stepper_stalled(void) { return g_stall; }
bool hal_stepper_idle(void) { return g_running && g_fn == 0 && ring_count(&g_ring) == 0 && g_stall; }

/* a PIO executa n pulsos (ou tenta) */
static void sim_pulses(uint32_t n)
{
    for (uint32_t i = 0; i < n && g_running; i++) {
        if (g_fn == 0) { g_stall = true; return; }
        uint32_t p = g_fifo[0]; memmove(g_fifo, g_fifo + 1, (g_fn - 1) * sizeof g_fifo[0]); g_fn--;
        if (g_seqn < 200000) { g_seq[g_seqn++] = p; }
        g_pos += g_fwd ? 1 : -1; g_done++;
        topup();
    }
    if (g_running && g_fn == 0) { g_stall = true; }   /* acabou de esvaziar: TXSTALL na próxima rodada */
}

static void reset(stepper_ctl_t *c) { hal_stepper_init(); g_pos = 0; g_stall = false; stepper_ctl_init(c); }

static void test_normal_move(void)
{
    stepper_ctl_t c; reset(&c);
    CHECK_EQ(stepper_ctl_move_hz(&c, 5000, 2000.0f, 10000), MV_OK);
    CHECK(stepper_ctl_busy(&c));
    for (int t = 0; t < 100000 && stepper_ctl_busy(&c); t++) { sim_pulses(2); stepper_ctl_tick(&c); }
    CHECK_EQ(c.state, MV_DONE);
    CHECK_EQ(g_pos, 5000); CHECK_EQ(g_done, 5000);
}

static void test_negative_and_zero(void)
{
    stepper_ctl_t c; reset(&c);
    CHECK_EQ(stepper_ctl_move_hz(&c, -300, 1000.0f, 10000), MV_OK);
    for (int t = 0; t < 100000 && stepper_ctl_busy(&c); t++) { sim_pulses(1); stepper_ctl_tick(&c); }
    CHECK_EQ(c.state, MV_DONE); CHECK_EQ(g_pos, -300);
    CHECK_EQ(stepper_ctl_move_hz(&c, 0, 1000.0f, 10000), MV_OK);
    CHECK_EQ(c.state, MV_DONE); CHECK_EQ(g_pos, -300);
}

static void test_busy_and_bad_params(void)
{
    stepper_ctl_t c; reset(&c);
    CHECK_EQ(stepper_ctl_move_hz(&c, 100, 0.5f, 10000), MV_BAD_PARAM);
    CHECK_EQ(stepper_ctl_move_hz(&c, 100, 200000.0f, 10000), MV_BAD_PARAM);
    CHECK_EQ(c.state, MV_IDLE);
    CHECK_EQ(stepper_ctl_move_hz(&c, 1000, 1000.0f, 10000), MV_OK);
    CHECK_EQ(stepper_ctl_move_hz(&c, 10, 1000.0f, 10000), MV_BUSY);
    CHECK_EQ(stepper_ctl_move_speed(&c, 10, 2000, 10000), MV_BUSY);
    CHECK(stepper_ctl_busy(&c));
}

static void test_word_sequence_equals_generator(void)
{
    stepper_ctl_t c; reset(&c);
    step_gen_t ref;
    CHECK_EQ(step_gen_start_speed(&ref, 3000, 2000, 12800, STEP_START_HZ), SG_OK);
    CHECK_EQ(stepper_ctl_move_speed(&c, 3000, 2000, 12800), MV_OK);
    for (int t = 0; t < 100000 && stepper_ctl_busy(&c); t++) { sim_pulses(1); stepper_ctl_tick(&c); }
    CHECK_EQ(c.state, MV_DONE); CHECK_EQ(g_seqn, 3000);
    for (uint32_t i = 0; i < g_seqn; i++) { CHECK_EQ(g_seq[i], step_gen_next(&ref)); }
}

static void test_underflow_detected(void)
{
    stepper_ctl_t c; reset(&c);
    CHECK_EQ(stepper_ctl_move_hz(&c, 20000, 6400.0f, 20000), MV_OK);
    /* a PIO consome muito sem que o laço principal rode: o anel+FIFO (136 passos) se esvazia */
    sim_pulses(400);
    stepper_ctl_tick(&c);
    CHECK_EQ(c.state, MV_UNDERFLOW);
    CHECK(!g_running);
    uint32_t done = g_done;
    sim_pulses(100); CHECK_EQ(g_done, done);              /* parou de verdade */
    CHECK_EQ(stepper_ctl_move_hz(&c, 10, 1000.0f, 10000), MV_OK);   /* novo movimento permitido depois */
}

static void test_no_false_underflow_when_ring_keeps_up(void)
{
    stepper_ctl_t c; reset(&c);
    CHECK_EQ(stepper_ctl_move_hz(&c, 20000, 6400.0f, 20000), MV_OK);
    for (int t = 0; t < 100000 && stepper_ctl_busy(&c); t++) { sim_pulses(6); stepper_ctl_tick(&c); }   /* ~6 passos por ms */
    CHECK_EQ(c.state, MV_DONE); CHECK_EQ(g_pos, 20000);
}

static void test_stop_mid_move(void)
{
    stepper_ctl_t c; reset(&c);
    CHECK_EQ(stepper_ctl_move_hz(&c, 5000, 2000.0f, 10000), MV_OK);
    for (int t = 0; t < 50; t++) { sim_pulses(2); stepper_ctl_tick(&c); }
    stepper_ctl_stop(&c);
    CHECK_EQ(c.state, MV_STOPPED);
    int32_t p = g_pos; CHECK(p > 0 && p < 5000);
    sim_pulses(100); stepper_ctl_tick(&c);
    CHECK_EQ(g_pos, p); CHECK_EQ(c.state, MV_STOPPED);
    CHECK_EQ(stepper_ctl_move_hz(&c, 10, 1000.0f, 10000), MV_OK);
}

int main(void)
{
    RUN(test_normal_move);
    RUN(test_negative_and_zero);
    RUN(test_busy_and_bad_params);
    RUN(test_word_sequence_equals_generator);
    RUN(test_underflow_detected);
    RUN(test_no_false_underflow_when_ring_keeps_up);
    RUN(test_stop_mid_move);
    MU_DONE();
}
