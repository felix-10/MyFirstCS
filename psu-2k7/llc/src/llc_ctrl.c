#include "llc_ctrl.h"

#include "llc_config.h"
#include "psu_math.h"

#include <math.h>

static void llc_enter(llc_ctx_t *ctx, llc_state_t st)
{
    ctx->state = st;
    ctx->t_state = 0.f;
}

static void llc_sr_timing(float fsw, float fr, float *delay_s, float *width_s)
{
    float half = 0.5f / fsw;
    float t_res = 0.5f / fr;
    float width = (fsw >= fr) ? half : t_res;
    width -= LLC_SR_MARGIN_S;
    float max_w = half - LLC_DEADTIME_S - 40.0e-9f;
    width = psu_clampf(width, 120.0e-9f, max_w);
    *delay_s = LLC_SR_DELAY_S;
    *width_s = width;
}

void llc_init(llc_ctx_t *ctx)
{
    llc_tank_design(&ctx->tank);
    llc_gain_init(&ctx->tank);
    pi_init(&ctx->vpi, LLC_KP_HZ_PER_V, LLC_KI_HZ_PER_VS, -1.2e5f, 1.2e5f);
    ctx->v_ref = LLC_VOUT_REF_V;
    ctx->fsw = LLC_FSW_MAX_HZ;
    ctx->f_ceil = LLC_FSW_MAX_HZ;
    ctx->f_boost = 0.f;
    ctx->f_pi = 0.f;
    ctx->q = 0.1f;
    ctx->m_req = 1.f;
    ctx->p_f = 0.f;
    ctx->i1_f = 0.f;
    ctx->i2_f = 0.f;
    ctx->bal_i = 0.f;
    ctx->share_i = 0.f;
    ctx->leg_deg[0] = 180.f;
    ctx->leg_deg[1] = 180.f;
    ctx->en[0] = true;
    ctx->en[1] = false;
    ctx->shed = true;
    ctx->gain_limit = false;
    ctx->fault = 0;
    ctx->retries = 0;
    ctx->t_state = 0.f;
    ctx->t_ovp = 0.f;
    ctx->t_ocp_fast = 0.f;
    ctx->t_ocp_slow = 0.f;
    ctx->t_uvp = 0.f;
    ctx->t_hiccup = 0.f;
    ctx->state = LLC_ST_SOFTSTART;
    llc_sr_timing(LLC_FSW_MAX_HZ, ctx->tank.fr_hz, &ctx->sr_delay_s, &ctx->sr_width_s);
}

void llc_hot_start(llc_ctx_t *ctx, float p_out_w)
{
    llc_init(ctx);
    ctx->state = LLC_ST_RUN;
    ctx->p_f = p_out_w;
    ctx->shed = (p_out_w < LLC_SHED_ENTER_W);
    ctx->en[0] = true;
    ctx->en[1] = !ctx->shed;
    ctx->f_ceil = LLC_FSW_MIN_HZ;
    ctx->t_state = 1.f;
    pi_reset(&ctx->vpi, 0.f);
}

void llc_clear_fault(llc_ctx_t *ctx)
{
    llc_init(ctx);
}

static void llc_faults(llc_ctx_t *ctx, const llc_in_t *in)
{
    float ts = in->ts_s;
    if (in->otp) {
        ctx->fault |= LLC_FAULT_OTP;
    }
    if (in->vout_v > LLC_OVP_FAST_V) {
        ctx->fault |= LLC_FAULT_OVP;
    }
    if (in->vout_v > LLC_OVP_V) {
        ctx->t_ovp += ts;
        if (ctx->t_ovp > 30.0e-6f) {
            ctx->fault |= LLC_FAULT_OVP;
        }
    } else {
        ctx->t_ovp = 0.f;
    }
    if (in->i_load_a > LLC_OCP_FAST_A) {
        ctx->t_ocp_fast += ts;
        if (ctx->t_ocp_fast > 40.0e-6f) {
            ctx->fault |= LLC_FAULT_OCP;
        }
    } else {
        ctx->t_ocp_fast = 0.f;
    }
    if (in->i_load_a > LLC_OCP_SLOW_A) {
        ctx->t_ocp_slow += ts;
        if (ctx->t_ocp_slow > 0.20f) {
            ctx->fault |= LLC_FAULT_OCP;
        }
    } else {
        ctx->t_ocp_slow = 0.f;
    }
    bool armed = (ctx->state == LLC_ST_RUN) && (ctx->t_state > 0.02f);
    if (armed && (in->vout_v < LLC_UVP_V)) {
        ctx->t_uvp += ts;
        if (ctx->t_uvp > 0.005f) {
            ctx->fault |= LLC_FAULT_UVP;
        }
    } else {
        ctx->t_uvp = 0.f;
    }

    if (ctx->fault == 0 || ctx->state == LLC_ST_FAULT || ctx->state == LLC_ST_HICCUP) {
        return;
    }
    bool latch = (ctx->fault & (LLC_FAULT_OVP | LLC_FAULT_OTP)) != 0;
    if (!latch && (ctx->fault & (LLC_FAULT_OCP | LLC_FAULT_UVP)) != 0) {
        ctx->retries += 1u;
        if (ctx->retries > 3u) {
            ctx->fault |= LLC_FAULT_RETRY;
            llc_enter(ctx, LLC_ST_FAULT);
        } else {
            llc_enter(ctx, LLC_ST_HICCUP);
            ctx->t_hiccup = 0.f;
        }
        return;
    }
    if (latch) {
        llc_enter(ctx, LLC_ST_FAULT);
    }
}

void llc_share_update(llc_ctx_t *ctx, float i_out_a, float i_share_a, int parallel, int n_share, float ts_s)
{
    float ts = (ts_s > 1.0e-7f) ? ts_s : (1.f / LLC_FR_HZ);
    if (!parallel) {
        ctx->v_ref = LLC_VOUT_REF_V;
        ctx->share_i = 0.f;
        return;
    }
    float i_rated = LLC_P_RATED_W / LLC_VOUT_REF_V;
    float i_local = psu_clampf(i_out_a, 0.f, i_rated * 1.4f);
    float droop = LLC_DROOP_FULL_V * (i_local / i_rated);
    float trim = 0.f;
    if (n_share >= 2 && n_share <= LLC_SHARE_MAX_N) {
        float err = i_share_a - i_local;
        ctx->share_i += LLC_SHARE_KI_V_PER_AS * err * ts;
        ctx->share_i = psu_clampf(ctx->share_i, -LLC_SHARE_TRIM_V, LLC_SHARE_TRIM_V);
        trim = psu_clampf(ctx->share_i + LLC_SHARE_KP_V_PER_A * err, -LLC_SHARE_TRIM_V, LLC_SHARE_TRIM_V);
    } else {
        ctx->share_i *= 0.98f;
    }
    ctx->v_ref = psu_clampf(LLC_VOUT_REF_V - droop + trim, 11.70f, 12.55f);
}

void llc_step(llc_ctx_t *ctx, const llc_in_t *in, llc_out_t *out)
{
    float ts = (in->ts_s > 1.0e-7f) ? in->ts_s : (1.f / LLC_FR_HZ);
    ctx->t_state += ts;
    llc_share_update(ctx, in->i_out_a, in->i_share_a, in->parallel ? 1 : 0, (int)in->n_share, ts);
    llc_faults(ctx, in);

    if (ctx->state == LLC_ST_HICCUP) {
        ctx->t_hiccup += ts;
        ctx->en[0] = false;
        ctx->en[1] = false;
        if (ctx->t_hiccup > 0.20f) {
            ctx->fault &= (uint16_t)~(LLC_FAULT_OCP | LLC_FAULT_UVP);
            ctx->f_ceil = LLC_FSW_MAX_HZ;
            pi_reset(&ctx->vpi, 0.f);
            llc_enter(ctx, LLC_ST_SOFTSTART);
        }
    }

    bool run = (ctx->state == LLC_ST_SOFTSTART) || (ctx->state == LLC_ST_RUN);
    if (!run) {
        ctx->en[0] = false;
        ctx->en[1] = false;
        ctx->fsw = LLC_FSW_MAX_HZ;
    } else {
        float p_inst = ctx->v_ref * psu_maxf(in->i_load_a, 0.f);
        float af = ts / (0.001f + ts);
        ctx->p_f += af * (p_inst - ctx->p_f);

        if (!ctx->shed && (ctx->p_f < LLC_SHED_ENTER_W) && (ctx->t_state > 0.002f)) {
            ctx->shed = true;
        } else if (ctx->shed && (ctx->p_f > LLC_SHED_EXIT_W) && (ctx->t_state > 0.002f)) {
            ctx->shed = false;
        }
        ctx->en[0] = true;
        ctx->en[1] = !ctx->shed;

        /* 输入限功率由 PFC 电流环执行。母线因此下跌时，增益表会把频率拉低，
         * 低到 fn_min 仍不够就置 gain_limit，电压环不再往容性区钻。 */
        float i_q = ctx->shed ? in->i_load_a : (0.5f * in->i_load_a);
        i_q = psu_maxf(i_q, 0.35f);
        float rl = ctx->v_ref / i_q;
        float rac = (8.f / (float)(M_PI * M_PI)) * ctx->tank.n * ctx->tank.n * rl;
        ctx->q = ctx->tank.z0_ohm / rac;
        float vbus = psu_maxf(in->vbus_v, 50.f);
        ctx->m_req = ctx->tank.n * ctx->v_ref / vbus;
        float fn_min = 0.6f;
        bool sat = false;
        float fn = llc_gain_fn(ctx->q, ctx->m_req, &fn_min, &sat);
        ctx->gain_limit = sat;
        float f_ff = fn * ctx->tank.fr_hz;

        float f = f_ff;
        if (ctx->state == LLC_ST_RUN) {
            float trim = pi_step(&ctx->vpi, ctx->v_ref - in->vout_v, ts);
            ctx->f_pi = trim;
            f = f_ff - trim;
        } else {
            ctx->f_pi = 0.f;
            if (f < ctx->f_ceil) {
                f = ctx->f_ceil;
            }
            ctx->f_ceil -= 6.0e6f * ts;
            if (ctx->f_ceil < LLC_FSW_MIN_HZ) {
                ctx->f_ceil = LLC_FSW_MIN_HZ;
            }
            if ((ctx->f_ceil <= f_ff + 2000.f) && (in->vout_v > (ctx->v_ref - 0.4f)) &&
                (ctx->t_state > 0.008f)) {
                pi_reset(&ctx->vpi, 0.f);
                llc_enter(ctx, LLC_ST_RUN);
            }
        }

        if (ctx->en[0] && (ctx->state == LLC_ST_RUN) &&
            (fabsf(in->vout_v - ctx->v_ref) < 1.0f) &&
            (LLC_ZVS_SIGN * in->ir_turnoff_a < -LLC_ZVS_TRIP_A)) {
            ctx->f_boost += 15.f;
        } else {
            ctx->f_boost *= 0.99f;
        }
        ctx->f_boost = psu_clampf(ctx->f_boost, 0.f, 60000.f);
        f += ctx->f_boost;

        float f_lo = psu_maxf(LLC_FSW_MIN_HZ, fn_min * ctx->tank.fr_hz);
        f = psu_clampf(f, f_lo, LLC_FSW_MAX_HZ);
        ctx->fsw = f;

        /* 均流只补元件偏差，比电压环慢一截，避免脉宽来回甩把输出纹波打大。 */
        float ai = ts / (0.0012f + ts);
        ctx->i1_f += ai * (in->i1_a - ctx->i1_f);
        ctx->i2_f += ai * (in->i2_a - ctx->i2_f);
        float bal = 0.f;
        if (ctx->en[0] && ctx->en[1]) {
            float id = ctx->i1_f - ctx->i2_f;
            ctx->bal_i += 900.f * id * ts;
            ctx->bal_i = psu_clampf(ctx->bal_i, -40.f, 40.f);
            bal = psu_clampf(ctx->bal_i + 0.8f * id, -44.f, 44.f);
        } else {
            ctx->bal_i = 0.f;
        }
        ctx->leg_deg[0] = 180.f - bal;
        ctx->leg_deg[1] = ctx->en[1] ? (180.f + bal) : 0.f;
        llc_sr_timing(ctx->fsw, ctx->tank.fr_hz, &ctx->sr_delay_s, &ctx->sr_width_s);
    }

    out->fsw_hz = ctx->fsw;
    out->leg_deg[0] = ctx->leg_deg[0];
    out->leg_deg[1] = ctx->leg_deg[1];
    out->sr_delay_s = ctx->sr_delay_s;
    out->sr_width_s = ctx->sr_width_s;
    out->en[0] = ctx->en[0];
    out->en[1] = ctx->en[1];
    out->pwm_enable = ctx->en[0] || ctx->en[1];
    out->fault = ctx->fault;
    out->state = (uint8_t)ctx->state;
    out->shed = ctx->shed ? 1u : 0u;
    out->gain_limit = ctx->gain_limit ? 1u : 0u;
}

void llc_get_status(const llc_ctx_t *ctx, llc_status_t *st)
{
    st->vout_v = ctx->v_ref;
    st->fsw_hz = ctx->fsw;
    st->q = ctx->q;
    st->m_req = ctx->m_req;
    st->p_w = ctx->p_f;
    st->state = (int)ctx->state;
    st->shed = ctx->shed ? 1 : 0;
    st->gain_limit = ctx->gain_limit ? 1 : 0;
    st->fault = ctx->fault;
}
