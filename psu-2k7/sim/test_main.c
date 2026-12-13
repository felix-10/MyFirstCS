#include "biquad.h"
#include "harmonics.h"
#include "llc_config.h"
#include "llc_ctrl.h"
#include "llc_gain.h"
#include "llc_pwm.h"
#include "loss_model.h"
#include "pfc_config.h"
#include "pfc_ctrl.h"
#include "pfc_pwm.h"
#include "pi_ctrl.h"
#include "psu_link.h"
#include "psu_math.h"
#include "psu_rating.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail;

static void expect_true(int cond, const char *msg)
{
    if (!cond) {
        printf("  失败  %s\n", msg);
        g_fail += 1;
    }
}

static int test_pi(void)
{
    printf("[单元] PI 抗饱和\n");
    pi_ctrl_t pi;
    pi_init(&pi, 1.f, 30.f, 0.f, 5.f);
    float y = 0.f;
    for (int i = 0; i < 400; ++i) {
        y = pi_step(&pi, 10.f, 0.001f);
    }
    expect_true(fabsf(y - 5.f) < 1.0e-3f, "饱和输出应停在上限");
    float wind = fabsf(pi.integ);
    for (int i = 0; i < 250; ++i) {
        y = pi_step(&pi, -2.f, 0.001f);
    }
    expect_true(y < 1.f, "反向误差应在 250 ms 内退出饱和");
    expect_true(wind < 80.f, "饱和期间积分不应无界累积");
    return 0;
}

static int test_notch(void)
{
    printf("[单元] 100 Hz 陷波\n");
    biquad_t f;
    biquad_notch(&f, 100.f, 4.f, 5000.f);
    biquad_prime(&f, 400.f);
    float y = biquad_step(&f, 400.f);
    expect_true(fabsf(y - 400.f) < 0.02f, "直流增益应为 1");
    float dev = 0.f;
    for (int i = 0; i < 1000; ++i) {
        float x = 400.f + 8.f * sinf(2.f * (float)M_PI * 100.f * (float)i / 5000.f);
        y = biquad_step(&f, x);
        if (i > 500) {
            dev = psu_maxf(dev, fabsf(y - 400.f));
        }
    }
    expect_true(dev < 0.35f, "陷波后 100 Hz 残留应小于 0.35 V");
    printf("  陷波残留 %.3f V\n", dev);
    return 0;
}

static int test_link(void)
{
    printf("[单元] PFC/LLC 通信帧\n");
    psu_link_msg_t msg;
    memset(&msg, 0, sizeof(msg));
    msg.src = PSU_LINK_SRC_LLC;
    msg.seq = 7;
    msg.flags = PSU_LINK_F_RUN | PSU_LINK_F_PHASE_SHED;
    msg.vbus_dV = 4002;
    msg.value = 1350;
    msg.current_cA = 11066;
    uint8_t frame[PSU_LINK_FRAME_BYTES];
    psu_link_pack(&msg, frame);
    frame[5] ^= 0xFFu;
    psu_link_msg_t bad;
    expect_true(!psu_link_unpack(frame, &bad), "改一个字节后 CRC 应失败");
    frame[5] ^= 0xFFu;
    psu_link_msg_t got;
    expect_true(psu_link_unpack(frame, &got), "正常帧应通过");
    expect_true(got.value == 1350 && got.current_cA == 11066 && got.seq == 7, "字段应原样还原");

    psu_link_parser_t parser;
    psu_link_parser_init(&parser);
    int hits = 0;
    uint8_t noise[3] = {0x11, 0x22, 0x00};
    for (int i = 0; i < 3; ++i) {
        if (psu_link_parser_byte(&parser, noise[i], &got)) {
            hits += 1;
        }
    }
    for (int i = 0; i < PSU_LINK_FRAME_BYTES; ++i) {
        if (psu_link_parser_byte(&parser, frame[i], &got)) {
            hits += 1;
        }
    }
    expect_true(hits == 1 && got.value == 1350, "字节流里应解出一帧");
    return 0;
}

static int test_gain_and_pwm(void)
{
    printf("[单元] LLC 增益表与 PWM 装载\n");
    llc_tank_t tank;
    llc_tank_design(&tank);
    llc_gain_init(&tank);
    printf("  谐振 %.0f kHz  n=%.2f  Lr=%.2f uH  Cr=%.2f nF  Lm=%.1f uH  Z0=%.1f ohm\n",
           tank.fr_hz / 1.0e3f, tank.n, tank.lr_h * 1.0e6f, tank.cr_f * 1.0e9f, tank.lm_h * 1.0e6f,
           tank.z0_ohm);
    float fn_min = 0.f;
    bool sat = false;
    float fn = llc_gain_fn(0.35f, 1.0f, &fn_min, &sat);
    float m = llc_fha_m(fn, 0.35f, tank.k);
    expect_true(!sat && fabsf(fn - 1.f) < 0.04f, "M=1 应落在谐振点附近");
    expect_true(fabsf(m - 1.f) < 0.03f, "反查频率代回 FHA 应回到 M=1");
    fn = llc_gain_fn(0.35f, 1.12f, &fn_min, &sat);
    m = llc_fha_m(fn, 0.35f, tank.k);
    expect_true(!sat && fn < 0.95f && fn > 0.60f, "M=1.12 应在谐振点下方的感性区");
    expect_true(fabsf(m - 1.12f) < 0.04f, "M=1.12 反查误差");
    printf("  M=1 -> fn %.3f，M=1.12 -> fn %.3f（代回增益 %.3f）\n", llc_gain_fn(0.35f, 1.f, &fn_min, &sat), fn,
           m);

    pfc_pwm_cmp_t pcmp;
    expect_true(pfc_pwm_build(65000.f, 0.25f, &pcmp) == 0, "PFC 65 kHz 应能装进 HRTIM");
    expect_true(pcmp.period > 1000 && pcmp.period < 65535, "PFC 周期计数");
    expect_true(abs((int)pcmp.cmp_duty - (int)pcmp.period / 4) <= 2, "25% 占空比比较值");
    expect_true(pfc_pwm_build(22000.f, 0.1f, &pcmp) == 0, "PFC 22 kHz 降频仍在 16 位内");
    float vin = pfc_adc_volt(2048, 450.f);
    expect_true(fabsf(vin - 225.1f) < 0.2f, "电压码值换算");

    llc_pwm_cmp_t lcmp;
    expect_true(llc_pwm_build(160000.f, 180.f, 180.f, 60e-9f, 2.5e-6f, true, true, &lcmp) == 0,
                "LLC 160 kHz 应能装进 HRTIM");
    expect_true(abs((int)lcmp.phase2_offset - (int)lcmp.period / 4) <= 1, "相 2 偏移 90°");
    expect_true(abs((int)lcmp.leg1_reset[0] - (int)lcmp.period / 2) <= 2, "180° 桥臂脉宽为半周期");
    expect_true(lcmp.sr_pos_reset[0] > lcmp.sr_pos_set[0], "同步整流脉宽为正");
    expect_true(lcmp.sr_pos_reset[0] < lcmp.period / 2u, "同步整流不应跨到另半周");
    expect_true(llc_pwm_build(95000.f, 170.f, 175.f, 60e-9f, 4.0e-6f, true, false, &lcmp) == 0,
                "最低频率单相应能装载");
    expect_true(lcmp.en[1] == 0 && lcmp.leg1_reset[1] == 0, "关掉的相比较值应为 0");
    return 0;
}

static float quantize(float x, float full_scale)
{
    if (x < 0.f) {
        x = 0.f;
    }
    if (x > full_scale) {
        x = full_scale;
    }
    float code = roundf(x / full_scale * 4095.f);
    return code / 4095.f * full_scale;
}

static void pfc_plant_cycle(float *i_l, float *vbus, float vin, float duty, float ts, float p_load, float *i_avg,
                            float *i_bus)
{
    const float L = PFC_L_H;
    const float C = PFC_C_BUS_F;
    const float R = 0.050f;
    const float vb = *vbus + PFC_VF_DIODE_V;
    float i = *i_l;
    float ton = duty * ts;
    float slope_on = (vin - i * R) / L;
    float slope_off = (vin - vb - i * R) / L;
    float i_off = i + slope_on * ton;
    float i_avg_l = 0.f;
    float i_bus_l = 0.f;
    if (duty <= 0.f || vin < 1.f) {
        float slope = (vin - vb - i * R) / L;
        float i_end = i + slope * ts;
        if (i_end < 0.f && slope < 0.f && i > 0.f) {
            float tz = i / -slope;
            if (tz > ts) {
                tz = ts;
            }
            i_avg_l = 0.5f * i * (tz / ts);
            i_bus_l = i_avg_l;
            i = 0.f;
        } else {
            if (i_end < 0.f) {
                i_end = 0.f;
            }
            i_avg_l = 0.5f * (i + i_end);
            i_bus_l = i_avg_l;
            i = i_end;
        }
    } else if (i_off < 0.f && slope_on < 0.f) {
        float tz = (i > 0.f) ? (i / -slope_on) : 0.f;
        if (tz > ton) {
            tz = ton;
        }
        i_avg_l = (ts > 0.f) ? (0.5f * i * tz / ts) : 0.f;
        i = 0.f;
    } else if (slope_off < 0.f) {
        float t_fall = (i_off > 0.f) ? (i_off / -slope_off) : 0.f;
        float toff = ts - ton;
        if (t_fall >= toff) {
            float i_end = i_off + slope_off * toff;
            if (i_end < 0.f) {
                i_end = 0.f;
            }
            i_avg_l = 0.5f * (i + i_off) * (ton / ts) + 0.5f * (i_off + i_end) * (toff / ts);
            i_bus_l = 0.5f * (i_off + i_end) * (toff / ts);
            i = i_end;
        } else {
            i_avg_l = 0.5f * (i + i_off) * (ton / ts) + 0.5f * i_off * (t_fall / ts);
            i_bus_l = 0.5f * i_off * (t_fall / ts);
            i = 0.f;
        }
    } else {
        float toff = ts - ton;
        float i_end = i_off + slope_off * toff;
        if (i_end < 0.f) {
            i_end = 0.f;
        }
        i_avg_l = 0.5f * (i + i_end);
        i_bus_l = 0.5f * (i_off + i_end) * (toff / ts);
        i = i_end;
    }
    float v = *vbus;
    float i_load = (v > 40.f) ? (p_load / v) : 0.f;
    v += ts * (i_bus_l - i_load - v / 40000.f) / C;
    if (v < 5.f) {
        v = 5.f;
    }
    if (v > 490.f) {
        v = 490.f;
    }
    *i_l = i;
    *vbus = v;
    *i_avg = i_avg_l;
    *i_bus = i_bus_l;
}

enum { PFC_TRACE = 20000 };

static float g_t[PFC_TRACE];
static float g_v[PFC_TRACE];
static float g_i[PFC_TRACE];
static float g_bus[PFC_TRACE];

typedef struct {
    harm_result_t harm;
    float vbus_avg;
    float vbus_min;
    float vbus_max;
    float fline;
    float p_pi_pp;
    float dcm_frac;
    int ac_mode;
    int samples;
    int crossings;
} pfc_run_t;

static void run_pfc_closed(pfc_ctx_t *ctx, float vrms, float line_hz, float p_load, int dc, float t_settle, float t_rec,
                           pfc_run_t *rr)
{
    memset(rr, 0, sizeof(*rr));
    float i_l = 0.f;
    float vbus = 400.f;
    float duty = 0.f;
    float ts = 1.f / PFC_FSW_NOM_HZ;
    float vpk = vrms * 1.41421356f;
    float w = 2.f * (float)M_PI * line_hz;
    const float cx = 2.2e-6f;
    int n = 0;
    int dcm_n = 0;
    float ppi_min = 1.0e9f;
    float ppi_max = -1.0e9f;
    float bus_sum = 0.f;
    float bus_min = 1.0e9f;
    float bus_max = -1.0e9f;
    double t = 0.0;
    double t_end = (double)t_settle + (double)t_rec;
    while (t < t_end && n < PFC_TRACE) {
        float vac;
        float vin;
        if (dc) {
            vac = vrms;
            vin = psu_maxf(vrms - 0.9f, 0.f);
        } else {
            vac = vpk * sinf(w * (float)t);
            vin = psu_maxf(fabsf(vac) - 1.7f, 0.f);
        }
        float i_avg = 0.f;
        float i_bus = 0.f;
        pfc_plant_cycle(&i_l, &vbus, vin, duty, ts, p_load, &i_avg, &i_bus);
        pfc_in_t in;
        memset(&in, 0, sizeof(in));
        in.vin_rect_v = quantize(vin, PFC_ADC_VIN_FS_V);
        in.i_avg_a = quantize(i_avg, PFC_ADC_IIN_FS_A);
        in.vbus_v = quantize(vbus, PFC_ADC_VBUS_FS_V);
        in.p_ff_w = p_load;
        in.ts_s = ts;
        pfc_out_t out;
        pfc_step(ctx, &in, &out);
        duty = out.pwm_enable ? out.duty : 0.f;
        ts = 1.f / psu_maxf(out.fsw_hz, 15000.f);
        t += ts;
        if (t < (double)t_settle) {
            continue;
        }
        float i_plug;
        if (dc) {
            i_plug = i_avg;
        } else {
            float i_ac = (vac >= 0.f) ? i_avg : -i_avg;
            float i_cx = cx * vpk * w * cosf(w * (float)t);
            i_plug = i_ac + i_cx;
        }
        g_t[n] = (float)t;
        g_v[n] = vac;
        g_i[n] = i_plug;
        g_bus[n] = vbus;
        bus_sum += vbus;
        bus_min = psu_minf(bus_min, vbus);
        bus_max = psu_maxf(bus_max, vbus);
        pfc_status_t st;
        pfc_get_status(ctx, &st);
        ppi_min = psu_minf(ppi_min, st.p_pi_w);
        ppi_max = psu_maxf(ppi_max, st.p_pi_w);
        if (out.dcm) {
            dcm_n += 1;
        }
        rr->ac_mode = st.ac_mode;
        rr->fline = st.fline_hz;
        n += 1;
    }
    rr->samples = n;
    rr->vbus_avg = (n > 0) ? (bus_sum / (float)n) : 0.f;
    rr->vbus_min = bus_min;
    rr->vbus_max = bus_max;
    rr->p_pi_pp = ppi_max - ppi_min;
    rr->dcm_frac = (n > 0) ? ((float)dcm_n / (float)n) : 0.f;
    if (dc || n < 100) {
        return;
    }
    int cross[64];
    int nc = 0;
    for (int k = 1; k < n && nc < 64; ++k) {
        if (g_v[k - 1] <= 0.f && g_v[k] > 0.f) {
            cross[nc++] = k;
        }
    }
    rr->crossings = nc;
    if (nc < 4) {
        return;
    }
    int c0 = cross[nc - 4];
    int c1 = cross[nc - 1];
    float f1 = 3.f / (g_t[c1] - g_t[c0]);
    harm_analyze(&g_t[c0], &g_v[c0], &g_i[c0], c1 - c0 + 1, f1, &rr->harm);
}

static int class_a_ok(const harm_result_t *h)
{
    for (int n = 2; n <= 40; ++n) {
        if (h->ih_rms[n] > iec61000_3_2_class_a_a(n)) {
            return 0;
        }
    }
    return 1;
}

static int test_pfc_power(void)
{
    printf("[PFC] 闭环：PF、谐波、母线\n");
    struct {
        const char *name;
        float vrms;
        float hz;
        float p;
        int dc;
        float pf_min;
        float thd_max;
        int check_class_a;
    } cases[] = {
        {"230Vac 50Hz 10%", 230.f, 50.f, 270.f, 0, 0.90f, 0.20f, 0},
        {"230Vac 50Hz 20%", 230.f, 50.f, 540.f, 0, 0.96f, 0.12f, 1},
        {"230Vac 50Hz 50%", 230.f, 50.f, 1350.f, 0, 0.99f, 0.08f, 1},
        {"230Vac 50Hz 100%", 230.f, 50.f, 2700.f, 0, 0.99f, 0.08f, 1},
        {"230Vac 60Hz 50%", 230.f, 60.f, 1350.f, 0, 0.99f, 0.08f, 1},
        {"115Vac 50Hz 降额", 115.f, 50.f, 1200.f, 0, 0.98f, 0.10f, 0},
        {"200Vdc 满载", 200.f, 0.f, 2500.f, 1, 0.f, 0.f, 0},
        {"320Vdc 满载", 320.f, 0.f, 2700.f, 1, 0.f, 0.f, 0},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        pfc_ctx_t ctx;
        pfc_hot_restart(&ctx, cases[i].vrms, cases[i].p, !cases[i].dc);
        if (cases[i].hz > 55.f) {
            ctx.fline = 60.f;
        }
        pfc_run_t rr;
        run_pfc_closed(&ctx, cases[i].vrms, cases[i].hz > 1.f ? cases[i].hz : 50.f, cases[i].p, cases[i].dc, 0.16f,
                       0.22f, &rr);
        int reg_ok = (rr.vbus_avg > 396.f) && (rr.vbus_avg < 404.f) && (rr.vbus_max < 430.f);
        if (cases[i].dc) {
            printf("  %-16s  Vbus=%.2f V (%.1f..%.1f)  采样 %d\n", cases[i].name, rr.vbus_avg, rr.vbus_min,
                   rr.vbus_max, rr.samples);
            expect_true(reg_ok && rr.ac_mode == 0, cases[i].name);
            continue;
        }
        printf("  %-16s  PF=%.4f  THD=%.2f%%  Vbus=%.2f  I1=%.2f A  3次=%.3f A  5次=%.3f A  DCM=%.0f%%  PPI=%.0f W\n",
               cases[i].name, rr.harm.pf, rr.harm.thd * 100.f, rr.vbus_avg, rr.harm.ih_rms[1], rr.harm.ih_rms[3],
               rr.harm.ih_rms[5], rr.dcm_frac * 100.f, rr.p_pi_pp);
        int ok = reg_ok && (rr.harm.pf >= cases[i].pf_min) && (rr.harm.thd <= cases[i].thd_max) && (rr.crossings >= 4);
        if (cases[i].check_class_a) {
            ok = ok && class_a_ok(&rr.harm);
        }
        if (cases[i].hz > 55.f) {
            ok = ok && (rr.fline > 57.f) && (rr.fline < 63.f);
        }
        expect_true(ok, cases[i].name);
        if (!ok && rr.samples > 10) {
            FILE *fp = fopen("/tmp/pfc_fail.csv", "w");
            if (fp) {
                fprintf(fp, "t,vac,i,vbus\n");
                int step = rr.samples / 4000;
                if (step < 1) {
                    step = 1;
                }
                for (int k = 0; k < rr.samples; k += step) {
                    fprintf(fp, "%.6f,%.3f,%.4f,%.3f\n", g_t[k], g_v[k], g_i[k], g_bus[k]);
                }
                fclose(fp);
            }
        }
    }
    return 0;
}

static int test_pfc_dynamic(void)
{
    printf("[PFC] 负载阶跃与 10 ms 掉电\n");
    pfc_ctx_t ctx;
    pfc_hot_restart(&ctx, 230.f, 540.f, true);
    float i_l = 2.f;
    float vbus = 400.f;
    float duty = 0.05f;
    float ts = 1.f / PFC_FSW_NOM_HZ;
    float vpk = 230.f * 1.41421356f;
    float w = 2.f * (float)M_PI * 50.f;
    double t = 0.0;
    float p = 540.f;
    float vmin = 400.f;
    float vmax = 400.f;
    int stepped = 0;
    while (t < 0.28) {
        if (!stepped && t > 0.12) {
            p = 2700.f;
            stepped = 1;
            vmin = vbus;
            vmax = vbus;
        }
        float vac = vpk * sinf(w * (float)t);
        float vin = psu_maxf(fabsf(vac) - 1.7f, 0.f);
        float i_avg = 0.f;
        float i_bus = 0.f;
        pfc_plant_cycle(&i_l, &vbus, vin, duty, ts, p, &i_avg, &i_bus);
        pfc_in_t in;
        memset(&in, 0, sizeof(in));
        in.vin_rect_v = quantize(vin, PFC_ADC_VIN_FS_V);
        in.i_avg_a = quantize(i_avg, PFC_ADC_IIN_FS_A);
        in.vbus_v = quantize(vbus, PFC_ADC_VBUS_FS_V);
        in.p_ff_w = p;
        in.ts_s = ts;
        pfc_out_t out;
        pfc_step(&ctx, &in, &out);
        duty = out.pwm_enable ? out.duty : 0.f;
        ts = 1.f / psu_maxf(out.fsw_hz, 15000.f);
        t += ts;
        if (stepped && t < 0.22) {
            vmin = psu_minf(vmin, vbus);
            vmax = psu_maxf(vmax, vbus);
        }
    }
    printf("  20%%→100%% 母线 %.1f .. %.1f V，结束 %.1f V\n", vmin, vmax, vbus);
    expect_true(vmin > 370.f && vmax < 435.f && fabsf(vbus - 400.f) < 6.f, "前馈后阶跃母线应留在 LLC 可工作区");

    pfc_hot_restart(&ctx, 230.f, 2700.f, true);
    i_l = 10.f;
    vbus = 400.f;
    duty = 0.2f;
    ts = 1.f / PFC_FSW_NOM_HZ;
    t = 0.0;
    vmin = 400.f;
    int dipping = 0;
    while (t < 0.20) {
        float amp = 230.f;
        if (t > 0.08 && t < 0.09) {
            amp = 0.f;
            dipping = 1;
        }
        float vac = amp * 1.41421356f * sinf(w * (float)t);
        float vin = psu_maxf(fabsf(vac) - 1.7f, 0.f);
        float i_avg = 0.f;
        float i_bus = 0.f;
        float p_load = (vbus > 340.f) ? 2850.f : 0.f;
        pfc_plant_cycle(&i_l, &vbus, vin, duty, ts, p_load, &i_avg, &i_bus);
        pfc_in_t in;
        memset(&in, 0, sizeof(in));
        in.vin_rect_v = quantize(vin, PFC_ADC_VIN_FS_V);
        in.i_avg_a = quantize(i_avg, PFC_ADC_IIN_FS_A);
        in.vbus_v = quantize(vbus, PFC_ADC_VBUS_FS_V);
        in.p_ff_w = p_load;
        in.ts_s = ts;
        pfc_out_t out;
        pfc_step(&ctx, &in, &out);
        duty = out.pwm_enable ? out.duty : 0.f;
        ts = 1.f / psu_maxf(out.fsw_hz, 15000.f);
        t += ts;
        if (dipping) {
            vmin = psu_minf(vmin, vbus);
        }
        expect_true(out.fault == 0, "短时掉电不应锁死");
        if (g_fail > 30) {
            break;
        }
    }
    printf("  10 ms 掉电母线最低 %.1f V，恢复后 %.1f V\n", vmin, vbus);
    expect_true(vmin > 340.f, "10 ms 掉电母线应撑住 LLC");
    return 0;
}

static int test_pfc_startup_and_protect(void)
{
    printf("[PFC] 预充软启动与保护\n");
    pfc_ctx_t ctx;
    pfc_init(&ctx);
    float vbus = 0.f;
    float i_l = 0.f;
    float duty = 0.f;
    float ts = 1.f / PFC_FSW_NOM_HZ;
    float vpk = 230.f * 1.41421356f;
    float w = 2.f * (float)M_PI * 50.f;
    double t = 0.0;
    float vmax = 0.f;
    int saw_run = 0;
    float p = 0.f;
    while (t < 0.55) {
        float vac = vpk * sinf(w * (float)t);
        float vin = psu_maxf(fabsf(vac) - 1.7f, 0.f);
        pfc_status_t st_before;
        pfc_get_status(&ctx, &st_before);
        if (!st_before.ac_mode && false) {
        }
        int relay;
        {
            /* 先用上一次输出的继电器状态。首拍按预充处理。 */
            relay = 0;
        }
        (void)relay;
        pfc_in_t in;
        memset(&in, 0, sizeof(in));
        in.vin_rect_v = vin;
        in.i_avg_a = 0.f;
        in.vbus_v = vbus;
        in.p_ff_w = p;
        in.ts_s = ts;
        pfc_out_t out;
        /* 用上一拍的继电器决定本拍电路。第一拍继电器断开。 */
        static int relay_on;
        if (t < ts) {
            relay_on = 0;
        }
        if (!relay_on) {
            float ichg = (vin > vbus) ? ((vin - vbus) / 20.f) : 0.f;
            vbus += ts * (ichg - vbus / 40000.f) / PFC_C_BUS_F;
            i_l = 0.f;
        } else {
            float i_avg = 0.f;
            float i_bus = 0.f;
            pfc_plant_cycle(&i_l, &vbus, vin, duty, ts, p, &i_avg, &i_bus);
            in.i_avg_a = i_avg;
            in.vbus_v = vbus;
        }
        pfc_step(&ctx, &in, &out);
        relay_on = out.relay_close;
        duty = out.pwm_enable ? out.duty : 0.f;
        ts = 1.f / psu_maxf(out.fsw_hz, 15000.f);
        t += (double)ts;
        vmax = psu_maxf(vmax, vbus);
        if (out.state == PFC_ST_RUN) {
            saw_run = 1;
            p = 600.f;
        }
        if (out.fault) {
            break;
        }
    }
    pfc_status_t st;
    pfc_get_status(&ctx, &st);
    printf("  软启动结束状态 %d  Vbus=%.1f  峰值 %.1f  工频 %.1f Hz\n", st.state, vbus, vmax, st.fline_hz);
    expect_true(saw_run && st.fault == 0 && vmax < 430.f && fabsf(vbus - 400.f) < 12.f, "软启动应进入运行且不超压");

    pfc_hot_restart(&ctx, 230.f, 1000.f, true);
    pfc_in_t in;
    memset(&in, 0, sizeof(in));
    in.vin_rect_v = 200.f;
    in.i_avg_a = 1.f;
    in.vbus_v = 470.f;
    in.p_ff_w = 1000.f;
    in.ts_s = 20.0e-6f;
    pfc_out_t out;
    pfc_step(&ctx, &in, &out);
    expect_true((out.fault & PFC_FAULT_OVP) != 0 && out.duty == 0.f && !out.relay_close, "母线 470 V 应立刻锁存并关断");
    return 0;
}

typedef struct {
    double ir, im, vcr;
    int cond;
    int sgn;
    double block;
    double th;
    double lr, lm, cr;
} llc_ph_t;

typedef struct {
    llc_ph_t ph[2];
    double vc;
    float fsw;
    float leg[2];
    float sr_delay;
    float sr_width;
    int en[2];
    float ir_off;
    float ir_peak;
    double acc_i[2];
    double acc_v;
    double acc_t;
    float cout;
    float esr;
    float rpri;
    float vbus;
    llc_tank_t tank;
} llc_sim_t;

static void llc_sim_init(llc_sim_t *s, float cout, float esr, float lr_scale_2)
{
    memset(s, 0, sizeof(*s));
    llc_tank_design(&s->tank);
    s->cout = cout;
    s->esr = esr;
    s->rpri = 0.80f;
    s->vbus = 400.f;
    s->vc = 12.2;
    s->fsw = 160000.f;
    s->leg[0] = 180.f;
    s->leg[1] = 180.f;
    s->en[0] = 1;
    s->en[1] = 1;
    s->ph[1].th = 0.25;
    for (int p = 0; p < 2; ++p) {
        s->ph[p].lr = s->tank.lr_h * ((p == 1) ? lr_scale_2 : 1.f);
        s->ph[p].lm = s->tank.lm_h;
        s->ph[p].cr = s->tank.cr_f;
        s->ph[p].ir = 0.0;
        s->ph[p].sgn = 1;
    }
}

static void llc_sim_step(llc_sim_t *s, double dt, float i_load, float *vterm, int *wrapped)
{
    *wrapped = 0;
    double i_sum = 0.0;
    float n = s->tank.n;
    for (int p = 0; p < 2; ++p) {
        llc_ph_t *ph = &s->ph[p];
        double th0 = ph->th;
        double th1 = th0 + dt * (double)s->fsw;
        float pulse = s->en[p] ? (s->leg[p] / 360.f) : 0.f;
        if (pulse < 0.f) {
            pulse = 0.f;
        }
        if (pulse > 0.5f) {
            pulse = 0.5f;
        }
        float vab = 0.f;
        if (s->en[p]) {
            if (th0 < pulse) {
                vab = s->vbus;
            } else if (th0 < 0.5f) {
                vab = 0.f;
            } else if (th0 < 0.5f + pulse) {
                vab = -s->vbus;
            }
        }
        if (p == 0 && th0 < (double)pulse && th1 >= (double)pulse) {
            s->ir_off = (float)ph->ir;
        }
        double i_sec = 0.0;
        double ls = ph->lr + ph->lm;
        double vclamp = (double)n * (s->vc + 0.05);
        if (ph->block > 0.0) {
            ph->block -= dt;
        }
        if (!ph->cond) {
            double vt = (double)vab - ph->vcr - ph->ir * (double)s->rpri;
            double v_lm = vt * ph->lm / ls;
            if (s->en[p] && ph->block <= 0.0 && fabs(v_lm) > vclamp) {
                ph->cond = 1;
                ph->sgn = (v_lm > 0.0) ? 1 : -1;
            } else {
                double irn = ph->ir + dt * vt / ls;
                ph->vcr += dt * irn / ph->cr;
                ph->ir = irn;
                ph->im = ph->ir;
            }
        }
        if (ph->cond) {
            double idiff = ph->ir - ph->im;
            if (fabs(idiff) > 0.05) {
                ph->sgn = (idiff > 0.0) ? 1 : -1;
            }
            double sgn = (ph->sgn >= 0) ? 1.0 : -1.0;
            float dly = s->sr_delay * s->fsw;
            float wid = s->sr_width * s->fsw;
            int sr_here;
            if (sgn > 0.0) {
                sr_here = ((float)th0 >= dly) && ((float)th0 < dly + wid);
            } else {
                float thn = (float)th0 - 0.5f;
                sr_here = (th0 >= 0.5) && (thn >= dly) && (thn < dly + wid);
            }
            double i_est = fabs(idiff) * (double)n;
            double drop = sr_here ? (i_est * 0.55e-3) : 0.70;
            double vlm = sgn * (double)n * (s->vc + drop);
            double irn = ph->ir + dt * ((double)vab - ph->vcr - vlm - ph->ir * (double)s->rpri) / ph->lr;
            ph->im += dt * vlm / ph->lm;
            ph->vcr += dt * irn / ph->cr;
            ph->ir = irn;
            double idiff_n = ph->ir - ph->im;
            if (idiff * idiff_n < 0.0 && fabs(idiff) > 0.02) {
                ph->im = ph->ir;
                ph->cond = 0;
                ph->block = 250.0e-9;
                i_sec = 0.0;
            } else {
                i_sec = fabs(idiff_n) * (double)n;
            }
        }
        if (fabs(ph->ir) > (double)s->ir_peak) {
            s->ir_peak = (float)fabs(ph->ir);
        }
        i_sum += i_sec;
        s->acc_i[p] += i_sec * dt;
        if (th1 >= 1.0) {
            th1 -= 1.0;
            if (p == 0) {
                *wrapped = 1;
            }
        }
        ph->th = th1;
    }
    double ic = i_sum - (double)i_load;
    s->vc += dt * ic / (double)s->cout;
    if (s->vc < 0.0) {
        s->vc = 0.0;
    }
    if (s->vc > 24.0) {
        s->vc = 24.0;
    }
    *vterm = (float)(s->vc + ic * (double)s->esr);
    s->acc_v += (double)(*vterm) * dt;
    s->acc_t += dt;
}

static int test_llc(void)
{
    printf("[LLC] 闭环稳压、纹波、动态、均流\n");
    llc_ctx_t ctx;
    llc_hot_start(&ctx, 2700.f);
    llc_in_t in;
    memset(&in, 0, sizeof(in));
    in.vout_v = 12.2f;
    in.vbus_v = 400.f;
    in.i_load_a = 2700.f / 12.2f;
    in.i1_a = in.i_load_a * 0.5f;
    in.i2_a = in.i1_a;
    in.ir_turnoff_a = 2.f;
    in.ts_s = 1.f / 160000.f;
    llc_out_t out;
    llc_step(&ctx, &in, &out);
    expect_true(out.en[0] && out.en[1] && !out.shed, "满载应两相都开");
    llc_hot_start(&ctx, 300.f);
    in.i_load_a = 300.f / 12.2f;
    in.i1_a = in.i_load_a;
    in.i2_a = 0.f;
    llc_step(&ctx, &in, &out);
    expect_true(out.shed && out.en[0] && !out.en[1], "轻载应切到单相");

    llc_hot_start(&ctx, 200.f);
    in.vout_v = 15.f;
    in.i_load_a = 5.f;
    llc_step(&ctx, &in, &out);
    expect_true((out.fault & LLC_FAULT_OVP) != 0 && !out.pwm_enable, "15 V 应锁存过压");

    struct {
        const char *name;
        float i_load;
        float vbus;
        float cout;
        float lr2;
        float t_run;
        int want_both;
    } cases[] = {
        {"50% 400V", 1350.f / 12.2f, 400.f, 12000e-6f, 1.00f, 0.020f, 1},
        {"100% 400V", 2700.f / 12.2f, 400.f, 12000e-6f, 1.00f, 0.020f, 1},
        {"100% 360V", 2700.f / 12.2f, 360.f, 12000e-6f, 1.00f, 0.020f, 1},
        {"100% 420V", 2700.f / 12.2f, 420.f, 12000e-6f, 1.00f, 0.020f, 1},
        {"15% 单相", 400.f / 12.2f, 400.f, 12000e-6f, 1.00f, 0.020f, 0},
        {"均流 8% Lr", 2700.f / 12.2f, 400.f, 12000e-6f, 1.08f, 0.040f, 1},
    };

    for (unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
        llc_sim_t sim;
        llc_sim_init(&sim, cases[c].cout, 0.12e-3f, cases[c].lr2);
        sim.vbus = cases[c].vbus;
        llc_hot_start(&ctx, cases[c].i_load * 12.2f);
        const double dt = 25.0e-9;
        float vterm = 12.2f;
        double v_sum = 0.0;
        double v_n = 0.0;
        float v_min = 100.f;
        float v_max = 0.f;
        float i1 = 0.f;
        float i2 = 0.f;
        double i1_sum = 0.0;
        double i2_sum = 0.0;
        int i_n = 0;
        float fsw = 0.f;
        int steps = (int)(cases[c].t_run / dt);
        int avg_from = steps - (int)(0.002 / dt);
        int rip_from = steps - (int)(0.0003 / dt);
        if (avg_from < 0) {
            avg_from = 0;
        }
        if (rip_from < avg_from) {
            rip_from = avg_from;
        }
        float v_bw = 12.2f;
        for (int k = 0; k < steps; ++k) {
            int wrapped = 0;
            llc_sim_step(&sim, dt, cases[c].i_load, &vterm, &wrapped);
            if (wrapped && sim.acc_t > 0.0) {
                memset(&in, 0, sizeof(in));
                in.vout_v = (float)(sim.acc_v / sim.acc_t);
                in.vbus_v = sim.vbus;
                in.i_load_a = cases[c].i_load;
                in.i1_a = (float)(sim.acc_i[0] / sim.acc_t);
                in.i2_a = (float)(sim.acc_i[1] / sim.acc_t);
                in.ir_turnoff_a = sim.ir_off;
                in.ts_s = (float)sim.acc_t;
                llc_step(&ctx, &in, &out);
                sim.fsw = out.fsw_hz;
                sim.leg[0] = out.leg_deg[0];
                sim.leg[1] = out.leg_deg[1];
                sim.sr_delay = out.sr_delay_s;
                sim.sr_width = out.sr_width_s;
                int was = sim.en[1];
                sim.en[0] = out.en[0];
                sim.en[1] = out.en[1];
                if (sim.en[1] && !was) {
                    sim.ph[1].th = sim.ph[0].th + 0.25;
                    if (sim.ph[1].th >= 1.0) {
                        sim.ph[1].th -= 1.0;
                    }
                }
                i1 = in.i1_a;
                i2 = in.i2_a;
                fsw = out.fsw_hz;
                if (k >= avg_from) {
                    i1_sum += in.i1_a;
                    i2_sum += in.i2_a;
                    i_n += 1;
                }
                sim.acc_i[0] = sim.acc_i[1] = sim.acc_v = sim.acc_t = 0.0;
            }
            float bw = (float)(dt / (dt + 12.0e-9));
            v_bw += (vterm - v_bw) * bw;
            if (k >= avg_from) {
                v_sum += v_bw;
                v_n += 1.0;
            }
            if (k >= rip_from) {
                v_min = psu_minf(v_min, v_bw);
                v_max = psu_maxf(v_max, v_bw);
            }
        }
        float v_avg = (v_n > 0.0) ? (float)(v_sum / v_n) : 0.f;
        if (i_n > 0) {
            i1 = (float)(i1_sum / i_n);
            i2 = (float)(i2_sum / i_n);
        }
        float share = 0.f;
        if (cases[c].want_both && (i1 + i2) > 1.f) {
            share = fabsf(i1 - i2) / (0.5f * (i1 + i2));
        }
        printf("  %-12s  Vout=%.3f V  纹波 %.0f mV  fsw=%.1f kHz  均流 %.1f%%  桥臂 %.0f/%.0f°\n",
               cases[c].name, v_avg, (v_max - v_min) * 1000.f, fsw / 1.0e3f, share * 100.f, sim.leg[0], sim.leg[1]);
        int ok = fabsf(v_avg - 12.2f) < 0.08f && (v_max - v_min) < 0.120f && fsw > 90000.f && fsw < 320000.f;
        if (cases[c].want_both) {
            ok = ok && share < 0.10f && i1 > 1.f && i2 > 1.f;
        } else {
            ok = ok && i2 < 5.f;
        }
        expect_true(ok, cases[c].name);
    }

    printf("[LLC] 50%% 负载阶跃，2.5 A/us，外加 3300 uF\n");
    llc_sim_t sim;
    llc_sim_init(&sim, 5600e-6f + 3300e-6f, 0.7e-3f, 1.f);
    float i0 = 0.20f * (2700.f / 12.2f);
    float i1t = 0.70f * (2700.f / 12.2f);
    llc_hot_start(&ctx, i0 * 12.2f);
    const double dt = 25.0e-9;
    double t = 0.0;
    float vterm = 12.2f;
    float i_load = i0;
    int ramping = 0;
    float vmin = 12.2f;
    float vmax = 12.2f;
    float v_end_sum = 0.f;
    int v_end_n = 0;
    int steps = (int)(0.006 / dt);
    for (int k = 0; k < steps; ++k) {
        if (t > 0.002 && t < 0.002 + (double)((i1t - i0) / 2.5e6f)) {
            if (!ramping) {
                ramping = 1;
                vmin = vterm;
                vmax = vterm;
            }
            i_load += (float)(dt * 2.5e6);
            if (i_load > i1t) {
                i_load = i1t;
            }
        } else if (t >= 0.002) {
            i_load = i1t;
        }
        int wrapped = 0;
        llc_sim_step(&sim, dt, i_load, &vterm, &wrapped);
        t += dt;
        if (wrapped && sim.acc_t > 0.0) {
            memset(&in, 0, sizeof(in));
            in.vout_v = (float)(sim.acc_v / sim.acc_t);
            in.vbus_v = 400.f;
            in.i_load_a = i_load;
            in.i1_a = (float)(sim.acc_i[0] / sim.acc_t);
            in.i2_a = (float)(sim.acc_i[1] / sim.acc_t);
            in.ir_turnoff_a = sim.ir_off;
            in.ts_s = (float)sim.acc_t;
            llc_step(&ctx, &in, &out);
            sim.fsw = out.fsw_hz;
            sim.leg[0] = out.leg_deg[0];
            sim.leg[1] = out.leg_deg[1];
            sim.sr_delay = out.sr_delay_s;
            sim.sr_width = out.sr_width_s;
            sim.en[0] = out.en[0];
            sim.en[1] = out.en[1];
            sim.acc_i[0] = sim.acc_i[1] = sim.acc_v = sim.acc_t = 0.0;
        }
        if (ramping) {
            vmin = psu_minf(vmin, vterm);
            vmax = psu_maxf(vmax, vterm);
        }
        if (t > 0.0045) {
            v_end_sum += vterm;
            v_end_n += 1;
        }
    }
    float vend = (v_end_n > 0) ? (v_end_sum / (float)v_end_n) : 0.f;
    printf("  阶跃期间 %.2f .. %.2f V，恢复后 %.3f V\n", vmin, vmax, vend);
    expect_true(vmin > 11.59f && vmax < 12.81f && fabsf(vend - 12.2f) < 0.08f, "动态应留在 12.2 V ±5%");
    return 0;
}

static float share_spread(const float *i, int n)
{
    float sum = 0.f;
    for (int k = 0; k < n; ++k) {
        sum += i[k];
    }
    float avg = sum / (float)n;
    float worst = 0.f;
    for (int k = 0; k < n; ++k) {
        worst = psu_maxf(worst, fabsf(i[k] - avg) / avg);
    }
    return worst;
}

/* 每台内环把输出端电压收到均流给定，带宽用 80 us 表示。母线电容是各台 12000 uF 再加负载端 3300 uF。 */
static int test_parallel(void)
{
    printf("[并联] 最多 %d 台，均流，负载斜率 2.5 A/us\n", LLC_SHARE_MAX_N);
    const float i_rated = LLC_P_RATED_W / LLC_VOUT_REF_V;
    const float gains[LLC_SHARE_MAX_N] = {0.98f, 1.02f, 0.97f, 1.03f, 1.00f, 0.99f, 1.01f, 0.985f};
    const float rw[LLC_SHARE_MAX_N] = {0.10e-3f, 0.14e-3f, 0.18e-3f, 0.22e-3f,
                                       0.12e-3f, 0.16e-3f, 0.11e-3f, 0.20e-3f};
    struct {
        const char *name;
        int n;
        int bus_ok;
        float pu0;
        float pu1;
        float t_pre;
        float t_after;
        float share_lim;
    } cases[] = {
        {"8台 50% 稳态", 8, 1, 0.50f, 0.50f, 0.040f, 0.f, 0.05f},
        {"8台 100% 稳态", 8, 1, 1.00f, 1.00f, 0.040f, 0.f, 0.05f},
        {"8台 20→70% 2.5A/us", 8, 1, 0.20f, 0.70f, 0.025f, 0.020f, 0.05f},
        {"2台 20→70% 2.5A/us", 2, 1, 0.20f, 0.70f, 0.025f, 0.020f, 0.05f},
        {"7台在线 60%", 7, 1, 0.60f, 0.60f, 0.040f, 0.f, 0.05f},
        {"8台均流线断开", 8, 0, 0.50f, 0.50f, 0.040f, 0.f, 0.25f},
    };

    for (unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
        int n = cases[c].n;
        llc_ctx_t ctx[LLC_SHARE_MAX_N];
        float i_out[LLC_SHARE_MAX_N];
        float i_acc[LLC_SHARE_MAX_N];
        for (int u = 0; u < n; ++u) {
            llc_init(&ctx[u]);
            ctx[u].state = LLC_ST_RUN;
            i_out[u] = cases[c].pu0 * i_rated;
            i_acc[u] = 0.f;
        }
        float i_load = cases[c].pu0 * (float)n * i_rated;
        float i_target = cases[c].pu1 * (float)n * i_rated;
        float v = LLC_VOUT_REF_V - LLC_DROOP_FULL_V * cases[c].pu0;
        const float dt = 5.0e-6f;
        float t_ramp = fabsf(i_target - i_load) / 2.5e6f;
        float t_end = cases[c].t_pre + t_ramp + cases[c].t_after;
        float vmin = v;
        float vmax = v;
        int saw_step = (t_ramp < 1.0e-6f);
        double v_acc = 0.0;
        int v_n = 0;
        int acc_n = 0;
        for (float t = 0.f; t < t_end; t += dt) {
            if (t >= cases[c].t_pre && i_load < i_target) {
                saw_step = 1;
                i_load += dt * 2.5e6f;
                if (i_load > i_target) {
                    i_load = i_target;
                }
            }
            float sum_s = 0.f;
            for (int u = 0; u < n; ++u) {
                sum_s += i_out[u] * gains[u];
            }
            float i_avg = sum_s / (float)n;
            float sum_i = 0.f;
            int n_share = cases[c].bus_ok ? n : 1;
            for (int u = 0; u < n; ++u) {
                llc_share_update(&ctx[u], i_out[u] * gains[u], i_avg, 1, n_share, dt);
                float i_goal = (ctx[u].v_ref - v) / rw[u];
                i_goal = psu_clampf(i_goal, 0.f, 1.15f * i_rated);
                i_out[u] += (i_goal - i_out[u]) * (dt / (dt + 80.0e-6f));
                sum_i += i_out[u];
            }
            float cbus = (float)n * 12000.0e-6f + 3300.0e-6f;
            v += (sum_i - i_load) * dt / cbus;
            v = psu_clampf(v, 0.f, 16.f);
            if (saw_step) {
                vmin = psu_minf(vmin, v);
                vmax = psu_maxf(vmax, v);
            }
            if (t > t_end - 0.002f) {
                v_acc += v;
                v_n += 1;
                for (int u = 0; u < n; ++u) {
                    i_acc[u] += i_out[u];
                }
                acc_n += 1;
            }
        }
        float i_fin[LLC_SHARE_MAX_N];
        for (int u = 0; u < n; ++u) {
            i_fin[u] = (acc_n > 0) ? (i_acc[u] / (float)acc_n) : i_out[u];
        }
        float v_fin = (v_n > 0) ? (float)(v_acc / v_n) : v;
        float spread = share_spread(i_fin, n);
        float i_mean = i_target / (float)n;
        float v_expect = LLC_VOUT_REF_V - LLC_DROOP_FULL_V * (i_mean / i_rated);
        printf("  %-22s  V=%.3f V（下垂给定 %.3f）  %.2f..%.2f V  均流偏差 %.1f%%\n", cases[c].name, v_fin,
               v_expect, vmin, vmax, spread * 100.f);
        int ok = spread < cases[c].share_lim && vmin > 11.59f && vmax < 12.81f && fabsf(v_fin - v_expect) < 0.08f;
        expect_true(ok, cases[c].name);
    }
    return 0;
}

static float fold_fsw(float p_w)
{
    if (p_w >= PFC_FSW_FOLD_W) {
        return PFC_FSW_NOM_HZ;
    }
    float x = psu_clampf(p_w / PFC_FSW_FOLD_W, 0.f, 1.f);
    return PFC_FSW_MIN_HZ + (PFC_FSW_NOM_HZ - PFC_FSW_MIN_HZ) * sqrtf(x);
}

static int test_loss_budget(void)
{
    printf("[预算] 230 V 冗余 80 PLUS Titanium 的器件损耗模型\n");
    struct {
        const char *name;
        float p;
        float eta_min;
    } rows[] = {
        {"10%", 270.f, 0.90f},
        {"20%", 540.f, 0.94f},
        {"50%", 1350.f, 0.96f},
        {"100%", 2700.f, 0.91f},
    };
    for (unsigned i = 0; i < 4; ++i) {
        psu_op_point_t op;
        memset(&op, 0, sizeof(op));
        op.p_out_w = rows[i].p;
        op.vrms = 230.f;
        op.n_llc_phase = (rows[i].p < LLC_SHED_ENTER_W) ? 1 : 2;
        op.fsw_pfc_hz = fold_fsw(rows[i].p);
        op.fsw_llc_hz = 160000.f;
        psu_loss_result_t lr;
        psu_estimate_loss(&op, &lr);
        printf("  %4s  效率 %.2f%%  损耗 %.1f W（PFC %.1f + LLC %.1f + 辅源风扇 %.1f）  相数 %d\n", rows[i].name,
               lr.eta * 100.f, lr.p_loss_w, lr.p_pfc_w, lr.p_llc_w, lr.p_aux_w, op.n_llc_phase);
        expect_true(lr.eta + 1.0e-4f >= rows[i].eta_min, rows[i].name);
    }
    float pin_180 = psu_pin_limit_w(180.f);
    float pin_230 = psu_pin_limit_w(230.f);
    printf("  输入功率上限 180 V → %.0f W，230 V → %.0f W（16 A 连续）\n", pin_180, pin_230);
    expect_true(pin_230 > 2900.f && pin_180 < 2900.f, "180 V 附近受 16 A 限制，230 V 可以满功率");
    return 0;
}

int main(void)
{
    test_pi();
    test_notch();
    test_link();
    test_gain_and_pwm();
    test_pfc_power();
    test_pfc_dynamic();
    test_pfc_startup_and_protect();
    test_llc();
    test_parallel();
    test_loss_budget();
    if (g_fail == 0) {
        printf("全部通过\n");
        return 0;
    }
    printf("失败 %d 项\n", g_fail);
    return 1;
}
