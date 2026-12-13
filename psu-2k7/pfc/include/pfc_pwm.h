#pragma once

#include <stdbool.h>
#include <stdint.h>

/* HRTIM 计数时钟 = 170 MHz × 8。22 kHz 到 70 kHz 都落在 16 位周期寄存器里。
 * 占空比用 CMP1。CMP2/CMP3/CMP4 和周期事件把 ADC 均匀打在开关周期的 4 个点上，
 * 中断里求平均，作为电流环的周期平均电流。 */

typedef struct {
    uint16_t period;
    uint16_t cmp_duty;
    uint16_t adc_cmp2;
    uint16_t adc_cmp3;
    uint16_t adc_cmp4;
} pfc_pwm_cmp_t;

int pfc_pwm_build(float fsw_hz, float duty, pfc_pwm_cmp_t *out);

float pfc_adc_volt(uint16_t raw, float full_scale_v);
float pfc_adc_amp(uint16_t raw, float full_scale_a, uint16_t zero_code);
