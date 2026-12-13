#pragma once

typedef struct {
    float b0, b1, b2;
    float a1, a2;
    float z1, z2;
} biquad_t;

/* 二阶陷波，fs 为调用节拍。用于 PFC 电压环去掉两倍工频纹波。 */
void biquad_notch(biquad_t *f, float f0_hz, float q, float fs_hz);
float biquad_step(biquad_t *f, float x);
void biquad_prime(biquad_t *f, float x);
