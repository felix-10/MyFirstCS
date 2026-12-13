#pragma once

/* 交流输入功率上限：min(Vrms * 16 A * 0.98, 2.7 kW / 0.90)。
 * 直流输入同样用电压乘电流上限。返回的是交流侧（或直流输入侧）功率。 */
float psu_pin_limit_w(float vrms_v);

/* 12.2 V 侧允许的输出功率。给 LLC 做限功率，给 PFC 前馈一个不会把输入电流打到限幅外的目标。 */
float psu_pout_limit_w(float vrms_v);
