/*
 * Gerador de pulsos de STEP (PIO1 SM0) + DIR e ENA por GPIO.
 * Fluxo: o laço principal empurra períodos (us) no anel; a interrupção "fim de passo" da PIO (PIO1_IRQ_0)
 * conta o passo e move períodos do anel para a FIFO da PIO (8 posições). Sem período -> a PIO para com STEP baixo.
 * Limite conhecido: o sinal de IRQ da PIO é um bit; dois fins de passo sem a CPU atender entre eles contariam um só.
 * Com período mínimo de 10 us e atendimento em poucos us isso não ocorre; o autoteste (medidor) confere.
 */
#include "hal_stepper.h"
#include "board_pins.h"
#include "machine_config.h"
#include "period_ring.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/sync.h"
#include "pico/time.h"
#include "pico/platform.h"
#include "stepgen.pio.h"

#define STEP_PIO      pio1
#define STEP_SM       0u
#define STEP_IRQ      PIO1_IRQ_0
#define STEP_PIO_HZ   1000000.0f      /* 1 ciclo = 1 us */
#define DIR_SETUP_US  20u             /* DM542: DIR/ENA antes do primeiro pulso */

static period_ring_t g_ring;
static uint32_t g_offset;
static pio_sm_config g_cfg;
static volatile bool g_running;
static volatile bool g_forward = true;
static volatile int32_t g_position;
static volatile uint32_t g_done;

static void __not_in_flash_func(refill_fifo)(void)
{
    uint32_t v;
    while (!pio_sm_is_tx_fifo_full(STEP_PIO, STEP_SM) && ring_pop(&g_ring, &v)) {
        pio_sm_put(STEP_PIO, STEP_SM, v - STEP_PIO_OVERHEAD_US);
    }
}

static void __not_in_flash_func(step_irq_handler)(void)
{
    pio_interrupt_clear(STEP_PIO, 0);
    g_position += g_forward ? 1 : -1;
    g_done++;
    refill_fifo();
}

static void step_low_and_restart(void)
{
    /* SM parada: reinicia o contador de programa e força STEP baixo */
    pio_sm_set_enabled(STEP_PIO, STEP_SM, false);
    pio_sm_clear_fifos(STEP_PIO, STEP_SM);
    pio_sm_restart(STEP_PIO, STEP_SM);
    pio_sm_exec(STEP_PIO, STEP_SM, pio_encode_jmp(g_offset));   /* início do programa */
    pio_sm_set_pins_with_mask(STEP_PIO, STEP_SM, 0u, 1u << PIN_DRV_STEP);
    pio_interrupt_clear(STEP_PIO, 0);
    STEP_PIO->fdebug = 1u << (PIO_FDEBUG_TXSTALL_LSB + STEP_SM);
}

void hal_stepper_init(void)
{
    ring_init(&g_ring);
    /* ENA e DIR com o nível definido antes de virarem saída (sem glitch no driver) */
    gpio_init(PIN_DRV_ENA);
    gpio_put(PIN_DRV_ENA, DRV_ENA_ACTIVE_HIGH ? 1 : 0);
    gpio_set_dir(PIN_DRV_ENA, GPIO_OUT);
    gpio_init(PIN_DRV_DIR);
    gpio_put(PIN_DRV_DIR, 0);
    gpio_set_dir(PIN_DRV_DIR, GPIO_OUT);

    g_offset = (uint32_t)pio_add_program(STEP_PIO, &stepgen_program);
    g_cfg = stepgen_program_get_default_config(g_offset);
    sm_config_set_sideset_pins(&g_cfg, PIN_DRV_STEP);
    sm_config_set_clkdiv(&g_cfg, (float)clock_get_hz(clk_sys) / STEP_PIO_HZ);
    sm_config_set_fifo_join(&g_cfg, PIO_FIFO_JOIN_TX);            /* FIFO de envio com 8 posições */
    pio_gpio_init(STEP_PIO, PIN_DRV_STEP);
    pio_sm_init(STEP_PIO, STEP_SM, g_offset, &g_cfg);
    pio_sm_set_pins_with_mask(STEP_PIO, STEP_SM, 0u, 1u << PIN_DRV_STEP);                 /* STEP baixo */
    pio_sm_set_pindirs_with_mask(STEP_PIO, STEP_SM, 1u << PIN_DRV_STEP, 1u << PIN_DRV_STEP);

    pio_interrupt_clear(STEP_PIO, 0);
    pio_set_irq0_source_enabled(STEP_PIO, pis_interrupt0, true);
    irq_set_exclusive_handler(STEP_IRQ, step_irq_handler);
    irq_set_enabled(STEP_IRQ, true);
    g_running = false;
}

void hal_stepper_set_enable(bool enabled)
{
    gpio_put(PIN_DRV_ENA, enabled ? DRV_ENA_ACTIVE_HIGH : !DRV_ENA_ACTIVE_HIGH);
}

void hal_stepper_set_enable_level(bool level)
{
    gpio_put(PIN_DRV_ENA, level);
}

static bool idle_internal(void)
{
    return ring_count(&g_ring) == 0u && pio_sm_is_tx_fifo_empty(STEP_PIO, STEP_SM)
           && (STEP_PIO->fdebug & (1u << (PIO_FDEBUG_TXSTALL_LSB + STEP_SM))) != 0u
           && !pio_interrupt_get(STEP_PIO, 0);
}

bool hal_stepper_idle(void)
{
    return !g_running || idle_internal();
}

bool hal_stepper_begin(bool forward)
{
    if (g_running && !idle_internal()) {
        return false;
    }
    irq_set_enabled(STEP_IRQ, false);
    step_low_and_restart();                       /* SM parada até hal_stepper_start() */
    ring_clear(&g_ring);
    g_running = false;
    g_done = 0u;
    g_forward = forward;
    gpio_put(PIN_DRV_DIR, forward ? DRV_DIR_FORWARD_LEVEL : !DRV_DIR_FORWARD_LEVEL);
    irq_set_enabled(STEP_IRQ, true);
    return true;
}

uint32_t hal_stepper_free(void)
{
    return ring_free(&g_ring);
}

bool hal_stepper_push(uint32_t period_us)
{
    if (period_us < STEP_PERIOD_MIN_US) {
        return false;
    }
    if (!ring_push(&g_ring, period_us)) {
        return false;
    }
    /* completa a FIFO já (a interrupção também retira do anel: ela fica desligada nesse trecho) */
    irq_set_enabled(STEP_IRQ, false);
    refill_fifo();
    irq_set_enabled(STEP_IRQ, true);
    return true;
}

void hal_stepper_start(void)
{
    busy_wait_us_32(DIR_SETUP_US);
    STEP_PIO->fdebug = 1u << (PIO_FDEBUG_TXSTALL_LSB + STEP_SM);
    g_running = true;
    pio_sm_set_enabled(STEP_PIO, STEP_SM, true);
}

void hal_stepper_stop_immediate(void)
{
    irq_set_enabled(STEP_IRQ, false);
    step_low_and_restart();
    ring_clear(&g_ring);
    g_running = false;
    irq_set_enabled(STEP_IRQ, true);
}

int32_t hal_stepper_position(void)
{
    return g_position;
}

uint32_t hal_stepper_steps_done(void)
{
    return g_done;
}

bool hal_stepper_stalled(void)
{
    return g_running && (STEP_PIO->fdebug & (1u << (PIO_FDEBUG_TXSTALL_LSB + STEP_SM))) != 0u;
}
