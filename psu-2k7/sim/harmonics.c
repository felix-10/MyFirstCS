#include "harmonics.h"

#include <math.h>

float iec61000_3_2_class_a_a(int harmonic)
{
    static const float lim[41] = {
        0.f,  0.f,   1.08f, 2.30f, 0.43f, 1.14f, 0.30f, 0.77f, 0.23f, 0.40f, 0.18f,
        0.33f, 0.15f, 0.21f, 0.13f, 0.15f, 0.11f, 0.13f, 0.10f, 0.11f, 0.09f, 0.10f,
        0.08f, 0.09f, 0.07f, 0.09f, 0.07f, 0.08f, 0.06f, 0.07f, 0.06f, 0.07f, 0.05f,
        0.06f, 0.05f, 0.06f, 0.05f, 0.06f, 0.04f, 0.05f, 0.04f};
    if (harmonic < 2 || harmonic > 40) {
        return 0.f;
    }
    return lim[harmonic];
}

void harm_analyze(const float *t, const float *v, const float *i, int n, float f1_hz, harm_result_t *out)
{
    double acc_v2 = 0.0;
    double acc_i2 = 0.0;
    double acc_p = 0.0;
    double s[41] = {0.0};
    double c[41] = {0.0};
    double t0 = t[0];
    double t1 = t[n - 1];
    double span = t1 - t0;
    if (span < 1.0e-4) {
        span = 1.0e-4;
    }
    for (int k = 0; k < n - 1; ++k) {
        double dt = (double)t[k + 1] - (double)t[k];
        if (dt <= 0.0) {
            continue;
        }
        double vm = 0.5 * ((double)v[k] + (double)v[k + 1]);
        double im = 0.5 * ((double)i[k] + (double)i[k + 1]);
        double tm = 0.5 * ((double)t[k] + (double)t[k + 1]);
        acc_v2 += vm * vm * dt;
        acc_i2 += im * im * dt;
        acc_p += vm * im * dt;
        for (int h = 1; h <= 40; ++h) {
            double ang = 2.0 * M_PI * (double)h * (double)f1_hz * tm;
            s[h] += im * sin(ang) * dt;
            c[h] += im * cos(ang) * dt;
        }
    }
    out->vrms = (float)sqrt(acc_v2 / span);
    out->irms = (float)sqrt(acc_i2 / span);
    out->p_w = (float)(acc_p / span);
    float den = out->vrms * out->irms;
    out->pf = (den > 1.0e-6f) ? (out->p_w / den) : 0.f;
    for (int h = 0; h <= 40; ++h) {
        out->ih_rms[h] = 0.f;
    }
    for (int h = 1; h <= 40; ++h) {
        out->ih_rms[h] = (float)(sqrt(2.0) * hypot(s[h], c[h]) / span);
    }
    double i1 = out->ih_rms[1];
    double rest = (double)out->irms * (double)out->irms - i1 * i1;
    if (rest < 0.0) {
        rest = 0.0;
    }
    out->thd = (i1 > 1.0e-6) ? (float)(sqrt(rest) / i1) : 0.f;
}
