#pragma once

#include "biquad.h"
#include "pi_ctrl.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    PFC_ST_PRECHARGE = 0,
    PFC_ST_SOFTSTART,
    PFC_ST_RUN,
    PFC_ST_BURST,
    PFC_ST_BROWNOUT,
    PFC_ST_FAULT
} pfc_state_t;

#define PFC_FAULT_OVP 0x0001u
#define PFC_FAULT_OCP 0x0002u
#define PFC_FAULT_OTP 0x0004u
#define PFC_FAULT_VIN_OV 0x0008u

typedef struct {
    float vin_rect_v; /* 整流桥后电压，已含二极管压降 */
    float i_avg_a;    /* 本开关周期电感电流平均值（一个周期 4 点采样） */
    float vbus_v;
    float p_ff_w;     /* LLC 从母线取走的功率估计，不是交流输入功率 */
    float ts_s;       /* 刚结束的开关周期 */
    bool otp;
} pfc_in_t;

typedef struct {
    float duty;
    float fsw_hz;
    bool pwm_enable;
    bool relay_close;
    uint16_t fault;
    uint8_t state;
    uint8_t dcm;
} pfc_out_t;

typedef struct {
    float vrms_v;
    float fline_hz;
    float p_cmd_w;
    float p_pi_w;
    float i_ref_a;
    float v_notch_v;
    float duty;
    float fsw_hz;
    int state;
    int dcm;
    int ac_mode;
    uint16_t fault;
} pfc_status_t;

typedef struct pfc_ctx {
    float L;
    float r_est;
    float k_db;
    float vrms;
    float v2_fast;
    float v2_acc;
    float v2_n;
    float fline;
    float notch_f;
    float vpk_hold;
    float vin_prev;
    float t_since_valley;
    float t_slow;
    float t_state;
    float t_reg;
    float t_brown;
    float t_recover;
    float t_ovp;
    float t_vin_ov;
    float v_ref;
    float v_notch;
    float v_f;
    float p_ff;
    float p_cmd;
    float p_pi;
    float i_ref;
    float fsw;
    float duty;
    int ocp_n;
    uint16_t fault;
    pfc_state_t state;
    bool have_ac;
    bool arm_valley;
    bool relay;
    bool dcm;
    bool spread_en;
    float spread_phase;
    pi_ctrl_t pi;
    biquad_t notch;
} pfc_ctx_t;

void pfc_init(pfc_ctx_t *ctx);
void pfc_hot_restart(pfc_ctx_t *ctx, float vrms_v, float p_bus_w, bool ac_mode);
void pfc_clear_fault(pfc_ctx_t *ctx);
void pfc_step(pfc_ctx_t *ctx, const pfc_in_t *in, pfc_out_t *out);
void pfc_get_status(const pfc_ctx_t *ctx, pfc_status_t *st);

/* 交流侧输入功率上限，同时受 2.7 kW 和输入电流限制。 */
float pfc_pin_limit_w(float vrms_v);
