#include "psu_rating.h"

#include "psu_math.h"

float psu_pin_limit_w(float vrms_v)
{
    const float i_limit_a = 16.0f;
    const float p_rated_w = 2700.f;
    const float eta_floor = 0.90f;
    float p_i = psu_maxf(vrms_v, 0.f) * i_limit_a * 0.98f;
    float p_rated = p_rated_w / eta_floor;
    return psu_minf(p_i, p_rated);
}

float psu_pout_limit_w(float vrms_v)
{
    return psu_pin_limit_w(vrms_v) * 0.93f;
}
