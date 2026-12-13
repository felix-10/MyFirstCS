#include "pfc_pwm.h"

#include "pfc_config.h"

int pfc_pwm_build(float fsw_hz, float duty, pfc_pwm_cmp_t *out)
{
    if (fsw_hz < 20000.f || fsw_hz > 90000.f || duty < 0.f || duty > 1.f) {
        return -1;
    }
    float ticks = PFC_HRTIM_CLK_HZ * PFC_HRTIM_MUL / fsw_hz;
    if (ticks < 200.f || ticks > 65535.f) {
        return -1;
    }
    uint16_t per = (uint16_t)(ticks + 0.5f);
    if (duty > 0.96f) {
        duty = 0.96f;
    }
    uint16_t cmp = (uint16_t)(duty * (float)per + 0.5f);
    if (cmp >= per) {
        cmp = (uint16_t)(per - 1u);
    }
    out->period = per;
    out->cmp_duty = cmp;
    out->adc_cmp2 = (uint16_t)(per / 4u);
    out->adc_cmp3 = (uint16_t)(per / 2u);
    out->adc_cmp4 = (uint16_t)((per * 3u) / 4u);
    return 0;
}

float pfc_adc_volt(uint16_t raw, float full_scale_v)
{
    return ((float)raw / 4095.f) * full_scale_v;
}

float pfc_adc_amp(uint16_t raw, float full_scale_a, uint16_t zero_code)
{
    return ((float)((int)raw - (int)zero_code) / 4095.f) * full_scale_a;
}
