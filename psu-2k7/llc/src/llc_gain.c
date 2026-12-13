#include "llc_gain.h"

#include "llc_config.h"
#include "psu_math.h"

#include <math.h>

enum { LLC_Q_N = 32, LLC_M_N = 64 };

static float s_q[LLC_Q_N];
static float s_m[LLC_M_N];
static float s_fn[LLC_Q_N][LLC_M_N];
static float s_fn_min[LLC_Q_N];
static float s_m_cap[LLC_Q_N];
static float s_k;
static int s_ready;

void llc_tank_design(llc_tank_t *tank)
{
    tank->fr_hz = LLC_FR_HZ;
    tank->k = LLC_K_LM_LR;
    tank->q_full = LLC_Q_FULL;
    tank->vbus_nom_v = LLC_VBUS_NOM_V;
    tank->vout_nom_v = LLC_VOUT_REF_V;
    tank->n = tank->vbus_nom_v / tank->vout_nom_v;

    float i_phase = (LLC_P_RATED_W / tank->vout_nom_v) * 0.5f;
    float rl = tank->vout_nom_v / i_phase;
    float rac = (8.f / (float)(M_PI * M_PI)) * tank->n * tank->n * rl;
    tank->z0_ohm = tank->q_full * rac;
    float w = 2.f * (float)M_PI * tank->fr_hz;
    tank->lr_h = tank->z0_ohm / w;
    tank->cr_f = 1.f / (w * tank->z0_ohm);
    tank->lm_h = tank->k * tank->lr_h;
}

float llc_fha_m(float fn, float q, float k)
{
    if (fn < 0.25f) {
        fn = 0.25f;
    }
    if (k < 0.5f) {
        k = 0.5f;
    }
    float a = 1.f + 1.f / k - 1.f / (k * fn * fn);
    float b = q * (fn - 1.f / fn);
    float den = sqrtf(a * a + b * b);
    if (den < 1.0e-6f) {
        return 1.f;
    }
    return 1.f / den;
}

static float scan_peak_fn(float q, float k, float *m_at)
{
    float best_fn = 1.f;
    float best_m = 0.f;
    for (int i = 0; i <= 300; ++i) {
        float fn = 0.40f + (1.05f - 0.40f) * ((float)i / 300.f);
        float m = llc_fha_m(fn, q, k);
        if (m > best_m) {
            best_m = m;
            best_fn = fn;
        }
    }
    *m_at = best_m;
    return best_fn;
}

void llc_gain_init(const llc_tank_t *tank)
{
    if (s_ready && fabsf(s_k - tank->k) < 1.0e-4f) {
        return;
    }
    s_k = tank->k;
    const float q_lo = 0.025f;
    const float q_hi = 1.80f;
    for (int iq = 0; iq < LLC_Q_N; ++iq) {
        float u = (LLC_Q_N == 1) ? 0.f : (float)iq / (float)(LLC_Q_N - 1);
        s_q[iq] = q_lo * powf(q_hi / q_lo, u);
        float m_peak = 0.f;
        float fn_peak = scan_peak_fn(s_q[iq], s_k, &m_peak);
        float fn_min = fn_peak + 0.10f;
        if (fn_min < 0.56f) {
            fn_min = 0.56f;
        }
        s_fn_min[iq] = fn_min;
        s_m_cap[iq] = llc_fha_m(fn_min, s_q[iq], s_k);
        for (int im = 0; im < LLC_M_N; ++im) {
            float mu = (float)im / (float)(LLC_M_N - 1);
            float m_req = 0.72f + (1.50f - 0.72f) * mu;
            s_m[im] = m_req;
            if (m_req >= s_m_cap[iq]) {
                s_fn[iq][im] = fn_min;
                continue;
            }
            float fn_hit = 1.95f;
            for (int s = 0; s <= 500; ++s) {
                float fn = 1.95f - (1.95f - fn_min) * ((float)s / 500.f);
                if (llc_fha_m(fn, s_q[iq], s_k) >= m_req) {
                    fn_hit = fn;
                    break;
                }
            }
            s_fn[iq][im] = fn_hit;
        }
    }
    s_ready = 1;
}

static float lerp_idx(const float *axis, int n, float x, int *i0, float *frac)
{
    if (x <= axis[0]) {
        *i0 = 0;
        *frac = 0.f;
        return axis[0];
    }
    if (x >= axis[n - 1]) {
        *i0 = n - 2;
        *frac = 1.f;
        return axis[n - 1];
    }
    int lo = 0;
    int hi = n - 1;
    while (hi - lo > 1) {
        int mid = (lo + hi) >> 1;
        if (axis[mid] <= x) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    *i0 = lo;
    float span = axis[lo + 1] - axis[lo];
    *frac = (span > 1.0e-9f) ? (x - axis[lo]) / span : 0.f;
    return x;
}

float llc_gain_fn(float q, float m_req, float *fn_min, bool *saturated)
{
    if (!s_ready) {
        llc_tank_t tank;
        llc_tank_design(&tank);
        llc_gain_init(&tank);
    }
    int iq = 0;
    int im = 0;
    float fq = 0.f;
    float fm = 0.f;
    lerp_idx(s_q, LLC_Q_N, q, &iq, &fq);
    lerp_idx(s_m, LLC_M_N, m_req, &im, &fm);

    float mcap = s_m_cap[iq] * (1.f - fq) + s_m_cap[iq + 1] * fq;
    float fnmin = s_fn_min[iq] * (1.f - fq) + s_fn_min[iq + 1] * fq;
    if (fn_min) {
        *fn_min = fnmin;
    }
    bool sat = m_req >= mcap;
    if (saturated) {
        *saturated = sat;
    }
    if (sat) {
        return fnmin;
    }
    float f00 = s_fn[iq][im];
    float f10 = s_fn[iq + 1][im];
    float f01 = s_fn[iq][im + 1];
    float f11 = s_fn[iq + 1][im + 1];
    float f0 = f00 * (1.f - fq) + f10 * fq;
    float f1 = f01 * (1.f - fq) + f11 * fq;
    return f0 * (1.f - fm) + f1 * fm;
}
