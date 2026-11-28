# BMC_CMZY_080 MCU 引脚映射与比较器分析

依据（均为本仓库 `DOCS/` 和 `Core/` 内文件，未做猜测）：

- `BMC_CMZY_080.ioc`（STM32CubeMX 6.18.1，STM32Cube FW_L4 V1.18.2）
- `DOCS/SCH_SCHEM_BTT_CTRL_82_2026-11-27.pdf`（4 页原理图，BTT_CTRL_82 / SHOOT_cmzy，V0.82，2026-11-27，**当前板**）
- `DOCS/SCH_SCHEM_BTT_CTRL_081_2026-10-30.pdf`（4 页原理图，BTT_CTRL_081 / SHOOT_cmzy，V0.80，2026-10-30，历史）
- `DOCS/32L432.pdf`（DS11451 Rev 4，STM32L432KB，UFQFPN32）
- `DOCS/bq769X0.pdf`（BQ76920/30/40，SLUSBK2I，2022-03 修订）
- `Core/Src/main.c`、`Core/Src/stm32l4xx_hal_msp.c`、`Core/Inc/main.h`

MCU：**STM32L432KBU6**，UFQFPN32 + 裸露焊盘（EP，原理图 pin 33）。

## 0. 一句话结论

- 3 节锂电池（BTT_0P_0V / 1P_4V / 2P_8V / 3P_12V），电池负极 BTT_N 经 1.5 mΩ 分流电阻
  （R2‖R26）和背靠背 N-MOS（Q2/Q3）到输出负极 PACK_N_0V；BQ76920 监控电芯、电流和 FET。
- MCU 用 **I2C1（PA9/PA10）** 访问 BQ76920，**CAN1（PA11/PA12）** 对外通信，
  **USART1（PB6/PB7）** 作调试/上位机口，**USART2（PA2）** 驱动 5 V 可寻址 RGB 灯。
- **COMP2**：同相输入 PA3 = `SC_BTTN`（电池负极取样），反相输入 PA4 = `SC_PACK`（输出负极取样）。
  比较器输出 **高 = 充电，低 = 放电**（详见第 3 节）。L0 固件在 `App_Init()` 中 `HAL_COMP_Start()`，
  由 250 Hz tick 采样、32 样本（约 128 ms）一致性消抖。
- 硬件已画、固件已接的点（L0）：5 V 由 PB0 门控（`App_Init()` 拉高，LP 拉低）、
  BQ 由 PB1 boot 脉冲唤醒并走 I2C1 CRC+DMA、TIM1 CH1N 由 `buzzer.c` 以 2–5 kHz 可调频率驱动、
  RTC 由 CubeMX 初始化，时钟源按 `LP_RTC_USE_LSE` 选择（默认 LSI，LSE 硬件修复后改 1）；LP 周期由 IWDG 超时复位驱动、RTC 只作绝对时间参考；PA8 为 EXTI **事件**模式（不能唤醒 STOP1，只在轻量 LP boot 按电平检查）、PB5 为下降沿中断（生产唤醒，由 `Button_WakeInit()` 配置 EXTI5）。外部 I2C 上拉已确认存在（2026-11-11）。

## 1. MCU 引脚总表（UFQFPN32）

| 封装引脚 | 端口 | .ioc 信号 / 标签 | 原理图网络 | 连接器件与功能 | 配置 / 固件备注 |
| --- | --- | --- | --- | --- | --- |
| 1 | VDD | — | `SUP_3V3D` | 3.3 V 数字电源 | U22 HT7533 由 `VBAT_12V` 产生；C95–C101 去耦 |
| 2 | PC14-OSC32_IN | `RCC_OSC32_IN` | X1 32.768 kHz + C14 5 pF | LSE 晶振输入 | 当前板 LSE 硬件不起振，`LP_RTC_USE_LSE=0`（默认）时 RTC 走 LSI，不启动 LSE；切到 `=1` 时 `RtcTime_MspClockSource()` 有界启动 LSE，失败回退 LSI 但禁用 LP。`MX_RTC_Init()` 配 RTC（异步 127 / 同步 255 → 1 Hz）；无 WUT，RTC 只作 epoch 参考 |
| 3 | PC15-OSC32_OUT | `RCC_OSC32_OUT` | X1 + C15 5 pF | LSE 晶振输出 | 同上 |
| 4 | NRST | — | `RST` | 复位：R12 10 kΩ 上拉 3.3 V，C16 100 nF 到 REF_GND，KEY1 按键到 REF_GND | 低有效复位；内部上拉 |
| 5 | VDDA/VREF+ | — | `SUP_3V3D` 经 L9 | 模拟电源/参考 | L9 磁珠；VREFBUF 关闭，COMP2 参考即 VDDA |
| 6 | PA0 | `HSE-External-Clock-Source-for-LittleOrca` | `HSE_12M` | OSC1 12 MHz 输出 → R14 22 Ω → PA0 | HSE **bypass**；PLL 输入；不是 GPIO。复位后 MCU 先跑 HSI16，`App_Init()` 拉低 PA1 后由 `PowerMode_ClkSwitchToHsePll()` 切到 HSE+PLL 80 MHz |
| 7 | PA1 | `GPIO_Output` / `HSE_DIS` | `HSE_DIS` + `CHGSC_DIS`（同一网络） | Q5 栅极（OSC1 tri-state 使能）+ Q6/Q7 栅极（PACK_SC 前置） | 推挽输出，`MX_GPIO_Init` 后为低；`PowerMode_ClkSwitchToHsePll()` 显式拉低，LP 中（STOP1 前、关 PLL/HSE 后）拉高，复位式唤醒后的完整 boot 重配置 HSE 前再拉低。低 = Q5 导通（OSC1 使能）+ Q6/Q7 导通（PACK_SC 有效）；高 = Q5 关 + PACK_SC 关。硬件复位期间 PA1 高阻、R16 4k7 上拉为高，但启动时钟已改 HSI16，因此不再影响开机（见 §5）。**运行中（HSE/PLL 为源时）拉高会关 PACK_SC 并使 PLL 失锁，只允许在切换序列中操作** |
| 8 | PA2 | `USART2_TX` / `RGB_USART2_TX` | `RGB_TX` | U20 `GL5050RGB01H-T` DIN（5 V 可寻址 RGB） | AF7 USART2。IOC 初始配置（半双工/开漏/115200）在运行时被 `ws2812_uart.c` 覆写：**deinit/reinit、USART2SEL=PCLK1（80 MHz）、BaudRate=3809523、UE=0 时写 BRR=21（3.8095 MBd）**、TXINV、清 HDSEL、PA2 推挽，按 WS2812 时序发 1 灯 12 B（GRB）；**USART2 中断发送（prio1），不使用 DMA**（DMA1_Ch7 留给 I2C1_RX）。冷启动 NORM 和 LP 唤醒 NORM 都重配。硬件风险：5 V 灯 VIH≈3.5 V 高于 3.3 V 输出，需上板实测 |
| 9 | PA3 | `COMP2_INP` / `COMP_BTTN` | `SC_BTTN` | PACK_SC 分压，取自电池负极 BTT_N | 模拟输入；COMP2 同相输入。约 `2.50 V + 0.266 × V(BTT_N)`；`App_Init()` 启动比较器，250 Hz tick 采样 + 32 样本消抖 |
| 10 | PA4 | `COMP2_INM` / `COMP_PACK` | `SC_PACK` | PACK_SC 分压，取自输出负极 PACK_N_0V | 模拟输入；COMP2 反相输入。约 `2.50 V + 0.266 × V(PACK_N)`。DAC1_OUT1 为内部模式（`DAC_OUT1_Int`），不驱动 PA4、不接 COMP2（INM=IO4），且未启动 |
| 11 | PA5 | — | — | 未连接（原理图打 X） | — |
| 12 | PA6 | — | — | 未连接（原理图打 X） | — |
| 13 | PA7 | `TIM1_CH1N` / `BUZ_TIM1_CH1` | `BUZ_TIM1_CH1` | Q8 AO3400A 栅极 → BUZZER1（4 kHz、5 V）；D16 续流 | AF1 TIM1 互补通道 CH1N。IOC 的 PSC=0 / ARR=65535 只是占位；`buzzer.c` 按音调表改 ARR（2.0/2.5/3.0/4.0/5.0 kHz）、CCR=ARR/2，用 `HAL_TIMEx_PWMN_Start()` + MOE 启停；LP 前停 PWM 并把 PA7 拉低 |
| 14 | PB0 | `GPIO_Output` / `SUP_5V_EN` | `SUP_5V_EN` | U21 LMR54410 的 EN（pin 4） | 推挽输出，`MX_GPIO_Init` 后为低。低 = 5 V 关；高 = 5 V 开。5 V 负载：TJA1044 VCC、U20 RGB、蜂鸣器、U18 的 +5 V |
| 15 | PB1 | `GPIO_Output` / `BQ_BOOT` | `BQ_BOOT` | **V0.82**：Q4 AO3401A **P-MOS** 栅极（源极 = TS1 `TSEXT_H`，漏极 → R8 10 Ω → CN3 → NTC → R9 10 Ω → GND）+ D11 B5819WS（阳极 `BQ_BOOT`，阴极 `TSEXT_H`）；V0.80 的 AO3400A N-MOS、R10 100 kΩ 下拉、外部 TS1 上拉均已取消 | 推挽输出，`MX_GPIO_Init` 后为低。高 = D11 把 TS1 抬到约 3.0–3.3 V（SHIP→NORMAL 上升沿），同时 Q4 关断 → NTC 无偏置电流；低 = D11 隔离，Q4 自偏置导通 → TS1 内部 10 kΩ + NTC 测温。高电平只用于 boot 脉冲（10 ms）和 STOP1 睡眠，ADC/TEMP 使能前必须为低 |
| 16 | VSS | — | `REF_GND` | 数字地 | 与 EP(33)、BQ VSS 同网络 |
| 17 | VDD | — | `SUP_3V3D` | 3.3 V 数字电源 | 同 pin 1 |
| 18 | PA8 | `GPXTI8` / `BQ_ALT_EXTI8` | `BQ_ALT` | BQ76920 `ALERT`（pin 20） | 输入，CubeMX 生成为 **EXTI 事件模式、上升沿**（`GPIO_MODE_EVT_RISING`）：不产生中断、没有 EXTI 挂起位，**不能唤醒 WFI/STOP1**。每次轻量 LP boot 在 BQ prepare 清掉 CC_READY/XREADY 后按电平检查；为高则完整唤醒并归因为 BQ ALERT，最坏延迟一个 IWDG 周期。ALERT 为高有效输出（带弱下拉），是 SYS_STAT 所有位的 OR；对应状态位写 1 清除后 ALERT 才撤销 |
| 19 | PA9 | `I2C1_SCL` / `BQ_IIC1_SCL` | `BQ_SCL` | RN4 22 Ω → BQ76920 SCL（pin 5） | AF4 开漏；固件在 `HAL_I2C_Init` **之前**写 `hi2c1.Init.Timing=0x1424A4FF`（PRESC 1 / SCLDEL 2 / SDADEL 4 / SCLH 164 / SCLL 255 → **95 kHz**，tHIGH=4.125 µs）；HAL 会清掉保留位，硬件 TIMINGR 读回 `0x1024A4FF` 属正常。IOC 生成的 ~103.6 kHz / tHIGH 3.93 µs 不满足 BQ 的 tHIGH≥4.0 µs。MSP 为 `GPIO_PULLUP`（内部上拉约 40 kΩ），**外部 I2C 上拉已确认存在**（见第 6 节）。I2C1_TX 用 DMA1_Ch6（生成句柄 `hdma_i2c1_tx`） |
| 20 | PA10 | `I2C1_SDA` / `BQ_IIC1_SDA` | `BQ_SDA` | RN4 22 Ω → BQ76920 SDA（pin 4） | AF4 开漏；同上。I2C1_RX 用生成的 **DMA1_Ch7**（`hdma_i2c1_rx`，Req3）；全部 DMA 只用 DMA1 |
| 21 | PA11 | `CAN1_RX` | `CAN1_RX` | RN4 22 Ω → TJA1044 RXD（pin 4） | AF9；500 kbit/s（App 在 80 MHz 下 Prescaler 10、BS1=13TQ、BS2=2TQ，采样点 87.5%；CubeMX 16 MHz 下同组参数为 100 kbit/s 中间态） |
| 22 | PA12 | `CAN1_TX` | `CAN1_TX` | RN4 22 Ω → TJA1044 TXD（pin 1） | AF9；TJA1044 VIO=3.3 V、VCC=5 V（需 PB0 高）、STB 接 GND（正常模式） |
| 23 | PA13 | `SYS_JTMS-SWDIO` | `SWDIO` | CN5 `TC-225-4PWT` SWD 口 | SWDIO；调试/下载，勿复用 |
| 24 | PA14 | `SYS_JTCK-SWCLK` | `SWCLK` | CN5 SWD 口 | SWCLK |
| 25 | PA15 | — | — | 未连接（原理图打 X） | — |
| 26 | PB3 | `GPIO_Output` / `IND_ROHT` | `IND_ROHT` | R11 510 Ω → LED1 → REF_GND | 推挽输出，`MX_GPIO_Init` 后为低。**高 = 点亮**（高有效）；由 `led_status.c` 驱动：NORM 常灭、故障时 5 Hz 快闪、LP 灭 |
| 27 | PB4 | `GPIO_Output` / `IND_NORM` | `IND_NORM` | R13 510 Ω → LED2 → REF_GND | 推挽输出，`MX_GPIO_Init` 后为低。高 = 点亮；`led_status.c`：NORM 常亮（调试期兼作心跳）、LP 平时灭；复位式 LP 每次 IWDG 轻量 boot 由 `lp_cycle.c` 打 `LP_HEARTBEAT_MS`（默认 10 ms）高脉冲，作为“IWDG 周期还活着”的心跳（生产测电流可置 0） |
| 28 | PB5 | `GPIO_Input` / `WAKE_EXTI5` | `WAKE_EXTI5` | SW1 B3F-3152 到 REF_GND；**PB5 外部上拉已确认存在**（2026-11-11） | `.ioc` 为 `GPIO_Input` + `GPIO_PULLUP`，生成的 `MX_GPIO_Init` 只配置电平/上拉；**EXTI5 下降沿由 `bsp/button.c` 的 `Button_WakeInit()` 在轻量 LP boot 中独占配置**（SYSCFG PB、FTSR、IMR、EXTI9_5 NVIC prio0）。NORM 用 4 ms 轮询；LP 用 EXTI5 唤醒。`EXTI9_5_IRQHandler`/`HAL_GPIO_EXTI_Callback` 的唯一 owner 是 `bsp/button.c`，只置 `exti_flag`。SMBA 实测时 PB5 临时切 AF4，EXTI5 保留为回退 |
| 29 | PB6 | `USART1_TX` | `UART1_TX` | U18 `WAFFER-GH1.25-4PWB`（+5 V/GND/RX/TX）；22 Ω + 100 pF EMC | AF7；`app_log.c` 覆写 BRR=694（80 MHz 下 115200 8N1），TX 走 DMA1_Ch4（`hdma_log_usart1_tx`）；调试/上位机通道，另承载 1 Hz `D,V,I,T,SOC,SOH,Q,R0` SOC 遥测（`DOCS/SOC_TELEMETRY.md`） |
| 30 | PB7 | `USART1_RX` | `UART1_RX` | U18；22 Ω + 100 pF EMC | AF7，115200 8N1；当前遥测只发不收，RX 未使用 |
| 31 | PH3-BOOT0 | — | `BOOT0` | R15 10 kΩ 到 REF_GND | 从 Flash 启动；无 BOOT 按键 |
| 32 | VSS | — | `REF_GND` | 数字地 | 同 pin 16 |
| 33 | EP | — | `REF_GND` | 裸露焊盘 | 必须焊到地平面（电气 + 散热） |

## 2. 未使用/保留的引脚

- **PA5、PA6、PA15**：原理图打 X，NC。
- **PC14/PC15**：32.768 kHz 晶振已装（X1 + 5 pF），但当前板 LSE 不起振。默认 `LP_RTC_USE_LSE=0` 时 RTC 走 LSI、不启动 LSE；`=1` 时才尝试 LSE，失败回退 LSI 但禁用 LP。无 RTC WUT。
- **DAC1**：CubeMX 配置了 CH1 为内部模式（`DAC_OUT1_Int`，`DAC_ConnectOnChipPeripheral=ENABLE`，不占引脚），
  代码 `MX_DAC1_Init()` 只初始化、从未 `HAL_DAC_Start()`；COMP2 的反相输入选的是 PA4（`COMP_INPUT_MINUS_IO4`），
  不是 DAC，因此 DAC 当前完全不参与比较器，也不影响 PA4。

## 3. 比较器（COMP2）与充放电判定

### 3.1 硬件通路

```
电池负极 BTT_N ──[ R2‖R26 = 3mΩ‖3mΩ = 1.5mΩ 分流 ]──[ Q2/Q3 SP40N01AAGTO 背靠背 ]── 输出负极 PACK_N_0V
        │                                                    ↑
        └── BQ_SRP (经 R6 100Ω)                              └── BQ_SRN (经 R7 100Ω) —— BQ76920 测分流电阻电压
```

PACK_SC 前置电路（左右两路完全对称）：

```
SUP_3V3D ── R17/R21 330k ──┬── SC_PACK / SC_BTTN ──→ PA4(COMP2_INM) / PA3(COMP2_INP)
                           │
                           ├── C17/C18 100nF ── REF_GND
                           │
                  Q6/Q7 AO3401A (P-MOS，源极在 SC 节点，栅极 = CHGSC_DIS)
                           │
                     R19/R22 910k
                           │
                     D4 / D5 (1N5819WS)
                           │
              PACK_N_0V (左) / BTT_N (右)
```

- Q6/Q7 的栅极由 **`CHGSC_DIS`** 驱动，而 `CHGSC_DIS` 与 PA1 的 `HSE_DIS` 在原理图上是**同一网络**（PA1 引脚处有连接点）。
  - PA1 = 低（`MX_GPIO_Init` 后）：Q6/Q7 导通，`SC_PACK` / `SC_BTTN` 有效。
  - PA1 = 高：Q6/Q7 关闭，两个 SC 节点被 330 kΩ 拉到约 3.3 V，比较器输入失效。
- 栅极还有 R20/R23 4.7 kΩ 上拉、D6/D7 到 REF_GND 的钳位；D4/D5 用来承受负极轨相对 REF_GND 的负压。
- 注意：**比较器输入是差分结构**，判据只取决于 `V(BTT_N) − V(PACK_N)`；REF_GND 的实际接点不影响“充电/放电”的符号，
  只影响共模点。BQ 数据手册明确要求 VSS 接分流电阻靠 SRP 的电池负极侧，本板 REF_GND = BQ VSS = MCU 地，
  因此共模在 2.5 V 附近，处于 COMP2 的 0…VDDA 范围内。

### 3.2 传递函数

设 `Vf` 为 1N5819WS 在约 2.4 µA 下的正向压降（约 0.2–0.3 V），则

```
V(SC) ≈ VDD3 − (VDD3 − V(neg) − Vf) × 330k/(330k+910k)
      ≈ 2.48…2.50 V + 0.266 × V(neg)
```

其中 `V(neg)` 是相应负极轨相对 REF_GND 的电压（BTT_N 或 PACK_N_0V）。因为：

```
V(SC_BTTN) − V(SC_PACK) = 0.266 × [ V(BTT_N) − V(PACK_N_0V) ]
```

- 斜率 = 330/(330+910) = **0.2661**。
- 直流共模 ≈ **2.48–2.50 V**。
- 滤波时间常数：节点看到的等效电阻 ≈ 330k‖(910k + 二极管) ≈ **242 kΩ**，C = 100 nF，
  因此 **τ ≈ 24 ms**（约 5τ ≈ 120 ms 才稳定到 1%）。这是“充放电状态”级别的慢信号，不能当快速过流保护。
- 比较器看到的差模信号 = `0.266 × I × (R分流 + Rds(on)Q2/Q3)`。
  10 A 时约几十 mV；1 A 时只有几 mV，**100 mA 时约 0.3 mV**，接近/低于 COMP2 的输入失调与噪声。
  **精确电流/荷电状态请用 BQ76920 的 SRP/SRN 库仑计读数，COMP2 只做粗方向判定。**
- 因此 `ChargePolicy` 在 CHARGE 中用充电电流兜底：`charge_current_ma >30 mA` 时即使 COMP2 为低也保持充电器存在；`<20 mA` 释放；20–30 mA 回差。接近充满（显示 SOC>90 且 −20 mA < 充电电流 < 220 mA）时只开 CHG、关 DSG，让 DSG 体二极管提供额外压降，COMP2 重新可判充电器；电流 >320 mA 或 SOC<85% 退出该子模式。

### 3.3 极性（结论）

| 工况 | 负极通路电流方向 | 电压关系 | COMP2 输出 |
| --- | --- | --- | --- |
| **充电** | BTT_N → 分流电阻 → Q2/Q3 → PACK_N_0V | `V(BTT_N) > V(PACK_N)` | **高（1）** |
| **放电** | PACK_N_0V → Q2/Q3 → 分流电阻 → BTT_N | `V(BTT_N) < V(PACK_N)` | **低（0）** |
| 静置 / 零电流 | 无 | 两者近似相等 | 不确定（无迟滞，会抖） |

推导：充电时充电器把电流灌入电池正极，回路由电池负极 BTT_N 流出，经分流电阻和 FET 到输出负极 PACK_N_0V；
电流从高电位流向低电位，所以 `BTT_N` 电位高于 `PACK_N`。`SC_BTTN` 接同相端、`SC_PACK` 接反相端，
故 `COMP2 = 高`。放电时方向相反，`COMP2 = 低`。

### 3.4 软件使用要点

1. **必须启动**：`MX_COMP2_Init()` 只做 `HAL_COMP_Init(&hcomp2)`；`App_Init()` 末尾补了
   `HAL_COMP_Start(&hcomp2)`，完整 boot（含 LP 唤醒复位）都会重启它；轻量 LP boot 的充电检查临时启动后立即停止。删除这一步会让
   `HAL_COMP_GetOutputLevel()` 永远读到无效/0。
2. **读数**：`HAL_COMP_GetOutputLevel(&hcomp2)`（内部读 `COMP_CSR_VALUE`，bit 30）。
   COMP2 没有输出引脚、没有 TIM 触发、没有 EXTI；L0 在 250 Hz TIM2 tick 中轮询。
3. **消抖**：无迟滞 + 24 ms 模拟滤波，软件连续 32 次（250 Hz 下约 128 ms ≈ 5τ）一致才提交方向；
   电流接近 0 时保持上一个稳定状态（状态机用 BQ 新鲜度区分 standby）。
4. **PA1 运行中必须为低、LP 中为高**：`HSE_DIS/CHGSC_DIS` 为高会关掉 PACK_SC 前置，两个 SC 节点被拉到约 3.3 V，
   比较器结果无意义；同时 Q5 关停 12 MHz HSE。轻量 LP boot 在 STOP1 前拉高 PA1；唤醒走复位，完整 boot 由 `PowerMode_ClkSwitchToHsePll()` 重新拉低再切 HSE/PLL。充电检查窗口会短暂拉低 PA1，检查完立即恢复高。
5. **BQ 电流符号**：SRP 靠电池负极/VSS 侧、SRN 靠 FET/PACK 侧；引脚电压关系是**充电时 `SRP > SRN`、放电时 `SRN > SRP`**（这不等于 CC 寄存器符号）。TI bq769x0 AFE FAQ / bq78350 对 CC 的约定是 `VSR = V(SRP) − V(SRN)`，**充电为正、放电为负**；即 **COMP2 高（充电）↔ CC 为正**。固件把符号集中在 `board.h` 的 `BQ_CC_DISCHARGE_SIGN`（默认 -1；若上板实测放电为正则改 +1），`soc_est` 和 `protection` 都从它派生。首次联动必须用已知充电/放电方向实测确认后再依赖 OCP 门槛；TI E2E 有极性反转个例，`s_protection.sign_mismatch_streak` 会与 COMP2 交叉检查。
6. **DAC1 是内部模式**：`DAC_OUT1_Int`，没有外部引脚，也不在 COMP2 的 INM 路径（INM = IO4），启动它不会影响 PA4；
   但不要改成外部引脚输出或把 COMP2_INM 改为 DAC——那会覆盖 `SC_PACK`。保持现状或关闭即可。
7. **PA8 ALERT 唤醒**：轻量 LP boot 先清 `CC_READY/XREADY/OVRD_ALERT`，只有 SYS_STAT 的 OV/UV/SCD/OCD/XREADY 才作为唤醒；仅 PA8 为高（例如只剩 CC_READY/OVRD_ALERT）不再唤醒。`OVRD_ALERT` 是 ALERT 引脚被外部强制拉高的锁存，BQ 会同时把 CHG/DSG 驱动清 0，因此正常 500 ms run script 也清它；若它反复出现，需按上表给 ALERT 加下拉/滤波并检查毛刺。

## 4. BQ76920 引脚/网络对照（U1，BQ7692003PWR）

器件变体（数据手册 Device Comparison Table）：

- **BQ7692003PWR：3–5 节，I2C 7 位地址 0x08（HAL 用 0x10），LDO = 3.3 V，CRC = Yes。**
- **V0.82 已把 3S 连接固化到 PCB**（与 V0.80 飞线结果相同）：VC0=0 V、VC1=4 V、VC2=VC3=VC4=8 V（短接）、VC5=12 V，CELL3 使用 VC5–VC4。软件固定读 VC1/VC2/VC5，`BQ_REG_CELL3=BQ_REG_VC5` 不变。
- CRC 使能意味着 I2C 读写每个字节后要跟 CRC-8；不能按普通无 CRC 器件访问。

### 3S 接法（BQ76920 Table 9-2，飞线后）

| Cell | 输入对 | 飞线后 |
| --- | --- | --- |
| CELL1 | VC1–VC0 | 正确 |
| CELL2 | VC2–VC1 | 正确 |
| CELL3 | **VC5–VC4** | R29/C6 移到 VC5，VC5 = `BTT_3P_12V` |
| 未用 | **VC4–VC3、VC3–VC2 short** | VC2/VC3/VC4 一起接到 `BTT_2P_8V` |

飞线前“第 3 节开机 6 V 后缓慢下降、BAT 不等于三节之和”的根因是 VC3/VC4/VC5 不在 3S 正确电位，BAT 寄存器还会计入悬空通道；**VC3–VC4 互短后若悬空仍会出错**，必须和 VC2 一起接 `BTT_2P_8V`（第 3 节负端）。飞线后已实测三节与包压正常。

### 保护/告警阈值（固件配置）

配置脚本完成后由 `Bq_ApplyProtectionConfig()` 写入并逐项回读；失败按配置重试处理（3 次后 sticky `FAULT_BQ_COMM`）。OV/UV 只在 NORM 的 `ADC_EN=1` 时有效，LP 关闭 ADC 后 OV/UV 暂停，SCD/OCD 仍工作。

| 项目 | 阈值 | 寄存器值 | 说明 |
| --- | --- | --- | --- |
| OV | 4.25 V/cell（NMC），delay 1 s | `PROTECT3=0x40`，`OV_TRIP` 动态计算 | 充电上限 4.20 V，留 50 mV 防 CV 末端误触发；数据手册范围 3.15–4.7 V |
| UV | 2.80 V/cell（NMC），delay 4 s | `PROTECT3=0x40`，`UV_TRIP` 动态计算 | 硬件最后保护；软件在有效帧参考节 <2.8 V 时立即只关 DSG，3.0 V/2 帧恢复；正常参考节为三节最低值，VC5/BAT 异常时仅为 VC2；UV-only 时固件允许 CHG；短接未用 VC 通道低于 UVMINQUAL，UV 自动忽略 |
| OCD | 56 mV（1.5 mΩ → 37.3 A），320 ms | `PROTECT2=0x57` | **仅放电方向**；高于 30 A 正常放电，硬件后备 |
| SCD | 67 mV（1.5 mΩ → 44.7 A），100 µs | `PROTECT1=0x89` | RSNS=1，放电硬件短路保护 |

BQ76920 **没有充电过流硬件保护，也没有可编程温度/die 保护阈值**。软件 OCP 由 `protection.c` 执行：**方向用 COMP2、幅值用 CC**（CC 极性不影响归类），充电 **5.5 A/1 s**、放电 **33 A/500 ms**，至少 2 个新发布帧确认后锁存、双 FET 关；充电 OCP 清除要求充电器移除，放电 OCP 要求负载断开；`Protection_RequestLatchClear()` 只在 FET 全关、`abs(I) ≤ 500 mA` 连续 2 s 后执行。充电硬件后备仍依赖充电器限流和保险丝。包温度门控由 MCU 读取 NTC 执行：**4.0–54.0 °C 允许，2 °C 回差/2 s 去抖，充放电都收紧**；`PROT_TEMP_ENABLE=1`，TS1 转换有效才放行，转换模型仍建议现场复核。

软件低压分级（2026-11-12）：参考节 `<2.8 V` 立即只关 DSG、允许 CHG，`>=3.0 V` 连续 2 帧恢复；BQ UV-only 也允许 CHG 恢复。参考节<3.1 V 或 SOC<10% 连续 2 帧进入低电充电状态，默认 CHG-only 且不要求先见充电器；低电状态内 >200 mA/2 帧且≥2.8 V 才开 DSG，<120 mA 或电流无效立即关闭，2.8 V 以下绝不开放 DSG；3.1 V+SOC≥10%/2 帧退出。正常参考节为三节最低值；`log_cell3_valid==0 || log_pack_valid==0` 时保护/SOC/遥测只使用实测 VC2。MCU 复位不恢复旧 CUTOFF_LATCH；低电状态无充电器可自动 LP、按钮唤醒红灯 5 Hz。充满只是 4.15 V/98% + −20..75 mA/30 s 的白灯提示，不关 CHG；BQ OV 仍是最终硬件保护。

TS1 上拉模型：BQ 在 `TEMP_SEL=1` 时内部有工厂修正的 10 kΩ 到约 3.3 V。**V0.82 取消了外部 10 kΩ 到 5 V**，所以只有内部上拉：25 °C（NTC=10 kΩ）节点约 1.65 V、`ts1_raw` ≈4300。`SOC_EST_TS1_PULL_MV/OHM` = `3300/10000`（戴维南）。PB1 高时 D11 会改写 TS1 电平并断开 NTC，**不能测温**。当前 `PROT_TEMP_ENABLE=1`，4.0–54.0 °C 门控已生效；注意 Q4 自偏置 Vgs 只有 −V(TS1)，54 °C 时约 0.79 V，已接近 AO3401A 阈值（典型 −0.9 V），热端读数可能饱和——必须用 40/50/54/60 °C 定点电阻复核 54 °C 门控是否真的会触发（V0.80 组合：仅外部 5000/10000、内外并联 4150/5000，仅作历史参考）。

`OV_TRIP/UV_TRIP` 按读回的 `ADCGAIN`（µV/LSB）和 `ADCOFFSET`（mV）反算：
`FULL=((V_mV−offset)×1000)/(365+gain)`，取 `FULL>>4` 的低 8 位；OV 全码高 2 位固定 `10`、低 4 位 `1000`，UV 固定 `01`/`0000`。

### L1 充放电 FET 策略

- `COMP2` 充电方向稳定为高，或 CHARGE 中充电电流 >30 mA：`ChargePolicy_Task()` 进入/保持 CHARGE，正常请求 `SYS_CTRL2=0x43`（CC + CHG + DSG）。
- 近满体二极管子模式（显示 SOC>90 且 −20 mA < 充电电流 < 220 mA）：请求 `SYS_CTRL2=0x41`（CC + CHG，DSG 关），利用 DSG 体二极管压降 + COMP2 判充电器；电流 >320 mA 或 SOC<85% 恢复 `0x43`。
- 无充电器时，`GESTURE_PAIR_HOLD3` 切换 DISCHARGE/IDLE；DISCHARGE 同样双管全开，IDLE 请求 `SYS_CTRL2=0x40`（双管关）。
- 充电器优先：DISCHARGE 中插入充电器转 CHARGE，并清放电 latch；拔出后回 IDLE，不自动恢复放电。
- 关键故障强制双管关；LP 进入前 `BQ_PrepareForLpMask()` 把请求影子同步为 LP mask（默认 0），避免唤醒后重放旧请求。
- 调试器 CAL 模式：`s_policy.cal_fet_mask` 指定 0x00..0x03，`s_policy.cal_mode=1` 进入；用于充放电/OCV/SOC 标定，自动 LP 关闭，BQ 硬件保护仍有效。

| BQ 引脚 | 名称 | 原理图网络 | 连接 / 功能 |
| --- | --- | --- | --- |
| 1 | DSG | `BQ_DSG` | 放电 FET 驱动，进 PACK_SWITCH 的 Q1/Q2/Q3 驱动网络 |
| 2 | CHG | `BQ_CHG` | 充电 FET 驱动 |
| 3 | VSS | `REF_GND` | IC 地；按 TI 要求接分流电阻靠 SRP 的电池负极侧 |
| 4 | SDA | `BQ_SDA` | 经 RN4 22 Ω → MCU PA10（I2C1_SDA） |
| 5 | SCL | `BQ_SCL` | 经 RN4 22 Ω → MCU PA9（I2C1_SCL） |
| 6 | TS1 | `TSEXT_H` | 外部 NTC（CN3）+ R8/R9 10 Ω + C13 10 nF；同时是 SHIP→NORMAL 的 boot 检测脚。**V0.82**：Q4 AO3401A P-MOS 高边开关（源极 = TS1，栅极 = PB1，漏极 → R8 → NTC）+ D11 B5819WS（阳极 PB1，阴极 TS1）；PB1 高 → TS1 被抬到 >1 V（boot）且 NTC 断开，PB1 低 → Q4 导通，仅靠内部 10 kΩ + NTC 测温，**无需外部上拉**（见 §4 末） |
| 7 | CAP1 | — | 内部 3.3 V LDO 电容到 VSS（BMS 块去耦网络，具体电容见原理图） |
| 8 | REGOUT | — | 外部 LDO 输出（003 变体 3.3 V，boot 后才有输出）；可作为 I2C 上拉电源（不建议在 SHIP 时依赖它） |
| 9 | REGSRC | `VBAT_12V`（应为） | 外部 LDO 输入；**V0.80 原理图只接了 C4 1 µF，未接 VBAT_12V**，必须飞线到 VBAT_12V（BAT/pin 10 节点），否则 REGOUT 不输出、CHG/DSG 栅极驱动无电源 |
| 10 | BAT | `VBAT_12V` | 电池组最高端 |
| 11 | NC | — | 未连接 |
| 12 | VC5 | `BQ_VC5`（V0.80 飞线，V0.82 已固化） | **3S 第 3 节正端**：R29 100 Ω / C6 100 nF 接 `BTT_3P_12V` |
| 13 | VC4 | 与 VC2/VC3 短接（V0.80 飞线，V0.82 已固化） | 一起短接到 `BTT_2P_8V` |
| 14 | VC3 | 与 VC2/VC4 短接（V0.80 飞线，V0.82 已固化） | 一起短接到 `BTT_2P_8V`；不再接第 3 节 |
| 15 | VC2 | `BQ_VC2` | R30 100 Ω / C7 100 nF → `BTT_2P_8V`；3S 时与 VC3/VC4 短接 |
| 16 | VC1 | `BQ_VC1` | R31 100 Ω / C8 100 nF → `BTT_1P_4V` |
| 17 | VC0 | `BQ_VC0` | R32 100 Ω / C9 100 nF → `BTT_0P_0V`（第 1 节负端） |
| 18 | SRP | `BQ_SRP` | R6 100 Ω → BTT_N 侧（靠近 VSS）的分流电阻端；数据手册定义为“负电流检测” |
| 19 | SRN | `BQ_SRN` | R7 100 Ω → 分流电阻的 FET/PACK 侧；数据手册定义为“正电流检测” |
| 20 | ALERT | `BQ_ALT` | → MCU PA8；高有效输出（带弱下拉），是 SYS_STAT 所有位的 OR；对应状态位写 1 清除后 ALERT 才撤销；数据手册也把它作 override 输入。**OVRD_ALERT(bit4) 不是保护故障，但会把 CHG/DSG 驱动强制为 0**；固件用 0xB0 清 `CC_READY/XREADY/OVRD_ALERT`，LP 只对 OV/UV/SCD/OCD/XREADY 唤醒。V0.80 只有 BQ 内部弱下拉（0.8–8 MΩ），建议在 ALERT 到 VSS 加 500 kΩ–1 MΩ + 约 470 pF（TI 建议），不要加上拉，否则一次毛刺会置 OVRD_ALERT 并跨 MCU 复位锁存 |

BQ 在 **POR 后总是进入 SHIP 模式**；退出 SHIP 需要 TS1 出现**上升沿**并越过 VBOOT（>1.0 V 才保证，
0.3–1.0 V 不确定，<0.3 V 不 boot）。BQ 内部 10 kΩ TS1 上拉只在 NORMAL/TEMP_SEL=1 测温时有效，
**SHIP 下不工作**。**V0.82**：PB1 高 → D11 把 TS1 抬到约 3.0–3.3 V（这就是 boot 上升沿），同时 Q4
栅极被拉高、源极为 TS1 → Vgs ≥ 0 → Q4 关断，NTC 无电流；PB1 低 → D11 反偏，Q4 自偏置导通，
TS1 由内部 10 kΩ + NTC 分压测温。推荐时序：PB1 低（确定电平）→ BQ NACK 时 PB1 高
（`BQ_BOOT_PULSE_MS`=10 ms；手册只保证 >2 ms 才 boot）→ 等 ≥20 ms（≥tBOOTREADY 10 ms）再访问 I2C；
首次电芯电压数据约需 250 ms，温度寄存器 2 s 一轮。boot 完成后 PB1 必须保持低，否则无法测温。
**不变量：PB1 高时禁止 ADC/TEMP 测量**（TS1≈3.3 V 会换算成约 −19 °C，触发 4 °C 低温禁充禁放）。
REGSRC 必须接 VBAT_12V（V0.80 漏接，V0.82 已改），否则 REGOUT 与 CHG/DSG 栅极驱动都没有电源。

## 5. 电源域与上电默认

| 电源轨 | 来源 | 默认状态 | 负载 |
| --- | --- | --- | --- |
| `VBAT_12V` | 3S 电池 `BTT_3P_12V` 经 R1 100 Ω + TVS/滤波 | 接电池即有 | BQ 的 BAT/REGSRC；U21 5 V buck；U22 3.3 V LDO |
| `SUP_3V3D` | U22 HT7533（从 VBAT_12V） | **常开**（无使能） | MCU VDD/VDDA、BQ I2C 外部上拉、LED、PACK_SC 分压、SWD |
| `SUP_5VD` | U21 LMR54410（从 VBAT_12V），EN = PB0 | **默认关**（`MX_GPIO_Init` 后 PB0 = 低） | TJA1044 VCC、U20 RGB LED、BUZZER1、U18 的 +5 V |
| `REF_GND` | 控制地 | — | MCU VSS/EP、BQ VSS、所有去耦/按键/LED/比较器钳位 |

上电默认（`MX_GPIO_Init` 之后、应用代码之前）：

- PA1 = 低 → OSC1 12 MHz 工作，PACK_SC 前置使能。
- PB0 = 低 → **5 V 关**；CAN 收发器、RGB 灯、蜂鸣器、UART 连接器 +5 V 都不可用。
- PB1 = 低 → 测温态（V0.82：Q4 导通，TS1 由内部 10 kΩ + NTC 分压）；BQ 在 SHIP 时内部偏置不工作，TS1≈0 V，必须靠固件 PB1 高脉冲 boot。
- PB3/PB4 = 低 → LED1/LED2 灭（高有效）。
- COMP2 未启动；DAC1 未启动；TIM1 未启动；TIM2 已初始化但未启动；I2C/CAN/USART 外设已初始化；
  PB5 为 `GPIO_Input`，外部上拉已确认存在；EXTI5/NVIC 由轻量 LP boot 的 `Button_WakeInit()` 配置。

`App_Init()` 之后（NORM）：

- 时钟 HSI16 → HSE bypass + PLL 80 MHz（失败重试 3 次 → `FAULT_CLK` 降级）；TIM2 覆写为 250 Hz 并启动。
- PB0 = 高（5 V 开，20 ms 软启动余量）；PB1 先 10 ms 高脉冲（V0.82：D11 抬高 TS1，强制 BQ 退出 SHIP）后保持低（测温态）。
- BQ 走 I2C1（95 kHz、CRC、DMA）配置；COMP2 启动；TIM1 由蜂鸣器模块按需启停；PB3/PB4 由灯效驱动。
- 轻量 LP boot 中：PA1 = 高、PB0 = 低、PB1 在嗅探/监测期间保持低（测温态）、HSE/PLL 关，最后 **PB1 拉高**再进 STOP1（V0.82：Q4 关断切断 NTC 偏置；SYSCLK 停止，退出时钟 `STOPWUCK=1`=HSI16），TIM2/I2C/USART/DMA 不运行；RTC 常开只作 epoch，IWDG/LSI 负责周期复位，PB5 EXTI5 是唯一生产唤醒中断（PA8 只按电平检查）。真实唤醒写 WAKE 令牌并软件复位到完整 `App_Init()`。

硬件复位期间（`MX_GPIO_Init` 之前）：PA1 为高阻，R16 4k7 把 `HSE_DIS` 拉高、Q5 关；但
`SystemClock_Config()` 现在只启动 HSI16，HSE 的使能由 App 在 PA1 已驱动为低之后执行，因此
OSC1 的 tri-state 默认电平不再影响能否开机。上板仍应确认 PA0 上 12 MHz 波形存在。

推荐的 bring-up 顺序（按需）：

1. 上电观察：PB4 灯亮（NORM）、USART1 115200 收到 `[BOOT]` 日志；示波器测 PA0 12 MHz。
2. 读 BQ：I2C 95 kHz、tHIGH≥4.0 µs；外部上拉已确认存在；若边沿/速率不足再检查 4.7–10 kΩ 上拉。
   若 BQ 不响应，固件自动发 10 ms PB1 高脉冲（D11 抬高 TS1）后等 ≥20 ms。
3. COMP2 已在 `App_Init()` 启动；用已知充/放电方向核对高/低与 BQ CC 符号。
4. 蜂鸣器/WS2812 由 App 驱动，需要时按状态/自检结果验证（WS2812 注意 5 V VIH 风险）。

## 6. 核对清单（按优先级）

1. **COMP2 已在 `App_Init()` 启动**（`HAL_COMP_Start`）：若被人为删除或 LP 唤醒后未重建，
   PA3/PA4 的采样结果无效；自检用 `HAL_COMP_GetState()==HAL_COMP_STATE_BUSY` 检查。
2. **I2C 上拉/时序**：PA9/PA10 经 RN4 22 Ω 到 BQ，MSP 为 `GPIO_PULLUP`（内部上拉约 40 kΩ），
   外部上拉已确认存在（2026-11-11）；仍按 **CRC=Yes** 的格式访问
   （地址 0x08）。固件在 `HAL_I2C_Init` **之前**写 `hi2c1.Init.Timing=0x1424A4FF`（95 kHz、tHIGH 4.125 µs）；
   HAL 会清掉保留位，硬件读回 `0x1024A4FF` 是正常的。I2C1_RX 使用生成的 DMA1_Ch7/Req3。
3. **5 V 默认关**：不先拉高 PB0，CAN（TJA1044 VCC）、RGB 灯、蜂鸣器、UART 连接器 +5 V 都不会工作。
4. **PA1 双功能**：`HSE_DIS` 与 `CHGSC_DIS` 同一网络；PA1 高会关 PACK_SC，且设计意图是停 HSE
   （实际是否停振取决于 OSC1 的 tri-state 默认电平；若 HSE 是 PLL 源，停振会失锁）。不要把 PA1 当普通 GPIO
   在运行中翻转。硬件复位期间 PA1 高阻、R16 4k7 上拉使 HSE_DIS 为高；`SystemClock_Config()` 在
   `MX_GPIO_Init()` 之前运行，HSE bypass 能否起振取决于 OSC1 的 tri-state 默认电平——上电前必须确认。
5. **BQ boot**：POR 后必在 SHIP；TS1 需要**上升沿**越过 VBOOT（>1.0 V 保证，0.3–1.0 V 不确定）。
   BQ 内部 10 kΩ TS1 上拉在 SHIP 下不工作。**V0.82** 用 PB1 高经 D11 把 TS1 抬到约 3.0–3.3 V 产生
   上升沿（`BQ_BOOT_PULSE_MS`=10 ms；手册只保证 >2 ms 才 boot），boot 后等 ≥20 ms、首次电芯数据
   约 250 ms、温度 2 s 一轮；boot 完成后 PB1 保持低，否则 Q4 关断、无法测温。TS1 绝对最大 3.6 V，
   PB1 是 3.3 V 逻辑，不能改成 5 V 驱动。
6. **EXTI 分工**：PA8（BQ ALERT）是**事件模式**（上升沿），不产生中断、没有挂起位，**不能唤醒 WFI/STOP1**，只在每次轻量 LP boot 按电平检查；PB5（WAKE）是**下降沿中断**，由 `Button_WakeInit()` 在轻量 LP boot 配置 EXTI5/NVIC。EXTI9_5 的 `EXTI9_5_IRQHandler` 只派发 PB5；`HAL_GPIO_EXTI_Callback` 的唯一 owner 是 `App/bsp/button.c`，只置标志。不要把 PA8 改回中断模式（会引入未消费的中断/挂起位）。
7. **USART2 与 RGB 灯**：用户已确认 U20 为 WS2812 类。`ws2812_uart.c` 在运行时 deinit/reinit USART2：
   USART2SEL=PCLK1、BaudRate=3809523、UE=0 时写 BRR=21（3.8095 MBd）、TXINV、推挽；冷启动 NORM 和
   LP 唤醒 NORM 都重配。RGB 帧用 **USART2 中断发送**（prio1，不使用 DMA；DMA1_Ch7 留给 I2C1_RX），
   不再使用 IOC 的 115200/开漏配置。硬件风险仍在：5 V 灯的 VIH≈3.5 V 高于 3.3 V 输出，若点不亮/闪烁，
   记录并降级用 PB3/PB4 指示。
8. **TIM1 蜂鸣器**：PA7 是 TIM1_CH1N（互补输出）。`buzzer.c` 按音调表写 ARR/CCR 并用
   `HAL_TIMEx_PWMN_Start()` + MOE 启停；IOC 的 ARR=65535 只是占位。LP 前停 PWM 并把 PA7 拉低。
9. **CAN 终端**：TJA1044 的 STB 接 GND（正常模式），板上只看到共模电感 L13、TVS D3，**未见 120 Ω 终端电阻**；
   确认整车线束两端终端由其他节点提供，否则通信反射/误码。
10. **LSE/RTC**：32.768 kHz 晶振已装但当前板 LSE 不起振。`.ioc` 显式选 RTC=LSI；生成的 `HAL_RTC_MspInit` 中 RTC 选择行由 `RtcTime_MspClockSource()` 按 `LP_RTC_USE_LSE` 决定（CubeMX 重新生成后必须重打这一行，并保持 `SystemClock_Config()` HSI-only）。默认 LSI 模式不启动 LSE；LSE 模式失败回退 LSI 但禁用 LP。RTC 只作绝对时间，30 min 监测由 IWDG 复位后的轻量 boot 完成。
11. **Flash 容量**：链接脚本的应用区已改为 **96 K**（实际 STM32L432KBU6 为 128 K，页 48–63 保留给 NVM/黑匣子）；**CubeMX 重生成会恢复成 256 K，必须手动改回**，
    否则大镜像会链接通过但烧录失败。应用区限制为 96K（`_image_end <= 0x08018000`）；页 48–49 为 SOC/SOH NVM、页 50–51 为 L1 StateStore，黑匣子占用 `0x0801A000–0x0801FFFF`。
12. **DAC1**：当前为内部模式（`DAC_OUT1_Int`），不占 PA4、不接 COMP2（INM=IO4）；不要改成外部引脚输出
    或把 COMP2_INM 改为 DAC，否则会干扰 `SC_PACK`。
13. **LED 极性**：PB3/PB4 经 510 Ω 驱动 LED 阳极，LED 阴极到 REF_GND → **高电平点亮**；`MX_GPIO_Init` 后为低 = 灭。
14. **比较器精度**：无迟滞、模拟 τ≈24 ms、差模仅 0.266×，1 A 级别接近失调；
    精确电流/充放电判据优先用 BQ 的 SRP/SRN 库仑计，COMP2 只作粗方向/冗余判断。
15. **LP 唤醒路径**：复位式 LP 的轻量 boot 先用 `BQ_LpBootPrepare()` 写 `SYS_CTRL1=0x00`（关 ADC/TEMP）、清 CC_READY/XREADY，再按电平检查 PA8；然后关 5 V、抬 PA1、关 PLL/HSE，配置校准后的 IWDG timeout 并进 STOP1。IWDG 超时复位是周期 tick；PB5 EXTI5 是生产唤醒；充电器由 COMP2 电平检查；监测失败完整唤醒。调试 LP 时须断开调试器，否则 STOP1 电流和唤醒行为不可信。

## 7. 快速查阅：比较器链路

```
PA3 (COMP2_INP) ← SC_BTTN ← R21 330k/Q7/R22 910k/D5 ← BTT_N (电池负极)
PA4 (COMP2_INM) ← SC_PACK ← R17 330k/Q6/R19 910k/D4 ← PACK_N_0V (输出负极)
COMP2 输出: SC_BTTN > SC_PACK → 高 → 充电
            SC_BTTN < SC_PACK → 低 → 放电
```
