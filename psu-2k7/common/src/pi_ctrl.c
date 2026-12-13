#include "pi_ctrl.h"

void pi_init(pi_ctrl_t *pi, float kp, float ki, float lo, float hi)
{
    pi->kp = kp;
    pi->ki = ki;
    pi->kaw = (kp > 1.0e-6f) ? (ki / kp) : 0.f;
    pi->integ = 0.f;
    pi->lo = lo;
    pi->hi = hi;
}

void pi_reset(pi_ctrl_t *pi, float integ)
{
    pi->integ = integ;
}

float pi_step(pi_ctrl_t *pi, float err, float dt_s)
{
    return pi_step_ff(pi, err, 0.f, dt_s);
}

float pi_step_ff(pi_ctrl_t *pi, float err, float ff, float dt_s)
{
    float unsat = ff + pi->kp * err + pi->integ;
    float out = unsat;
    if (out > pi->hi) {
        out = pi->hi;
    } else if (out < pi->lo) {
        out = pi->lo;
    }
    pi->integ += (pi->ki * err + pi->kaw * (out - unsat)) * dt_s;
    return out;
}
