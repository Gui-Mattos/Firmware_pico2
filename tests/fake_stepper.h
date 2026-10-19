#ifndef FAKE_STEPPER_H
#define FAKE_STEPPER_H
/* HAL falso do gerador de passos para simulação com tempo: anel + FIFO de 8; sim_advance_us() executa os pulsos que cabem. */
#include "hal_stepper.h"
#include "machine_config.h"
#include "period_ring.h"
#include <string.h>

#define FS_FIFO 8u
static period_ring_t fs_ring;
static uint32_t fs_fifo[FS_FIFO]; static uint32_t fs_fn;
static bool fs_running, fs_stall, fs_fwd;
static int32_t fs_pos; static uint32_t fs_done; static uint32_t fs_budget_us;
static int fs_begin_calls;

static void fs_topup(void) { uint32_t v; while (fs_fn < FS_FIFO && ring_pop(&fs_ring, &v)) { fs_fifo[fs_fn++] = v; } }

void hal_stepper_init(void) { ring_init(&fs_ring); fs_fn = 0; fs_running = false; }
void hal_stepper_set_enable(bool e) { (void)e; }
void hal_stepper_set_enable_level(bool l) { (void)l; }
bool hal_stepper_begin(bool fwd)
{
    if (fs_running && !(fs_fn == 0 && ring_count(&fs_ring) == 0 && fs_stall)) { return false; }   /* parado ou ocioso */
    fs_running = false;
    ring_clear(&fs_ring); fs_fn = 0; fs_fwd = fwd; fs_done = 0; fs_stall = false; fs_budget_us = 0; fs_begin_calls++;
    return true;
}
bool hal_stepper_push(uint32_t p) { if (p < STEP_PERIOD_MIN_US) { return false; } bool ok = ring_push(&fs_ring, p); fs_topup(); return ok; }
uint32_t hal_stepper_free(void) { return ring_free(&fs_ring); }
void hal_stepper_start(void) { fs_running = true; fs_topup(); }
void hal_stepper_stop_immediate(void) { fs_running = false; fs_fn = 0; ring_clear(&fs_ring); }
int32_t hal_stepper_position(void) { return fs_pos; }
uint32_t hal_stepper_steps_done(void) { return fs_done; }
bool hal_stepper_stalled(void) { return fs_stall; }
bool hal_stepper_idle(void) { return fs_running && fs_fn == 0 && ring_count(&fs_ring) == 0 && fs_stall; }

static void sim_advance_us(uint32_t us)
{
    if (!fs_running) { return; }
    fs_budget_us += us;
    while (fs_running && fs_fn > 0) {
        const uint32_t p = fs_fifo[0] + STEP_PIO_OVERHEAD_US;
        if (fs_budget_us < p) { return; }
        fs_budget_us -= p;
        memmove(fs_fifo, fs_fifo + 1, (fs_fn - 1) * sizeof fs_fifo[0]); fs_fn--;
        fs_pos += fs_fwd ? 1 : -1; fs_done++;
        fs_topup();
    }
    if (fs_running && fs_fn == 0) { fs_stall = true; fs_budget_us = 0; }
}
#endif
