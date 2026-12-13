/* PFC 的 HRTIM 初始化。只在 CubeIDE 工程定义了 STM32G474xx 时编译。
 * 时钟、引脚和 ADC DMA 由 CubeMX 生成，这里只写和 Boost 开关有关的定时器。
 * 寄存器位名与 STM32CubeG4 的 HRTIM_Buck 例程一致。 */

#include "pfc_pwm.h"

#if defined(STM32G474xx)

#include "stm32g4xx_hal.h"

extern HRTIM_HandleTypeDef hhrtim1;

void pfc_hrtim_start(void)
{
    HAL_HRTIM_DLLCalibrationStart(&hhrtim1, HRTIM_CALIBRATIONRATE_3);
    HAL_HRTIM_PollForDLLCalibration(&hhrtim1, 100);

    pfc_pwm_cmp_t cmp;
    pfc_pwm_build(65000.f, 0.f, &cmp);

    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].PERxR = cmp.period;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].CMP1xR = cmp.cmp_duty;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].CMP2xR = cmp.adc_cmp2;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].CMP3xR = cmp.adc_cmp3;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].CMP4xR = cmp.adc_cmp4;

    /* 周期置位、CMP1 复位：低有效空闲，故障时输出被硬件拉死。 */
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].SETx1R = HRTIM_SET1R_PER;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].RSTx1R = HRTIM_RST1R_CMP1;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].TIMxCR =
        HRTIM_TIMCR_CONT | HRTIM_TIMCR_PREEN | HRTIM_TIMCR_TREPU;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].TIMxDIER = HRTIM_TIMDIER_REPIE;

    /* CMP2/3/4 与周期事件触发 ADC1，一个开关周期 4 次采样。 */
    HRTIM1->sCommonRegs.ADC1R =
        HRTIM_ADC1R_AD1TAPER | HRTIM_ADC1R_AD1TAC2 | HRTIM_ADC1R_AD1TAC3 | HRTIM_ADC1R_AD1TAC4;

    HRTIM1->sCommonRegs.OENR |= HRTIM_OENR_TA1OEN;
    HRTIM1->sMasterRegs.MCR |= HRTIM_MCR_TACEN;
}

void pfc_hrtim_apply(const pfc_pwm_cmp_t *cmp, int enable)
{
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].PERxR = cmp->period;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].CMP1xR = enable ? cmp->cmp_duty : 0u;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].CMP2xR = cmp->adc_cmp2;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].CMP3xR = cmp->adc_cmp3;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].CMP4xR = cmp->adc_cmp4;
}

#endif
