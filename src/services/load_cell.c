#include "load_cell.h"
#include "machine_config.h"

static int32_t median3(int32_t a, int32_t b, int32_t c)
{
    if (a > b) { const int32_t t = a; a = b; b = t; }
    if (b > c) { b = c; }
    return (a > b) ? a : b;
}

void lc_init(load_cell_t *lc, uint64_t now_us)
{
    *lc = (load_cell_t){ 0 };
    lc->capacity_g = LC_CAPACITY_DEFAULT_G;
    lc->decim = 1u;
    lc->t_last_us = now_us;
    lc->status = LC_NO_DATA;
}

int32_t lc_sign_extend24(uint32_t word)
{
    const uint32_t w = word & 0x00FFFFFFu;
    return (w & 0x00800000u) ? (int32_t)w - 0x01000000 : (int32_t)w;
}

bool lc_set_capacity_g(load_cell_t *lc, uint32_t capacity_g)
{
    if (capacity_g < LC_CAPACITY_MIN_G || capacity_g > LC_CAPACITY_MAX_G) {
        return false;
    }
    lc->capacity_g = capacity_g;
    return true;
}

bool lc_set_decim(load_cell_t *lc, uint8_t decim)
{
    if (decim != 1u && decim != 2u && decim != 4u && decim != 8u) {
        return false;
    }
    lc->decim = decim;
    lc->med_n = 0u;
    lc->acc = 0;
    lc->acc_n = 0u;
    return true;
}

uint32_t lc_rate_sps(const load_cell_t *lc)
{
    return LC_ADC_SPS_HW / lc->decim;
}

static void update_health(load_cell_t *lc, uint64_t t_us, int32_t raw)
{
    lc->t_last_us = t_us;
    if (raw == lc->last_raw && lc->status != LC_NO_DATA) {
        if (lc->same_count < 0xFFFFu) {
            lc->same_count++;
        }
    } else {
        lc->same_count = 0u;
    }
    lc->last_raw = raw;
    if (raw <= LC_RAW_MIN || raw >= LC_RAW_MAX) {
        lc->status = LC_SATURATED;
    } else if (lc->same_count >= LC_FROZEN_SAMPLES) {
        lc->status = LC_FROZEN;
    } else {
        lc->status = LC_OK;
    }
}

bool lc_push(load_cell_t *lc, uint64_t t_us, uint32_t word, lc_sample_t *out)
{
    const int32_t raw = lc_sign_extend24(word);
    update_health(lc, t_us, raw);

    /* mediana de 3 deslizante: a primeira saída sai quando há 3 amostras */
    if (lc->med_n < 3u) {
        lc->med[lc->med_n++] = raw;
        if (lc->med_n < 3u) {
            return false;
        }
    } else {
        lc->med[0] = lc->med[1];
        lc->med[1] = lc->med[2];
        lc->med[2] = raw;
    }
    const int32_t m = median3(lc->med[0], lc->med[1], lc->med[2]);

    lc->acc += m;               /* 8 * 2^23 cabe em int32 */
    lc->acc_n++;
    if (lc->acc_n < lc->decim) {
        return false;
    }
    const float counts = (float)lc->acc / (float)lc->acc_n;
    lc->acc = 0;
    lc->acc_n = 0u;
    lc->last_counts = counts;
    lc->has_counts = true;

    if (out != 0) {
        out->t_us = t_us;
        out->raw = raw;
        out->counts = counts;
        out->has_force = lc_force_valid(lc);
        out->force_n = out->has_force ? lc_force_n_from_counts(lc, counts) : 0.0f;
        out->force_kgf = out->has_force ? lc_force_kgf_from_counts(lc, counts) : 0.0f;
    }
    return true;
}

lc_status_t lc_check(load_cell_t *lc, uint64_t now_us)
{
    if ((now_us - lc->t_last_us) > (uint64_t)LC_TIMEOUT_US) {
        lc->status = LC_TIMEOUT;
    }
    return lc->status;
}

bool lc_apply_cal(load_cell_t *lc, const lc_cal_t *cal)
{
    lc->cal = *cal;
    lc->counts_per_kgf = 0.0f;
    lc->tare_counts = 0;   /* a tara era relativa ao zero antigo */
    if (!cal->valid || cal->cal_mass_g == 0u) {
        lc->cal.valid = false;
        return false;
    }
    const int32_t span = cal->span_raw - cal->zero_raw;
    if (span <= 0) {
        lc->cal.valid = false;
        return false;
    }
    lc->counts_per_kgf = (float)span / ((float)cal->cal_mass_g / 1000.0f);
    return true;
}

bool lc_force_valid(const load_cell_t *lc)
{
    return lc->cal.valid && lc->counts_per_kgf > 0.0f;
}

float lc_force_kgf_from_counts(const load_cell_t *lc, float counts)
{
    if (!lc_force_valid(lc)) {
        return 0.0f;
    }
    return (counts - (float)lc->cal.zero_raw - (float)lc->tare_counts) / lc->counts_per_kgf;
}

float lc_force_n_from_counts(const load_cell_t *lc, float counts)
{
    return lc_force_kgf_from_counts(lc, counts) * KGF_TO_N;
}

float lc_raw_force_n(const load_cell_t *lc, int32_t raw)
{
    return lc_force_n_from_counts(lc, (float)raw);
}

bool lc_tare(load_cell_t *lc)
{
    if (!lc->has_counts) {
        return false;
    }
    /* contagens - zero: no máximo ~2^24, exato em float */
    const float net = lc->last_counts - (float)lc->cal.zero_raw;
    lc->tare_counts = (int32_t)(net >= 0.0f ? net + 0.5f : net - 0.5f);
    return true;
}

float lc_overload_limit_n(const load_cell_t *lc)
{
    const float cap_kgf = (float)lc->capacity_g / 1000.0f;
    return cap_kgf * (float)OVERLOAD_FRACTION_NUM / (float)OVERLOAD_FRACTION_DEN * KGF_TO_N;
}

lc_cal_result_t lc_cal_compute(uint32_t capacity_g, uint32_t mass_g, int32_t zero_raw, int32_t span_raw, lc_cal_t *out)
{
    out->valid = false;
    if (mass_g > capacity_g || (uint64_t)mass_g * 100u < (uint64_t)capacity_g * CAL_MASS_MIN_PERCENT) {
        return LC_CAL_MASS_RANGE;
    }
    const int32_t span = span_raw - zero_raw;
    if (span < 0) {
        return LC_CAL_SPAN_NEGATIVE;
    }
    if (span < CAL_MIN_SPAN_COUNTS) {
        return LC_CAL_SPAN_SMALL;
    }
    out->valid = true;
    out->cal_mass_g = mass_g;
    out->zero_raw = zero_raw;
    out->span_raw = span_raw;
    return LC_CAL_OK;
}

void lc_capture_start(lc_capture_t *c, uint16_t target)
{
    *c = (lc_capture_t){ 0 };
    c->active = true;
    c->target = target;
    c->min = LC_RAW_MAX;
    c->max = LC_RAW_MIN;
}

bool lc_capture_add(lc_capture_t *c, int32_t raw)
{
    if (!c->active) {
        return false;
    }
    c->sum += raw;
    c->n++;
    if (raw < c->min) { c->min = raw; }
    if (raw > c->max) { c->max = raw; }
    if (raw <= LC_RAW_MIN || raw >= LC_RAW_MAX) {
        c->saturated = true;
    }
    if (c->n >= c->target) {
        c->active = false;
        return true;
    }
    return false;
}

lc_cap_result_t lc_capture_result(const lc_capture_t *c, int32_t *mean_raw)
{
    if (c->n == 0u) {
        return LC_CAP_UNSTABLE;
    }
    const int64_t n = (int64_t)c->n;
    const int64_t half = n / 2;
    const int64_t mean = (c->sum >= 0) ? (c->sum + half) / n : -((-c->sum + half) / n);
    *mean_raw = (int32_t)mean;
    if (c->saturated) {
        return LC_CAP_SATURATED;
    }
    if ((c->max - c->min) > CAL_MAX_SPREAD_COUNTS) {
        return LC_CAP_UNSTABLE;
    }
    return LC_CAP_OK;
}
