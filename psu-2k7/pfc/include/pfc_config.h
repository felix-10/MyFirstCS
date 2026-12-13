#pragma once

/* 2.7 kW 整流桥 + Boost PFC。母线 400 V。
 * 连续输入电流按 16 A 限制，使额定电流落在 IEC 61000-3-2（≤16 A）范围内。
 * 180 Vac / 180 Vdc 附近因此略低于 2.7 kW，200 V 以上为满功率。
 * 连接器和认证改走 IEC 61000-3-12 时，只改 PFC_IIN_LIMIT_A。 */

#define PFC_P_RATED_W 2700.f
#define PFC_VBUS_REF_V 400.f
#define PFC_IIN_LIMIT_A 16.0f
#define PFC_ETA_FLOOR 0.90f

#define PFC_L_H 150.0e-6f
#define PFC_C_BUS_F 2000.0e-6f
#define PFC_R_EST_OHM 0.040f
#define PFC_VF_DIODE_V 0.90f
#define PFC_K_DB 0.62f

#define PFC_FSW_NOM_HZ 65000.f
#define PFC_FSW_MIN_HZ 22000.f
#define PFC_FSW_FOLD_W 350.f

#define PFC_HRTIM_CLK_HZ 170.0e6f
#define PFC_HRTIM_MUL 8.0f

#define PFC_ADC_VIN_FS_V 450.f
#define PFC_ADC_VBUS_FS_V 500.f
#define PFC_ADC_IIN_FS_A 80.f
#define PFC_ADC_IIN_ZERO 0u

#define PFC_OCP_A 48.f
#define PFC_OVP_LATCH_V 435.f
#define PFC_OVP_NOW_V 460.f
#define PFC_VIN_OVP_V 395.f

#define PFC_VLOOP_HZ 5000.f
#define PFC_KP_W_PER_V 40.f
#define PFC_KI_W_PER_VS 700.f

/* 电压环看到的母线先过两倍工频陷波。陷波 Q 取 4。 */
#define PFC_NOTCH_Q 4.f
