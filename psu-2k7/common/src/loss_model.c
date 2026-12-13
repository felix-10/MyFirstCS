#include "loss_model.h"

#include "psu_math.h"

#include <math.h>

void psu_estimate_loss(const psu_op_point_t *op, psu_loss_result_t *out)
{
    const float vout = 12.2f;
    const int nph = (op->n_llc_phase < 1) ? 1 : op->n_llc_phase;
    float p_out = psu_maxf(op->p_out_w, 1.f);
    float i_out = p_out / vout;
    float i_phase = i_out / (float)nph;
    float i_rms_sec = i_phase * 1.57f;

    float f_llc = psu_clampf(op->fsw_llc_hz, 90.0e3f, 320.0e3f);
    float f_scale = f_llc / 160.0e3f;
    float load_pu = psu_clampf(i_phase / 110.66f, 0.f, 1.6f);

    float p_sr = (float)nph * psu_sqrf(i_rms_sec) * 0.55e-3f;
    float p_core = (float)nph * 8.0f * (0.55f + 0.45f * f_scale);
    float p_tx = (float)nph * 3.2f * psu_sqrf(load_pu);
    float p_pri = (float)nph * 1.6f * psu_sqrf(load_pu);
    float p_gate = (float)nph * 0.8f * f_scale;
    float p_llc = p_sr + p_core + p_tx + p_pri + p_gate;

    float p_bus = p_out + p_llc;
    float p_pfc = 0.f;
    float pin = p_bus;
    for (int k = 0; k < 3; ++k) {
        float v = psu_maxf(op->vrms, 50.f);
        float i_rms = pin / v;
        float i_avg = op->dc_input ? i_rms : (i_rms * 0.63662f);
        float p_bridge = op->dc_input ? (0.9f * i_avg) : (2.f * 0.90f * i_avg);
        float p_diode = (p_bus / 400.f) * 1.10f;
        float f_pfc = psu_clampf(op->fsw_pfc_hz, 20.0e3f, 80.0e3f);
        float f_pu = f_pfc / 65.0e3f;
        float i_pu = psu_clampf(i_rms / 13.f, 0.05f, 1.6f);
        float p_sw = 6.0f * f_pu * i_pu;
        float p_core_pfc = 2.6f * powf(f_pu, 1.3f) * psu_minf(i_pu, 1.f);
        float p_cu = psu_sqrf(i_rms) * 0.015f;
        if (op->pfc_burst) {
            p_sw *= 0.25f;
            p_core_pfc *= 0.35f;
        }
        p_pfc = p_bridge + p_diode + p_sw + p_core_pfc + p_cu;
        pin = p_bus + p_pfc;
    }

    float fan = 1.2f + 9.0f * psu_clampf(p_out / 2700.f, 0.f, 1.f);
    float bias = 2.0f;
    float p_aux = fan + bias;
    float p_loss = p_pfc + p_llc + p_aux;
    pin = p_out + p_loss;

    out->pin_w = pin;
    out->p_pfc_w = p_pfc;
    out->p_llc_w = p_llc;
    out->p_aux_w = p_aux;
    out->p_loss_w = p_loss;
    out->eta = p_out / pin;
}
