#include "biquad.h"

#include <math.h>

void biquad_notch(biquad_t *f, float f0_hz, float q, float fs_hz)
{
    float w0 = 2.f * (float)M_PI * f0_hz / fs_hz;
    float cw = cosf(w0);
    float alpha = sinf(w0) / (2.f * q);
    float a0 = 1.f + alpha;
    f->b0 = 1.f / a0;
    f->b1 = -2.f * cw / a0;
    f->b2 = 1.f / a0;
    f->a1 = -2.f * cw / a0;
    f->a2 = (1.f - alpha) / a0;
    f->z1 = 0.f;
    f->z2 = 0.f;
}

float biquad_step(biquad_t *f, float x)
{
    float y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

void biquad_prime(biquad_t *f, float x)
{
    f->z1 = 0.f;
    f->z2 = 0.f;
    for (int i = 0; i < 800; ++i) {
        biquad_step(f, x);
    }
}
