#include "tare_guard.h"
#include <stddef.h>
#include "machine_config.h"

tare_check_t tare_check(machine_state_t state, bool moving, bool grips_closed, const load_cell_t *lc)
{
    if (state != ST_NOT_REF && state != ST_READY && state != ST_DONE) {
        return TARE_BAD_STATE;
    }
    if (moving) {
        return TARE_MOVING;
    }
    if (grips_closed) {
        return TARE_GRIPS_CLOSED;
    }
    if (!lc_force_valid(lc)) {
        return TARE_NO_CAL;
    }
    if (lc->status != LC_OK || !lc->has_counts) {
        return TARE_LC_FAULT;
    }
    /* leitura sem tara, em kgf, em relação ao zero da calibração */
    const float net_kgf = (lc->last_counts - (float)lc->cal.zero_raw) / lc->counts_per_kgf;
    const float max_kgf = (float)lc->capacity_g / 1000.0f * (float)TARE_MAX_PERCENT / 100.0f;
    if (net_kgf > max_kgf || net_kgf < -max_kgf) {
        return TARE_RANGE;
    }
    return TARE_OK;
}

tare_check_t tare_apply(machine_state_t state, bool moving, bool grips_closed, load_cell_t *lc)
{
    const tare_check_t r = tare_check(state, moving, grips_closed, lc);
    if (r == TARE_OK && !lc_tare(lc)) {
        return TARE_LC_FAULT;
    }
    return r;
}

const char *tare_why(tare_check_t r)
{
    switch (r) {
    case TARE_OK:           return NULL;
    case TARE_BAD_STATE:    return "recusado_no_estado";
    case TARE_MOVING:       return "carro_ocupado";
    case TARE_GRIPS_CLOSED: return "garras_fechadas";
    case TARE_NO_CAL:       return "sem_calibracao";
    case TARE_LC_FAULT:     return "celula_sem_leitura";
    case TARE_RANGE:        return "tara_fora_da_faixa";
    }
    return "?";
}

float tare_offset_n(const load_cell_t *lc)
{
    if (!lc_force_valid(lc)) {
        return 0.0f;
    }
    return (float)lc->tare_counts / lc->counts_per_kgf * KGF_TO_N;
}
