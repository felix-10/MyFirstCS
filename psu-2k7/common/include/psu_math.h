#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline float psu_clampf(float x, float lo, float hi)
{
    if (x < lo) {
        return lo;
    }
    if (x > hi) {
        return hi;
    }
    return x;
}

static inline float psu_absf(float x)
{
    return (x < 0.f) ? -x : x;
}

static inline float psu_maxf(float a, float b)
{
    return (a > b) ? a : b;
}

static inline float psu_minf(float a, float b)
{
    return (a < b) ? a : b;
}

static inline float psu_sqrf(float x)
{
    return x * x;
}
