#pragma once

typedef struct {
    float kp;
    float ki;
    float kaw;
    float integ;
    float lo;
    float hi;
} pi_ctrl_t;

void pi_init(pi_ctrl_t *pi, float kp, float ki, float lo, float hi);
void pi_reset(pi_ctrl_t *pi, float integ);
float pi_step(pi_ctrl_t *pi, float err, float dt_s);
/* ff 与 PI 相加后再统一限幅，抗饱和按总输出回算，避免前馈把积分打满。 */
float pi_step_ff(pi_ctrl_t *pi, float err, float ff, float dt_s);
