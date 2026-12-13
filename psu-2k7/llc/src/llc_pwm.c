#include "llc_pwm.h"

#include "llc_config.h"

static uint16_t wrap_add(uint16_t per, uint16_t a, uint16_t b)
{
    uint32_t s = (uint32_t)a + (uint32_t)b;
    if (s >= per) {
        s -= per;
    }
    return (uint16_t)s;
}

static void leg_pair(uint16_t per, float leg_deg, uint16_t *reset1, uint16_t *set2, uint16_t *reset2)
{
    if (leg_deg < 20.f) {
        leg_deg = 20.f;
    }
    if (leg_deg > 180.f) {
        leg_deg = 180.f;
    }
    float pulse_f = ((float)per * leg_deg) / 360.f;
    uint16_t pulse = (uint16_t)(pulse_f + 0.5f);
    if (pulse < 2u) {
        pulse = 2u;
    }
    if (pulse >= per / 2u) {
        pulse = (uint16_t)(per / 2u);
    }
    *reset1 = pulse;
    *set2 = (uint16_t)(per / 2u);
    *reset2 = wrap_add(per, *set2, pulse);
}

int llc_pwm_build(float fsw_hz, float leg_deg_0, float leg_deg_1, float sr_delay_s, float sr_width_s,
                  bool en0, bool en1, llc_pwm_cmp_t *out)
{
    if (fsw_hz < 85000.f || fsw_hz > 340000.f) {
        return -1;
    }
    float ticks = LLC_HRTIM_CLK_HZ * LLC_HRTIM_MUL / fsw_hz;
    if (ticks < 200.f || ticks > 65535.f) {
        return -1;
    }
    uint16_t per = (uint16_t)(ticks + 0.5f);
    out->period = per;
    out->phase2_offset = (uint16_t)(per / 4u);
    float dt_ticks = LLC_DEADTIME_S * LLC_HRTIM_CLK_HZ * LLC_HRTIM_MUL;
    if (dt_ticks < 1.f) {
        dt_ticks = 1.f;
    }
    if (dt_ticks > 4000.f) {
        dt_ticks = 4000.f;
    }
    out->deadtime_ticks = (uint16_t)(dt_ticks + 0.5f);
    out->en[0] = en0 ? 1u : 0u;
    out->en[1] = en1 ? 1u : 0u;

    float legs[2] = {leg_deg_0, leg_deg_1};
    bool ens[2] = {en0, en1};
    for (int p = 0; p < 2; ++p) {
        if (!ens[p]) {
            out->leg1_reset[p] = 0;
            out->leg2_set[p] = 0;
            out->leg2_reset[p] = 0;
            out->sr_pos_set[p] = 0;
            out->sr_pos_reset[p] = 0;
            out->sr_neg_set[p] = 0;
            out->sr_neg_reset[p] = 0;
            continue;
        }
        leg_pair(per, legs[p], &out->leg1_reset[p], &out->leg2_set[p], &out->leg2_reset[p]);
        float clk = LLC_HRTIM_CLK_HZ * LLC_HRTIM_MUL;
        uint16_t dly = (uint16_t)(sr_delay_s * clk + 0.5f);
        uint16_t wid = (uint16_t)(sr_width_s * clk + 0.5f);
        if ((uint32_t)dly + (uint32_t)wid >= per / 2u) {
            wid = (uint16_t)(per / 2u - dly - 1u);
        }
        out->sr_pos_set[p] = dly;
        out->sr_pos_reset[p] = (uint16_t)(dly + wid);
        out->sr_neg_set[p] = wrap_add(per, (uint16_t)(per / 2u), dly);
        out->sr_neg_reset[p] = wrap_add(per, out->sr_neg_set[p], wid);
    }
    return 0;
}
