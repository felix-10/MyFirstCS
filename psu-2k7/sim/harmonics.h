#pragma once

typedef struct {
    float p_w;
    float vrms;
    float irms;
    float pf;
    float thd;
    float ih_rms[41];
} harm_result_t;

/* 对不均匀时间步做整数工频周期的功率和 1..40 次谐波。f1 用过零点测到的基波。 */
void harm_analyze(const float *t, const float *v, const float *i, int n, float f1_hz, harm_result_t *out);

/* IEC 61000-3-2 Class A 的谐波电流限值，单位 A RMS。h=1 返回 0。 */
float iec61000_3_2_class_a_a(int harmonic);
