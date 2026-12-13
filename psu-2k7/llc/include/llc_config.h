#pragma once

/* 全桥 LLC，两相并联交错，副边全波同步整流。
 * 谐振点增益 M=1 时，400 V 母线对应 12.2 V，所以匝比 n = 400/12.2。
 * 每相按半载 Q=0.35、k=Lm/Lr=5、fr=160 kHz 设计，满载保持在感性区。 */

#define LLC_P_RATED_W 2700.f
#define LLC_VOUT_REF_V 12.2f
#define LLC_VBUS_NOM_V 400.f
#define LLC_FR_HZ 160000.f
#define LLC_K_LM_LR 5.0f
#define LLC_Q_FULL 0.35f

#define LLC_FSW_MIN_HZ 95000.f
#define LLC_FSW_MAX_HZ 300000.f
#define LLC_HRTIM_CLK_HZ 170.0e6f
#define LLC_HRTIM_MUL 32.0f

#define LLC_SHED_ENTER_W 700.f
#define LLC_SHED_EXIT_W 900.f

#define LLC_OVP_V 13.8f
#define LLC_OVP_FAST_V 14.5f
#define LLC_UVP_V 10.0f
#define LLC_OCP_FAST_A 320.f
#define LLC_OCP_SLOW_A 255.f

#define LLC_KP_HZ_PER_V 22000.f
#define LLC_KI_HZ_PER_VS 8.0e6f

/* 最多 8 台输出并联。并联时每台带 50 mV 满载下垂，均流母线再把电流差积分掉。
 * 下垂让均流线断开时仍能粗分电流；积分把稳态偏差收到采样误差以内。 */
#define LLC_SHARE_MAX_N 8
#define LLC_DROOP_FULL_V 0.050f
#define LLC_SHARE_KP_V_PER_A 0.00035f
#define LLC_SHARE_KI_V_PER_AS 0.12f
#define LLC_SHARE_TRIM_V 0.20f

/* 电流互感器方向：感性关断时 sign * i 应为正。样机若方向反了，只改这个符号。 */
#define LLC_ZVS_SIGN (1.f)
#define LLC_ZVS_TRIP_A 1.0f

#define LLC_DEADTIME_S 150.0e-9f
#define LLC_SR_MARGIN_S 100.0e-9f
#define LLC_SR_DELAY_S 60.0e-9f

#define LLC_ADC_VOUT_FS_V 20.f
#define LLC_ADC_IBUS_FS_A 40.f
#define LLC_ADC_IOUT_FS_A 400.f
#define LLC_ADC_IPH_FS_A 250.f
