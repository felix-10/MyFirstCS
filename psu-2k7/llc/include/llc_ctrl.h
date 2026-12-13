#pragma once

#include "llc_gain.h"
#include "pi_ctrl.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LLC_ST_SOFTSTART = 0,
    LLC_ST_RUN,
    LLC_ST_HICCUP,
    LLC_ST_FAULT
} llc_state_t;

#define LLC_FAULT_OVP 0x0001u
#define LLC_FAULT_OCP 0x0002u
#define LLC_FAULT_UVP 0x0004u
#define LLC_FAULT_OTP 0x0008u
#define LLC_FAULT_RETRY 0x0010u

typedef struct {
    float vout_v;
    float vbus_v;
    float i_load_a;     /* 输出电容之后的负载电流 */
    float i1_a;         /* 相 1 副边平均电流 */
    float i2_a;
    float ir_turnoff_a; /* 正半周结束时的初级谐振电流，感性区应大于 0 */
    float i_out_a;      /* 本台输出电流采样，并联均流用 */
    float i_share_a;    /* 均流母线上的平均电流，含本台 */
    float ts_s;
    bool otp;
    bool parallel; /* 装在并联机柜里时为真，使能下垂 */
    uint8_t n_share; /* 均流母线上的在线台数，含本台。0 或 1 表示母线断开 */
} llc_in_t;

typedef struct {
    float fsw_hz;
    float leg_deg[2];
    float sr_delay_s;
    float sr_width_s;
    bool en[2];
    bool pwm_enable;
    uint16_t fault;
    uint8_t state;
    uint8_t shed;
    uint8_t gain_limit;
} llc_out_t;

typedef struct {
    float vout_v;
    float fsw_hz;
    float q;
    float m_req;
    float p_w;
    int state;
    int shed;
    int gain_limit;
    uint16_t fault;
} llc_status_t;

typedef struct {
    llc_tank_t tank;
    pi_ctrl_t vpi;
    float v_ref;
    float fsw;
    float f_ceil;
    float f_boost;
    float f_pi;
    float q;
    float m_req;
    float p_f;
    float i1_f;
    float i2_f;
    float bal_i;
    float share_i; /* 并联均流积分，单位 V */
    float leg_deg[2];
    float sr_delay_s;
    float sr_width_s;
    float t_state;
    float t_ovp;
    float t_ocp_fast;
    float t_ocp_slow;
    float t_uvp;
    float t_hiccup;
    bool en[2];
    bool shed;
    bool gain_limit;
    uint16_t fault;
    uint8_t retries;
    llc_state_t state;
} llc_ctx_t;

void llc_init(llc_ctx_t *ctx);
void llc_hot_start(llc_ctx_t *ctx, float p_out_w);
void llc_clear_fault(llc_ctx_t *ctx);
void llc_share_update(llc_ctx_t *ctx, float i_out_a, float i_share_a, int parallel, int n_share, float ts_s);
void llc_step(llc_ctx_t *ctx, const llc_in_t *in, llc_out_t *out);
void llc_get_status(const llc_ctx_t *ctx, llc_status_t *st);
