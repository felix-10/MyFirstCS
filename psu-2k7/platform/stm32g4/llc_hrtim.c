/* LLC 两相全桥 + 同步整流的 HRTIM 装载。
 * 比较值由 llc_pwm_build() 计算，这里只负责写进定时器。
 * 相 2 的 90° 交错用主定时器 MCMP1 = period/4 复位 Timer C/D。
 * 具体的死区预分频要和 CubeMX 里 DeadTime 的 prescaler 一致，
 * deadtime_ticks 是 170 MHz×32 的计数，换算到 DTG 时要除以死区分频。 */

#include "llc_pwm.h"

#if defined(STM32G474xx)

#include "stm32g4xx_hal.h"

extern HRTIM_HandleTypeDef hhrtim1;

static void load_leg(uint32_t idx, uint16_t period, uint16_t reset1, uint16_t set2, uint16_t reset2)
{
    HRTIM_Timerx_TypeDef *tim = &HRTIM1->sTimerxRegs[idx];
    tim->PERxR = period;
    tim->CMP1xR = reset1;
    tim->CMP2xR = set2;
    tim->CMP3xR = reset2 == 0u ? period : reset2;
    tim->SETx1R = HRTIM_SET1R_PER;
    tim->RSTx1R = HRTIM_RST1R_CMP1;
    tim->TIMxCR = HRTIM_TIMCR_CONT | HRTIM_TIMCR_PREEN | HRTIM_TIMCR_TREPU;
}

void llc_hrtim_apply(const llc_pwm_cmp_t *cmp)
{
    load_leg(HRTIM_TIMERINDEX_TIMER_A, cmp->period, cmp->leg1_reset[0], cmp->leg2_set[0],
             cmp->leg2_reset[0]);
    load_leg(HRTIM_TIMERINDEX_TIMER_B, cmp->period, cmp->leg1_reset[0], cmp->leg2_set[0],
             cmp->leg2_reset[0]);
    /* Timer B 是同一相的另一只桥臂：置位改到半周期，复位在 CMP3。 */
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_B].SETx1R = HRTIM_SET1R_CMP2;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_B].RSTx1R = HRTIM_RST1R_CMP3;

    load_leg(HRTIM_TIMERINDEX_TIMER_C, cmp->period, cmp->leg1_reset[1], cmp->leg2_set[1],
             cmp->leg2_reset[1]);
    load_leg(HRTIM_TIMERINDEX_TIMER_D, cmp->period, cmp->leg1_reset[1], cmp->leg2_set[1],
             cmp->leg2_reset[1]);
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_D].SETx1R = HRTIM_SET1R_CMP2;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_D].RSTx1R = HRTIM_RST1R_CMP3;

    HRTIM1->sMasterRegs.MPER = cmp->period;
    HRTIM1->sMasterRegs.MCMP1R = cmp->phase2_offset;

    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_E].PERxR = cmp->period;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_E].CMP1xR = cmp->sr_pos_set[0];
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_E].CMP2xR = cmp->sr_pos_reset[0];
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_E].CMP3xR = cmp->sr_neg_set[0];
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_E].CMP4xR = cmp->sr_neg_reset[0];

    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_F].PERxR = cmp->period;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_F].CMP1xR = cmp->sr_pos_set[1];
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_F].CMP2xR = cmp->sr_pos_reset[1];
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_F].CMP3xR = cmp->sr_neg_set[1];
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_F].CMP4xR = cmp->sr_neg_reset[1];

    uint32_t oe = HRTIM_OENR_TA1OEN | HRTIM_OENR_TA2OEN | HRTIM_OENR_TB1OEN | HRTIM_OENR_TB2OEN |
                  HRTIM_OENR_TC1OEN | HRTIM_OENR_TC2OEN | HRTIM_OENR_TD1OEN | HRTIM_OENR_TD2OEN |
                  HRTIM_OENR_TE1OEN | HRTIM_OENR_TE2OEN | HRTIM_OENR_TF1OEN | HRTIM_OENR_TF2OEN;
    if (!cmp->en[0]) {
        oe &= ~(HRTIM_OENR_TA1OEN | HRTIM_OENR_TA2OEN | HRTIM_OENR_TB1OEN | HRTIM_OENR_TB2OEN |
                HRTIM_OENR_TE1OEN | HRTIM_OENR_TE2OEN);
    }
    if (!cmp->en[1]) {
        oe &= ~(HRTIM_OENR_TC1OEN | HRTIM_OENR_TC2OEN | HRTIM_OENR_TD1OEN | HRTIM_OENR_TD2OEN |
                HRTIM_OENR_TF1OEN | HRTIM_OENR_TF2OEN);
    }
    HRTIM1->sCommonRegs.OENR = oe;
}

#endif
