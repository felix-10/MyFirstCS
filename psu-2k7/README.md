# 2.7 kW 服务器电源控制（STM32G474 × 2）

PFC 与 LLC 各用一颗 STM32G474。PFC 是整流桥加 Boost，LLC 是全桥两相并联交错，副边同步整流。输出最多 8 台并联，均流母线加 50 mV 满载下垂。负载阶跃按 2.5 A/µs。

| | 输入 | 输出 |
| --- | --- | --- |
| PFC | 90–264 Vac，或 180–320 Vdc | 400 Vdc |
| LLC | 400 V 母线 | 12.2 Vdc，额定 2.7 kW |

控制算法在 `pfc/` 和 `llc/`，不依赖 HAL，可以在主机上闭环仿真。`platform/stm32g4/` 是 HRTIM 寄存器接入，只在定义了 `STM32G474xx` 时编译。

## 主机仿真

```bash
cmake -S psu-2k7 -B psu-2k7/out
cmake --build psu-2k7/out
./psu-2k7/out/psu_tests
```

仿真覆盖功率因数、IEC 61000-3-2 Class A 谐波、母线动态、10 ms 掉电、软启动、过压锁存、LLC 稳压、纹波、两相均流、2.5 A/µs 负载阶跃，以及 2 到 8 台并联时的均流。通过只说明这套算法在给定的电感和电容上算得过来。80 PLUS 和 CE 还要靠实机的磁性元件、EMI 滤波器和安规电路，软件单独不能出证。

参数、引脚和上电顺序见 [docs/设计说明.md](docs/设计说明.md)。引脚表在 [platform/stm32g4/引脚说明.md](platform/stm32g4/引脚说明.md)。
