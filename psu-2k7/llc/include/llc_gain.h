#pragma once

#include <stdbool.h>

typedef struct {
    float fr_hz;
    float n;
    float k;
    float q_full;
    float lr_h;
    float cr_f;
    float lm_h;
    float z0_ohm;
    float vbus_nom_v;
    float vout_nom_v;
} llc_tank_t;

void llc_tank_design(llc_tank_t *tank);

/* FHA 归一化增益。fn = fsw/fr，k = Lm/Lr，Q = Z0/Rac。谐振点 M=1。 */
float llc_fha_m(float fn, float q, float k);

/* 建表。同一进程只保留一份表，两颗芯片各自有自己的固件镜像。 */
void llc_gain_init(const llc_tank_t *tank);

/* 取感性侧（较高频率）的 fn，使增益达到 m_req。
 * 做不到时 *saturated=true，并返回该 Q 下允许的最低 fn。 */
float llc_gain_fn(float q, float m_req, float *fn_min, bool *saturated);
