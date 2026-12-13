#include "pfc_ctrl.h"

#include "pfc_config.h"
#include "psu_math.h"
#include "psu_rating.h"

#include <math.h>

float pfc_pin_limit_w(float vrms_v)
{
    return psu_pin_limit_w(vrms_v);
}

static void pfc_enter(pfc_ctx_t *ctx, pfc_state_t st)
{
    ctx->state = st;
    ctx->t_state = 0.f;
    ctx->t_reg = 0.f;
}

void pfc_init(pfc_ctx_t *ctx)
{
    ctx->L = PFC_L_H;
    ctx->r_est = PFC_R_EST_OHM;
    ctx->k_db = PFC_K_DB;
    ctx->vrms = 0.f;
    ctx->v2_fast = 0.f;
    ctx->v2_acc = 0.f;
    ctx->v2_n = 0.f;
    ctx->fline = 50.f;
    ctx->notch_f = 100.f;
    ctx->vpk_hold = 0.f;
    ctx->vin_prev = 0.f;
    ctx->t_since_valley = 0.f;
    ctx->t_slow = 0.f;
    ctx->t_state = 0.f;
    ctx->t_reg = 0.f;
    ctx->t_brown = 0.f;
    ctx->t_recover = 0.f;
    ctx->t_ovp = 0.f;
    ctx->t_vin_ov = 0.f;
    ctx->v_ref = 0.f;
    ctx->v_notch = PFC_VBUS_REF_V;
    ctx->v_f = PFC_VBUS_REF_V;
    ctx->p_ff = 0.f;
    ctx->p_cmd = 0.f;
    ctx->p_pi = 0.f;
    ctx->i_ref = 0.f;
    ctx->fsw = PFC_FSW_NOM_HZ;
    ctx->duty = 0.f;
    ctx->ocp_n = 0;
    ctx->fault = 0;
    ctx->state = PFC_ST_PRECHARGE;
    ctx->have_ac = true;
    ctx->arm_valley = false;
    ctx->relay = false;
    ctx->dcm = false;
    ctx->spread_en = false;
    ctx->spread_phase = 0.f;
    pi_init(&ctx->pi, PFC_KP_W_PER_V, PFC_KI_W_PER_VS, 0.f, PFC_P_RATED_W / PFC_ETA_FLOOR);
    biquad_notch(&ctx->notch, 100.f, PFC_NOTCH_Q, PFC_VLOOP_HZ);
    biquad_prime(&ctx->notch, PFC_VBUS_REF_V);
}

void pfc_hot_restart(pfc_ctx_t *ctx, float vrms_v, float p_bus_w, bool ac_mode)
{
    pfc_init(ctx);
    ctx->state = PFC_ST_RUN;
    ctx->vrms = vrms_v;
    ctx->v2_fast = vrms_v * vrms_v;
    ctx->have_ac = ac_mode;
    ctx->fline = ac_mode ? 50.f : 0.f;
    ctx->relay = true;
    ctx->v_ref = PFC_VBUS_REF_V;
    ctx->p_ff = p_bus_w;
    ctx->p_cmd = p_bus_w;
    ctx->t_state = 1.f;
    ctx->arm_valley = false;
    ctx->t_since_valley = 0.f;
    pi_reset(&ctx->pi, 30.f);
    biquad_prime(&ctx->notch, PFC_VBUS_REF_V);
    ctx->v_f = PFC_VBUS_REF_V;
    ctx->v_notch = PFC_VBUS_REF_V;
}

void pfc_clear_fault(pfc_ctx_t *ctx)
{
    ctx->fault = 0;
    ctx->ocp_n = 0;
    ctx->t_ovp = 0.f;
    ctx->t_vin_ov = 0.f;
    pfc_enter(ctx, PFC_ST_PRECHARGE);
    ctx->relay = false;
    pi_reset(&ctx->pi, 0.f);
}

static void pfc_track_input(pfc_ctx_t *ctx, const pfc_in_t *in)
{
    float vin = in->vin_rect_v;
    float ts = in->ts_s;
    if (ts < 1.0e-7f) {
        ts = 1.0e-5f;
    }

    float decay = ts / 0.12f;
    if (decay > 0.2f) {
        decay = 0.2f;
    }
    ctx->vpk_hold *= (1.f - decay);
    if (vin > ctx->vpk_hold) {
        ctx->vpk_hold = vin;
    }

    ctx->v2_acc += vin * vin;
    ctx->v2_n += 1.f;
    ctx->t_since_valley += ts;

    float a_fast = ts / 0.02f;
    if (a_fast > 1.f) {
        a_fast = 1.f;
    }
    ctx->v2_fast += a_fast * (vin * vin - ctx->v2_fast);

    bool falling_low = ctx->arm_valley && (vin < 12.f) && (ctx->vin_prev > vin);
    if (falling_low && ctx->t_since_valley > 0.004f) {
        if (ctx->v2_n > 8.f) {
            float half = sqrtf(ctx->v2_acc / ctx->v2_n);
            ctx->vrms = (ctx->vrms < 1.f) ? half : (0.5f * ctx->vrms + 0.5f * half);
        }
        if (ctx->t_since_valley < 0.014f) {
            float fline = 0.5f / ctx->t_since_valley;
            ctx->fline = (ctx->fline < 1.f) ? fline : (0.6f * ctx->fline + 0.4f * fline);
            ctx->have_ac = true;
        }
        ctx->v2_acc = 0.f;
        ctx->v2_n = 0.f;
        ctx->t_since_valley = 0.f;
        ctx->arm_valley = false;
    }
    if (vin > 40.f) {
        ctx->arm_valley = true;
    }
    if (ctx->t_since_valley > 0.030f) {
        ctx->have_ac = false;
        ctx->vrms = sqrtf(psu_maxf(ctx->v2_fast, 1.f));
    }

    float fnotch = ctx->have_ac ? (2.f * psu_clampf(ctx->fline, 45.f, 65.f)) : 100.f;
    if (psu_absf(fnotch - ctx->notch_f) > 4.f) {
        biquad_notch(&ctx->notch, fnotch, PFC_NOTCH_Q, PFC_VLOOP_HZ);
        biquad_prime(&ctx->notch, in->vbus_v);
        ctx->notch_f = fnotch;
        ctx->v_f = in->vbus_v;
        ctx->v_notch = in->vbus_v;
    }
    ctx->vin_prev = vin;
}

static void pfc_fault_scan(pfc_ctx_t *ctx, const pfc_in_t *in)
{
    float ts = in->ts_s;
    if (in->otp) {
        ctx->fault |= PFC_FAULT_OTP;
    }
    if (in->vbus_v > PFC_OVP_NOW_V) {
        ctx->fault |= PFC_FAULT_OVP;
    }
    if (in->vbus_v > PFC_OVP_LATCH_V) {
        ctx->t_ovp += ts;
        if (ctx->t_ovp > 50.0e-6f) {
            ctx->fault |= PFC_FAULT_OVP;
        }
    } else {
        ctx->t_ovp = 0.f;
    }
    if (in->vin_rect_v > PFC_VIN_OVP_V) {
        ctx->t_vin_ov += ts;
        if (ctx->t_vin_ov > 200.0e-6f) {
            ctx->fault |= PFC_FAULT_VIN_OV;
        }
    } else {
        ctx->t_vin_ov = 0.f;
    }
    if (in->i_avg_a > PFC_OCP_A) {
        ctx->ocp_n += 1;
        if (ctx->ocp_n > 80) {
            ctx->fault |= PFC_FAULT_OCP;
        }
    } else if (ctx->ocp_n > 0) {
        ctx->ocp_n -= 1;
    }
    if (ctx->fault != 0 && ctx->state != PFC_ST_FAULT) {
        pfc_enter(ctx, PFC_ST_FAULT);
        ctx->relay = false;
        ctx->duty = 0.f;
    }
}

static void pfc_voltage_loop(pfc_ctx_t *ctx, const pfc_in_t *in)
{
    const float dt = 1.f / PFC_VLOOP_HZ;
    ctx->t_slow += in->ts_s;
    if (ctx->t_slow < dt) {
        return;
    }
    while (ctx->t_slow >= dt) {
        ctx->t_slow -= dt;
    }

    float vn = biquad_step(&ctx->notch, in->vbus_v);
    ctx->v_notch = vn;
    float w = 2.f * (float)M_PI * 40.f;
    float ap = (w * dt) / (1.f + w * dt);
    ctx->v_f += ap * (vn - ctx->v_f);

    float af = dt / (0.001f + dt);
    ctx->p_ff += af * (in->p_ff_w - ctx->p_ff);

    if (ctx->state == PFC_ST_SOFTSTART) {
        ctx->v_ref += 1400.f * dt;
        if (ctx->v_ref > PFC_VBUS_REF_V) {
            ctx->v_ref = PFC_VBUS_REF_V;
        }
    } else if (ctx->state == PFC_ST_RUN || ctx->state == PFC_ST_BURST) {
        ctx->v_ref = PFC_VBUS_REF_V;
    }

    float pmax = pfc_pin_limit_w(ctx->vrms);
    if (ctx->state == PFC_ST_SOFTSTART) {
        float cap = 200.f + 4000.f * ctx->t_state;
        pmax = psu_minf(pmax, cap);
    }
    ctx->pi.lo = 0.f;
    ctx->pi.hi = pmax;
    float err = ctx->v_ref - ctx->v_f;
    ctx->p_cmd = pi_step_ff(&ctx->pi, err, ctx->p_ff, dt);
    ctx->p_pi = ctx->p_cmd - ctx->p_ff;

    float f = PFC_FSW_NOM_HZ;
    if (ctx->p_cmd < PFC_FSW_FOLD_W) {
        float x = psu_clampf(ctx->p_cmd / PFC_FSW_FOLD_W, 0.f, 1.f);
        f = PFC_FSW_MIN_HZ + (PFC_FSW_NOM_HZ - PFC_FSW_MIN_HZ) * sqrtf(x);
    }
    if (ctx->spread_en) {
        ctx->spread_phase += 2.f * (float)M_PI * 180.f * dt;
        f *= 1.f + 0.03f * sinf(ctx->spread_phase);
    }
    ctx->fsw = psu_clampf(f, PFC_FSW_MIN_HZ, PFC_FSW_NOM_HZ * 1.05f);
}

static void pfc_state_machine(pfc_ctx_t *ctx, const pfc_in_t *in)
{
    float ts = in->ts_s;
    ctx->t_state += ts;

    bool ac_low = ctx->have_ac && (ctx->vrms > 1.f) && (ctx->vrms < 75.f);
    bool dc_low = (!ctx->have_ac) && (ctx->t_since_valley > 0.04f) && (ctx->vrms < 165.f);
    if (ac_low || dc_low) {
        ctx->t_brown += ts;
    } else {
        ctx->t_brown = 0.f;
    }
    bool ac_ok = ctx->have_ac && (ctx->vrms > 85.f);
    bool dc_ok = (!ctx->have_ac) && (ctx->vrms > 175.f);
    if (ac_ok || dc_ok) {
        ctx->t_recover += ts;
    } else {
        ctx->t_recover = 0.f;
    }

    switch (ctx->state) {
    case PFC_ST_PRECHARGE:
        ctx->relay = false;
        ctx->v_ref = in->vbus_v;
        if ((in->vbus_v > ctx->vpk_hold - 18.f) && (in->vbus_v > 80.f) && (ctx->t_state > 0.012f)) {
            ctx->relay = true;
            ctx->v_ref = in->vbus_v;
            pi_reset(&ctx->pi, 0.f);
            biquad_prime(&ctx->notch, in->vbus_v);
            ctx->v_f = in->vbus_v;
            pfc_enter(ctx, PFC_ST_SOFTSTART);
        }
        break;
    case PFC_ST_SOFTSTART:
        ctx->relay = true;
        if (ctx->t_brown > 0.012f) {
            pfc_enter(ctx, PFC_ST_BROWNOUT);
            break;
        }
        if ((ctx->v_ref >= PFC_VBUS_REF_V - 0.5f) && (psu_absf(in->vbus_v - PFC_VBUS_REF_V) < 8.f)) {
            ctx->t_reg += ts;
            if (ctx->t_reg > 0.012f) {
                pfc_enter(ctx, PFC_ST_RUN);
            }
        } else {
            ctx->t_reg = 0.f;
        }
        break;
    case PFC_ST_RUN:
        ctx->relay = true;
        if (ctx->t_brown > 0.012f) {
            pfc_enter(ctx, PFC_ST_BROWNOUT);
            break;
        }
        if ((ctx->t_state > 0.004f) && (ctx->p_cmd < 55.f) && (in->vbus_v > 406.f)) {
            pfc_enter(ctx, PFC_ST_BURST);
        }
        break;
    case PFC_ST_BURST:
        ctx->relay = true;
        if (ctx->t_brown > 0.012f) {
            pfc_enter(ctx, PFC_ST_BROWNOUT);
            break;
        }
        if ((in->vbus_v < 390.f) || (ctx->p_cmd > 90.f)) {
            pfc_enter(ctx, PFC_ST_RUN);
        }
        break;
    case PFC_ST_BROWNOUT:
        ctx->relay = (in->vbus_v > 80.f);
        if (ctx->t_recover > 0.010f) {
            ctx->v_ref = in->vbus_v;
            pi_reset(&ctx->pi, 0.f);
            biquad_prime(&ctx->notch, in->vbus_v);
            ctx->v_f = in->vbus_v;
            pfc_enter(ctx, PFC_ST_SOFTSTART);
        }
        break;
    case PFC_ST_FAULT:
        ctx->relay = false;
        break;
    }
}

static void pfc_current_loop(pfc_ctx_t *ctx, const pfc_in_t *in, bool gate)
{
    float vin = psu_clampf(in->vin_rect_v, 0.f, 450.f);
    float vbus = psu_maxf(in->vbus_v, 20.f);
    float ts = 1.f / ctx->fsw;
    float vb = vbus + PFC_VF_DIODE_V;
    float v2 = psu_maxf(ctx->vrms * ctx->vrms, 2500.f);
    float i_ref;
    if (!ctx->have_ac) {
        i_ref = ctx->p_cmd / psu_maxf(vin, 30.f);
    } else {
        i_ref = ctx->p_cmd * vin / v2;
    }
    i_ref = psu_clampf(i_ref, 0.f, PFC_OCP_A - 2.f);
    ctx->i_ref = i_ref;

    float duty = 0.f;
    ctx->dcm = false;
    bool oc_cycle = in->i_avg_a > PFC_OCP_A;
    if (gate && (vin >= 15.f) && !oc_cycle) {
        float d_ff = 1.f - (vin - i_ref * ctx->r_est) / vb;
        d_ff = psu_clampf(d_ff, 0.f, 0.96f);
        float i_bound = vin * d_ff * ts / (2.f * ctx->L);
        if (i_ref <= i_bound) {
            float x = 2.f * ctx->L * i_ref * (vb - vin) / psu_maxf(vin * vb * ts, 1.0e-9f);
            duty = sqrtf(psu_maxf(x, 0.f));
            ctx->dcm = true;
        } else {
            float corr = ctx->k_db * ctx->L / (ts * vb) * (i_ref - in->i_avg_a);
            corr = psu_clampf(corr, -0.18f, 0.18f);
            duty = 1.f - (vin - i_ref * ctx->r_est) / vb + corr;
        }
        float dmin = 180.0e-9f * ctx->fsw;
        duty = psu_clampf(duty, 0.f, 0.96f);
        if (duty < dmin) {
            duty = 0.f;
        }
    }
    ctx->duty = duty;
}

void pfc_step(pfc_ctx_t *ctx, const pfc_in_t *in, pfc_out_t *out)
{
    pfc_track_input(ctx, in);
    pfc_fault_scan(ctx, in);
    if (ctx->state != PFC_ST_FAULT) {
        pfc_state_machine(ctx, in);
    }
    bool regulate = (ctx->state == PFC_ST_SOFTSTART) || (ctx->state == PFC_ST_RUN) ||
                    (ctx->state == PFC_ST_BURST);
    if (regulate) {
        pfc_voltage_loop(ctx, in);
    }
    bool gate = (ctx->state == PFC_ST_SOFTSTART) || (ctx->state == PFC_ST_RUN);
    if ((ctx->fault & PFC_FAULT_OVP) != 0) {
        gate = false;
    }
    pfc_current_loop(ctx, in, gate);

    out->duty = ctx->duty;
    out->fsw_hz = ctx->fsw;
    out->pwm_enable = gate && (ctx->duty > 0.f);
    out->relay_close = ctx->relay;
    out->fault = ctx->fault;
    out->state = (uint8_t)ctx->state;
    out->dcm = ctx->dcm ? 1u : 0u;
}

void pfc_get_status(const pfc_ctx_t *ctx, pfc_status_t *st)
{
    st->vrms_v = ctx->vrms;
    st->fline_hz = ctx->fline;
    st->p_cmd_w = ctx->p_cmd;
    st->p_pi_w = ctx->p_pi;
    st->i_ref_a = ctx->i_ref;
    st->v_notch_v = ctx->v_notch;
    st->duty = ctx->duty;
    st->fsw_hz = ctx->fsw;
    st->state = (int)ctx->state;
    st->dcm = ctx->dcm ? 1 : 0;
    st->ac_mode = ctx->have_ac ? 1 : 0;
    st->fault = ctx->fault;
}
