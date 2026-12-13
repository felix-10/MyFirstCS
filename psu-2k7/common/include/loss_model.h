#pragma once

/* 整机损耗估算。常数是设计预算，不是实测。
 * 实机要用功率分析仪替换这些系数，固件算法本身不产生 80 PLUS 证书。 */

typedef struct {
    float p_out_w;     /* 12.2 V 输出功率 */
    float vrms;        /* 交流有效值；直流输入时填直流电压 */
    int dc_input;
    int n_llc_phase;   /* 1 或 2 */
    float fsw_pfc_hz;
    float fsw_llc_hz;
    int pfc_burst;
} psu_op_point_t;

typedef struct {
    float pin_w;
    float p_pfc_w;
    float p_llc_w;
    float p_aux_w;
    float p_loss_w;
    float eta;
} psu_loss_result_t;

void psu_estimate_loss(const psu_op_point_t *op, psu_loss_result_t *out);
