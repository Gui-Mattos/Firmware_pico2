#include "bench_cli.h"
#include <string.h>
#include "hal_log.h"
#include "hal_pulse_meter.h"
#include "hal_stepper.h"
#include "safety.h"
#include "machine_config.h"

#define BENCH_HZ_MAX 6400u

static bool state_ok(machine_state_t s)
{
    return s == ST_INIT || s == ST_NOT_REF || s == ST_READY || s == ST_DONE || s == ST_FAULT;
}

/* número decimal com até 2 casas, devolve valor x100; *rest aponta para o resto do texto */
static bool parse_x100(const char *s, uint32_t *out, const char **rest)
{
    uint64_t v = 0u;
    uint32_t digits = 0u;
    while (*s >= '0' && *s <= '9') {
        v = v * 10u + (uint32_t)(*s - '0');
        if (v > 100000000u) { return false; }
        s++; digits++;
    }
    if (digits == 0u) { return false; }
    v *= 100u;
    if (*s == '.') {
        s++;
        uint32_t scale = 10u, frac = 0u;
        while (*s >= '0' && *s <= '9') {
            if (scale > 0u) { frac += (uint32_t)(*s - '0') * scale; scale /= 10u; }
            s++;
        }
        v += frac;
    }
    *out = (uint32_t)v;
    *rest = s;
    return true;
}

bool bench_parse_steps(const char *s, int32_t *out)
{
    if (s == 0) { return false; }
    bool neg = false;
    if (*s == '-') { neg = true; s++; } else if (*s == '+') { s++; }
    int64_t v = 0;
    uint32_t digits = 0u;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        if (v > 2000000000) { return false; }
        s++; digits++;
    }
    if (digits == 0u || *s != '\0') { return false; }
    *out = (int32_t)(neg ? -v : v);
    return true;
}

bool bench_parse_speed(const char *s, bool *is_hz, uint32_t *value_x100)
{
    if (s == 0) { return false; }
    const char *rest;
    uint32_t v;
    if (!parse_x100(s, &v, &rest)) { return false; }
    if (strcmp(rest, "hz") == 0) { *is_hz = true; }
    else if (strcmp(rest, "mm/min") == 0) { *is_hz = false; }
    else { return false; }
    *value_x100 = v;
    return true;
}

bool bench_parse_mmmin(const char *s, uint32_t *value_x100)
{
    const char *rest;
    uint32_t v;
    if (s == 0 || !parse_x100(s, &v, &rest) || *rest != '\0') { return false; }
    *value_x100 = v;
    return true;
}

static void usage(void)
{
    hal_log("bancada: gap [mm] | goto | jog | open | mov <passos> <400hz|20mm/min> [acc passos/s2] | stop | pos (abertura, se referenciado) | meter | in | st | ack | ena 0|1\n");
    hal_log("         ref | clamp | test | abort | return\n");
}

static const char *mv_name(mv_state_t s)
{
    switch (s) {
    case MV_IDLE:      return "parado";
    case MV_RUNNING:   return "em movimento";
    case MV_DONE:      return "concluido";
    case MV_STOPPED:   return "interrompido";
    case MV_UNDERFLOW: return "FALHA: faltou periodo (subfluxo)";
    default:           return "?";
    }
}

static void cmd_mov(bench_cli_t *b, int argc, char **argv)
{
    int32_t steps;
    bool hz;
    uint32_t v100;
    if (argc < 3 || !bench_parse_steps(argv[1], &steps) || !bench_parse_speed(argv[2], &hz, &v100)) {
        usage();
        return;
    }
    uint32_t acc = STEP_ACCEL_DEFAULT_STEPS_S2;
    if (argc >= 4) {
        int32_t a;
        if (!bench_parse_steps(argv[3], &a) || a <= 0) { usage(); return; }
        acc = (uint32_t)a;
    }
    if (!state_ok(b->state)) {
        hal_log("recusado: nao permitido neste estado da maquina (%d)\n", (int)b->state);
        return;
    }
    if (stepper_ctl_busy(b->mv)) {
        hal_log("recusado: motor em movimento (use stop)\n");
        return;
    }
    const uint32_t hz_x100 = hz ? v100 : (uint32_t)(((uint64_t)v100 * STEPS_PER_MM) / 60u);
    if (hz_x100 > BENCH_HZ_MAX * 100u) {
        hal_log("recusado: limite de bancada %u Hz\n", BENCH_HZ_MAX);
        return;
    }
    if (!safety_jog_allowed(b->sf, steps >= 0)) {
        hal_log("recusado: sentido bloqueado pela seguranca (limite acionado ou falha travada)\n");
        return;
    }
    if (b->state == ST_FAULT && hz_x100 > (uint32_t)(((uint64_t)JOG_MAX_MM_MIN_X100 * STEPS_PER_MM) / 60u)) {
        hal_log("recusado: em FALHA so ate %u mm/min\n", (unsigned)(JOG_MAX_MM_MIN_X100 / 100u));
        return;
    }
    hal_pulse_meter_reset();
    const mv_result_t r = hz ? stepper_ctl_move_hz(b->mv, steps, (float)v100 / 100.0f, acc)
                             : stepper_ctl_move_speed(b->mv, steps, v100, acc);
    if (r == MV_BAD_PARAM) {
        hal_log("recusado: parametros invalidos (velocidade minima %u Hz, periodo minimo %u us)\n", STEP_MIN_HZ,
                STEP_PERIOD_MIN_US);
    } else if (r == MV_BUSY) {
        hal_log("recusado: motor ocupado\n");
    } else {
        b->planned = (uint32_t)(steps >= 0 ? steps : -steps);
        b->last = b->mv->state;
        hal_log("mov: %ld passos, %s %lu.%02lu, acc %lu passos/s2\n", (long)steps, hz ? "Hz" : "mm/min",
                (unsigned long)(v100 / 100u), (unsigned long)(v100 % 100u), (unsigned long)acc);
    }
}

static void cmd_pos(bench_cli_t *b)
{
    if (b->sq != 0 && b->sq->referenced) {
        /* abertura entre as garras = abertura no sensor + posicao em relacao ao zero (o sentido + aumenta a abertura) */
        const double rel_mm = (double)(hal_stepper_position() - b->sq->zero_steps) / (double)STEPS_PER_MM;
        hal_log("abertura %.3f mm (= %u %+.3f), posicao %ld passos, movimento %s, passos feitos %lu\n",
                (double)REF_OPENING_MM + rel_mm, REF_OPENING_MM, rel_mm, (long)hal_stepper_position(),
                mv_name(b->mv->state), (unsigned long)hal_stepper_steps_done());
        return;
    }
    hal_log("posicao %ld passos (%.3f mm), movimento %s, passos feitos %lu\n", (long)hal_stepper_position(),
            (double)hal_stepper_position() / (double)STEPS_PER_MM, mv_name(b->mv->state),
            (unsigned long)hal_stepper_steps_done());
}

static void cmd_in(bench_cli_t *b)
{
    hal_log("entradas (1 = acionado): referencia %d, limite min %d, limite max %d, emergencia %d\n", (int)b->inp->ref,
            (int)b->inp->safety.limit_min, (int)b->inp->safety.limit_max, (int)b->inp->safety.estop);
    if (b->sf->latched == 0u) {
        hal_log("falhas travadas: nenhuma\n");
        return;
    }
    hal_log("falhas travadas:");
    for (uint32_t bit = 1u; bit <= SAFE_F_NO_SAMPLE; bit <<= 1) {
        if ((b->sf->latched & bit) != 0u) {
            hal_log(" [%s]", safety_fault_name(bit));
        }
    }
    hal_log("\n");
}

static void cmd_meter(bench_cli_t *b)
{
    pulse_stats_t s;
    hal_pulse_meter_get(&s);
    if (s.pulses == 0u) {
        hal_log("medidor: nenhum pulso medido desde o ultimo mov\n");
        return;
    }
    const double ns = (double)PULSE_METER_NS_PER_COUNT;
    const double hi_mean = (double)s.high_sum / (double)s.pulses * ns;
    const uint32_t irq_steps = hal_stepper_steps_done();
    hal_log("medidor: %lu pulsos (passos contados pela IRQ %lu, planejados %lu)\n", (unsigned long)s.pulses,
            (unsigned long)irq_steps, (unsigned long)b->planned);
    hal_log("  largura em alto: min %.0f ns, media %.0f ns, max %.0f ns\n", (double)s.high_min * ns, hi_mean,
            (double)s.high_max * ns);
    if (s.pulses > 1u) {
        const double span_us = (double)(uint32_t)(s.t_last_us - s.t_first_us);
        const double mean_us = span_us / (double)(s.pulses - 1u);
        hal_log("  periodo: media %.2f us (%.1f Hz); min %.2f us, max %.2f us (hardware)\n", mean_us, 1.0e6 / mean_us,
                (double)s.per_min * ns / 1000.0, (double)s.per_max * ns / 1000.0);
    }
    /* O medidor só fecha um pulso na subida do seguinte (perde o último): aceita diferença de 1 em relação à contagem
     * da IRQ, que é independente. Em movimento concluído, a IRQ tem de ter contado todos os passos planejados. */
    const uint32_t diff = (s.pulses > irq_steps) ? (s.pulses - irq_steps) : (irq_steps - s.pulses);
    const bool count_ok = (diff <= 1u) && (b->mv->state != MV_DONE || irq_steps == b->planned);
    const bool width_ok = (s.high_min * PULSE_METER_NS_PER_COUNT >= 4600u) && (s.high_max * PULSE_METER_NS_PER_COUNT <= 5400u);
    hal_log("  contagem %s; largura 5 us +-0,4 %s\n", count_ok ? "OK" : "DIFERENTE", width_ok ? "OK" : "FORA");
}

static void cmd_st(bench_cli_t *b)
{
    hal_log("estado %d", (int)b->state);
    if (b->sq != 0) {
        hal_log(", fase [%s], abertura de ensaio %lu mm, %s, posicao %.3f mm do zero, garras %s", seq_phase_name(b->sq->phase),
                (unsigned long)b->sq->gap_mm,
                b->sq->referenced ? "referenciado" : "NAO referenciado", (double)seq_position_mm(b->sq),
                b->sq->grips_closed ? "FECHADAS" : "abertas");
        hal_log(", %s", seq_ready_target(b->sq) == hal_stepper_position() ? "na abertura de ensaio" : "FORA da abertura de ensaio");
        if (b->sq->err != 0) {
            hal_log(", erro: %s", b->sq->err);
        }
    }
    hal_log("\n");
}

bool bench_cli_command(void *ctx, int argc, char **argv)
{
    bench_cli_t *b = (bench_cli_t *)ctx;
    if (argc < 1) { return false; }
    if (strcmp(argv[0], "mov") == 0) {
        cmd_mov(b, argc, argv);
    } else if (strcmp(argv[0], "stop") == 0) {
        b->jog_dir = 0;
        stepper_ctl_stop(b->mv);
        hal_log("parada imediata; posicao %ld passos\n", (long)hal_stepper_position());
    } else if (strcmp(argv[0], "pos") == 0) {
        cmd_pos(b);
    } else if (strcmp(argv[0], "meter") == 0) {
        cmd_meter(b);
    } else if (strcmp(argv[0], "in") == 0) {
        cmd_in(b);
    } else if (strcmp(argv[0], "ena") == 0) {
        if (argc < 2 || (strcmp(argv[1], "0") != 0 && strcmp(argv[1], "1") != 0)) {
            hal_log("uso: ena 0 | ena 1  (nivel de GP12: 1 = alto = transistor ligado)\n");
        } else if (stepper_ctl_busy(b->mv)) {
            hal_log("recusado: motor em movimento\n");
        } else {
            const bool lvl = (argv[1][0] == '1');
            hal_stepper_set_enable_level(lvl);
            hal_log("GP12 (ENA) = %s: transistor %s. Veja se o eixo ficou %s\n", lvl ? "ALTO" : "BAIXO",
                    lvl ? "ligado (ENA conduzindo)" : "desligado (ENA aberto)", "livre ou preso");
        }
    } else if (strcmp(argv[0], "ack") == 0) {
        b->pending = CMD_ACK;
        hal_log("reconhecimento pedido\n");
    } else if (strcmp(argv[0], "jog") == 0) {
        uint32_t v = 0u;
        if (argc == 2 && strcmp(argv[1], "0") == 0) {
            b->jog_dir = 0;
            stepper_ctl_stop(b->mv);
            hal_log("jog encerrado\n");
        } else if (argc == 3 && (argv[1][0] == '+' || argv[1][0] == '-') && argv[1][1] == '\0' &&
                   bench_parse_mmmin(argv[2], &v)) {
            b->jog_dir = (argv[1][0] == '+') ? 1 : -1;
            b->jog_speed_x100 = v;
        } else {
            hal_log("uso: jog + 60 | jog - 60 | jog 0   (velocidade em mm/min)\n");
        }
    } else if (strcmp(argv[0], "open") == 0) {
        b->pending = CMD_OPEN_GRIPS;
    } else if (strcmp(argv[0], "goto") == 0) {
        b->pending = CMD_GOTO_GAP;
    } else if (strcmp(argv[0], "ref") == 0) {
        b->pending = CMD_REF;
    } else if (strcmp(argv[0], "clamp") == 0) {
        b->pending = CMD_CLAMP;
    } else if (strcmp(argv[0], "test") == 0) {
        b->pending = CMD_TEST;
    } else if (strcmp(argv[0], "abort") == 0) {
        b->pending = CMD_ABORT;
    } else if (strcmp(argv[0], "return") == 0) {
        b->pending = CMD_RETURN;
    } else if (strcmp(argv[0], "gap") == 0) {
        int32_t mm;
        if (b->sq == 0) {
            hal_log("gap indisponivel\n");
        } else if (argc < 2) {
            hal_log("abertura de ensaio: %lu mm (faixa %u..%u)\n", (unsigned long)b->sq->gap_mm, GAP_MIN_MM, GAP_MAX_MM);
        } else if (!bench_parse_steps(argv[1], &mm) || mm < 0 || !state_ok(b->state) ||
                   !seq_set_gap_mm(b->sq, (uint32_t)mm)) {
            hal_log("recusado: abertura de %u a %u mm e estado sem movimento\n", GAP_MIN_MM, GAP_MAX_MM);
        } else {
            hal_log("abertura de ensaio = %ld mm; use goto para reposicionar (ref e return tambem vao para ela)\n", (long)mm);
        }
    } else if (strcmp(argv[0], "st") == 0) {
        cmd_st(b);
    } else {
        return false;
    }
    return true;
}

machine_cmd_t bench_cli_take_cmd(bench_cli_t *b)
{
    machine_cmd_t c = b->pending;
    b->pending = CMD_NONE;
    if (c == CMD_NONE && b->jog_dir != 0) {
        c = (b->jog_dir > 0) ? CMD_JOG_POS : CMD_JOG_NEG;
    }
    return c;
}

void bench_cli_init(bench_cli_t *b, stepper_ctl_t *mv, const safety_t *sf, const inputs_ctl_t *inp, sequencer_t *sq)
{
    memset(b, 0, sizeof(*b));
    b->mv = mv;
    b->sf = sf;
    b->inp = inp;
    b->sq = sq;
    b->state = ST_INIT;
    b->last = MV_IDLE;
}

uint32_t bench_cli_jog_speed(const bench_cli_t *b)
{
    return b->jog_speed_x100;
}

void bench_cli_jog_cancel(bench_cli_t *b)
{
    b->jog_dir = 0;
}

void bench_cli_set_state(bench_cli_t *b, machine_state_t s)
{
    b->state = s;
}

void bench_cli_tick(bench_cli_t *b)
{
    const mv_state_t now = b->mv->state;
    if (b->last == MV_RUNNING && now != MV_RUNNING) {
        hal_log("movimento %s; posicao %ld passos, passos feitos %lu de %lu\n", mv_name(now),
                (long)hal_stepper_position(), (unsigned long)hal_stepper_steps_done(), (unsigned long)b->mv->planned);
    }
    b->last = now;
}
