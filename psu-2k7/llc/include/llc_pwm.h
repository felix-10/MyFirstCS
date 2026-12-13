#pragma once

#include <stdbool.h>
#include <stdint.h>

/* 两相全桥 LLC 的 HRTIM 比较值。
 * 计数时钟 = 170 MHz × 32，约 184 ps。
 * 相 1：Timer A/B。相 2：Timer C/D，由主定时器在周期的 1/4 处复位，形成 90° 交错。
 * 每相一个桥臂用死区生成互补管，另一个桥臂的置位/复位决定桥臂相位（满调制度为 180°）。
 * 同步整流在 Timer E/F，正负半周各一路。 */

typedef struct {
    uint16_t period;
    uint16_t deadtime_ticks;
    uint16_t phase2_offset;
    uint16_t leg1_reset[2];
    uint16_t leg2_set[2];
    uint16_t leg2_reset[2];
    uint16_t sr_pos_set[2];
    uint16_t sr_pos_reset[2];
    uint16_t sr_neg_set[2];
    uint16_t sr_neg_reset[2];
    uint8_t en[2];
} llc_pwm_cmp_t;

int llc_pwm_build(float fsw_hz, float leg_deg_0, float leg_deg_1, float sr_delay_s, float sr_width_s,
                  bool en0, bool en1, llc_pwm_cmp_t *out);
