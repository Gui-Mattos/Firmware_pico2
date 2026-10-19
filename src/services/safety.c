#include "safety.h"
#include "machine_config.h"

void safety_init(safety_t *s)
{
    s->latched = 0u;
    s->active = 0u;
    s->over_cnt = 0u;
}

void safety_force_sample(safety_t *s, float force_n, float limit_n)
{
    if (limit_n > 0.0f && force_n >= limit_n) {
        if (s->over_cnt < 255u) {
            s->over_cnt++;
        }
    } else {
        s->over_cnt = 0u;
    }
}

static uint32_t causes(const safety_t *s, const safety_inputs_t *in)
{
    uint32_t a = 0u;
    if (in->limit_min) { a |= SAFE_F_LIMIT_MIN; }
    if (in->limit_max) { a |= SAFE_F_LIMIT_MAX; }
    if (in->estop)     { a |= SAFE_F_ESTOP; }
    if (s->over_cnt >= OVERLOAD_SAMPLES) { a |= SAFE_F_OVERLOAD; }
    return a;
}

uint32_t safety_update(safety_t *s, const safety_inputs_t *in)
{
    s->active = causes(s, in);
    uint32_t now = s->active;
    if (in->underflow) {
        now |= SAFE_F_UNDERFLOW;
    }
    if (in->no_sample) {
        now |= SAFE_F_NO_SAMPLE;
    }
    const uint32_t fresh = now & ~s->latched;
    s->latched |= now;
    return fresh;
}

bool safety_critical(const safety_t *s)
{
    return s->latched != 0u;
}

bool safety_try_ack(safety_t *s, const safety_inputs_t *in)
{
    if (causes(s, in) != 0u) {
        return false;
    }
    s->latched = 0u;
    return true;
}

bool safety_jog_allowed(const safety_t *s, bool forward)
{
    /* nunca em direção a um limite acionado */
    if (forward && (s->active & SAFE_F_LIMIT_MAX) != 0u) { return false; }
    if (!forward && (s->active & SAFE_F_LIMIT_MIN) != 0u) { return false; }
    if ((s->latched & SAFE_F_ESTOP) != 0u || (s->active & SAFE_F_ESTOP) != 0u) { return false; }
    const bool lmin = (s->latched & SAFE_F_LIMIT_MIN) != 0u;
    const bool lmax = (s->latched & SAFE_F_LIMIT_MAX) != 0u;
    if (lmin && lmax) { return false; }           /* os dois: fio rompido ou defeito; sem JOG */
    if (lmin && !forward) { return false; }       /* só sai do limite mínimo para o sentido + */
    if (lmax && forward) { return false; }
    if ((s->latched & SAFE_F_OVERLOAD) != 0u) {
        /* só no sentido que reduz a força */
        if (forward == (DIR_POSITIVE_INCREASES_FORCE != 0)) { return false; }
    }
    return true;
}

const char *safety_fault_name(uint32_t bit)
{
    switch (bit) {
    case SAFE_F_LIMIT_MIN: return "limite minimo (ou fio rompido)";
    case SAFE_F_LIMIT_MAX: return "limite maximo (ou fio rompido)";
    case SAFE_F_ESTOP:     return "parada de emergencia";
    case SAFE_F_OVERLOAD:  return "sobrecarga da celula";
    case SAFE_F_UNDERFLOW: return "subfluxo do gerador de passos";
    case SAFE_F_NO_SAMPLE: return "amostra ausente (sem forca no deslocamento)";
    default:               return "?";
    }
}
