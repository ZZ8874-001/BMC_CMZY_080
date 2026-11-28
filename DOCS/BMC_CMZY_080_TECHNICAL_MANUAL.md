# BMC_CMZY_080 电池管理盒技术手册

> 适用硬件：**HW 0.80**（BTT_CTRL_081 / SHOOT_cmzy，2026-10-30 原理图）；**HW 0.82** 差异见下方说明
> 适用固件：**SW 0.0.11**（Git tag `v0.0.11+hw0.80`）；V0.82 起硬件版本字符串为 `"0.82"`
> 代码基线：分支 `FuckADC_2`，commit `4e10d12`（2026-11-14）；文档整理日期 2026-11-20
>
> **V0.82 更新（2026-11-27）**：本手册主体仍按 HW 0.80 编写。新原理图 `DOCS/SCH_SCHEM_BTT_CTRL_82_2026-11-27.pdf` 重做了 TS1/BQ_BOOT：Q4 换成 AO3401A P-MOS（栅极 PB1、源极 TS1），新增 D11 B5819WS（阳极 PB1、阴极 TS1），取消外部 10 kΩ TS1 上拉和 R10 栅极下拉。固件随之把 `SOC_EST_TS1_PULL_MV` 改为 **3300**（只剩内部 10 kΩ）、boot 脉冲改为 **10 ms**、LP STOP1 期间 **PB1 拉高**断开 NTC。下文凡涉及 "V0.80 外部上拉 / Q4 拉低短路 NTC / 5000 mV 模型" 的描述均属 V0.80 历史，以 `DOCS/PINMAP.md` 与代码为准。
> 文档性质：以**当前源码与原理图**为准的整机技术手册，覆盖硬件、固件与用户操作维护

---

## 文档信息

| 项目 | 内容 |
| --- | --- |
| 产品名称 | BMC_CMZY_080 3S 锂电池管理盒 |
| 电芯配置 | 3S 三元锂（NMC），标称 1500 mAh |
| 主控 | STM32L432KBU6（Arm Cortex-M4F，80 MHz，UFQFPN32） |
| 电池前端（AFE） | TI BQ7692003PWR（3–5 串，I2C + CRC，3.3 V LDO） |
| 功率开关 | 背靠背 N-MOS（Q2/Q3，SP40N01AAGTO） |
| 电流检测 | 1.5 mΩ 分流（R2‖R26）+ BQ 库仑计 |
| 方向检测 | 片内 COMP2 + PACK_SC 分压网络 |
| 通信 | USART1（115200，日志/遥测）、CAN（硬件已布，L0 未启用）、SWD |
| 指示 | LED1（PB3）、LED2（PB4）、单颗 WS2812 RGB、蜂鸣器 |
| 固件版本 | `APP_FW_VERSION_STR = "0.0.11"` |
| 硬件版本 | `APP_HW_VERSION_STR = "0.80"` |
| 文档基线 | `4e10d12`，2026-11-14 |

### 阅读路径

| 读者 | 建议章节 |
| --- | --- |
| 固件/硬件研发、维护工程师 | 第 1–16 章、第 21–22 章 |
| 测试/台架工程师 | 第 4–6 章、第 8–12 章、第 16 章、附录 A–D |
| 电池盒用户、现场运维、售后 | 第 17–20 章（第 2.4、3.3 节可帮助理解状态） |

### 文档优先级

当本文与其它资料冲突时，按以下顺序取信：

1. 当前源码（`App/`、`Core/`）与原理图 `DOCS/SCH_SCHEM_BTT_CTRL_081_2026-10-30.pdf`；
2. 芯片数据手册 `DOCS/32L432.pdf`、`DOCS/bq769X0.pdf`；
3. 已提交的专题文档（`DOCS/PINMAP.md`、`DOCS/POWER_MODE.md` 等）；
4. `BMC_CMZY_080.ioc`（只代表 CubeMX 配置意图，不代表运行时状态）。

> **注意**：`DOCS/` 下部分文档正文仍保留已删除机制（partial 批次、2 A OCP、9 帧/2 min/5 min 闩锁、`bq_anomaly` 等）的历史描述。本文不沿用这些内容；相关差异集中列在第 21.4 节。

---

## 目录

- [0. 文档说明](#0-文档说明)
- **第一部分 产品与系统概述**
  - [1. 产品概述与整机规格](#1-产品概述与整机规格)
  - [2. 系统架构与工作原理](#2-系统架构与工作原理)
  - [3. 接口、连接器与板级部件](#3-接口连接器与板级部件)
- **第二部分 硬件架构与选型指标**
  - [4. 硬件模块划分](#4-硬件模块划分)
  - [5. 硬件选型指标汇总](#5-硬件选型指标汇总)
  - [6. 硬件设计约束与 V0.80 勘误](#6-硬件设计约束与-v080-勘误)
- **第三部分 固件架构与关键机制**
  - [7. 软件分层与模块地图](#7-软件分层与模块地图)
  - [8. 启动、主循环与调度](#8-启动主循环与调度)
  - [9. BQ76920 驱动与数据模型](#9-bq76920-驱动与数据模型)
  - [10. 保护系统](#10-保护系统)
  - [11. 充电策略](#11-充电策略)
  - [12. 低功耗管理](#12-低功耗管理)
  - [13. SOC / SOH 估算](#13-soc--soh-估算)
  - [14. 人机接口实现](#14-人机接口实现)
  - [15. 通信、日志与存储](#15-通信日志与存储)
  - [16. 构建、烧录与调试](#16-构建烧录与调试)
- **第四部分 用户操作与维护**
  - [17. 电池盒使用说明](#17-电池盒使用说明)
  - [18. 指示灯、蜂鸣器与按键含义总表](#18-指示灯蜂鸣器与按键含义总表)
  - [19. 灯效异常与故障处置](#19-灯效异常与故障处置)
  - [20. 维护、校准与安全](#20-维护校准与安全)
- **第五部分 设计决策、限制与附录**
  - [21. 设计决策与已知限制](#21-设计决策与已知限制)
  - [22. 附录](#22-附录)

---

# 0. 文档说明

## 0.1 目的与范围

本文描述 BMC_CMZY_080 电池管理盒的：

- 整机功能、电气指标与接口；
- 板级硬件模块划分、关键器件选型与硬件指标；
- 固件分层架构、启动与调度、BQ 驱动、保护、充电策略、低功耗、SOC/SOH、人机接口、通信与存储；
- 面向用户的充放电操作、休眠唤醒、灯效/蜂鸣含义与异常处置、维护与安全注意事项。

不包含：上位机软件、生产测试工装、其它节点 CAN 协议栈（BMC 电池节点见 15.4）、SOC/SOH 算法库的数学推导（见 `li-ion-soc-soh-toolkit/` 上游文档）。

## 0.2 单位与符号约定

| 符号/写法 | 含义 |
| --- | --- |
| mV / V | 电压，1 V = 1000 mV |
| mA / A | 电流，1 A = 1000 mA |
| °C / 0.1 °C | 温度；固件内部 `temp_dc` 为 0.1 °C 单位 |
| SOC 0.01% | `soc01` 取值 0–10000，10000 = 100.00% |
| `CHG` / `DSG` | 充电 FET / 放电 FET；`SYS_CTRL2` bit0 / bit1 |
| FET mask | bit0=CHG，bit1=DSG，0x03=双开 |
| 充电为正 | BQ CC 原始换算的 `current_ma`：充电为正、放电为负（`BQ_CC_DISCHARGE_SIGN=-1`） |
| 放电为正 | 遥测/算法库约定的电流方向；数值 = `current_ma × (-1)` |
| NORM | 正常运行模式（80 MHz，主循环 + 250 Hz tick） |
| LP | 低功耗模式（复位式 IWDG + STOP1 循环） |
| 参考节 | `BQ_GetRefCellMv()`：正常为三节最低值，VC5/BAT 不可信时为实测 VC2 |

## 0.3 术语与缩写

| 缩写 | 全称/含义 |
| --- | --- |
| AFE | Analog Front End，电池模拟前端（本文指 BQ7692003） |
| CC | Coulomb Counter，库仑计/电流 ADC |
| OCV | Open Circuit Voltage，开路电压 |
| SOC | State of Charge，荷电状态 |
| SOH | State of Health，健康状态 |
| OV / UV | 过压 / 欠压 |
| OCD / SCD | 放电过流 / 放电短路 |
| OCP | 过流保护（本文特指 MCU 软件 OCP） |
| FET | 场效应管，本文指充放电功率开关 |
| PVD | Programmable Voltage Detector，可编程电压检测（欠压中断） |
| IWDG | Independent Watchdog，独立看门狗 |
| BKP | RTC 备份寄存器（backup registers） |
| WUT | RTC Wakeup Timer（本设计未使用） |
| CAL | 调试器控制的充放电校准模式 |

---

# 第一部分 产品与系统概述

# 1. 产品概述与整机规格

## 1.1 产品定位

BMC_CMZY_080 是一款面向 3 串三元锂（NMC）电池组的**智能电池管理盒**。它在电池组与外部负载/充电器之间提供：

- 电芯电压、组压、电流、温度的连续采集；
- 硬件 + 软件多层过压、欠压、过流、短路、温度保护；
- 充电器自动识别、充放电 FET 管理、近满与充满指示；
- 基于库仑计 + 模型的 SOC/SOH 估算；
- 低功耗值守（自动休眠、按键/充电器唤醒、30 分钟存储监测）；
- 板载灯效、蜂鸣器、按键，以及 UART 日志/遥测和 SWD 调试；
- 掉电黑匣子与跨掉电状态存储。

## 1.2 整机关键指标

| 项目 | 指标 | 说明/来源 |
| --- | --- | --- |
| 电芯配置 | 3S NMC，标称 1500 mAh | `SOC_CAPACITY_NOMINAL_MAH=1500` |
| 标称电压 | 11.1 V（3 × 3.7 V） | 3S NMC 常规标称 |
| 满电电压 | 12.6 V（3 × 4.20 V） | 充电器 CV 上限 |
| 硬件过压保护 | 4.25 V/节，延时 1 s | BQ `OV_TRIP`，`PROTECT3=0x40` |
| 硬件欠压保护 | 2.80 V/节，延时 4 s | BQ `UV_TRIP`，`PROTECT3=0x40` |
| 推荐使用下限 | 3.0 V/节（9.0 V） | MCU 软 UV 恢复点；低于 2.8 V 立即禁放 |
| 标称能量 | 约 16.7 Wh | 11.1 V × 1.5 Ah |
| 硬件放电过流 | 37.3 A / 320 ms | 56 mV / 1.5 mΩ，`PROTECT2=0x57` |
| 硬件放电短路 | 44.7 A / 100 µs | 67 mV / 1.5 mΩ，`PROTECT1=0x89` |
| 软件充电过流 | 5.5 A / 1 s | `PROT_OCP_CHG_MA/MS` |
| 软件放电过流 | 33 A / 500 ms | `PROT_OCP_DSG_MA/MS` |
| 充电温度窗口 | 4.0–54.0 °C | 回差 2 °C（恢复 6.0–52.0 °C） |
| 放电温度窗口 | 4.0–54.0 °C | 同上 |
| 工作温度（板级） | −40…+80 °C（受 RGB 灯等器件限制） | 以最严器件为准；电芯以电芯规格为准 |
| 低功耗周期 | 约 30 s 一次 IWDG 复位 | `LP_BASE_CYCLE_MS=30000` |
| 存储监测周期 | 30 min | `APP_BB_PERIOD_MS=1800000` |
| 自动休眠 | 空闲 10 s | `APP_IDLE_LP_MS=10000` |
| 日志串口 | 115200 8N1 | USART1，PB6/PB7 |
| CAN | 500 kbit/s（App 已启用，0x351/0x370–0x372） | CAN1，PA11/PA12 |
| 固件尺寸 | text 91992 B / data 168 B / bss 8336 B | `_image_end=0x08016800`（2026-11-25 构建） |
| 应用 Flash 限制 | 96 KB | `0x08000000–0x08017FFF` |
| 记录保留 | 黑匣子 1020 条 ≈ 21 天 | 30 min/条 |

> 表中“硬件保护”指 BQ76920 内部比较器/逻辑；“软件保护”指 MCU 在主循环中的判断。两者独立，任一层都可关断 FET。

## 1.3 整机功能清单

| 功能 | 实现位置 | 说明 |
| --- | --- | --- |
| 3 节电压采集 | BQ76920 + `bq_ic.c` | VC1/VC2/VC5；VC3/VC4 仅诊断 |
| 组压采集 | BQ `BAT` | 真实 BAT 可信时使用，否则三节估算 |
| 电流采集 | BQ CC | 8.44 µV/LSB，250 ms 平均 |
| 温度采集 | BQ TS1 + NTC | MF52 10 kΩ/B3950，软件换算 |
| 硬件保护 | BQ76920 | OV/UV/OCD/SCD，独立于 MCU |
| 软件保护 | `protection.c` | 软件 OCP、温度门、2.8 V 硬 UV、低电、满电指示 |
| 充电策略 | `charge_policy.c` | 充电器识别、FET 请求、近满体二极管模式、低电充电 |
| 低功耗 | `lp_cycle.c` 等 | 复位式 LP、30 min 监测、唤醒注入 |
| SOC/SOH | `soc_est.c` + `bms/` | 库仑积分 + OCV 重同步 + EKF + SOH 学习 |
| 状态指示 | `led_status.c` | PB3/PB4 + RGB 渐变 |
| 提示音 | `buzzer.c` | 2–5 kHz 音型 |
| 按键 | `button.c` + `gesture.c` | 短按/长按/组合手势 |
| 日志/遥测 | `app_log.c` + `app_telemetry.c` | 文本日志 + 1 Hz `D` 帧 |
| 黑匣子 | `black_box.c` | 24 B 环形记录，事件码 |
| 跨掉电状态 | `state_store.c` | 48 B 记录，双页 |
| SOC/SOH NVM | `bms_nvm_port.c` | 132 B → 136 B，双槽 |
| CAN | `app_can.c` | 500 kbit/s 从节点，0x351/0x370/0x371/0x372 |

## 1.4 版本与分支说明

- 发布版本由 `App/board.h` 的 `APP_HW_VERSION_STR` / `APP_FW_VERSION_STR` 定义，启动日志打印 `[BOOT] app init, HW=0.80 SW=0.0.11, reset=0x..`。
- 发布产物位于 `release/v0.0.11+hw0.80/`，包含 `.bin/.elf/.hex/.map`、发布说明与 SHA256。
- 仓库分支名**不能**作为功能判断依据（历史上存在 `main`、`FuckADC`、`Fuck_ADC_2` 等多条线）。切换分支后必须：

```sh
make clean
make -j2 all
```

并核对：

```sh
git log --oneline -1
ls App/app/protection.c App/app/bq_anomaly.c
```

当前正确树中 `protection.c` 存在、`bq_anomaly.c` 不存在。

- 本文描述的是 `4e10d12` 工作树；更早的 `FuckADC` 线缺少 `protection.c`、缺少 VC2 回退与低电充电态，不能套用本文的保护章节。

---

# 2. 系统架构与工作原理

## 2.1 整机框图

```mermaid
flowchart LR
    subgraph PACK["3S NMC 电池组"]
        C1["CELL1<br/>VC1-VC0"]
        C2["CELL2<br/>VC2-VC1"]
        C3["CELL3<br/>VC5-VC4"]
    end

    subgraph AFE["BQ7692003 AFE"]
        ADC["14-bit ADC<br/>CC / TS1"]
        PROT["OV / UV / OCD / SCD<br/>比较器与逻辑"]
        DRV["CHG / DSG<br/>栅极驱动"]
    end

    subgraph SW["充放电开关"]
        Q23["Q2/Q3 背靠背 N-MOS"]
        SRN["1.5 mΩ 分流<br/>R2‖R26"]
    end

    subgraph MCU["STM32L432KBU6"]
        I2C["I2C1 + DMA"]
        CMP["COMP2<br/>PACK_SC 方向"]
        APP["App<br/>保护/策略/SOC/存储"]
        HMI["LED / RGB / 蜂鸣器 / 按键"]
    end

    subgraph PWR["电源域"]
        B5["LMR54410<br/>VBAT→5 V"]
        L33["HT7533<br/>VBAT→3.3 V"]
    end

    LOAD["外部负载 / 充电器<br/>XT60 PACK"]
    UART["USART1<br/>115200 日志/遥测"]
    CAN["CAN / TJA1044<br/>(电池节点)"]

    C1 --> ADC
    C2 --> ADC
    C3 --> ADC
    ADC <--> I2C
    PROT --> DRV
    DRV --> Q23
    Q23 <--> LOAD
    SRN --- Q23
    SRN --> ADC
    CMP --> APP
    I2C <--> APP
    APP --> HMI
    APP --> UART
    APP --> CAN
    B5 --> LOAD
    L33 --> MCU
```

**数据流要点**

- BQ76920 负责“快保护”：OV/UV/OCD/SCD 由内部比较器/逻辑直接驱动 CHG/DSG，不依赖 MCU 固件。
- MCU 通过 I2C1（95 kHz、逐字节 CRC、DMA）读取电压/电流/温度/状态，执行“慢保护”和策略：软件 OCP、温度门、2.8 V 硬 UV、低电充电、FET 请求。
- COMP2 只做充放电方向粗判；精确电流来自 BQ CC。
- 所有 FET 请求最终由 `ChargePolicy` 发出，并与 `Protection` 的允许掩码相与。

## 2.2 充放电通路

```
充电：充电器 → PACK_P → 电芯组 → BTT_N → 1.5 mΩ 分流 → Q2/Q3 → PACK_N → 充电器负极
放电：电芯组 → BTT_N → 分流 → Q2/Q3 → PACK_N → 负载 → PACK_P → 电芯组
```

- 充电时 `V(BTT_N) > V(PACK_N)`，COMP2 输出**高**；放电时相反，输出**低**。
- 背靠背 N-MOS 的体二极管在双管关断时阻断双向通路；近满“只开 CHG”模式下，放电极性由 DSG 体二极管提供压降，便于 COMP2 判断充电器是否仍存在。
- Q2/Q3 为 SP40N01AAGTO（40 V、600 A、Rds(on) 约 0.55 mΩ @10 V），实际持续电流受 PCB、分流、连接器与软件 OCP 限制，不应按器件峰值使用。

## 2.3 保护分层

| 层 | 执行者 | 保护项 | 响应速度 | 是否依赖 MCU |
| --- | --- | --- | --- | --- |
| L1 硬件 | BQ76920 | OV 4.25 V/1 s、UV 2.80 V/4 s、OCD 37.3 A/320 ms、SCD 44.7 A/100 µs | µs–s | 否 |
| L2 软件 | `protection.c` | 软件 OCP 5.5 A/1 s（充）、33 A/500 ms（放）、温度 4–54 °C、2.8 V 硬 UV、3.1 V/SOC<10% 低电、VC2 软件 OV（backoff 期间） | 主循环（约 ms–s） | 是 |
| L3 策略 | `charge_policy.c` | FET 请求、充电器识别、近满、手动放电 | 主循环 | 是 |
| L4 UI | `faults.c` / `led_status.c` / `buzzer.c` | 故障聚合、红灯/蜂鸣、状态机 FAULT | 主循环 | 是 |

**安全原则**

1. 任一层都可以关断 FET；软件不能绕过 BQ 硬件保护。
2. 软件请求与硬件允许掩码取交集；保护未就绪时默认全关（fail-closed）。
3. BQ OV/UV 假触发（VC5/BAT 不可信）时，驱动会临时退避 BQ OV/UV，由 MCU 用实测 VC2 做软件 OV/UV；SCD/OCD/XREADY 始终有效（详见第 9.7 节）。
4. 温度传感器无效超过 2 s，充电和放电都禁止。

## 2.4 工作模式

| 模式 | 进入条件 | 时钟/外设 | 退出 |
| --- | --- | --- | --- |
| 硬件复位/上电 | 上电、NRST、BOR | HSI16，IWDG 启动护栏 | 进入启动流程 |
| 启动/完整初始化 | `LP_BOOT_NORMAL/WAKE/FAULT` | HSI16 → HSE+PLL 80 MHz | 进入 NORM |
| NORM | 初始化完成 | 80 MHz，TIM2 250 Hz，I2C/DMA/USART 全开 | 自动 LP、故障、复位 |
| LP 轻启动/STOP1 | 空闲 10 s 且无阻塞 | HSI16，仅 RTC/IWDG/必要 GPIO | PB5、充电器、BQ 告警、监测失败、IWDG 复位 |
| FAULT | 关键故障位置位 | NORM（或降级） | 故障清除 + 数据恢复后回 NORM |
| 时钟降级 | HSE/PLL 连续 3 次失败 | HSI16，仅故障灯 | 复位后重试 |

**LP 的核心思想**：不是让 MCU 长时间 STOP1，而是让 IWDG 约 30 s 超时复位一次；每次复位后的轻量 boot 做一次 BQ 嗅探/充电器检查，然后重新进 STOP1。真实事件（按键、充电器、BQ 告警、30 min 监测失败）写 WAKE 令牌并软件复位进入完整 `App_Init()`。

## 2.5 状态与指示映射概览

| 状态 | PB3（LED1） | PB4（LED2） | RGB | 蜂鸣器 |
| --- | --- | --- | --- | --- |
| 启动/自检 | 灭 | 1 Hz 闪 | 蓝色 1 Hz 闪 | 自检通过后 4 kHz 双短鸣 |
| 正常待机 | 灭 | 常亮 | SOC 渐变，5 Hz 暗闪 | — |
| 充电中 | 灭 | 常亮 | SOC 渐变，1 Hz 闪 | 进入充电时 5 kHz 短鸣 |
| 近满/充满 | 灭 | 常亮 | 白色常亮 | — |
| 放电中 | 灭 | 常亮 | SOC 渐变常亮 | 进入放电时 5 kHz 短鸣 |
| 低电量 | 灭 | 常亮 | 红色 5 Hz 闪 | — |
| 故障 | 5 Hz 闪 | 灭 | 红色 5 Hz 闪 | 2 kHz 三长鸣 |
| 校准（调试） | 灭 | 常亮 | 琥珀色常亮 | — |
| 休眠 | 灭 | 每 ~30 s 10 ms 心跳 | 灭（5 V 关） | 退出放电/校准进入待机时 2.5 kHz 短鸣 |

> 完整表格、亮度数值与用户处置见第 18、19 章。

---

# 3. 接口、连接器与板级部件

## 3.1 电池组与功率接口

| 接口/部件 | 网络/型号 | 功能 | 注意事项 |
| --- | --- | --- | --- |
| 电芯组接口 CN2 | `BTT_0P_0V / 1P_4V / 2P_8V / 3P_12V` | 4-pin 均衡/电芯抽头 | 接线顺序不可反；反接可能损坏 AFE |
| 电芯组接口 CN1 | 同上（另一组 4-pin） | 并联/测量抽头 | 与 CN2 定义一致 |
| 充放电口 | XT60（PACK_P_12V / PACK_N_0V） | 主功率输入/输出 | 充电器与负载共用；注意极性 |
| 保险丝 F2 | 板载 | 功率通路过流/短路后备 | 更换需同规格 |
| TVS D8/D9 | SMCJ15A / SMCJ15CA | 功率口浪涌/静电 | 失效后需更换 |
| 分流电阻 R2‖R26 | 3 mΩ‖3 mΩ = 1.5 mΩ | 电流检测 | 开尔文走线；焊接电阻影响计量 |
| 背靠背 FET Q2/Q3 | SP40N01AAGTO | 双向充放电开关 | 40 V/600 A，实际受散热与布局限制 |

## 3.2 通信与调试接口

| 接口 | 连接器/引脚 | 参数 | 用途 |
| --- | --- | --- | --- |
| USART1 | U18（4-pin：+5 V/GND/RX/TX），PB6 TX / PB7 RX | 115200 8N1，22 Ω + 100 pF EMC | 文本日志、1 Hz 遥测、CAL CSV |
| CAN | CN6（2-pin），PA11 RX / PA12 TX，TJA1044 | 500 kbit/s，正常模式 | 电池节点从站，0x351/0x370–0x372 |
| SWD | CN5（4-pin），PA13 SWDIO / PA14 SWCLK | J-Link/Ozone，4 MHz | 烧录、调试、Ozone 变量观察 |
| 唤醒按键 | SW1（B3F-3152），PB5 | 外部上拉，下降沿 EXTI5 | 用户操作与 LP 唤醒 |
| NTC | CN3（2-pin），BQ TS1 | MF52 10 kΩ/B3950 | 温度采集与保护门控 |

## 3.3 板载指示与发声

| 部件 | 引脚/接口 | 电气 | 用途 |
| --- | --- | --- | --- |
| LED1 | PB3（`IND_ROHT`） | 510 Ω 限流，高电平点亮 | 故障指示（5 Hz） |
| LED2 | PB4（`IND_NORM`） | 510 Ω 限流，高电平点亮 | 运行指示/启动闪/LP 心跳 |
| RGB LED | U20 GL5050RGB01H-T，PA2 USART2_TX | 5 V 供电，3.8095 MBd，单灯 12 B | SOC 颜色、充电/满电/低电/故障/校准 |
| 蜂鸣器 | BUZZER1，PA7 TIM1_CH1N → Q8 | 5 V，2–5 kHz PWM | 启动/故障/模式切换提示 |

> RGB 灯由 `SUP_5VD` 供电；进入 LP 时 PB0 关 5 V，RGB 随之熄灭。WS2812 的数据电平为 3.3 V，灯珠 VIH 典型 ≥3.1 V（手册标称），存在边沿裕量偏小的风险，详见第 6 章。

## 3.4 上电默认状态（`MX_GPIO_Init` 之后、App 之前）

| 信号 | 默认 | 影响 |
| --- | --- | --- |
| PA1 `HSE_DIS`/`CHGSC_DIS` | 低 | HSE 使能、PACK_SC 前置有效 |
| PB0 `SUP_5V_EN` | 低 | 5 V 关：CAN/RGB/蜂鸣器/UART +5 V 不可用 |
| PB1 `BQ_BOOT` | 低（V0.82 测温态：Q4 导通，内部 10 kΩ + NTC） | V0.80：Q4 关，TS1 由外部上拉/NTC 决定；V0.82：低=测温，高=boot 脉冲/STOP1 断 NTC |
| PB3/PB4 | 低 | LED 灭 |
| COMP2/DAC/TIM1 | 未启动 | 需 App 启动 |
| TIM2 | 已初始化未启动 | 由 App 设为 250 Hz |
| PB5 | 输入/上拉 | EXTI5 由 LP 轻启动配置 |
| 5 V/3.3 V | 3.3 V 常开；5 V 默认关 | 3.3 V 由 VBAT 经 HT7533 产生 |

## 3.5 电源树

```
VBAT_12V (3S 电池经 R1 100 Ω + TVS/滤波)
├── BQ7692003 BAT / REGSRC
├── U21 LMR54410 → SUP_5VD (PB0 使能)
│   ├── TJA1044 VCC
│   ├── U20 RGB LED
│   ├── BUZZER1
│   └── U18 UART +5 V
└── U22 HT7533 → SUP_3V3D (常开)
    ├── MCU VDD/VDDA
    ├── BQ I2C 上拉
    ├── PACK_SC 分压
    ├── LED1/LED2
    └── SWD
```

- `SUP_3V3D` 无使能，电池接入即供电；因此 MCU 在 5 V 关闭时仍可运行。
- `SUP_5VD` 由 PB0 控制；`App_Init()` 拉高后等待 20 ms 再初始化依赖 5 V 的外设。
- LP 轻启动会关闭 5 V 并把 PA1 拉高（停 HSE、关 PACK_SC），以降低静态功耗。

---

# 第二部分 硬件架构与选型指标

> 本章按功能模块展开，每个模块统一回答：**做什么、用什么器件、怎么工作、接口是什么、关键指标、设计约束**。
> 器件指标来源：`DOCS/32L432.pdf`、`DOCS/bq769X0.pdf`、原理图 PDF、`DOCS/PINMAP.md`，以及厂商公开数据手册；无法从仓库确认的数值标注“待实测/待核对”。

# 4. 硬件模块划分

## 4.1 电池组与电压采样输入

### 功能

将 3 串电芯的每节电压、组压送入 BQ7692003，供计量与保护使用；为未使用的 VC 通道提供正确的短接，避免悬空通道影响 BAT 计算。

### 电池组参数

| 项目 | 数值 | 说明 |
| --- | --- | --- |
| 电芯化学 | 三元锂（NMC） | `bms_config.h` 注释 |
| 串数 | 3S | `BQ_CELL_COUNT=3` |
| 标称容量 | 1500 mAh | `SOC_CAPACITY_NOMINAL_MAH=1500` |
| 单节标称电压 | 3.7 V | NMC 常规 |
| 单节工作范围 | 3.0–4.2 V（推荐） | 保护阈值 2.80–4.25 V |
| 组压范围 | 9.0–12.6 V | 3 × 单节 |
| 标称能量 | 约 16.7 Wh | 11.1 V × 1.5 Ah |
| 电芯温度范围 | 以电芯规格书为准 | 固件保护门 4.0–54.0 °C |

### 采样网络

| BQ 引脚 | 网络 | 连接 | 备注 |
| --- | --- | --- | --- |
| VC0 | `BQ_VC0` | `BTT_0P_0V` 经 100 Ω + 100 nF | CELL1 负端 |
| VC1 | `BQ_VC1` | `BTT_1P_4V` 经 100 Ω + 100 nF | CELL1 正端 / CELL2 负端 |
| VC2 | `BQ_VC2` | `BTT_2P_8V` 经 100 Ω + 100 nF | CELL2 正端 / CELL3 负端（飞线后） |
| VC3 | 飞线 | 与 VC2/VC4 短接至 `BTT_2P_8V` | 3S 未使用 |
| VC4 | 飞线 | 与 VC2/VC3 短接至 `BTT_2P_8V` | CELL3 负端（3S 映射） |
| VC5 | `BQ_VC5` | `BTT_3P_12V` 经 100 Ω + 100 nF | CELL3 正端（3S 映射） |
| BAT | `VBAT_12V` | 电池组最高端 | 组压测量 + LDO 输入 |

### 3S 映射与飞线

BQ76920 的标准 3S 接法（数据手册 Table 9-2）：

```
CELL1 = VC1 − VC0
CELL2 = VC2 − VC1
CELL3 = VC5 − VC4      ← 3S 时使用 VC5，而不是 VC3
VC4 − VC3、VC3 − VC2 必须短接
```

V0.80 板已完成飞线：R29/C6 从 VC3 移到 VC5，VC2/VC3/VC4 一起接到 `BTT_2P_8V`。固件固定读取 VC1/VC2/VC5，不再保留 4S 兼容分支。

### 固件有效窗

| 项目 | 范围 | 行为 |
| --- | --- | --- |
| VC1/VC2 单节 | 1.0–5.0 V | 超出则整批拒绝（`BQ_FRAME_REJECT_CELL_RANGE`） |
| 真实 VC5（cell3） | 1.0–5.0 V | 仅影响可信度，不阻塞 VC1/VC2 发布 |
| 真实 BAT（组压） | 3.0–15.0 V | 且需满足 `abs(BAT − (VC1+VC2+cell3)) ≤ 300 mV` |
| VC3/VC4 | 仅诊断 | 任何值都不参与控制/记录 |

### 设计约束

1. 未使用的 VC 通道不能悬空；必须按 3S 规则短接，否则 BAT 寄存器会累加悬空通道，产生“组压 ≠ 三节之和”。
2. VC 输入 RC 为 100 Ω + 100 nF，兼顾滤波与采样建立时间；不要随意增大电容，否则会影响 250 ms 转换后的建立。
3. 电芯抽头接线顺序不可反；反接可能通过 VC 输入 ESD 二极管损坏 AFE。

---

## 4.2 电池监控 AFE：BQ7692003PWR

### 选型与关键指标

| 参数 | 指标 | 说明 |
| --- | --- | --- |
| 器件 | TI BQ7692003PWR | 3–5 串电池监控 AFE |
| 封装 | 20-TSSOP（PW） | 6.5 × 4.4 mm |
| 工作温度 | −40…+85 °C | 器件级 |
| 串数 | 3–5 | 本设计 3S |
| 通信 | I2C，7 位地址 0x08 | HAL 使用 8 位地址 0x10 |
| CRC | 使能 | 每个字节后跟 CRC-8 |
| 外部 LDO | 3.3 V（REGOUT） | 需 REGSRC 供电；电流限制约 30–45 mA |
| ADC | 14-bit | 电芯电压/温度 |
| 电芯电压 LSB | `365 + ADCGAIN` µV/LSB | ADCGAIN 5 bit → 365–396 µV/LSB，典型约 380 µV |
| 组压 LSB | 4 × 单节 LSB ≈ 1.52 mV | BAT 寄存器 = 各节之和 / 4 |
| 电流 CC | 16-bit，8.44 µV/LSB | 250 ms 转换 |
| 硬件保护 | OV/UV/OCD/SCD | 比较器 + 逻辑，直接驱动 CHG/DSG |
| 告警输出 | ALERT（高有效） | SYS_STAT 所有位的 OR |
| 低功耗 | SHIP 模式 | POR 后默认进入；需 TS1 上升沿退出 |
| 典型功耗 | 40–90 µA（NORMAL，视 ADC） | SHIP 约 0.6–1.8 µA |

### 保护配置（本设计）

| 项目 | 阈值 | 寄存器 | 说明 |
| --- | --- | --- | --- |
| OV | 4.25 V/节，延时 1 s | `PROTECT3=0x40`，`OV_TRIP` 动态 | 高于充电器 CV 4.20 V 50 mV |
| UV | 2.80 V/节，延时 4 s | `PROTECT3=0x40`，`UV_TRIP` 动态 | 最终硬件欠压保护 |
| OCD | 56 mV → 37.3 A，320 ms | `PROTECT2=0x57` | RSNS=1；仅放电方向 |
| SCD | 67 mV → 44.7 A，100 µs | `PROTECT1=0x89` | RSNS=1，SCD_D=01；仅放电方向 |

`OV_TRIP`/`UV_TRIP` 由固件按回读的 `ADCGAIN`/`ADCOFFSET` 反算，写入后逐项回读；失败重试 3 次后置 `FAULT_BIT_BQ_COMM`。

### 器件能力边界

- **没有充电过流硬件保护**：OCD/SCD 只作用于放电方向；充电过流由 MCU 软件 OCP（5.5 A/1 s）与充电器限流/保险丝共同承担。
- **没有自主温度保护**：TS1 只是 ADC 测量，温度门控必须由 MCU 读取并执行。
- OV/UV 依赖 ADC 使能；LP 中 ADC 关闭后 OV/UV 暂停，SCD/OCD 仍工作。
- OV/UV 是**全局锁存**，无法区分具体哪一节；VC5/BAT 异常时可能误触发，固件为此设计了退避机制（第 9.7 节）。

### 上电与 SHIP

- BQ 在 POR 后总是进入 SHIP 模式；退出 SHIP 需要 TS1 出现上升沿并越过 VBOOT（>1.0 V 保证）。
- V0.80 板 Q4 只能把 TS1 拉低，TS1 释放后由 NTC 拉到 0 V，因此**必须外接 TS1 上拉**（例如 10 kΩ 到 `SUP_3V3D` 或 VC1）。
- 推荐时序：PB1 高（拉低 TS1）→ PB1 低（释放）→ 等 ≥10 ms（tBOOTREADY）→ 访问 I2C；首次电芯数据约 250 ms。
- boot 完成后 PB1 必须保持低，否则 Q4 会短路 NTC，温度测量失效。

---

## 4.3 主控 MCU：STM32L432KBU6

### 选型与关键指标

| 参数 | 指标 |
| --- | --- |
| 内核 | Arm Cortex-M4F，单精度 FPU |
| 最高主频 | 80 MHz |
| Flash | 128 KB（本工程应用区限制 96 KB） |
| SRAM | 64 KB（其中 16 KB 带硬件奇偶校验） |
| 供电 | 1.71–3.6 V |
| 封装 | UFQFPN32，5 × 5 mm，0.5 mm 间距 |
| I/O | 26 |
| 温度 | −40…+85 °C |
| 调试 | SWD（PA13/PA14） |
| 其他 | 12-bit ADC、2 个比较器、DAC、RTC、IWDG、PVD、USB FS |

### 外设分配

| 外设 | 引脚/通道 | 配置 | 用途 |
| --- | --- | --- | --- |
| I2C1 | PA9 SCL / PA10 SDA，AF4 | 95 kHz，CRC 由软件逐字节校验；DMA1_Ch6 TX / Ch7 RX | BQ76920 |
| USART1 | PB6 TX / PB7 RX，AF7 | 115200 8N1；DMA1_Ch4 TX | 日志、遥测、CAL |
| USART2 | PA2 TX，AF7 | 运行时重配为 3.8095 MBd、TXINV、推挽；中断发送 | WS2812 RGB |
| TIM1 | PA7 CH1N，AF1 | PSC=0，ARR 按音调 15999–39999 | 蜂鸣器 PWM |
| TIM2 | 内部 | PSC=319，ARR=999 → 250 Hz，NVIC prio 2 | 应用 tick |
| COMP2 | PA3 INP（`SC_BTTN`）/ PA4 INM（`SC_PACK`） | 高速、无迟滞、无输出 | 充放电方向 |
| RTC | PC14/PC15 | LSI（默认）或 LSE；异步 127/同步 255 | 绝对时间参考 |
| IWDG | 内部 | 启动护栏 /256、NORM /64、LP 动态 | 复位源 |
| PVD | 内部 | Level 5（约 2.8 V），NVIC prio 4 | 欠压监测 |
| CAN1 | PA11 RX / PA12 TX，AF9 | 500 kbit/s，87.5% | 电池节点从站（`app_can.c`） |
| DAC1 | 内部 CH1 | 未启动 | 不参与 COMP2 |
| SWD | PA13/PA14 | 4 MHz | 烧录/调试 |

### 时钟树

```
复位 → HSI16 16 MHz（VOS2，2 WS）
  └─ App_Init → PowerMode_ClkSwitchToHsePll()
       PA1 低 → OSC1 12 MHz（HSE bypass）→ PLLM=3, PLLN=40, PLLR=2
       → SYSCLK 80 MHz（VOS1，4 WS）
       失败 3 次 → HSI16 降级 + FAULT_CLK
```

- `SystemClock_Config()` 只负责 HSI16 启动，不启动 LSE，不配置 PLL。
- App 代码不得直接调用 `SystemClock_Config()`；唯一的 HSE/PLL 入口是 `PowerMode_ClkSwitchToHsePll()`。
- 每次 SYSCLK 变化后必须重建 SysTick，否则 `HAL_Delay/HAL_GetTick` 失效。

### 存储资源

| 区域 | 地址 | 大小 | 用途 |
| --- | --- | --- | --- |
| 应用 | `0x08000000–0x08017FFF` | 96 KB | 代码/常量 |
| BMS NVM | `0x08018000–0x08018FFF` | 2 页 × 2 KB | SOC/SOH 记录（132 B → 136 B） |
| StateStore | `0x08019000–0x08019FFF` | 2 页 × 2 KB | 跨掉电状态（48 B） |
| 黑匣子 | `0x0801A000–0x0801FFFF` | 12 页 × 2 KB | 1020 × 24 B 环形日志 |

- 链接脚本已把 FLASH 长度改为 96 K，并断言 `_image_end ≤ 0x08018000`。
- CubeMX 再生成会把长度恢复为 256 K，必须手动改回。

---

## 4.4 充放电开关与驱动

### 器件与拓扑

| 器件 | 型号 | 关键指标 | 作用 |
| --- | --- | --- | --- |
| Q2/Q3 | SP40N01AAGTO | 40 V，600 A（25 °C），Rds(on) 0.55 mΩ typ @10 V / 0.8 mΩ typ @4.5 V，TOLL | 背靠背双向开关 |
| Q4 | V0.80: AO3400A（N-MOS，拉低 TS1）；**V0.82: AO3401A（P-MOS 高边开关，源极 TS1，栅极 BQ_BOOT）**，另加 D11 B5819WS（阳极 BQ_BOOT → 阴极 TS1） | — | V0.82：PB1 高经 D11 抬高 TS1 触发 boot 并关断 Q4 断 NTC；PB1 低 Q4 自偏置导通测温 |
| Q6/Q7 | AO3401A | −30 V P-MOS，4 A，44 mΩ @10 V | PACK_SC 前置开关 |
| Q8 | AO3400A | 30 V N-MOS | 蜂鸣器低边驱动 |

### 工作原理

- BQ 的 CHG/DSG 输出经 REGOUT（3.3 V）驱动 Q2/Q3 栅极；两管源极相对，体二极管方向相反，关断时双向阻断。
- 充电时电流从 `BTT_N` 经分流、Q2/Q3 到 `PACK_N`；放电时相反。
- 近满“只开 CHG、关 DSG”时，放电极性由 DSG 体二极管提供约 0.7 V 压降，使 COMP2 能重新分辨充电器是否在位。

### 导通损耗估算

按 Rds(on) ≈ 0.8 mΩ @4.5 V、两管串联：

| 电流 | 两管总损耗（估算） | 说明 |
| --- | --- | --- |
| 5.5 A | 2 × 0.8 mΩ × 5.5² ≈ 0.048 W | 软件充电 OCP 门槛 |
| 30 A | 2 × 0.8 mΩ × 30² ≈ 1.44 W | 常规大电流放电 |
| 33 A | ≈ 1.74 W | 软件放电 OCP 门槛 |
| 44.7 A | ≈ 3.2 W | 硬件 SCD 门槛（瞬态） |

> 以上为 25 °C、Vgs≈4.5 V 的粗略估算；实际 Rds(on) 随结温上升，PCB 铜箔与散热决定持续能力。持续大电流应以温升实测为准。

### 设计约束

- Q2/Q3 的栅极驱动由 BQ REGOUT 提供；REGSRC 必须接 `VBAT_12V`，否则 REGOUT 无输出、FET 无法导通。
- 背靠背管的源极/漏极方向不可装反；体二极管方向决定关断阻断能力。
- 分流电阻应靠近 Q2/Q3 与 BQ SRP/SRN，采用开尔文连接；大电流走线与采样走线分开。

---

## 4.5 电流检测

### 分流与标度

| 项目 | 数值 |
| --- | --- |
| 分流电阻 | R2‖R26 = 3 mΩ‖3 mΩ = **1.5 mΩ** |
| BQ CC LSB | 8.44 µV |
| 电流 LSB | 8.44 µV / 1.5 mΩ = **5.63 mA/LSB** |
| 固件换算 | `current_ma = cc_raw × 844 / 150` |
| CC 位宽 | 16-bit signed |
| 理论量程 | ±32767 × 5.63 mA ≈ **±184 A** |
| 软件合理性上限 | 60 A（超过按异常帧忽略） |
| 转换时间 | 250 ms（连续模式） |

### 分流功耗

| 电流 | 分流压降 | 分流功耗（1.5 mΩ） |
| --- | --- | --- |
| 5.5 A | 8.25 mV | 0.045 W |
| 30 A | 45 mV | 1.35 W |
| 33 A | 49.5 mV | 1.63 W |
| 37.3 A | 56 mV | 2.09 W |
| 44.7 A | 67 mV | 3.00 W |

> R2/R26 各承担一半功耗。硬件 SCD 的 44.7 A 是 100 µs 瞬态，但仍应确认电阻的脉冲功率额定；持续 30 A 以上时需评估温升与焊点可靠性。

### 精度与限制

- 分流电阻本身有 tolerance 与温漂；两块 3 mΩ 并联后的实际阻值受焊接影响。
- 固件没有做板级电流校准；`current_ma` 为“未板级校准”的 CC 换算值。
- CC 是 BQ 的单一电流 ADC，不是独立冗余传感器；`CC_READY` 只证明新转换完成。
- 充电/放电方向由 COMP2 判定；CC 符号只影响 SOC/遥测，不影响软件 OCP 的方向归类。

---

## 4.6 充放电方向检测：COMP2 + PACK_SC

### 电路

```
BTT_N ── R21 330k ──┬── SC_BTTN ── PA3 (COMP2_INP)
                    ├── C18 100nF ── REF_GND
                    └── Q7 AO3401A ── R22 910k ── D5 1N5819WS ── BTT_N

PACK_N_0V ─ R17 330k ─┬── SC_PACK ── PA4 (COMP2_INM)
                      ├── C17 100nF ── REF_GND
                      └── Q6 AO3401A ── R19 910k ── D4 1N5819WS ── PACK_N_0V
```

Q6/Q7 的栅极由 `CHGSC_DIS` 控制，与 PA1 `HSE_DIS` 同网络：

- PA1 低 → Q6/Q7 导通，SC 节点有效；
- PA1 高 → Q6/Q7 关断，SC 节点被 330 kΩ 拉到约 3.3 V，比较器输入失效。

### 传递函数

```
V(SC) ≈ 2.48…2.50 V + 0.2661 × V(neg)
V(SC_BTTN) − V(SC_PACK) = 0.2661 × [V(BTT_N) − V(PACK_N_0V)]
```

| 项目 | 数值 |
| --- | --- |
| 分压比 | 330 / (330 + 910) = 0.2661 |
| 共模 | 约 2.48–2.50 V |
| 等效源阻抗 | 约 242 kΩ |
| 滤波电容 | 100 nF |
| 时间常数 | τ ≈ 24 ms（5τ ≈ 120 ms） |
| 极性 | 高 = 充电，低 = 放电 |
| 软件消抖 | 32 × 4 ms = 128 ms 一致才提交 |

### 分辨率限制

- 差模信号 = 0.2661 × I × (Rshunt + Rds(on))。
- 10 A 时约几十 mV；1 A 时只有几 mV；100 mA 时约 0.3 mV，接近/低于 COMP2 失调与噪声。
- 因此 COMP2 只做“方向”粗判；精确电流/SOC 必须用 BQ CC。
- 无迟滞，零电流附近会抖动；状态机用 BQ 新鲜度区分待机。

---

## 4.7 电源域与转换

### 电源轨

| 电源轨 | 来源 | 默认状态 | 负载 |
| --- | --- | --- | --- |
| `VBAT_12V` | 3S 电池经 R1 100 Ω + TVS/滤波 | 接电池即有（9.0–12.6 V） | BQ BAT/REGSRC、U21、U22 |
| `SUP_5VD` | LMR54410（VBAT→5 V），EN=PB0 | 默认关 | TJA1044 VCC、RGB、蜂鸣器、UART +5 V |
| `SUP_3V3D` | HT7533（VBAT→3.3 V） | 常开 | MCU、BQ 上拉、PACK_SC、LED、SWD |
| `REGOUT` | BQ 内部 LDO 3.3 V | SHIP 时无输出；boot 后输出 | CHG/DSG 栅极驱动 |

### 转换器指标

| 器件 | 型号 | 关键指标 | 用途 |
| --- | --- | --- | --- |
| 5 V Buck | LMR54410 | 输入 4–36 V（绝对最大 45 V），输出 1 A，1.1 MHz，SOT-23 | VBAT→5 V |
| 3.3 V LDO | HT7533 | 输出 3.3 V，100 mA（常见规格）， dropout 约 55–100 mV @1 mA，最大输入约 30 V | VBAT→3.3 V |

> 电池组最高 12.6 V，均在两器件输入范围内；5 V 负载总和应小于 1 A，3.3 V 负载应小于 100 mA。具体裕量需按实际负载实测。

### 上电/掉电顺序

1. 电池接入 → `SUP_3V3D` 建立 → MCU 从 HSI16 启动。
2. `App_Init()` → PB0 高 → 5 V 建立 → 等 20 ms → 初始化日志/BQ/灯/RGB/蜂鸣器。
3. 进入 LP 前：停 TIM2/USART/CAN/TIM1、关 5 V、PA1 高、BQ ADC/TEMP/CC 关。
4. 唤醒走复位：重新走完整 boot，按需恢复 5 V 与外设。

---

## 4.8 温度检测

### 器件与网络

| 项目 | 数值/说明 |
| --- | --- |
| NTC | MF52，10 kΩ @25 °C，B=3950 |
| 接口 | CN3 2-pin → BQ TS1 |
| 滤波 | R8/R9 10 Ω + C13 10 nF |
| 上拉 | **V0.82：仅 BQ 内部 10 kΩ 到约 3.3 V（TEMP_SEL=1）**，无外部上拉；PB1 高时 D11 改写 TS1 且 Q4 断开 NTC |
| 固件有效范围 | −40.0…100.0 °C（温度换算有效） |
| 保护门 | 4.0–54.0 °C，2 °C 回差，2 s 去抖 |

### 上拉模型

固件用戴维南等效把 TS1 节点电压换算为 NTC 阻值，再由 MF52 R-T 表插值。**V0.82 起** `soc_est.h` 配置为：

```c
#define SOC_EST_TS1_PULL_MV   3300u
#define SOC_EST_TS1_PULL_OHM  10000u
```

即只有 BQ 内部 10 kΩ 到约 3.3 V（V0.82 已取消外部上拉），25 °C（NTC=10 kΩ）节点约 **1.65 V**、`ts1_raw` ≈4300。PB1 高时 D11 会改写 TS1 电平并断开 NTC，此时不能测温。

历史（V0.80）组合参考：

| 组合 | 等效上拉 | 25 °C 节点电压 |
| --- | --- | --- |
| 仅 BQ 内部 10 kΩ 到 3.3 V（= **V0.82 实际**） | 3300 mV / 10 kΩ | ≈1.65 V |
| 仅外部 10 kΩ 到 5 V（V0.80 固件假设） | 5000 mV / 10 kΩ | ≈2.50 V |
| 内部 + 外部并联 | 4150 mV / 5 kΩ | ≈2.77 V |

> **V0.82 精度警告**：Q4 自偏置时 Vgs = −V(TS1)，54 °C 理想节点仅约 0.79 V，已接近 AO3401A 阈值（典型 −0.9 V）。必须用 40/50/54/60 °C 定点电阻确认热端读数不饱和、54 °C 保护门确实会触发。

---

## 4.9 人机接口硬件

| 部件 | 型号/参数 | 电气连接 | 驱动方式 |
| --- | --- | --- | --- |
| LED1 | 普通 LED，510 Ω 限流 | PB3 → R11 → LED1 → GND，高有效 | GPIO 推挽 |
| LED2 | 普通 LED，510 Ω 限流 | PB4 → R13 → LED2 → GND，高有效 | GPIO 推挽 |
| RGB | GL5050RGB01H-T，5050 封装，4.5–5.5 V，800 kbit/s，VIH ≥3.1 V，−40…+80 °C | PA2 → DIN；5 V 供电 | USART2 3.8095 MBd，TXINV，12 B/帧 |
| 蜂鸣器 | 5 V 无源蜂鸣器/扬声器（PWM 驱动），2–5 kHz | PA7 → Q8 AO3400A → BUZZER1 | TIM1_CH1N PWM，ARR 15999–39999 |
| 按键 | B3F-3152，外部上拉 | PB5 → SW1 → GND | 4 ms 轮询 + EXTI5 下降沿 |

> RGB 灯的数据高电平为 3.3 V，灯珠 VIH 标称 ≥3.1 V，理论兼容但裕量仅 0.2 V；若出现点不亮/闪烁，优先检查 5 V 供电、TXINV、BRR=21 与 PA2 推挽配置。

---

## 4.10 通信与调试硬件

| 接口 | 器件/连接 | 关键指标 | 当前状态 |
| --- | --- | --- | --- |
| CAN | TJA1044GTK/3Z，HVSON-8 | CAN FD 最高 5 Mbit/s；VCC 4.75–5.25 V；VIO 3.3 V；STB 接 GND | 500 kbit/s 电池节点从站；板上无 120 Ω 终端 |
| USART1 | U18 4-pin，PB6/PB7 | 115200 8N1，22 Ω + 100 pF EMC | 日志/遥测/CAL |
| SWD | CN5，PA13/PA14 | J-Link/Ozone，4 MHz | 烧录/调试 |
| 唤醒 | SW1，PB5 | 外部上拉，下降沿 EXTI5 | 用户操作/LP 唤醒 |

> CAN 总线的 120 Ω 终端需由线束两端其它节点提供；若整条总线只有本节点，通信反射/误码风险高。

---

# 5. 硬件选型指标汇总

## 5.1 选型总表

| 功能模块 | 器件/型号 | 封装 | 关键指标 | 在本设计中的用途 | 数据来源/备注 |
| --- | --- | --- | --- | --- | --- |
| 主控 | STM32L432KBU6 | UFQFPN32 5×5 | Cortex-M4F 80 MHz；128 KB Flash；64 KB SRAM；1.71–3.6 V | 采集/策略/存储/通信 | ST 数据手册 |
| AFE | BQ7692003PWR | 20-TSSOP | 3–5S；I2C 0x08 + CRC；3.3 V LDO；14-bit ADC；CC 8.44 µV/LSB | 电压/电流/温度/硬件保护 | TI SLUSBK2I |
| 主开关 | SP40N01AAGTO ×2 | TOLL | 40 V；600 A；0.55 mΩ @10 V | 背靠背充放电开关 | 厂商数据手册 |
| 小信号 N-MOS | AO3400A | SOT-23 | 30 V；5.7 A；26.5 mΩ @10 V | 蜂鸣器驱动（V0.80 也用于 BQ_BOOT） | AOS 数据手册 |
| 小信号 P-MOS | AO3401A | SOT-23 | −30 V | **V0.82 的 Q4**：TS1 高边开关，栅极 BQ_BOOT | AOS 数据手册 |
| 小信号 P-MOS | AO3401A ×2 | SOT-23 | −30 V；−4 A；44 mΩ @10 V | PACK_SC 前置 | AOS 数据手册 |
| 分流 | 3 mΩ ×2 并联 | 功率电阻 | 1.5 mΩ；30 A 时 1.35 W | 电流检测 | 原理图 R2/R26 |
| 5 V 转换 | LMR54410 | SOT-23 | 4–36 V 输入；1 A；1.1 MHz | VBAT→5 V | TI 数据手册 |
| 3.3 V 转换 | HT7533 | SOT-23/SOT-89 | 3.3 V；100 mA（常见规格，按具体型号核对）；低静态电流 | VBAT→3.3 V | 厂商数据手册 |
| CAN 收发器 | TJA1044GTK/3Z | HVSON-8 | CAN FD 5 Mbit/s；5 V VCC；3.3 V VIO | CAN 电池节点 | NXP 数据手册 |
| RGB LED | GL5050RGB01H-T | 5050 | 4.5–5.5 V；800 kbit/s；VIH ≥3.1 V | SOC/状态颜色 | 厂商规格书 |
| NTC | MF52 10 kΩ/B3950 | 插件 | −40…+125 °C（常用） | 温度采集 | 需按实际批次核对 |
| 蜂鸣器 | 5 V 蜂鸣器 | 插件 | 2–5 kHz 驱动 | 提示音 | 原理图 |
| 主晶振 | OSC1 12 MHz | 插件/贴片 | 12 MHz | HSE bypass | 原理图 |
| RTC 晶振 | X1 32.768 kHz | 贴片 | 32.768 kHz，5 pF | LSE（当前失效） | 原理图 |
| 电池接口 | XT60 / PH2.54-4P | 连接器 | 主功率 / 电芯抽头 | 充放电与采样 | 原理图 |
| 保护 | F2 + SMCJ15A/15CA | 保险丝/TVS | 15 V 级 TVS | 功率口浪涌/短路后备 | 原理图 |

## 5.2 关键计算

### 电流标度

```
I(mA) = cc_raw × 8.44 µV / 1.5 mΩ / 1 mV/A
      = cc_raw × 5.6267 mA
```

固件用整数近似 `cc_raw × 844 / 150`，误差可忽略。

### 分流功耗

```
P = I² × R = I² × 1.5 mΩ
30 A → 1.35 W
33 A → 1.63 W
44.7 A（100 µs）→ 3.0 W
```

### 电压标度

```
V(cell, mV) = (365 + ADCGAIN) µV/LSB × ADC / 1000 + ADCOFFSET(mV)
V(pack, mV) = 4 × (365 + ADCGAIN) µV/LSB × ADC / 1000 + 3 × ADCOFFSET
```

- 单节典型 LSB 约 380 µV；14-bit 满量程约 6.2 V。
- 组压典型 LSB 约 1.52 mV。

### 方向检测

```
Vdiff = 0.2661 × I × (1.5 mΩ + 2 × Rds(on))
```

- 10 A、Rds(on)=0.8 mΩ 时约 8.3 mV；
- 1 A 时约 0.83 mV；
- 100 mA 时约 0.083 mV。
> 与 PINMAP 的“100 mA ≈0.3 mV”同量级；实际受 FET 工作点与失调影响，不能用于精确电流判断。

---

# 6. 硬件设计约束与 V0.80 勘误

| 编号 | 项目 | 现状 | 影响/处理 |
| --- | --- | --- | --- |
| H-01 | LSE 32.768 kHz 不起振 | X1 已装但无波形 | 固件默认 `LP_RTC_USE_LSE=0`，RTC 走 LSI；LP 时间会漂移，30 min 为相对时间 |
| H-02 | REGSRC 未接 `VBAT_12V` | 原理图只接 C4 1 µF | 必须飞线到 `VBAT_12V`，否则 REGOUT 无输出、CHG/DSG 栅极无驱动 |
| H-03 | TS1 无外部上拉（V0.80） | Q4 只能拉低 | V0.80：外加 10 kΩ 上拉；**V0.82 已解决**（D11 + Q4 P-MOS，PB1 高直接抬高 TS1） |
| H-04 | I2C 时序 | CubeMX 默认约 103.6 kHz、tHIGH 3.93 µs | 固件在 `HAL_I2C_Init` 前写 `0x1424A4FF`，实际 95 kHz、tHIGH 4.125 µs |
| H-05 | 5 V 默认关 | PB0 低 | 不拉高 PB0，CAN/RGB/蜂鸣器/UART +5 V 均不可用 |
| H-06 | PA1 双功能 | `HSE_DIS` 与 `CHGSC_DIS` 同网络 | 运行中拉高会关 PACK_SC 并可能使 PLL 失锁；只允许在切换序列中操作 |
| H-07 | PA8 仅事件模式 | EXTI 事件、上升沿 | 不能唤醒 STOP1；LP 只在轻启动时按电平检查 |
| H-08 | CAN 无 120 Ω 终端 | 板上只有共模电感/TVS | 需由线束两端其它节点提供终端 |
| H-09 | WS2812 VIH 裕量 | 3.3 V 输出 vs VIH ≥3.1 V | 理论兼容；异常时检查 5 V、TXINV、BRR、PA2 推挽 |
| H-10 | DAC1 内部模式 | `DAC_OUT1_Int`，INM=IO4 | 不驱动 PA4、不接 COMP2；不要改成外部输出 |
| H-11 | Flash 容量 | 物理 128 KB，应用限制 96 KB | 页 48–63 保留给 NVM/黑盒；CubeMX 再生成需改回 96 K |
| H-12 | 温度上拉模型不确定（V0.80） | V0.80 代码按 5000 mV/10 kΩ | **V0.82 起固定为内部 10 kΩ：3300 mV/10 kΩ**；仍需用定点电阻复核热端（Q4 阈值） |
| H-13 | 分流热设计 | 1.5 mΩ，44.7 A 时 3 W（100 µs） | 持续 30 A 以上需评估 R2/R26 温升与焊点 |
| H-14 | 无充电过流硬件保护 | BQ OCD/SCD 仅放电 | 充电依赖软件 OCP + 充电器限流 + 保险丝 |

---

# 第三部分 固件架构与关键机制

# 7. 软件分层与模块地图

## 7.1 目录结构

```
App/
├── board.h                 外设句柄 extern、板级常量、Flash 布局、故障位
├── bsp/                    板级驱动
│   ├── bq_ic.c/.h          BQ7692003 驱动（I2C+DMA+CRC）
│   ├── button.c/.h         PB5 按键/EXTI5/SMBA
│   ├── flash_store.c/.h    Flash 页擦除/双字编程
│   ├── ws2812_uart.c/.h    USART2 → WS2812
│   └── buzzer.c/.h         TIM1_CH1N 蜂鸣器
├── comm/                   通信
│   ├── app_log.c/.h        USART1 环形日志 + DMA
│   └── app_telemetry.c/.h  1 Hz SOC/SOH 遥测
├── app/                    应用流程/策略
│   ├── main_app.c/.h       启动、主循环、250 Hz tick、诊断
│   ├── power_mode.c/.h     HSE/PLL、时钟降级、LP 请求
│   ├── lp_cycle.c/.h       IWDG 复位式 LP
│   ├── lp_session.c/.h     BKP 会话
│   ├── rtc_time.c/.h       RTC epoch
│   ├── watchdog.c/.h       IWDG
│   ├── reset_cause.c/.h    复位原因
│   ├── faults.c/.h         故障注册表 + PVD
│   ├── self_test.c/.h      自检
│   ├── state_machine.c/.h  BOOT/NORM/FAULT
│   ├── charge_policy.c/.h  FET 请求/充电策略
│   ├── protection.c/.h     保护监督
│   ├── cal_stream.c/.h     CAL CSV
│   ├── led_status.c/.h     LED/RGB
│   ├── black_box.c/.h      黑匣子
│   └── state_store.c/.h    跨掉电状态
└── detect/                 SOC/SOH
    ├── soc_est.c/.h        BQ → 算法库适配
    ├── gesture.c/.h        手势
    ├── bms_port_stm32.c    算法库 tick 端口
    ├── bms_nvm_port.c      算法库 Flash 端口
    └── bms/                上游 li-ion-soc-soh-toolkit 核心（只改 bms_config.h）
```

## 7.2 模块职责与私有状态

| 模块 | 职责 | 私有状态 | 调用节奏 |
| --- | --- | --- | --- |
| `main_app` | 启动分派、初始化顺序、主循环、250 Hz tick、诊断 | `s_app` | 启动/主循环/ISR |
| `power_mode` | HSE/PLL 切换、降级、LP 请求、LSE 健康 | `s_power` | Init/Loop |
| `lp_cycle` | 启动分类、轻量 LP、STOP1、30 min 监测、唤醒注入 | `s_lp` | 启动/LP 轻路径 |
| `lp_session` | BKP 会话打包/校验/CRC | 无 | LP 路径 |
| `rtc_time` | RTC 源选择、日历→epoch | `s_rtc_ready` | 启动/LP/归档 |
| `watchdog` | IWDG 启动护栏/NORM/LP 超时 | `s_started` | Init/Loop/LP |
| `reset_cause` | RCC CSR + BKP 复位原因 | `s_reset_cause` | 启动/异常 |
| `faults` | live/sticky 故障位、PVD | `s_fault` | 全库/主循环 |
| `self_test` | 自检状态机 | `s_self_test` | 启动/主循环 |
| `state_machine` | BOOT/NORM/FAULT 与 flow | `s_sm` | 主循环 |
| `charge_policy` | FET 请求、充电/放电/CAL/低电 | `s_policy` | 主循环/手势 |
| `protection` | 保护评估、OCP、温度、低压、允许掩码 | `s_protection` | 主循环 |
| `cal_stream` | CAL CSV/事件 | `s_cal_stream` | 主循环 |
| `led_status` | PB3/PB4 + RGB | `s_led` | Tick/主循环 |
| `black_box` | 24 B 环形日志 | `s_bb`、`s_bb_shadow` | 主循环/LP |
| `state_store` | 48 B 跨掉电状态 | `s_state` | Init/归档 |
| `bq_ic` | BQ 事务、快照、保护、backoff、LP | `s_bq` | 主循环/ISR/LP |
| `button` | PB5 去抖/队列/EXTI/SMBA | `s_button` | 主循环/ISR |
| `buzzer` | 音型播放 | `s_buzzer` | 主循环 |
| `flash_store` | 擦除/编程原语 | 无 | 主循环/LP |
| `ws2812_uart` | RGB 帧发送 | `s_ws2812` | 主循环/ISR |
| `app_log` | 日志环形缓冲/USART1 DMA | `s_log` | 主循环/ISR |
| `app_telemetry` | 1 Hz D 帧 | `s_telemetry` | 1 s 分支 |
| `soc_est` | BQ→算法库、NTC、NVM | `s_soc_est` | 主循环 |
| `gesture` | 手势识别 | `s_gesture` | 主循环 |

## 7.3 代码约定

1. **状态私有化**：每个模块用有名字的 `static struct` 保存状态（如 `s_bq`、`s_power`），便于 Ozone 展开；跨模块只通过快照/API。
2. **ISR 只置标志**：I2C/DMA/USART/EXTI 中断只记录完成/错误或事件，状态机在主循环推进。
3. **Flash 只在主循环或 LP 轻启动写**：从不在 ISR 写 Flash。
4. **外设句柄唯一入口**：所有 CubeMX 句柄在 `App/board.h` extern，模块不得自行声明。
5. **App 不进 `Core/`**：生成代码与手写代码分离，CubeMX 再生成不会覆盖 App。
6. **全局唯一源文件名**：Makefile 使用 `notdir` 扁平化目标文件，禁止重名 `.c`。

---

# 8. 启动、主循环与调度

## 8.1 启动调用链

```
main()
 ├─ HAL_Init()
 ├─ 清理遗留 LSE CSS（必要时触发一次备份域复位）
 ├─ SystemClock_Config()                // 仅 HSI16 16 MHz，PLL 关闭
 ├─ MX_GPIO_Init → MX_DMA_Init → MX_CAN1_Init → MX_COMP2_Init
 │   → MX_DAC1_Init → MX_I2C1_Init → MX_USART1_Init → MX_USART2_Init
 │   → MX_TIM1_Init → MX_RTC_Init → MX_TIM2_Init → MX_LPTIM1_Init
 │   → MX_IWDG_Init                    // 先 /4 启动，再 Watchdog_Init() 改 /256
 ├─ App_Boot()
 │   ├─ ResetCause_Init()
 │   ├─ PA1 高、5 V 关
 │   ├─ RtcTime_Init()
 │   ├─ boot = LpCycle_ClassifyBoot()
 │   ├─ START/RESUME → LpCycle_Run(boot)   // 轻量路径，通常不返回
 │   └─ NORMAL/WAKE/FAULT → App_Init()
 └─ while (1) App_Loop()
```

- `App_Boot()` 在 `Core/Src/main.c` 的 USER CODE 中调用；`App_Init()` 由 `App_Boot()` 分派。
- `MX_IWDG_Init` 中 HAL 先以 /4、RLR=4095 启动（约 0.5 s），随后 USER CODE 调用 `Watchdog_Init()` 立即改为 /256、约 32.8 s 启动护栏，避免初始化期间被误复位。

## 8.2 `App_Init()` 顺序

| 顺序 | 步骤 | 说明 |
| --- | --- | --- |
| 1 | `Watchdog_InitNorm()` | 改为 /64、约 8.2 s 的死机保险 |
| 2 | 清 `s_app` 运行/归档/fake-switch 状态 | 保证冷启动干净 |
| 3 | `Fault_Init()` | 清 live/sticky |
| 4 | `PowerMode_Init()` | HSE/PLL 80 MHz、LSE/时基评估、LP 禁用判断 |
| 5 | `Watchdog_Feed()` | 长耗时前喂狗 |
| 6 | `BlackBox_Init()` / `StateStore_Init()` | 扫描 Flash 头 |
| 7 | 计算 `uptime_base_s` | 取黑匣子/LP 会话的较大者 |
| 8 | 若时钟降级 → 早退 | 只保留故障灯，不初始化业务 |
| 9 | PB0 高（5 V 开）→ 等 20 ms | 5 V 外设上电 |
| 10 | `App_Log_Init()` → 打印 `[BOOT]` | 115200 日志 |
| 11 | `BQ_Init()` | SHIP 脉冲、配置、ADC 建立 |
| 12 | `SocEst_Init()` | CAL/SOH/NVM 初始化 |
| 13 | `Ws2812_Init()` / `LedStatus_Init()` / `Buzzer_Init()` | HMI |
| 14 | `Button_Init()` / `Gesture_Init()` | 按键/手势 |
| 15 | `SelfTest_Init()` / `SelfTest_Request()` | 启动自检 |
| 16 | `StateMachine_Init()` / `ChargePolicy_Init()` / `Protection_Init()` / `CalStream_Init()` / `App_Telemetry_Init()` | 策略层 |
| 17 | `HAL_COMP_Start(&hcomp2)` | COMP2 必须显式启动 |
| 18 | `App_TickTimerInit()` / `App_TickStart()` | TIM2 250 Hz |
| 19 | `LpCycle_ApplyWake()` | 注入 LP 唤醒原因、策略复位、黑匣子记录 |

> `Wdog` 在 BQ 配置/SOC NVM 读取等长耗时步骤之间多次喂狗；`App_Init` 中任何一步失败都应通过故障位/降级路径体现，而不是死等。

## 8.3 `App_Loop()` 顺序

| 顺序 | 步骤 | 说明 |
| --- | --- | --- |
| 1 | `Watchdog_Feed()` / `Fault_PowerRecoverTask()` | 先喂狗，PVD sticky 自动恢复 |
| 2 | 降级检查 | `POWER_STATE_DEGRADED` → 只跑故障灯 |
| 3 | `PowerMode_Loop()` | LSE 健康、消费 LP 请求（可能软复位） |
| 4 | `Button_Poll()` → 事件入 `Gesture_OnButtonEvent()` → `Gesture_Poll()` | 手势 |
| 5 | `PAIR_HOLD3` → `ChargePolicy_OnPairHold3()` | 切换放电 |
| 6 | 500 ms 标志 → `BQ_RequestRead()` | 请求一轮 BQ 读取 |
| 7 | `BQ_Poll()` → 取快照 | 推进 I2C 状态机 |
| 8 | 有效/新鲜 → `SocEst_OnSnapshot()`，否则 `SocEst_InvalidateInput()` | SOC/SOH 输入 |
| 9 | `SocEst_Task()` / `App_BqAdcEventTask()` | NVM、ADC 事件落盘 |
| 10 | `SelfTest_Poll()` / `App_HandleSelfTestCompletion()` | 自检与一次性提示 |
| 11 | 1 s 标志 → `App_Telemetry_Task()` → `App_DiagTask()` | 遥测/诊断（诊断实际 10 s 一次） |
| 12 | 取一次 `SocEst_GetSnapshot()` | 供保护/策略/LED 共用 |
| 13 | `Protection_Task(...)` | 保护评估（用上一轮策略状态） |
| 14 | `BQ_ServiceVoltageBackoff()` | OV/UV 退避/恢复 |
| 15 | `StateMachine_Update()` | BOOT/NORM/FAULT + flow |
| 16 | 构造 `charge_policy_input_t` → `ChargePolicy_Task()` | FET 请求 |
| 17 | `Protection_Service()` / `App_ProtectionEventTask()` | 安全清锁存、事件 |
| 18 | `CalStream_Task()` / `App_UpdateLedMode()` | CAL、LED |
| 19 | `App_ArchiveTask()` / `App_FakeSwitchTask()` | 30 min 归档、假开关 |
| 20 | 自动 LP 门控 | 10 s 空闲且无阻塞 |
| 21 | `Buzzer_Poll()` / `LedStatus_Flush()` / `App_Log_Poll()` / `App_Log_FlushSmall()` | 输出 |

**排序约束**

- `Protection_Task` 必须在 `StateMachine_Update` 之前：状态机需要本轮保护结论。
- `ChargePolicy_Task` 在 `Protection_Task` 之后：策略请求要与本轮允许掩码相与。
- `Protection_Service` 在策略之后：清锁存要求 FET 已确认全关。
- `SocEst_OnSnapshot` 在保护/策略之前：同一轮使用同一 SOC 快照。

## 8.4 250 Hz tick

`App_OnTick250Hz()` 只做轻量工作：

- 采样 COMP2，连续 32 次（32 × 4 ms = 128 ms）一致才更新 `s_app.comparator_charging`；
- `LedStatus_Tick()` 推进 1 Hz/5 Hz 相位并驱动 PB3/PB4；
- 每 125 tick（500 ms）置 `flag_bq_read_request`；
- 每 250 tick（1 s）`uptime_s++`、置 `flag_diag_request`；
- 每 450000 tick（30 min）置 `flag_blackbox_request`。

## 8.5 调度表

| 周期/触发 | 执行内容 |
| --- | --- |
| 250 Hz ISR | COMP2 消抖、LED 相位、500 ms/1 s/30 min 预分频 |
| 每主循环 | 电源、按键、BQ、SOC、自检、保护、策略、归档、HMI、日志 |
| 500 ms | `BQ_RequestRead()`（实际读取受 250 ms 转换与脚本状态约束） |
| 1 s | uptime、遥测 D 帧、诊断标志（日志实际 10 s 一次） |
| 30 min | 黑匣子/StateStore 归档标记 |
| 事件 | 按键手势、保护事件、ADC 事件、CAL、LP 唤醒 |

## 8.6 中断、DMA 与 NVIC

| 符号/中断 | 所有者 | 作用 |
| --- | --- | --- |
| `SysTick_Handler` | Core | HAL 1 ms |
| `TIM2_IRQHandler` → `HAL_TIM_PeriodElapsedCallback` | Core → `main_app.c` | 250 Hz tick |
| `EXTI9_5_IRQHandler` + `HAL_GPIO_EXTI_Callback` | `button.c` | PB5 EXTI5，只置标志 |
| `I2C1_EV/ER_IRQHandler` + 回调 | `bq_ic.c` | I2C 事务完成/错误 |
| `DMA1_Channel6_IRQHandler` | 生成 → `hdma_i2c1_tx` | BQ TX |
| `DMA1_Channel7_IRQHandler` | 生成 → `hdma_i2c1_rx` | BQ RX |
| `DMA1_Channel4_IRQHandler` + `USART1_IRQHandler` | `app_log.c` | 日志 TX |
| `USART2_IRQHandler` + `HAL_UART_TxCpltCallback` | `ws2812_uart.c` | RGB 发送 |
| `PVD_PVM_IRQHandler` + `HAL_PWR_PVDCallback` | `faults.c` | 欠压事件 |
| `RTC_WKUP_IRQHandler` | `power_mode.c` | 仅清标志（WUT 未用） |

| 中断 | 优先级 |
| --- | --- |
| EXTI9_5 | 0 |
| USART2 | 1 |
| RTC_WKUP | 1（禁用/遗留） |
| TIM2 | 2 |
| I2C1 / DMA1_Ch6 / DMA1_Ch7 | 3 |
| USART1 / DMA1_Ch4 / PVD | 4 |

| DMA 请求 | 通道 | CSELR | 句柄 |
| --- | --- | --- | --- |
| I2C1_TX | DMA1_Ch6 | 0011（Req3） | `hdma_i2c1_tx` |
| I2C1_RX | DMA1_Ch7 | 0011（Req3） | `hdma_i2c1_rx` |
| USART1_TX | DMA1_Ch4 | 0010（Req2） | `hdma_log_usart1_tx` |
| USART2_TX | — | — | USART2 中断，无 DMA |

## 8.7 自动 LP 门控

`s_app.auto_lp_block` 为 16 位位图；只有全 0 且空闲 ≥10 s 才请求 LP：

| 位 | 名称 | 置位条件 |
| --- | --- | --- |
| 0 | CHARGING | 策略处于 CHARGE |
| 1 | BUTTON | 按键按下/手势忙 |
| 2 | TEST | 自检未完成/未通过（低电充电逃逸例外） |
| 3 | STATE | 状态机不是 NORM |
| 4 | BQ | BQ 不新鲜/恢复中/ADC 恢复失败 |
| 5 | TIMEBASE | `PowerMode_LpTimebaseReady()==0` |
| 6 | POWER | 电源状态不是 NORM |
| 7 | POLICY | 策略 LP 阻塞（CHARGE/DISCHARGE/CAL/待进入 CAL/低电有充电器等） |
| 8 | PROTECTION | 保护状态不是 NORMAL |
| 9 | FLASH_MARK | 有待写 LP/NORM 30 min 标记 |

**低电充电逃逸**：当策略处于 `LOW_BATTERY_CHARGE`、策略本身不阻塞 LP、自检唯一失败项是 `SELFTEST_FAIL_BQ_DATA`、且无严重故障时，允许跳过 bit2，使深度低电的电池盒能休眠而不是一直清醒耗电。真实 BQ/保护/温度/Flash 故障仍阻塞。

## 8.8 时钟降级

`PowerMode_ClkSwitchToHsePll()` 失败 3 次后：

- 强制回到 HSI16（VOS2、2 WS、`SystemCoreClock=16 MHz`、重建 HAL tick）；
- 置 `FAULT_BIT_CLK`，`s_power.state=POWER_STATE_DEGRADED`；
- `App_Init()` 早退，不初始化 BQ/日志/TIM2；`App_Loop()` 只跑 `App_DegradedLoop()`（故障灯 + 喂狗）；
- 需要复位后重新尝试。

---

# 9. BQ76920 驱动与数据模型

## 9.1 I2C + DMA + CRC 架构

- 物理层：I2C1，95 kHz，7 位地址 0x08；每个字节后跟 CRC-8（BQ 的 CRC 使能变体）。
- 事务层：非阻塞状态机 + 寄存器脚本；I2C/DMA 中断只置完成/错误标志，`BQ_Poll()` 在主循环推进。
- 读脚本示例：`VC1_LO/VC2_LO/VC5_LO/BAT/TS1/CC/SYS_STAT/PROTECT1/2/3` 顺序读取；每项独立 CRC/格式校验。
- 失败处理：超时（100 ms）、重试、总线恢复、重新 CONFIG；连续失败置 `FAULT_BIT_BQ_COMM`。
- LP 轻启动使用独立的阻塞式 `BQ_LpSniffInit/Read/DeInit`，不依赖 NORM 的 DMA 状态。

## 9.2 驱动状态机

| 状态 | 含义 | 退出 |
| --- | --- | --- |
| `BQ_ST_RESET` | 未初始化 | `BQ_Init` |
| `BQ_ST_BOOT_PULSE` | PB1 高脉冲，拉低 TS1 | 脉冲结束 |
| `BQ_ST_BOOT_WAIT` | 等待 tBOOTREADY | ≥10 ms |
| `BQ_ST_CONFIG` | 强制关闭、写配置、回读 | 成功 → SETTLE |
| `BQ_ST_SETTLE` | ADC_EN 后 300 ms 建立 | 首帧 → RUN |
| `BQ_ST_RUN` | 250/500 ms 轮询 | 错误/重启 |
| `BQ_ST_BACKOFF` | 通信退避 | 重入 CONFIG |
| `BQ_ST_ADC_RESTART_OFF` | 受控重启：ADC/CC/FET 关闭 | 一个 ADC 帧后重入 CONFIG |

## 9.3 配置序列

每次 CONFIG（冷启动、LP 唤醒、总线恢复、运行时重启）都执行：

1. 快照 `SYS_CTRL1/2`、`SYS_STAT`、`CELLBAL1`；
2. 强制 ADC/TEMP/CC/FET/均衡关闭，并回读验证；
3. 保持 ADC 关闭 300 ms（`BQ_ADC_SETTLE_MS`）；
4. 写 `CC_CFG`、`ADCGAIN/ADCOFFSET`、`PROTECT1/2/3`、`OV_TRIP/UV_TRIP`；
5. 写 `SYS_CTRL2=CC_EN`、`SYS_CTRL1=0x18`（ADC_EN+TEMP_SEL）；
6. 回读 `SYS_CTRL1/2`、`SYS_STAT`、`PROTECT1/2/3`，确认 XREADY 与配置一致；
7. 进入 SETTLE，等待 300 ms 后开始 RUN。

**均衡永久关闭**：每次使能 ADC/进入 LP 后都回读 `CELLBAL1`，必须为 0；代码不提供设置均衡的 API。

## 9.4 帧发布与数据质量

### 必需字段

`VC1/VC2/TS1/CC/SYS_STAT/SYS_CTRL1/SYS_CTRL2/PROTECT1/2/3` 必须 CRC 通过且格式合理。`VC5/BAT/VC3/VC4` 是可选诊断字段，异常不阻塞 VC1/VC2 发布。

### 发布条件

- ADC 已建立（`voltage_settled`）；
- VC1/VC2 在 1.0–5.0 V；
- 配置回读一致；
- 首次发布（boot/LP/重启后）需要**两帧确认**：
  - 严格：±4 raw LSB/寄存器（电芯约 1.5 mV，BAT 约 6 mV）；
  - 若连续三对都超出严格窗（电压松弛/负载变化），退化为粗确认一次（250/300 mV）；
- 运行时重确认使用粗阈值，避免负载阶跃导致“永不发布”。

### 拒绝与恢复

| 现象 | 计数/动作 |
| --- | --- |
| VC1/VC2 越界或必需字段不完整 | `reject_reason`，`fresh=0`，不更新 SOC/黑匣子/状态机 |
| 连续 OOR 8 帧 | 请求一次受控 ADC 重启 |
| 每次上电最多 2 次重启 | 之后置 `FAULT_BIT_BQ_ADC_STUCK`，停止自动重启 |
| 重启后 1500 ms 判决窗（`BQ_ADC_VERDICT_MS`） | 只有确认发布才算成功 |
| 连续 4 帧成功发布 | 清除 ADC stuck 与尝试计数 |

黑匣子事件：`0x15` 重启、`0x16` 故障、`0x17` 恢复。

## 9.5 FET 控制与影子

- API：`BQ_RequestFetMask()` 只更新请求影子；`BQ_ApplyFetMaskNow()` 在主循环、BQ RUN/idle 时写 `SYS_CTRL2`。
- `SYS_CTRL2` bit0=CHG_ON，bit1=DSG_ON；`BQ_FET_MASK_ALL=0x03`。
- 默认 `BQ_DEFAULT_FET_MASK = NONE`；`ChargePolicy_Init()` 请求 0，IDLE 保持双关。
- `fet_mask_applied` 是软件影子，不是栅极实测；若 RUN 批次回读的 `SYS_CTRL2` FET 位与影子不同且无保护/OVRD/XREADY 故障，驱动把影子对账到回读值，下一次脚本重试请求掩码。
- **同态重写**（fake switch）：`BQ_ApplyFetMaskIfUnchanged(expected_mask)` 只在 BQ RUN/idle、无 FET/SYS_STAT 同步、无 ADC 重启/恢复/重采样/判决、`request==applied`、实际寄存器与 expected 一致时，把相同 FET 状态再写一次；不改变请求/影子/保护状态。

## 9.6 电压可信度与 VC2 回退

### 三套语义

| 用途 | 取值 | 说明 |
| --- | --- | --- |
| 控制/显示 `cell_mv[2]`、`pack_mv` | 真实 VC5/BAT 可信时用实测，否则估算 | `cell3=(cell1+cell2+1)/2`，`pack=cell1+cell2+cell3` |
| 保护/SOC 参考节 | `BQ_GetRefCellMv()` | 正常 `min(cell1,cell2,cell3)`；`ref_cell2_only` 时只取 VC2 |
| 记录（黑匣子/StateStore） | 真实可信值，否则 0 | 估算值绝不入档 |

### 可信判据

| 字段 | 范围/条件 |
| --- | --- |
| 真实 cell3（VC5） | 1.0–5.0 V |
| 真实 BAT | 3.0–15.0 V 且 `abs(BAT − (cell1+cell2+cell3)) ≤ 300 mV` |
| VC1/VC2 | 1.0–5.0 V（发布必需） |
| VC3/VC4 | 仅诊断，不参与任何判断 |

### `ref_cell2_only` 的影响

当发布帧的 `log_cell3_valid==0 || log_pack_valid==0`：

- `BQ_GetRefCellMv()` 返回实测 VC2；
- SOC/SOH 只喂 VC2，跳过全节范围与组压和校验；
- 保护层的 BQ OV/UV 归因只比较 VC2（20 mV 保护带）；
- 控制值仍可用 VC1/VC2 估算，但记录为 0；
- 诊断字段 `ref_cell2_only` 出现在 `s_bq`、`soc_est`、`s_protection` 与 `[DIAG] ref2=`、`[SOC] ref2=`、`[PROT] ref2=`、`[BQ] ref2=`。

## 9.7 BQ OV/UV 退避（voltage backoff）

### 触发

第一个完整 RUN 批次出现 `ref_cell2_only==1` 且 VC2 有效时，驱动不再信任 BQ 的全局 OV/UV：

1. `BQ_ServiceVoltageBackoff()` 在主循环中验证并写 `OV_TRIP=0xFF`、`UV_TRIP=0x00`（只改 OV/UV，不改 PROTECT1/2/3）；
2. 一次性清除 OV/UV；清除失败只置诊断 `voltage_backoff_clear_failed`；
3. `voltage_backoff_pending` 期间暂停 FET 同步；激活后**完全忽略 raw BQ OV/UV**（只记录到 `voltage_relatch_mask`）；
4. 软件 VC2 OV/UV 成为唯一电压门：OV ≥4250 mV/2 帧，恢复 ≤4150 mV/2 帧，仅关 CHG；UV 仍为 2.8 V/3.0 V。

### 恢复

- 连续 3 个有效发布批次 `ref_cell2_only==0`（真实 VC5/BAT 可信）后，恢复原 OV/UV trip code 并回读；
- 写/回读失败 → `voltage_backoff_failed`，FET 保持关闭（fail-closed）；
- LP 进入前尽力恢复；唤醒后的完整 CONFIG 会重新写正常 trip code。

### 边界

- 退避期间 SCD/OCD/XREADY/OVRD_ALERT、温度、软件 OCP 仍有效；
- fake switch 不受退避抑制，会尝试同值重写；
- BQ 硬件仍可能自行清 CHG/DSG；FET 影子对账会在下一批次重写请求掩码。

## 9.8 VC5/BAT 假开关恢复（fake switch）

触发条件：每个新完整批次，VC1/VC2 有效且 `log_cell3_valid==0 || log_pack_valid==0`。

动作：`App_FakeSwitchTask()` 在最低优先级调用 `BQ_ApplyFetMaskIfUnchanged(applied & ALL)`，即**不改 FET 状态**地把 `SYS_CTRL2` 同值重写一次，用于扰动可能卡住的 VC5/BAT 前端。

门控：

- 自检完成且通过、状态机 NORM、BQ RUN+fresh、无恢复/ADC 故障；
- 电源 NORM、保护 NORMAL、策略非 CAL/FAULT、按键未按下、无待写标记；
- 实际 applied mask 是允许掩码的子集；
- 距自动 LP ≥3 s；蜂鸣器忙时推迟；
- 失败/门控不满足时 2.5 s 后重试（门控推迟 50 ms）。

诊断：`s_app.fake_switch_*`、`[VSW]`。

## 9.9 LP 专用 API

| API | 作用 |
| --- | --- |
| `BQ_DeInitForLp()` | 关闭 NORM 的 I2C/DMA 资源 |
| `BQ_LpSniffInit/Read/DeInit` | HSI16 下有界阻塞 I2C，读单个寄存器 |
| `BQ_LpBootPrepare()` | 强制均衡/ADC/TEMP/CC/FET 关，300 ms 建立，清 CC_READY/XREADY/OVRD_ALERT，返回 `load_present/chg_on` |
| `BQ_LpMonitorRun()` | 30 min 监测：两次独立帧（VC1/VC2 差 ≤4 LSB），失败返回 -1 |
| `BQ_RestoreVoltageProtectionForLp()` | 进 LP 前尽力恢复 OV/UV trip code |

## 9.10 诊断

关键字段（`s_bq`）：

- 帧质量：`frame_ok_count/reject_count/reject_streak/frame_confirm_count/oor_streak/resample_count`；
- ADC：`adc_restart_count/attempts/reason/verdict_active/good_publish_streak/adc_recovery_failed`；
- 电压：`log_cell3_valid/log_pack_valid/ref_cell2_only/voltage_backoff*`；
- FET：`fet_mask_applied/request/voltage_hold_mask/voltage_relatch_mask`；
- 配置：`protect1/2/3/ov_trip_mv/uv_trip_mv/protection_ok`。

日志：`[BQ]` 每 10 s 输出 5 行，覆盖配置前/后、原始/记录电压、帧统计、拒绝详情、ADC/退避状态。

---

# 10. 保护系统

## 10.1 输入与判定顺序

`Protection_Task()` 每主循环执行（在 `StateMachine_Update` 之前）：

1. 缓存 COMP2 方向、`ref_cell2_only`、backoff 状态、BQ FET hold mask；
2. backoff 期间把 OV/UV 从 `sys_stat` 中屏蔽；形成 `latch` 与 `hard_latch`（OV|SCD|OCD）；
3. 更新温度门；
4. 判断 BQ 就绪/数据就绪；backoff 且 VC2 无效时强制数据未就绪；
5. 计算 `uv_only`（仅 UV，无其它硬闩锁/XREADY/软件 OCP/清除失败）；
6. 更新低压覆盖层（2.8 V、3.1 V/SOC、4.25 V VC2 OV、满电）；
7. 低电 DSG boost 准入；
8. 数据丢失/任何 BQ 闩锁时清 OCP 计数；
9. 启动一次性捕获 boot SCD/OCD 闩锁；
10. 仅在新发布快照上评估软件 OCP；
11. 合成 `reasons`；
12. 决定状态与允许掩码；
13. 应用低压覆盖、backoff FET hold；
14. 产生 trip/latched 事件、置/清 `FAULT_BIT_PROTECTION`、`FAULT_BIT_TEMP`。

## 10.2 BQ 硬件闩锁

| 位 | 处理 |
| --- | --- |
| OV / UV | 正常归因；`uv_only` 时允许 CHG；OV 或 UV+其它硬故障进入 FAULT |
| SCD / OCD | 硬闩锁；`LATCHED`，双 FET 关 |
| XREADY | 数据未就绪；`RECOVERY`，双 FET 关 |
| OVRD_ALERT | 非保护故障，但 BQ 会强制 CHG/DSG=0；固件清 `0xB0`（CC_READY/XREADY/OVRD_ALERT） |
| boot SCD/OCD 闩锁 | 安全条件下清除（BQ idle、FET 关、abs(I) ≤500 mA、持续 2 s） |

**UV-only**：`allow = CHG`，状态保持 `NORMAL`（不置 `FAULT_BIT_PROTECTION`，不进入 `SM_STATE_FAULT`），以便充电恢复。OV/SCD/OCD、UV+其它硬故障、软件 OCP、清除失败才进入通用故障。

## 10.3 软件 OCP

| 方向 | 门槛 | 持续时间 | 说明 |
| --- | --- | --- | --- |
| 充电 | ≥5500 mA | 1000 ms | 方向由 COMP2；幅值用 CC 绝对值 |
| 放电 | ≥33000 mA | 500 ms | 同上 |

- 至少 2 个新发布帧确认；`|I|>60000 mA` 视为异常 CC 帧忽略。
- COMP2 与 CC 符号不一致：≥2000 mA 时计 `sign_mismatch_streak`，3 帧置 `PROT_RSN_CURRENT_SIGN`（仅诊断，不触发）。
- 锁存后双 FET 关，置 `FAULT_BIT_PROTECTION`；事件 `0x1C`（充电）/`0x1D`（放电）。
- **不自动清除**：只能通过 `Protection_RequestLatchClear()`（Ozone/调试器）并在安全条件下执行；充电 OCP 还要求 COMP2 确认充电器已移除。

## 10.4 温度门

| 项目 | 数值 |
| --- | --- |
| 允许窗口 | 4.0–54.0 °C（CHG 与 DSG 相同） |
| 恢复窗口 | 6.0–52.0 °C（2 °C 回差） |
| 去抖 | 2 s |
| 无效传感器 | 2 s 后禁 CHG+DSG，置 `FAULT_BIT_TEMP` |
| 初始状态 | 上电后 2 s 内视为无效（禁止输出） |

温度来自 `SocEst_IsTempValid/GetTempDc`（TS1 → MF52 R-T 表）。温度无效时充放电都禁止，属于 fail-closed。

## 10.5 电压覆盖层

### 2.8 V 硬欠压（MCU 软件）

- 参考节 `<2800 mV`：立即清 DSG（CHG 保持允许）；
- 恢复：`≥3000 mV` 连续 2 帧；
- **纯电压**，不依赖 SOC；**不**置 `FAULT_BIT_PROTECTION`，不进入 `SM_STATE_FAULT`；
- 参考节按 `BQ_GetRefCellMv()`：正常三节最低，`ref_cell2_only` 时 VC2。

### 低电充电状态

- 进入：参考节 `<3100 mV` **或** 校准 SOC `<10%`，连续 2 帧；
- 行为：CHG-only，不要求先检测充电器（解决 boot 时 CHG/充电器检测死锁）；
- DSG boost：仅在该状态内，参考节 `≥2800 mV` 且充电电流 `>200 mA` 连续 2 帧才开 DSG；`<120 mA` 或电流无效立即关；**2.8 V 以下绝不开放 DSG**；
- 退出：参考节 `≥3100 mV` 且 SOC `≥10%` 连续 2 帧；SOC 无效时只看电压；
-  latch 为 RAM-only（MCU 复位视为换包）；无 `FAULT_BIT_PROTECTION`；可自动 LP，唤醒后红灯 5 Hz。

### VC2 软件过压（backoff 期间）

- `≥4250 mV` 连续 2 帧：清 CHG，允许 DSG；
- 恢复 `≤4150 mV` 连续 2 帧；
- 只在 BQ OV/UV backoff 时生效；正常模式下由 BQ 硬件 OV 负责。

### 充满指示

- 条件：策略处于 CHARGE，参考节 `≥4150 mV` 或 SOC `≥98%`，且充电电流在 `[-20, 75] mA` 持续 30 s；
- 行为：`charge_full=1`，RGB 白色常亮；**不关 CHG**，BQ OV 4.25 V 仍是最终保护；
- 清除：充电电流 `>150 mA` 连续 2 帧。

## 10.6 保护状态与允许掩码

| 状态 | 条件 | 允许 FET |
| --- | --- | --- |
| `INIT` | 尚未就绪 | NONE |
| `NORMAL` | 数据就绪、无硬闩锁 | 温度掩码；UV-only 时仅 CHG |
| `RECOVERY` | 仅 boot SCD/OCD 闩锁等待安全清除 | NONE |
| `LATCHED` | 硬闩锁/软件 OCP/清除失败 | NONE |

允许掩码还会叠加：

- 低压覆盖（2.8 V、低电、VC2 OV）；
- BQ 电压 backoff 的 FET hold mask；
- 温度禁充/禁放。

## 10.7 锁存清除

`Protection_Service()` 的安全清除条件：

1. BQ RUN 且 idle；
2. 实际/请求 FET 都为 0；
3. `|I| ≤ 500 mA`；
4. 条件持续 2 s；
5. 充电 OCP 还需 COMP2 确认充电器已移除；
6. `BQ_ClearProtectionVerified()` 成功。

失败 → `clear_failed`、`LATCHED`、允许掩码 NONE、事件 `0x1A`。

## 10.8 故障映射与事件

| 故障位 | 进入通用 FAULT/红灯？ | 说明 |
| --- | --- | --- |
| `BQ_COMM` | 是 | I2C/配置失败 |
| `BQ_XREADY` | 是 | BQ 未就绪 |
| `BQ_OV` / `BQ_UV` | 否（单独） | OV 在特定组合下进入；UV-only 允许 CHG |
| `BQ_SCD` / `BQ_OCD` | 是 | 硬闩锁 |
| `TEMP` | 是（故障位） | 温度无效/禁充放 |
| `PROTECTION` | 是 | 聚合：OV/SCD/OCD/XREADY/SW OCP/清除失败 |
| `POWER` | 是 | PVD，1 s 无新边沿自动清 sticky |
| `CLK` | 是 | 时钟降级 |
| `BQ_STALE` | 否 | 数据过期，UI 不进入 FAULT |
| `BQ_ADC_STUCK` | 是 | ADC 重启失败 |
| `FLASH_LOG/FLASH_STATE` | 视情况 | 存储故障 |
| `LSE/TIMEBASE` | 否（LP 阻止） | 时基不可用 |

一次性事件通过 `Protection_TakeEvent()` 取走，写黑匣子：`0x18` trip、`0x19` cleared、`0x1A` clear failed、`0x1B` latched、`0x1C/0x1D` 软件 OCP、`0x1E/0x1F` 温度抑制/恢复、`0x24–0x2B` 低电/UV/满电/VC2 OV。

## 10.9 LP 阻塞

`Protection_IsLpBlocked()` 返回 `state != NORMAL`。即：

- 任何硬闩锁/恢复/初始化未完成 → 禁止自动 LP；
- UV-only 保持 NORMAL → 不阻塞 LP（低电可休眠）；
- 2.8 V/低电覆盖层不改变状态 → 不阻塞 LP（策略层另有判断）。

---

# 11. 充电策略

## 11.1 角色与优先级

`ChargePolicy` 是**唯一的 FET 请求者**。所有请求最终：

```c
requested = requested & BQ_FET_MASK_ALL & Protection_GetAllowedFetMask();
```

状态优先级（代码实际顺序）：

```
FAULT > CAL > LOW_BATTERY_CHARGE > CHARGE(充电器) > DISCHARGE(手势) > IDLE
```

## 11.2 充电器检测

充电器“存在”的判据（任一）：

1. COMP2 消抖后为高（充电方向）；
2. `charge_current_hold`：在 CHARGE/低电状态中，充电电流 `>30 mA` 置位，`<20 mA` 释放（20–30 mA 回差）；
3. DISCHARGE 前 50 s 内检测到净充电电流（见 11.5）。

**移除判据**：COMP2 低且电流保持释放，连续 **10.4 s**（`CHARGE_POLICY_CHARGER_LOW_MS=10400`）才认定充电器移除。该长去抖用于兼容平衡充的短暂断流，避免 CHARGE→IDLE→CHARGE 反复；代价是真实拔出后最多延迟约 10.4 s 才切换。

> 代码注释仍写“5.2 s”，以 `#define` 的 10400 ms 为准。

## 11.3 状态与 FET 请求

| 状态 | 请求掩码 | LED flow | LP 阻塞 |
| --- | --- | --- | --- |
| `IDLE` | 0x00 | STANDBY | 否 |
| `CHARGE` | 0x03；近满时 0x01 | CHARGING/CHARGE_FULL | 是 |
| `DISCHARGE` | 0x03 | DISCHARGING | 是 |
| `CAL` | `s_policy.cal_fet_mask` | CAL | 是 |
| `FAULT` | 0x00 | FAULT | 是 |
| `LOW_BATTERY_CHARGE` | 0x01；DSG boost 时 0x03 | LOW_BATT | 视充电器/DSG/电流 |

模式切换、CAL、FAULT、允许掩码收紧时，策略会尝试 `BQ_ApplyFetMaskNow()` 立即写；否则走请求影子，由 500 ms RUN 脚本应用。

## 11.4 近满体二极管模式

条件（全部满足）：

- 状态 CHARGE；
- 显示 SOC `>90%`；
- 充电电流 `-20 mA < I < 220 mA`（允许未校准 CC 的负偏置）；
- CHG 被允许。

动作：请求 `CHG only`（DSG 关），让 DSG 体二极管提供额外压降，COMP2 重新可判充电器。

退出：电流 `>320 mA`、SOC `<85%`、或 CHG 不被允许。

## 11.5 放电→充电识别

- 仅在 DISCHARGE 状态、进入后的 **50 s** 窗口内（`CHARGE_POLICY_DISCHARGE_CHARGE_WINDOW_MS=50000`）；
- 净充电电流 `≥200 mA` 置位检测，`≤160 mA` 清除；
- 检测到后立即切 CHARGE；若充电器已存在或电流无效则不启用。

> 代码注释/头文件仍写“前 10 s / 100/90 mA”，以 `#define` 的 50 s、200/160 mA 为准。

## 11.6 低电充电状态

由 `Protection_IsLowBattery()` 触发（3.1 V/SOC<10%，2 帧）。

- 默认 CHG-only，不要求充电器先存在；
- DSG boost：参考节 `≥2800 mV` 且充电电流 `>200 mA` 连续 2 帧 → 请求 0x03；`<120 mA` 或电流无效 → 回 0x01；
- 2.8 V 以下绝不开放 DSG；
- LP 阻塞：充电器存在、DSG boost 开、或充电电流 `>30 mA` 时阻塞；否则允许休眠；
- 退出后进入正常 CHARGE/IDLE。

## 11.7 手动放电

手势：**短按一次，2 s 内再长按 3 s**（`GESTURE_PAIR_HOLD3`）。

- 只在 IDLE/DISCHARGE 生效；FAULT/CAL/CHARGE/低电状态拒绝；
- 充电器存在、电芯 UV、SOC 截止闩锁、数据未就绪时拒绝；
- 切换后进入 DISCHARGE（请求 0x03）或回 IDLE（请求 0）；
- 充电器插入会立即切 CHARGE 并清放电闩锁；拔出后回 IDLE，不自动恢复放电。

## 11.8 CAL 校准模式

- 调试器写 `s_policy.cal_mode=1`、`s_policy.cal_fet_mask=0x00..0x03` 进入；
- 允许绕过自检失败；BQ 硬件保护仍有效；
- 自动 LP 禁用；`CalStream` 以约 2 Hz 输出 `[CAL]` CSV；
- 开始/结束写黑匣子事件 `0x12/0x13`；
- 清除 `cal_mode` 或故障/数据不就绪时退出（记录 `CAL_END_USER/FAULT/NOTREADY/LP`）。

## 11.9 LP 唤醒复位

`ChargePolicy_OnLpWake()`：

- 清所有缓存输入；
- 中止 CAL（`CAL_END_LP`）；
- 请求并立即应用 0；
- 状态回 IDLE。

因此唤醒后不会重放休眠前的放电请求，必须由用户重新手势进入放电。

---

# 12. 低功耗管理

## 12.1 总体架构

本设计**不使用 RTC Wakeup Timer / LPTIM1**。低功耗由“**IWDG 超时复位 + 轻量 boot + STOP1**”循环实现：

```
NORM 空闲 10 s
  → PowerMode_RequestLp() / LpCycle_RequestStart()
  → 写 START 会话令牌到 BKP
  → NVIC_SystemReset()
  → 轻量 boot（HSI16，不跑 App_Init）
  → 读 RTC、BQ 嗅探、充电器/PB5 检查、30 min 监测
  → 配置 IWDG 约 30 s 超时，进 STOP1
  → IWDG 超时复位 → 下一次轻量 boot（RESUME）
  ↘ 真实事件（PB5/充电器/ALERT/监测失败）→ 写 WAKE 令牌 → 软复位 → 完整 App_Init
```

优点：不需要 RTC WUT/LPTIM，STOP1 电流低；缺点：每次唤醒都要经历一次复位与轻量初始化，RTC 绝对时间在 LSI 下会漂移。

## 12.2 跨复位会话

### BKP 布局

| BKP | 内容 |
| --- | --- |
| BKP0R | 复位原因（ResetCause 使用） |
| BKP1R | 魔数 `0x4C503033`（"LP03"） |
| BKP2R | CRC-16/CCITT（覆盖 BKP3..BKP10） |
| BKP3R | state[7:0]、anomaly_count[15:8]、flags[23:16] |
| BKP4R | `next_mark_epoch` |
| BKP5R | `lsi_hz_q16` |
| BKP6R | `last_pr[2:0]`、`last_rlr[14:3]`、uptime base 低 17 位 |
| BKP7R | `last_arm_epoch` |
| BKP8R | `last_arm_ms[9:0]`、`boot_overhead_ms[25:10]` |
| BKP9R | `wake_cause[7:0]`、`pb5_mode[9:8]`、`smba_result[11:10]`、uptime base 高位 |
| BKP10R | 会话保存序号 |
| BKP20–23 | HardFault 现场（CFSR/HFSR/MMFAR/BFAR） |

- 写序固定：魔数清零 → 数据 → CRC → 魔数 → `__DSB()`；读取时校验魔数与 CRC，失败即失效。
- 会话状态：`IDLE / START / PREP / STOPPED / PAUSED / FAULT`。
- 唤醒原因位：`BUTTON / CHARGER / ALERT / MONITOR / FAULT / SMBA`。
- 标志：`UPTIME_VALID / MARK_PENDING / FULL_WAKE / MARK_LP_ARCHIVED / FAULT`。

## 12.3 启动分类

`LpCycle_ClassifyBoot()` 的优先级（从高到低）：

| 顺序 | 条件 | 结果 |
| --- | --- | --- |
| 1 | `MARK_PENDING` 标志 | 强制 `LP_BOOT_WAKE`（保留 MONITOR/FAULT 原因） |
| 2 | HardFault/NMI | 使会话失效 → `LP_BOOT_FAULT` |
| 3 | 时基不就绪 | 使会话失效；WDG 复位→FAULT，否则 NORMAL |
| 4 | 无有效会话 | WDG 复位→FAULT，否则 NORMAL |
| 5 | 软件复位 + `START` + RTC 有效 | `LP_BOOT_START` |
| 6 | 软件复位 + `PAUSED` + `FULL_WAKE` | `LP_BOOT_WAKE` |
| 7 | WDG 复位 + `STOPPED` + 间隔为期望的 75–125%（或短间隔 0–10 s） | `LP_BOOT_RESUME` |
| 8 | PIN/BOR 复位 | 使会话失效 → NORMAL |
| 9 | 其它 WDG 复位 | 使会话失效 → FAULT |
| 10 | 其它 | NORMAL |

> 本板可能同时报告 PIN 与软件/IWDG 复位；有效令牌优先级高于 PIN，避免把正常 LP 周期误判为异常。

## 12.4 轻量 LP 启动步骤

`LpCycle_Run()`：

1. 检查会话/时基/RTC；失败 → 故障完整唤醒。
2. 若 `MARK_PENDING` → 完整唤醒（MONITOR|FAULT）。
3. RESUME：LSI 校准；连续 2 次异常 → 故障完整唤醒。
4. 置 `PREP`，清 `FULL_WAKE/FAULT`，保存会话。
5. 应用 `POWER_LP_KEEP_SWD` 的 DBG_STOP 设置。
6. 关 5 V/指示灯、PA1 高、停 COMP2、反初始化 USART1/2/CAN/DAC/TIM1/TIM2/LPTIM1，配置 PB5 EXTI5 唤醒。
7. 禁用遗留 RTC WUT。
8. 可选：`LP_SMBA_WAKE_TEST` 一次性 SMBA 测试。
9. **BQ 嗅探**：`BQ_LpSniffInit()` → `BQ_LpBootPrepare()`：
   - 强制均衡/ADC/TEMP/CC/FET 关；
   - 300 ms 建立；
   - 清 `CC_READY/XREADY/OVRD_ALERT`；
   - 返回 `load_present/chg_on`。
   嗅探失败重试一次；两次失败 → 故障完整唤醒。
10. 若 `LOAD_PRESENT && !CHG_ON` → 临时拉低 PA1、启动 COMP2、30 ms 后读方向、停 COMP2、恢复 PA1 高；判定充电器存在则完整唤醒（CHARGER）。
11. 检查 `SYS_STAT` 的 SCD/OCD/XREADY → ALERT 完整唤醒。
12. PB4 心跳脉冲 10 ms。
13. 读 RTC，更新 boot 开销 EMA（7/8，最大 5000 ms）。
14. 若 `next_mark_epoch==0`，设为 RTC+1800 s。
15. 计算距下一个 30 min 点的剩余时间；若在 ±1 s 内或已过 → `LpCycle_DoMark()`。
16. 计算睡眠目标：
    - 常规：`30000 ms − boot_overhead`；
    - 临近标记：`remaining − boot_overhead`；
    - 下限 `LP_MIN_SLEEP_MS=1000`。
17. 可选启用 SMBA。
18. `LpCycle_EnterStop(target_ms)`。

## 12.5 30 分钟监测与归档

`LpCycle_DoMark()`：

1. 置 `MARK_PENDING`、清 `MARK_LP_ARCHIVED`，保存会话并喂狗。
2. `BQ_LpMonitorRun()`：
   - 两次独立帧，VC1/VC2 原始差 ≤4 LSB；
   - 读取 VC1/VC2/VC5/BAT/TS1；
   - 结束后强制 ADC/TEMP/CC/FET 关。
   失败 → 完整唤醒（MONITOR|FAULT）。
3. `StateStore_Init/GetView`，重复标记去重。
4. `BlackBox_Init`，选择 uptime base，写一条 qualified periodic 记录（缺失的 cell3/pack 标 0 并置质量位）。
5. `LpCycle_NotePendingMarkArchived()`；`StateStore_CommitArchiveMark()`；`LpCycle_FinishMark()` 推进 `next_mark_epoch`。
6. 任何 Flash/提交失败 → 完整唤醒。

## 12.6 STOP1 与 IWDG

`LpCycle_EnterStop(target_ms)`：

1. `Watchdog_SetTimeoutMs(target_ms, LSI Hz)`：选择最小预分频使 tick ≤4095；失败 → 故障唤醒。
2. 读 RTC；失败 → 故障唤醒。
3. 最后窗口检查 PB5/ALERT：有事件 → 对应唤醒。
4. 记录 IWDG PR/RLR、arm 时间；状态置 `STOPPED`，保存会话。
5. 使能 PWR/RTCAPB/GPIOA/GPIOB/SYSCFG 的 Stop 时钟；SMBA 测试额外使能 I2C1。
6. 开中断、喂狗、`HAL_SuspendTick()`、清 SysTick pending。
7. 设置 `STOPWUCK=HSI16`、`LPMS=STOP1`、`SLEEPDEEP`、`DSB`、`WFI`。
8. WFI 后（如果是非 IWDG 唤醒）：清 SLEEPDEEP、强制 `SystemCoreClock=16 MHz`、重建 HAL tick、喂狗；处理 SMBA/PB5/PA8/SYS_STAT；否则 `LpCycle_ForceFullWake(FAULT)`。
9. 非 IWDG 唤醒一律写 WAKE 令牌并软件复位进入完整 boot；IWDG 超时则自然复位，下一次分类为 RESUME。

**IWDG 三个角色**

| 场景 | 预分频/重装 | 超时 |
| --- | --- | --- |
| 启动护栏（`Watchdog_Init`） | /256，RLR=4095 | 约 32.8 s |
| NORM 死机保险（`Watchdog_InitNorm`） | /64，RLR=4095 | 约 8.2 s |
| LP 周期（`Watchdog_SetTimeoutMs`） | 动态最小预分频 | 约 30 s（可调） |

## 12.7 唤醒注入

`LpCycle_ApplyWake()` 在 `App_Init()` 末尾执行：

- 把 LP 唤醒位映射为 `POWER_WAKE_*`（默认 RTC）；
- `PowerMode_NoteLpFullWake()`、`Button_OnWake()`、`ChargePolicy_OnLpWake()`；
- FAULT 唤醒 → 禁用自动 LP；
- 除非 MONITOR，写一条黑匣子 WAKE 记录；
- 清 `FULL_WAKE`、置 `PAUSED`，保存会话。

## 12.8 自动 LP 入口

`LpCycle_RequestStart()`：

- 时基必须就绪；
- 最多等 100 ms 让 BQ idle/I2C 空闲（期间喂狗）；
- `BQ_RestoreVoltageProtectionForLp()` 尽力恢复 OV/UV trip；
- 读 RTC，加载会话；`MARK_PENDING` 时拒绝进入；
- 新会话默认：START、next mark = now+1800 s、LSI 32000 Hz Q16、PR=6、RLR=4095、boot overhead=300 ms；
- 保存 uptime base（`App_GetUptimeSeconds()`，不含 LP 时间）；
- 禁用遗留 WUT；保存会话、喂狗、`__DSB`、`NVIC_SystemReset()`。

## 12.9 LSI 校准

仅在 RESUME 且期望间隔 ≥5 s 时进行：

- 实测间隔必须在期望的 75–125%；
- 采样频率 = `(RLR+1) × 分频 × 1000 / (elapsed − boot_overhead)`；
- 合理范围 26–34 kHz；
- EMA 7/8 平滑；
- 连续 2 次异常 → 故障完整唤醒。

## 12.10 构建宏

| 宏 | 默认 | 作用 |
| --- | --- | --- |
| `LP_RTC_USE_LSE` | 0 | 0=LSI（当前板 LSE 坏）；1=启动/选择 LSE，失败回退 LSI 并禁用 LP |
| `LP_SMBA_WAKE_TEST` | 0 | 1=首个 LP 周期做一次 SMBA host-alert 测试，EXTI5 回退 |
| `POWER_LP_KEEP_SWD` | 0 | 1=STOP1 保持 SWD 调试时钟（调试用，功耗升高） |

---

# 13. SOC / SOH 估算

## 13.1 算法库与移植边界

- 上游：`li-ion-soc-soh-toolkit/`（MIT，独立 `.git`，未跟踪）。
- 固件副本：`App/detect/bms/`，核心 `.c/.h` 与上游逐字节一致，唯一差异是 `bms_config.h`。
- 不参与编译：`bms_tune.*`、`移植示例/`、Python 校准脚本、Windows GUI。
- 升级上游时：复制核心源码，再重新应用 `bms_config.h` 的本板差异，不要整体覆盖。

## 13.2 本板配置

| 参数 | 值 | 说明 |
| --- | --- | --- |
| 化学体系 | NMC（三元锂） | 3S |
| 标称容量 | 1500 mAh | `SOC_CAPACITY_NOMINAL_MAH` |
| 更新周期 | 500 ms | `BMS_UPDATE_PERIOD_MS` |
| 标定温度点 | 5 / 25 / 45 °C | `BMS_CAL_TEMP_N=3`，仅 25 °C 有实测 |
| R0/R1 | 25 °C 实测表 | 满电起每 130 mAh 一点，共 10 点，映射到 10% SOC 网格 |
| OCV | 占位 | 沿用原库 NMC 3350 mAh 曲线，未按本电芯标定 |
| tau | 占位 | 沿用原库 |
| 均衡 | 永久关闭 | `CELLBAL1=0` |
| 持久化 | 开启 | `BMS_USE_NVM=1` |
| 调参 | 关闭 | `BMS_USE_TUNE=0` |
| 校准有效标志 | 1 | `SOC_EST_CAL_VALID=1`，SOC 可参与低电判断/显示 |

## 13.3 适配层 `soc_est.c`

### 输入

每个新发布 BQ 帧（约 500 ms）：

- 参考节 `BQ_GetRefCellMv()`：正常三节最低，`ref_cell2_only` 时 VC2；
- 电流：`SOC_EST_CURRENT_SIGN × current_ma`，库约定放电为正；
- 温度：TS1 → MF52 R-T 表插值（`SocEst_Ts1ToDeciC`）；
- 电压范围/组压和校验：正常模式要求三节 + 组压一致；VC2-only 时跳过组压门。

### 门控

- 只有 `fresh && valid` 的完整发布帧才喂算法；坏帧保持上次 SOC。
- 温度无效：SOC 仍按 25 °C 占位更新（`temp_dc=250`），**SOH 不学习**；`temp_valid=0`。
- 温度范围：−40.0…100.0 °C；超出按无效处理。
- `SocEst_IsValid()` 要求 cal_valid + frame_valid + temp_valid 三者同时为真。

### 质量

`soc_est_snapshot_t.quality`：

- `NONE`：当前无可信新样本，SOC 仅保持旧值；
- `REAL`：已发布的三节 + BAT 合成/实测帧。

`display gate`（LED）使用 `frame_valid && quality==REAL`，不是 `cal_valid`。

## 13.4 算法链

```
BMS_CAL_Init() → SOH_Init() → BMS_NVM_Init()
每帧：BMS_CAL_Update(temp)
      → SOC_AhUpdate(ref_mv, current)
      → SOH_Update(ref_mv, current, temp)   // 仅温度有效
      → SOC_GetPercent01()/SOH_GetPercent01()
```

- **SOC**：库仑积分 + 静置 OCV 重同步 + EKF；`SOC_EkfReset()` 只重置 EKF，保留 Ah 积分基准。
- **SOH**：R0 学习（电流阶跃）+ 容量学习（OCV 锚点）+ 卡尔曼融合；按温度/SOC 网格统计。
- 估算标志 `soc_estimated` 只在真实帧静置重同步后清零。

## 13.5 NVM 持久化

- 记录：132 B（12 B 头 + 120 B 载荷），补齐到 136 B 双字编程。
- 头：magic `BNM1`、版本、序号、CRC、长度。
- 载荷：学习容量、R0 表（放电/充电方向）、基线、样本计数、温度、EKF 协方差、累计充放电量、半循环计数。
- 介质：Flash 页 48/49，两槽轮转；写入前擦除整页。
- 去抖：`BMS_NVM_Task` 默认 60 s（有脏数据时）。
- 版本不匹配 → 判无效，回退标称值，不会读串。

## 13.6 遥测与校准

- 1 Hz `D,V_mV,I_mA,T_0p1C,SOC_0p01,SOH_0p01,Q_mAh,R0_mohm`；详见第 15.2 节。
- 校准流程（详见 `DOCS/SOC_TELEMETRY.md`）：
  1. 25 °C 静置，满充到 4.2 V/CV 截止；
  2. 记录 OCV-SOC 曲线；
  3. 恒流放电分段记录 R0/R1；
  4. 容量/SOH-Q 标定；
  5. 写回 `bms_config.h` 并清除旧 SOH。

## 13.7 限制

- OCV/tau 仍是占位成分，SOC 绝对精度受限；R0/R1 仅 25 °C 实测。
- SOC 只作策略启发/显示；2.8 V 电压硬保护独立兜底。
- SOH 无保护角色。
- 电流未做板级校准，SOC 积分误差需实测评估。
- 温度上拉模型未现场复核时，温度门与 SOH 学习都可能偏差。

---

# 14. 人机接口实现

## 14.1 LED 模式与亮度

`led_status.c` 用 250 Hz tick 生成 1 Hz/5 Hz 相位；主循环按状态选择 mode/flow。

| 模式/flow | PB3（LED1） | PB4（LED2） | RGB（R,G,B） | 频率 |
| --- | --- | --- | --- | --- |
| BOOT | 灭 | 1 Hz 闪 | (0,0,64) 蓝 | 1 Hz |
| STANDBY | 灭 | 常亮 | SOC 渐变，max=29 | 5 Hz 暗闪 |
| DISCHARGING | 灭 | 常亮 | SOC 渐变，max=46 | 常亮 |
| CHARGING | 灭 | 常亮 | SOC 渐变，max=46 | 1 Hz 闪 |
| CHARGE_FULL | 灭 | 常亮 | (38,38,38) 白 | 常亮 |
| CAL | 灭 | 常亮 | (48,24,0) 琥珀 | 常亮 |
| LOW_BATT | 灭 | 常亮 | (64,0,0) 红 | 5 Hz 闪 |
| FAULT | 5 Hz 闪 | 常亮/灭 | (128,0,0) 红 | 5 Hz 闪 |

- SOC 无效时的回退：STANDBY 白色 (12,12,12)、DISCHARGE 蓝色 (0,0,48)、CHARGE 绿色 (0,48,0)。
- SOC 按 1% 量化，只有颜色变化才发新 RGB 帧；相同帧抑制。
- RGB 帧 12 B/灯，USART2 中断发送；忙时跳过，下轮再发。

## 14.2 SOC 颜色渐变

```
SOC ∈ [0, 50%]:  R = max, G = max × SOC / 50%
SOC ∈ (50, 100%]: R = max × (100% − SOC) / 50%, G = max
```

- 0% = 纯红，50% = 黄（R=G=max），100% = 纯绿；
- 蓝色分量恒为 0（除 BOOT/回退色）；
- `max` 由 flow 决定（29/46 等）。

## 14.3 蜂鸣器

| 音型 | 频率 | 时序 | 触发 |
| --- | --- | --- | --- |
| `BOOT_OK` | 4 kHz | 120 ms 响、100 ms 停、120 ms 响 | 自检通过 |
| `FAULT` | 2 kHz | 400 ms 响、180 ms 停，×3 | 故障/自检失败 |
| `LP_ENTER` | 2.5 kHz | 150 ms 响 | 进入 IDLE（退出放电/CAL） |
| `WAKE` | 5 kHz | 80 ms 响 | 进入 CHARGE/DISCHARGE/CAL |

- TIM1_CH1N PWM，PSC=0，CCR=ARR/2；静音步 ARR=0。
- LP 前停 PWM、PA7 拉低；5 V 关后蜂鸣器不工作。

## 14.4 按键与手势

| 手势 | 条件 | 当前动作 |
| --- | --- | --- |
| SHORT | 按下 20–600 ms | 仅作为 PAIR 候选，无独立动作 |
| HOLD3 | 按住 ≥3 s | 产生事件，App 未消费 |
| PAIR_HOLD3 | 先短按释放，2 s 内再按住 3 s | **切换放电/待机** |
| HOLD5 | 按住 ≥5 s | 产生事件，App 未消费 |
| RELEASE_AFTER_HOLD5 | HOLD5 后 0.5 s 内释放 | 未消费 |
| TRIPLE | 1 s 内三次短按 | 产生事件，App 未消费 |

- 按键采样 4 ms，去抖 20 ms，事件队列 8 条。
- LP 中用 EXTI5 下降沿唤醒；唤醒后 `Button_OnWake()` 合成一次短按（若在时钟恢复期间已释放）。

---

# 15. 通信、日志与存储

## 15.1 USART1 日志

- 2 KB 环形缓冲；`vsnprintf` 128 B 暂存；64 B DMA 分块发送。
- 发送忙时数据留在环形缓冲；缓冲满则覆盖最旧并计数丢弃。
- 100 ms DMA 卡死超时后中止并计数。
- 主循环每圈 `App_Log_Poll()` + `App_Log_FlushSmall(4)`；CAL 时 32。
- NVIC 优先级 4；TX 用 DMA1_Ch4，RX 未使用。

## 15.2 1 Hz 遥测

格式（仅一行，约 35–49 B）：

```
D,V_mV,I_mA,T_0p1C,SOC_0p01,SOH_0p01,Q_mAh,R0_mohm\r\n
```

| 字段 | 单位 | 说明 |
| --- | --- | --- |
| `D` | — | 帧头 |
| `V` | mV | 参考节电压 |
| `I` | mA | **放电为正、充电为负** |
| `T` | 0.1 °C | 温度 |
| `SOC` | 0.01% | 0–10000 |
| `SOH` | 0.01% | 0–10000 |
| `Q` | mAh | 学到的容量；无效为 0 |
| `R0` | mΩ | 平均 R0；无效为 0 |

发帧门控：BQ valid/fresh、SOC frame_valid、温度有效、V 1500–5000 mV、|I|≤30000 mA、T −40.0…125.0 °C；任一失败跳过该秒，不发送全 0 假数据。

## 15.3 CAL CSV

- 调试器置 `s_policy.cal_mode=1`、`s_policy.cal_fet_mask` 后，`CalStream_Task` 每有新 BQ 快照（约 2 Hz）输出一行 `[CAL]` CSV。
- 行宽 <127 B，避免被日志 128 B 截断。
- `[CAL] BEGIN/END` 写黑匣子事件 `0x12/0x13`；Flash 事件延迟到 BQ idle。

## 15.4 CAN

- CubeMX 在 HSI16 下生成 CAN1 初始化（Prescaler 10、BS1 13 TQ、BS2 2 TQ，16 MHz 下 100 kbit/s）；`App_Init()` 在 `PowerMode_Init()` 切到 80 MHz 后由 `App_Can_Init()` 重写同一组 Init 字段，得到 **500 kbit/s、87.5% 采样点**。不要在 .ioc 中把标称波特率改成 500 k：CubeMX 会按 16 MHz 重新分频，80 MHz 下会变成 2.5 Mbit/s。
- `App/comm/app_can.c`：标准 11 位 ID，数据帧；0x351 故障（DLC=1）、0x370 上报控制（DLC=1）、0x371 电池数据（DLC=8）、0x372 预留控制（DLC=4）。RX 过滤器只收 0x370/0x372；ISR 只入 4 项小环，协议/发送在主循环。
- 自动 bus-off（ABOM）开启；自动重传关闭（NART），无主控时不长期占用邮箱。CAN 错误只进 `s_can` 计数，不映射为电池故障位。
- 0x01 开启 10 Hz 0x371，保持到显式 0x00；高优先级 0x351 与使能无关，变化立即发、非 0 每 100 ms 重发、恢复发 0。
- 调试变量：`s_can`（主循环状态/ISR 计数/4 项 RX 环/`last_error_code`/`last_esr`/`esr_history[8]`）、`CAN1->ESR/TSR/RF0R/BTR/MCR`、`s_led.can_linked/phase_2s`；`s_can.last_esr` 在 `CAN1_SCE_IRQHandler()` 入口、HAL 清 LEC 前抓取（TEC=bit23:16、REC=bit31:24、LEC=bit6:4、BOFF/EPVF/EWGF），10 s `[CAN] esr=...` 行直接输出；逐位错误码及 0x23 等组合的判读见 `DOCS/总体通信协议.md` 第 10.6 节。
- 硬件：TJA1044，5 V VCC（需 PB0），3.3 V VIO，STB 接地；无板载 120 Ω。LP 时 PB0 断电、CAN DeInit，节点离线。

## 15.5 黑匣子

### 记录布局（24 B，小端）

| 偏移 | 字段 | 类型 | 说明 |
| --- | --- | --- | --- |
| 0 | `seq` | u32 | 全局递增；0xFFFFFFFF 为空白 |
| 4 | `uptime_s` | u32 | 累计 NORM 秒（不含 LP） |
| 8 | `cell1_mv` | u16 | 真实或 0 |
| 10 | `cell2_mv` | u16 | 真实或 0 |
| 12 | `cell3_mv` | u16 | 真实或 0 |
| 14 | `pack_mv` | u16 | 真实或 0 |
| 16 | `cc_raw` | i16 | 原始 CC |
| 18 | `ts1_raw` | u16 | 原始 TS1 |
| 20 | `flags` | u16 | bit2:0 种类；bit5:3 旧唤醒码；bit14:6 周期性质量 |
| 22 | `crc16` | u16 | CRC-16-CCITT，覆盖前 22 B |

### 记录种类

| 值 | 名称 | 说明 |
| --- | --- | --- |
| 0 | PERIODIC | 30 min 周期记录 |
| 1 | LP_ENTER | 旧格式，复位式 LP 不写 |
| 2 | WAKE | 兼容旧记录 |
| 3 | WAKE_MASK | 新记录，wake 字段存 `POWER_WAKE_*` 位图 |
| 4 | EVENT | `flags[15:6]` 为事件码 |

### 周期性质量位（flags[14:6]）

| 位 | 名称 | 含义 |
| --- | --- | --- |
| 6 | PARTIAL | 部分数据 |
| 7/8/9 | CELL1/2/3_MISSING | 对应实测缺失（写 0） |
| 10 | PACK_MISSING | 组压缺失（写 0） |
| 11 | SOC_ESTIMATED | SOC 为估算 |
| 12 | SOC_INVALID | SOC 无效 |
| 13 | CC_INVALID | CC 无本批可信转换 |
| 14 | TS1_INVALID | TS1 无本批可信采样 |

### 事件码

| 码 | 事件 | 码 | 事件 |
| --- | --- | --- | --- |
| 0x10 | 充电器唤醒 | 0x11 | 监测唤醒 |
| 0x12 | CAL 开始 | 0x13 | CAL 结束 |
| 0x15 | ADC 重启 | 0x16 | ADC 故障 |
| 0x17 | ADC 恢复 | 0x18 | 保护 trip |
| 0x19 | 保护清除 | 0x1A | 清除失败 |
| 0x1B | 保护闩锁 | 0x1C | 软件充电 OCP |
| 0x1D | 软件放电 OCP | 0x1E | 温度抑制 |
| 0x1F | 温度恢复 | 0x24 | 低电闩锁 |
| 0x25 | 低电清除 | 0x26 | 2.8 V UV |
| 0x27 | 2.8 V UV 清除 | 0x28 | 满电指示 |
| 0x29 | 满电清除 | 0x2A | VC2 软件 OV |
| 0x2B | VC2 软件 OV 清除 | 0x20–0x23 | 旧电压告警（保留未用） |

### 存储与寿命

- 12 页 × 85 条 = 1020 条；30 min/条 ≈ **21.25 天**。
- 每跨页擦除一次，即每 85 条（约 42.5 h）擦一页。
- RAM 影子保留最近 12 条，调试器可在复位后读取。
- 上电扫描最高 `seq`，跳过 CRC 失败/空白槽。

## 15.6 StateStore

### 48 B 布局（小端）

| 偏移 | 字段 | 类型 | 说明 |
| --- | --- | --- | --- |
| 0 | `magic` | u32 | `0x4C315354`（"L1ST"） |
| 4 | `version` | u16 | v1/v2 |
| 6 | `flags` | u16 | `STATE_FLAG_*` |
| 8 | `seq` | u32 | 序号 |
| 12 | `battery_epoch` | u32 | RTC 秒 |
| 16 | `cell_mv[3]` | u16×3 | 真实或 0 |
| 22 | `pack_mv` | u16 | 真实或 0 |
| 24 | `soc01` | u16 | 0–10000 |
| 26 | `soh01` | u16 | 0–10000 |
| 28 | `temp_dc` | i16 | 0.1 °C |
| 30 | `reserved[16]` | — | v1 全 0xFF；v2 存归档元数据 |
| 46 | `crc16` | u16 | 覆盖前 46 B |

### v2 归档元数据

| 偏移 | 字段 | 说明 |
| --- | --- | --- |
| 30 | `last_mark_epoch` | RTC 秒 |
| 34 | `last_mark_id` | 单调标记 ID |
| 38 | `anomaly_count` | 连续异常，饱和 4 |
| 39 | `alarm_flags` | PENDING/LATCHED/SHUTDOWN_CONFIRMED |
| 40 | `estimate_flags` | 数据质量 |
| 41 | `mark_quality` | FULL/DEGRADED/CRITICAL |
| 42/43 | tag | 0xA2/0x5D |
| 44 | archive CRC | 覆盖 reserved[0..13] |

- 两页 × 42 槽/页 = 84 槽环形；写前擦页。
- 上电兼容 v1/v2；新写一律 v2。
- flags 包含换电/锁存/死存储/满电/SOC 有效/估算/部分电压等历史标志；当前低电闩锁为 RAM-only。

## 15.7 BMS NVM

- 132 B 块（12 B 头 + 120 B 载荷），补齐 136 B 双字编程。
- 页 48/49 两槽；`BMS_NVM_SlotWrite` 先擦页再写。
- 内容：学习容量、两方向 R0 表、基线、样本计数、温度、EKF 协方差、累计充放电、半循环。
- 60 s 去抖；只在学习结果变化后写。
- 版本不匹配判无效并回退标称值。

## 15.8 写入频率与寿命

| 区域 | 写入频率 | 擦除粒度 | 备注 |
| --- | --- | --- | --- |
| 黑匣子 | 1 条/30 min | 85 条/页 ≈ 42.5 h | 1020 条覆盖约 21 天 |
| StateStore | 30 min + LP 标记 | 42 条/页 ≈ 21 h | 与黑匣子同批 |
| BMS NVM | 学习结果变化 + 60 s 去抖 | 1 次/槽 | 充放电频繁时写入较多 |

> STM32L4 内部 Flash 的擦写寿命以数据手册为准（典型约 10k 次）。黑匣子/StateStore 按 30 min 频率寿命很长；BMS NVM 的实际寿命取决于充放电次数与学习频率，长期高频使用场景应评估两槽轮转余量。

---

# 16. 构建、烧录与调试

## 16.1 工具链

- `arm-none-eabi-gcc`（GCC 12.2.0 验证），GNU Make 4.4.1。
- 默认 `DEBUG=1`、`OPT=-Og`、`-g -gdwarf-2`；Cortex-M4F 硬浮点。
- 生成 `build/BMC_CMZY_080.elf/.hex/.bin/.map/.lst`。

## 16.2 构建命令

```sh
make -j2 all                       # 默认构建
make clean                         # 切换分支/宏后必须执行
make -j2 all POWER_LP_KEEP_SWD=1   # STOP1 保持 SWD
make -j2 all LP_RTC_USE_LSE=1      # LSE 变体（当前板 LSE 坏，不建议）
make -j2 all LP_SMBA_WAKE_TEST=1   # 一次性 SMBA 测试
```

- `GCC_PATH=<dir>` 可指定工具链。
- 没有测试目标；验证方式 = 编译 + 烧录 + 板上行为。

## 16.3 构建宏

| 宏 | 默认 | 影响 |
| --- | --- | --- |
| `POWER_LP_KEEP_SWD` | 0 | `DBGMCU_CR.DBG_STOP`；1=STOP1 保持调试时钟，功耗升高 |
| `LP_RTC_USE_LSE` | 0 | RTC 源与 LP 时基；1 时启动 LSE，失败回退 LSI 并禁用 LP |
| `LP_SMBA_WAKE_TEST` | 0 | 首个 LP 周期做一次 SMBA host-alert 测试 |

> 修改任一宏后必须 `make clean`；`build/` 不感知宏变化。

## 16.4 `app.mk` 集成

- `Makefile` 在 `C_INCLUDES` 之后、编译标志之前 `-include app.mk`。
- `APP_SOURCES` 列出 App/app、App/bsp、App/comm、App/detect 与 `bms/` 核心源文件。
- `APP_HAL_SOURCES` 追加 HAL RTC/RTC Ex/LPTIM 源。
- include 路径：`-IApp -IApp/bsp -IApp/comm -IApp/app -IApp/detect -IApp/detect/bms`。
- Makefile 用 `notdir` 扁平化目标文件 → **源文件名必须全局唯一**。

## 16.5 CubeMX 再生成规则

每次 “Generate Code” 后必须：

1. 在 `C_INCLUDES` 后、`# compile gcc flags` 前重新加入 `-include app.mk`。
2. 把 `STM32L432xx_FLASH.ld` 的 `FLASH LENGTH` 从 256K 改回 **96K**，并恢复 `_image_end ≤ 0x08018000` 断言。
3. 确认 `main.c` 三个 USER CODE 钩子仍在：`#include "app/main_app.h"`、`App_Boot();`、`App_Loop();`。
4. 保留生成的 RTC/TIM2/IWDG/I2C-DMA 初始化；App 依赖 `hrtc/htim2/hiwdg/hdma_i2c1_tx/hdma_i2c1_rx`。
5. 重新同步 `compile_commands.json`。
6. `.ioc` 的 RTC/LPTIM 源保持 **LSI**（当前死 LSE 板），`EnableCSSLSE=false`。
7. **RTC 选择补丁**：在 `HAL_RTC_MspInit` 的 USER CODE Includes 加 `#include "app/rtc_time.h"`，把生成的 `PeriphClkInit.RTCClockSelection = ...;` 替换为 `PeriphClkInit.RTCClockSelection = RtcTime_MspClockSource();`。保持 `SystemClock_Config()` HSI-only、不等待 LSE。

> `.ioc` 只代表 CubeMX 意图；运行时时钟由 App 切换为 HSE bypass + PLL 80 MHz。

## 16.6 烧录与调试

- 推荐 SEGGER Ozone + J-Link（`BMC.jdebug`，SWD 4 MHz）。
- **不要整片擦除**：页 48–63 存 NVM/StateStore/黑匣子；全片擦除会丢失校准与历史记录。
- LP 调试：
  - 默认 `POWER_LP_KEEP_SWD=0`，STOP1 会关闭调试时钟，调试器可能断开；
  - 需要观察 STOP1 时用 `POWER_LP_KEEP_SWD=1` 重新编译；
  - LP 周期中调试器连接会改变电流/唤醒行为，测功耗时必须断开。
- 启动日志：`[BOOT] app init, HW=0.80 SW=0.0.11, reset=0x..`。

## 16.7 常见问题

| 现象 | 可能原因 | 处理 |
| --- | --- | --- |
| 编译后行为与预期不符 | 切换分支/宏未 `make clean` | `make clean && make -j2 all` |
| 烧录失败/镜像过大 | 链接脚本被 CubeMX 恢复为 256K，或镜像超过 96K | 改回 96K，检查 `_image_end` |
| LSE 相关故障 | 当前板 LSE 不起振 | 保持 `LP_RTC_USE_LSE=0`；修复硬件后再切 1 |
| BQ 无响应 | REGSRC 未飞线、TS1 无上拉、PB1 脉冲缺失 | 按第 6 章 H-02/H-03 检查 |
| I2C 通信不稳 | 上拉不足/时序不符 | 检查 95 kHz、tHIGH ≥4.0 µs、外部上拉 |
| 5 V 外设不工作 | PB0 未拉高 | 检查 `SUP_5V_EN` |
| 温度异常 | TS1 上拉模型不符 | 按第 4.8 节实测并改 `SOC_EST_TS1_PULL_*` |
| STOP1 电流偏大 | SWD 保持、5 V 未关、外设未反初始化 | 检查 `POWER_LP_KEEP_SWD=0`、PB0、LP 步骤 |

---

# 第四部分 用户操作与维护

> 本部分面向电池盒的**终端用户、现场运维和售后人员**。不需要了解固件内部细节；按“现象 → 含义 → 动作”执行即可。
> 涉及拆机、SWD 烧录、SOC 校准的操作只允许受训的维护人员执行。

# 17. 电池盒使用说明

## 17.1 部件与接口识别

| 部件/接口 | 位置/标识 | 用途 | 用户是否可操作 |
| --- | --- | --- | --- |
| XT60 充放电口 | 电池盒主功率口 | 接充电器或负载 | 是 |
| 电芯抽头接口 CN1/CN2 | 4-pin | 电芯电压采样/均衡 | 否（出厂已接） |
| 按键 SW1 | 面板 | 唤醒、切换放电 | 是 |
| LED1（PB3） | 面板 | 故障指示 | 观察 |
| LED2（PB4） | 面板 | 运行/心跳指示 | 观察 |
| RGB 灯 | 面板 | 电量颜色/状态 | 观察 |
| 蜂鸣器 | 面板 | 提示音 | 听 |
| UART 口 U18 | 4-pin | 日志/遥测/校准 | 维护人员 |
| SWD 口 CN5 | 4-pin | 烧录/调试 | 维护人员 |
| CAN 口 CN6 | 2-pin | 预留 | 维护人员 |

> 电芯抽头接口带电，**禁止在充放电过程中插拔**；禁止反接。

## 17.2 首次使用与上电检查

1. 确认电池盒外观无破损、连接器无松动、XT60 无短路/异物。
2. 接入负载或按一下按键唤醒。
3. 正常上电现象：
   - PB4（LED2）1 Hz 闪烁；
   - RGB 蓝色 1 Hz 闪烁（启动阶段）；
   - 自检通过后听到 **4 kHz 双短鸣**；
   - 约 2 s 后进入正常状态：PB4 常亮，RGB 按 SOC 显示颜色。
4. 若上电后立即红灯 5 Hz + 三声长鸣：进入故障态，按第 19 章处理。

## 17.3 充电操作

1. 将匹配的充电器接入 XT60 充放电口。
2. 电池盒自动识别充电器并进入充电：
   - RGB 以 **1 Hz 闪烁**，颜色随 SOC 从红→黄→绿变化；
   - 可能听到一声 5 kHz 短鸣（进入充电提示）。
3. 接近充满时：
   - 充电电流减小；
   - 满足条件后 RGB 变为**白色常亮**（满电指示）；
   - 满电只是提示，不会主动切断充电；BQ 硬件 OV 4.25 V/节仍是最终保护。
4. 拔除充电器：
   - 充电器移除检测最长约 10.4 s（为兼容平衡充的短暂断流）；
   - 之后回到待机，RGB 转为暗闪的 SOC 颜色。

**充电注意事项**

- 使用与 3S NMC 匹配的充电器（12.6 V CV，建议限流 ≤5 A；软件充电 OCP 为 5.5 A/1 s）。
- 充电温度窗口 4.0–54.0 °C；过冷/过热时禁止充电，等待温度恢复（6.0–52.0 °C 回差）。
- 充电中不要插拔电芯抽头，不要覆盖散热。
- 若充电器接入后 RGB 一直红色 5 Hz 且 PB3 不闪：可能是低电充电状态或温度禁止，见第 19 章。

## 17.4 放电操作

### 进入放电

1. 确认负载已正确接入 XT60，负载电流在允许范围内。
2. **短按一次按键**（约 20–600 ms），松开；
3. 在 **2 s 内再次按住按键 3 s**（PAIR_HOLD3 手势）；
4. 听到 5 kHz 短鸣，RGB 转为**常亮**的 SOC 颜色，表示进入放电。

### 退出放电

- 用同样的手势（短按一次，2 s 内再按住 3 s）切换回待机；
- 或拔除负载后等待自动进入待机/休眠；
- 插入充电器会立即切到充电并退出放电，拔出后保持待机（不会自动恢复放电）。

### 放电注意事项

- 软件放电 OCP 为 33 A/500 ms；硬件 OCD 37.3 A/320 ms、SCD 44.7 A/100 µs。不要依赖这些阈值作为正常工作电流。
- 低电量时（参考节 <3.1 V 或 SOC<10%）进入低电充电状态，放电被禁止；RGB 红色 5 Hz，需尽快充电。
- 参考节 <2.8 V 时立即禁止放电（即使充电电流很大也不开放）。
- 温度超出 4.0–54.0 °C 时禁止放电。

## 17.5 待机、休眠与唤醒

### 自动休眠

- 无充电、无放电、无按键操作、自检完成、无保护/存储阻塞时，**空闲 10 s** 自动进入 LP。
- 休眠后：
  - RGB 熄灭（5 V 关闭）；
  - LEDs 熄灭；
  - PB4 每约 30 s 闪一下（10 ms 心跳，表示 IWDG 周期仍在运行）；
  - 蜂鸣器不工作。

### 唤醒

| 唤醒源 | 动作 |
| --- | --- |
| 按键 | 按一下 SW1（EXIT5 下降沿） |
| 充电器 | 接入充电器（COMP2/LOAD_PRESENT 判定） |
| BQ 告警 | SCD/OCD/XREADY（OV/UV 在 LP 中不直接唤醒，由 30 min 监测处理） |
| 30 min 监测失败 | 内部故障唤醒 |

### 唤醒后

- 重新走完整启动（蓝闪 → 自检 → 双短鸣 → 正常）；
- 策略复位为 IDLE，**不会自动恢复休眠前的放电**；需要重新手势进入放电；
- 若因故障唤醒，自动 LP 会被禁用，直到复位/故障清除。

## 17.6 长期存放与运输

> 以下为维护建议；固件不强制限制存放 SOC。

| 项目 | 建议 |
| --- | --- |
| 存放 SOC | 40–60%（约 3.6–3.8 V/节） |
| 存放温度 | 0–25 °C，避免阳光直射/高温 |
| 湿度 | 干燥、无凝露 |
| 补电 | 每 3 个月检查并补电至 40–60% |
| 运输 | 断开负载，避免挤压/短路；按锂电池运输规定 |
| 长期不用 | 不要满电或空电存放；不要接负载 |

## 17.7 使用边界与安全

- 不要短路 XT60、不要反接充电器、不要浸水、不要拆解电芯。
- 不要使用非匹配充电器（电压/电流/接口）。
- 充放电时保持通风；发现鼓包、异味、异常发热立即停止使用。
- 电池盒内部的保护不能替代外部保险丝/线束保护；负载侧应有过流/短路保护。
- 非专业人员不要连接 SWD/UART 或修改固件。

---

# 18. 指示灯、蜂鸣器与按键含义总表

## 18.1 快速对照表

| 状态/事件 | PB3（LED1） | PB4（LED2） | RGB 颜色/亮度 | 蜂鸣器 | 含义 | 用户动作 |
| --- | --- | --- | --- | --- | --- | --- |
| 上电/启动 | 灭 | 1 Hz 闪 | 蓝色 (0,0,64) 1 Hz | — | 初始化/自检中 | 等待 |
| 自检通过 | 灭 | 1 Hz→常亮 | 蓝色保持约 2 s | 4 kHz 双短鸣 | 启动成功 | 无 |
| 正常待机 | 灭 | 常亮 | SOC 渐变，暗闪 5 Hz（max 29） | — | 待机，可充电/放电 | 需要放电时做手势 |
| 充电中 | 灭 | 常亮 | SOC 渐变，1 Hz 闪（max 46） | 进入时 5 kHz 短鸣 | 正在充电 | 无需操作 |
| 近满/充满 | 灭 | 常亮 | 白色 (38,38,38) 常亮 | — | 已充满/接近充满 | 可拔充电器 |
| 放电中 | 灭 | 常亮 | SOC 渐变，常亮（max 46） | 进入时 5 kHz 短鸣 | 正在放电 | 无需操作 |
| 低电量 | 灭 | 常亮 | 红色 (64,0,0) 5 Hz 闪 | — | 电量低，禁止放电 | 尽快充电 |
| 故障 | 5 Hz 闪 | 灭 | 红色 (128,0,0) 5 Hz 闪 | 2 kHz 三长鸣 | 保护/硬件故障 | 按第 19 章处理 |
| 退出放电/校准 | 灭 | 常亮 | SOC 暗闪 | 2.5 kHz 短鸣 | 回到待机 | 无 |
| 校准 | 灭 | 常亮 | 琥珀色 (48,24,0) 常亮 | — | 维护校准模式 | 仅维护人员 |
| 休眠 | 灭 | 每 ~30 s 10 ms 心跳 | 灭 | — | LP 值守 | 按键/充电器唤醒 |

> PB3/PB4 的具体颜色以实物为准；本文按“故障/运行”功能描述。

## 18.2 逐场景说明

### 启动阶段

- 上电或唤醒后，PB4 以 1 Hz 闪烁，RGB 蓝色 1 Hz 闪烁。
- 自检内容包括：RTC 时基、BQ 链路/首帧、COMP2、黑匣子区。
- 通过：4 kHz 双短鸣；约 2 s 后 PB4 常亮，RGB 进入待机颜色。
- 失败：RGB/ PB3 红灯 5 Hz，2 kHz 三长鸣；按第 19 章排查。

### 待机

- PB4 常亮 = 固件在正常运行。
- RGB 以 5 Hz 暗闪显示 SOC：红色电量低，黄色约一半，绿色电量高。
- 10 s 无操作后自动休眠。

### 充电

- RGB 1 Hz 闪烁，颜色随 SOC 变化；充满后白色常亮。
- 充电器移除后最多约 10.4 s 才回到待机，属正常去抖。

### 放电

- RGB 常亮显示 SOC。
- 放电期间不会自动休眠；退出放电后 10 s 才进入休眠。

### 低电量

- RGB 红色 5 Hz 闪，但 PB3 不闪、蜂鸣器不响。
- 放电被禁止；接入充电器可恢复。
- 参考节 <2.8 V 时即使有大电流也不开放放电。

### 故障

- PB3 5 Hz + RGB 红色 5 Hz + 三声 2 kHz 长鸣。
- 与低电量的区别：故障有 PB3 闪烁和蜂鸣器；低电量没有。

### 校准

- 仅当维护人员通过调试器进入 CAL 模式时出现琥珀色常亮。
- 校准期间自动休眠禁用；BQ 硬件保护仍有效。

### 休眠

- 所有灯灭；PB4 每约 30 s 有一次极短（10 ms）的闪，属正常心跳。
- 按按键或接充电器唤醒。

## 18.3 蜂鸣器音型

| 声音 | 频率/节奏 | 含义 | 用户动作 |
| --- | --- | --- | --- |
| 双短鸣 | 4 kHz，响 120 ms / 停 100 ms / 响 120 ms | 启动自检通过 | 无 |
| 三长鸣 | 2 kHz，响 400 ms / 停 180 ms，×3 | 故障/自检失败 | 按第 19 章处理 |
| 单短鸣（高） | 5 kHz，80 ms | 进入充电/放电/校准 | 无 |
| 单短鸣（低） | 2.5 kHz，150 ms | 退出放电/校准，回到待机 | 无 |
| 偶发短鸣 | 5 kHz 或 2.5 kHz | VC5/BAT 异常时的内部诊断提示 | 若频繁出现，记录并联系售后 |

## 18.4 按键操作

| 操作 | 手势 | 作用 |
| --- | --- | --- |
| 短按 | 20–600 ms | 无独立动作；作为“短按+长按”组合的第一步 |
| 切换放电 | 短按一次，2 s 内再按住 3 s | 待机↔放电 |
| 唤醒 | 短按 | 从休眠唤醒 |
| 长按 5 s | 按住 ≥5 s | 当前固件未分配动作 |
| 三连击 | 1 s 内三次短按 | 当前固件未分配动作 |

> 手势失败时，先确认按键回弹正常、短按与长按之间不超过 2 s；在充电、低电、故障、校准状态下不允许切换放电。

## 18.5 SOC 颜色说明

| 颜色 | 大致 SOC | 说明 |
| --- | --- | --- |
| 红 | 0–25% | 电量低，尽快充电 |
| 橙/黄 | 25–60% | 中等电量 |
| 黄绿 | 60–85% | 电量较高 |
| 绿 | 85–100% | 电量高 |
| 白色常亮 | 满电指示 | 不是 SOC 渐变，是充满提示 |
| 蓝色闪 | 启动 | 不是 SOC |
| 红色 5 Hz + PB3 | 故障 | 不是 SOC |

> 若 RGB 显示为固定的暗白/蓝/绿且不随充放电变化，说明 SOC 估算当前无效（回退色），见第 19.6 节。

---

# 19. 灯效异常与故障处置

## 19.1 快速排障流程

```mermaid
flowchart TD
    A["观察灯效"] --> B{"所有灯都不亮?"}
    B -- 是 --> C["是否在休眠?<br/>按按键/接充电器"]
    C --> D{"唤醒后有灯?"}
    D -- 否 --> E["检查电池电压/保险丝/<br/>5 V 使能; 接 UART 看日志"]
    D -- 是 --> F["正常"]
    B -- 否 --> G{"PB3 5 Hz 闪?"}
    G -- 是 --> H["故障态: 断开负载/充电器,<br/>静置后重试; 仍故障→售后"]
    G -- 否 --> I{"RGB 红色 5 Hz?"}
    I -- 是 --> J["低电量: 接充电器"]
    I -- 否 --> K{"PB4 一直 1 Hz?"}
    K -- 是 --> L["启动/自检未完成:<br/>检查 BQ/温度/日志"]
    K -- 否 --> M["按颜色/闪烁判断"]
```

## 19.2 灯全不亮

| 可能原因 | 判断 | 处理 |
| --- | --- | --- |
| 处于休眠 | PB4 每 ~30 s 有 10 ms 心跳 | 按按键或接充电器唤醒 |
| 电池电压过低/保险丝断 | 无心跳、无日志 | 测量电池电压、检查 F2 |
| 5 V 未使能 | 有日志但 RGB/蜂鸣器不工作 | 检查 PB0/`SUP_5V_EN` |
| 固件未启动/时钟降级 | 无日志、故障灯也不亮 | 接 SWD 查看；检查 HSE/PLL |
| LED 硬件故障 | 其它功能正常 | 送修 |

## 19.3 PB4 一直 1 Hz 闪

- 启动/自检未完成；常见于 BQ 通信失败、首帧未发布、RTC 时基异常。
- 处理：
  1. 接 UART（115200 8N1）查看 `[BOOT]`/`[BQ]`/`[FAULT]`；
  2. 检查 BQ 供电（REGSRC 飞线）、TS1 上拉、PB1 boot 脉冲；
  3. 检查温度是否在允许范围；
  4. 若自检失败项为 `BQ_DATA`，等待 BQ ADC 建立/重试；持续失败→售后。

## 19.4 PB3 5 Hz 闪（故障态）

| 伴随现象 | 可能原因 | 处理 |
| --- | --- | --- |
| RGB 红 5 Hz + 三声长鸣 | 保护 trip/硬件故障 | 断开负载/充电器，静置 1 min，重新上电；仍故障→售后 |
| 仅 PB3 闪，无 RGB | LED/驱动异常或特定故障 | 接 UART 查看 `[FAULT]` |
| 充电时出现 | BQ OV/OCD/SCD、温度、软件 OCP | 拔充电器，检查温度/电流；仍故障→售后 |
| 放电时出现 | 软件/硬件过流、短路、温度 | 断开负载，检查线束；仍故障→售后 |

**故障分级**

| 级别 | 例子 | 恢复方式 |
| --- | --- | --- |
| 自恢复 | 温度过高/过低、充电器移除、低电、UV | 条件恢复后自动 |
| 重新上电可清 | 软件 OCP（RAM 闩锁）、部分 BQ 闩锁 | 断开负载/充电器，重新上电 |
| 需售后/调试器 | BQ 通信、ADC stuck、Flash 故障、需显式清除的软件 OCP | SWD/专用工具 |

## 19.5 RGB 红 5 Hz 但 PB3 不闪

- 这是**低电量充电状态**，不是故障。
- 放电被禁止；接入充电器即可。
- 若充电器已接但仍红闪：检查温度（4–54 °C）、充电器电压/极性、BQ 是否闩锁。

## 19.6 RGB 颜色不随 SOC 变化

| 现象 | 含义 | 处理 |
| --- | --- | --- |
| 待机时暗白 (12,12,12) 闪 | SOC 无效，回退色 | 检查 BQ 数据/温度/校准 |
| 放电时蓝色 (0,0,48) 常亮 | SOC 无效，回退色 | 同上 |
| 充电时绿色 (0,48,0) 闪 | SOC 无效，回退色 | 同上 |
| 颜色长期不变但亮度正常 | SOC 量化/估算停滞 | 接 UART 看 `[SOC]` 的 `fv/tv/cv/upd` |

SOC 无效常见原因：BQ 帧不新鲜、温度无效、参考节无效、校准未完成。SOC 无效不影响 2.8 V 电压硬保护。

## 19.7 充满后不转白色/一直白色

| 现象 | 可能原因 | 处理 |
| --- | --- | --- |
| 充到 4.2 V 仍不白 | SOC/电压条件未满足 30 s、电流不在 −20…75 mA | 继续观察；检查 `[PROT]` 的满电事件 |
| 一直白色但不拔充电器 | 满电指示不主动切断充电 | 正常；需要时手动拔除 |
| 白色后电流增大仍白 | 清除条件 >150 mA/2 帧未满足 | 检查充电器/负载 |

## 19.8 无法放电

| 检查项 | 说明 |
| --- | --- |
| 手势是否正确 | 短按一次，2 s 内再按住 3 s |
| 是否在充电 | 充电器存在时禁止切换放电 |
| 是否低电 | 参考节 <3.1 V 或 SOC<10% → 低电状态，禁止放电 |
| 是否 2.8 V 以下 | 立即禁放，必须充电 |
| 温度 | 4–54 °C 之外禁放 |
| 故障 | PB3 5 Hz → 按故障处理 |
| 数据未就绪 | BQ 帧不新鲜/ADC 恢复中，等待 |

## 19.9 无法充电

| 检查项 | 说明 |
| --- | --- |
| 充电器 | 12.6 V CV、极性正确、接口匹配 |
| 温度 | 4–54 °C 之外禁充；等待恢复 |
| BQ 闩锁 | OV/UV/OCD/SCD 可能禁止 CHG |
| 低电状态 | 默认 CHG-only，应允许充电；若不允许，检查保护闩锁 |
| 充电器检测 | 电流 <30 mA 时 COMP2 可能无法保持；观察 RGB 是否进入充电 |
| 硬件 | REGSRC/TS1 上拉/REGOUT、FET 驱动 |

## 19.10 蜂鸣器异常

| 现象 | 含义 | 处理 |
| --- | --- | --- |
| 三声 2 kHz 长鸣 | 故障 | 按故障处理 |
| 频繁短鸣 | VC5/BAT 异常诊断提示 | 记录频率/场景，联系售后 |
| 长鸣不停 | 固件/驱动异常 | 断电重启；仍异常→售后 |
| 完全不响 | 5 V 关闭/蜂鸣器故障 | 确认非休眠；检查 5 V；送修 |

## 19.11 UART 无输出

1. 确认接线：U18 的 TX/RX/GND，115200 8N1，3.3 V 电平。
2. 确认 5 V 已使能（U18 的 +5 V 由 PB0 控制）。
3. 确认设备已唤醒（休眠时日志停）。
4. 若仍无输出：检查固件是否启动、SWD 是否可连接、时钟是否降级。

---

# 20. 维护、校准与安全

## 20.1 日常检查

| 周期 | 检查项 |
| --- | --- |
| 每次使用前 | 外观、XT60/线束、异味、异常发热 |
| 每月 | 充放电灯效、蜂鸣器、按键手感、连接器氧化 |
| 每 3 个月（存放） | 补电至 40–60%，检查鼓包/漏液 |
| 每年（高频使用） | 容量/SOH 评估、连接器/焊点检查 |

## 20.2 清洁与存放

- 用干燥软布清洁外壳；禁止水洗、溶剂、压缩空气直吹连接器。
- 存放于 0–25 °C、干燥、无凝露环境；避免金属物短路 XT60。
- 长期存放前断开负载，电量保持 40–60%。

## 20.3 电量显示校准（维护人员）

1. 通过 UART1 连接上位机，确认 `D` 帧遥测正常。
2. 在 25 °C 环境静置，按 `DOCS/SOC_TELEMETRY.md` 的流程做满充/分段放电。
3. 用调试器进入 CAL 模式（`s_policy.cal_mode=1`，`cal_fet_mask` 选择充/放）。
4. 记录 OCV-SOC、R0/R1、容量数据，写回 `bms_config.h` 并重新编译。
5. 清除旧 SOH 学习结果后重新上电。
6. 校准后验证：充放电灯效、SOC 方向、温度门、2.8 V 保护。

> 校准不会关闭 BQ 硬件保护；但仍应在安全台架、有人值守条件下进行。

## 20.4 固件升级（维护人员）

1. 使用 SWD/J-Link + Ozone 或 `make` + 烧录工具。
2. **不要整片擦除**：页 48–63 保存校准/黑匣子/状态；使用扇区擦除或保留这些页。
3. 烧录后检查启动日志版本号：`[BOOT] ... HW=0.80 SW=x.y.z`。
4. 升级后执行一次充放电自检，确认保护/灯效/遥测正常。
5. 若升级后行为异常：`make clean` 重新构建，确认分支/宏正确。

## 20.5 安全警告

> **危险**
> - 电芯短路可产生数百安培电流，可能起火/爆炸。
> - 禁止反接充电器、刺穿/挤压/拆解电芯、浸水、在高温环境充放电。
> - 电池盒内部没有用户可维修部件；异常时联系专业人员。
> - 保护电路不能替代外部保险丝、线束保护和正确的充电器。

## 20.6 维护周期建议

| 项目 | 建议周期 | 备注 |
| --- | --- | --- |
| 外观/连接器检查 | 每月 | 氧化/松动/破损 |
| 满充满放一次 | 每 3 个月 | 刷新 SOC/SOH 参考 |
| 存放补电 | 每 3 个月 | 40–60% |
| 校准 | 每年或更换电芯后 | 维护人员 |
| 固件版本核对 | 每次维修 | 记录版本/分支/commit |

---

# 第五部分 设计决策、限制与附录

# 21. 设计决策与已知限制

## 21.1 关键设计决策与权衡

| 决策 | 内容 | 原因 | 代价/边界 |
| --- | --- | --- | --- |
| VC2-only 回退 | VC5/BAT 不可信时，保护/SOC 只使用实测 VC2 | VC5/CELL3 与 BAT 存在间歇异常，不能让其污染保护 | 失去三节最低值信息；真实 VC5 异常由 30 min 监测/硬件 UV 兜底 |
| BQ OV/UV 退避 | 异常时写 `OV_TRIP=0xFF/UV_TRIP=0x00`，软件 VC2 OV/UV 接管 | BQ 全局 OV/UV 无法归因，可能被 VC5 假触发 | 退避期间失去 BQ 硬件 OV/UV；写/读失败则 fail-closed |
| Fake switch | 对 `SYS_CTRL2` 做同值重写 | 扰动可能卡住的 VC5/BAT 前端 | 不改变 FET 状态；无法覆盖 BQ 硬件 OV/UV 闩锁 |
| 低电充电状态 | 3.1 V/SOC<10% 进入 CHG-only，DSG 条件恢复 | 解决 boot 时 CHG/充电器检测死锁 | 低电闩锁为 RAM-only；复位后不恢复 |
| 长充电器移除去抖 | 10.4 s | 兼容平衡充的短暂断流 | 真实拔出延迟最多约 10.4 s |
| 放电→充电 50 s 窗口 | 进入放电后 50 s 内识别外部充电 | 避免误判/漏判 | 50 s 后插入充电器仍走 COMP2/电流保持 |
| 满电仅指示 | 4.15 V/98% + 小电流 30 s 白灯；不切 CHG | 避免 CV 末端反复开关 | 依赖充电器自身终止；BQ OV 4.25 V 兜底 |
| 复位式 LP | IWDG 约 30 s 复位 + 轻量 boot + STOP1 | 无需 RTC WUT/LPTIM；STOP1 电流低 | 每次唤醒经历复位；LSI 下时间漂移 |
| 均衡永久关闭 | `CELLBAL1=0` | 本板不需要/不安全 | 电芯长期不一致只能靠筛选/维护 |
| 2.8 V 纯电压硬 UV | 不依赖 SOC，立即禁放 | SOC 可能无效/漂移 | 低电时可能提前禁放；恢复需 3.0 V/2 帧 |
| 温度无效即禁止 | 传感器无效 2 s 后 CHG+DSG 都关 | fail-closed | 传感器故障会导致无法使用；需维护 |

## 21.2 已删除机制的“墓碑清单”

以下机制在历史分支/旧文档中存在，**当前固件没有**，不得据此排障或配置：

| 已删除 | 说明 |
| --- | --- |
| `bq_anomaly.c/.h` | 部分电压异常闩锁/归档模块；当前树不存在 |
| `BQ_BATCH_PARTIAL_VC5_PACK` | partial 批次枚举；当前只有 INVALID/FULL_CANDIDATE/FULL_REAL_OK |
| 2 A 软件 OCP | 旧的低门槛 OCP；当前为 5.5 A 充/33 A 放 |
| 9 帧确认/60 s/2 min/5 min 闩锁 | 旧电压告警策略；当前无 |
| 电压告警事件 0x20–0x23 | 保留码但不再写入 |
| 主动均衡 | 永久关闭，无 API |
| SOC 5%/0% 截止 | 未实现；只有 2.8 V 硬 UV 和 3.1 V/SOC<10% 低电状态 |
| RTC WUT / LPTIM1 LP | 当前 LP 由 IWDG 复位驱动；LPTIM1 停用 |
| `timebase.c` / `lp_stage` / `lp_test_mode` | 已删除，不得重新引入 |
| 部分电压自动 LP 例外 | 已删除；以 `auto_lp_block` 为准 |

## 21.3 硬件限制

| 编号 | 限制 | 影响 |
| --- | --- | --- |
| H-01 | LSE 不起振 | RTC 走 LSI，30 min 为相对时间；LP 绝对时间漂移 |
| H-02 | REGSRC 未接 VBAT | 必须飞线，否则 FET 无驱动 |
| H-03 | TS1 无外部上拉 | 必须外加，否则 BQ 不 boot |
| H-04 | I2C tHIGH 裕量小 | 必须用 95 kHz 配置 |
| H-05 | 5 V 默认关 | 依赖 PB0 初始化 |
| H-06 | PA1 双功能 | 运行中不可随意翻转 |
| H-07 | PA8 仅事件 | 不能唤醒 STOP1 |
| H-08 | CAN 无终端 | 需线束其它节点提供 120 Ω |
| H-09 | WS2812 VIH 裕量 | 3.3 V 驱动 5 V 灯，需实测 |
| H-10 | DAC 内部模式 | 不参与 COMP2，勿改 |
| H-11 | Flash 96 KB | 镜像超限/整片擦除风险 |
| H-12 | 温度上拉模型 | 需实测，否则温度门偏差 |
| H-13 | 分流热 | 大电流需评估 R2/R26 温升 |
| H-14 | 无充电过流硬件 | 依赖软件 OCP/充电器/保险丝 |

## 21.4 代码、注释与旧文档不一致清单

> 本文正文按**代码实际值**记述。下列差异用于排障时避免被注释/旧文档误导。

| 项目 | 代码实际 | 注释/旧文档 | 处理 |
| --- | --- | --- | --- |
| `BQ_DEFAULT_FET_MASK` | `BQ_FET_MASK_NONE`（0x00） | `CLAUDE.md` 曾写 `ALL` | 以头文件为准；`ChargePolicy_Init` 也请求 0 |
| 充电器移除去抖 | `CHARGE_POLICY_CHARGER_LOW_MS=10400 ms` | 注释/旧文 5.2 s | 以 10.4 s 为准 |
| 放电→充电窗口 | `50000 ms`，200/160 mA | 注释/头文件 10 s，100/90 mA | 以 50 s、200/160 mA 为准 |
| SCD 延时 | 100 µs（PROTECT1=0x89，SCD_D=01） | `bq_ic.c` 注释 70 µs | 以数据手册 100 µs 为准 |
| 自动 LP 空闲 | `APP_IDLE_LP_MS=10000 ms` | 部分旧文 5 s | 以 10 s 为准 |
| `BQ_PrepareForLpMask` | 旧 API，仅兼容 | `PINMAP.md` 曾说 LP 使用它 | 当前 LP 用 `BQ_LpBootPrepare/BQ_LpMonitorRun` |
| 旧文档正文 | — | BATTERY_PROTECTION §5–6、POWER_MODE §3、SYSTEM_STATES §1.6.4 仍写 partial/2 A OCP/9 帧/2 min/5 min | 以本文第 21.2 节为准 |
| `CLAUDE.md` | 本地、git-ignored | 部分段落自述“旧文本”，且含 `BQ_DEFAULT_FET_MASK=ALL` 等陈旧值 | 仅作索引，关键值以源码为准 |

## 21.5 未验证项与风险

| 项目 | 状态 | 建议 |
| --- | --- | --- |
| 自动化测试 | 无 | 依赖台架/板上验证 |
| 台架验收 | 不完整 | 按第 21.6 节的清单补测 |
| OCV/tau | 占位 | 按 SOC_TELEMETRY 标定 |
| R0/R1 | 仅 25 °C 实测 | 补 5/45 °C 或按温度模型 |
| 电流精度 | 未板级校准 | 用已知电流源校准/记录 |
| NTC 上拉模型 | 未现场复核 | 25 °C 三点比对 |
| 分流热 | 未实测 | 30 A 持续温升测试 |
| WS2812 VIH | 未批量验证 | 高低温/批次测试 |
| CAN | 未启用/未验证终端 | 整车线束联调 |
| LP 电流 | 未给出实测值 | 断开调试器测 STOP1 电流 |

## 21.6 建议的补充验证清单

1. 充电：0.5 A/2 A/5 A 三档，观察 CHARGE/近满/满电/拔除时序。
2. 放电：5 A/20 A/30 A，记录 FET/分流温升与软件 OCP。
3. 保护：模拟 UV/OV/OCD/SCD/软件 OCP/温度越界，确认 FET 关断与恢复。
4. LP：30 s 周期、PB5 唤醒、充电器唤醒、30 min 监测、掉电恢复。
5. Flash：黑匣子跨页擦除、StateStore v1/v2、BMS NVM 掉电。
6. SOC：满充满放曲线、静置 OCV 重同步、温度无效行为。
7. HMI：全部灯效/蜂鸣/手势，含 SOC 无效回退。
8. 硬件：REGSRC/TS1 飞线、I2C 眼图、5 V/3.3 V 纹波、CAN 终端。

---

# 22. 附录

## 附录 A：参数速查

### A.1 调度与采样

| 参数 | 值 | 文件 |
| --- | --- | --- |
| `APP_TICK_HZ` | 250 | `board.h` |
| `APP_TICK_MS` | 4 | `board.h` |
| `APP_BQ_READ_PERIOD_MS` | 500 | `board.h` |
| `APP_BQ_STALE_MS` | 2000 | `board.h` |
| `BQ_ADC_SETTLE_MS` | 300 | `board.h` |
| `APP_BB_PERIOD_MS` | 1800000（30 min） | `board.h` |
| `APP_IDLE_LP_MS` | 10000（10 s） | `main_app.c` |
| `APP_DIAG_LOG_PERIOD_MS` | 10000（10 s） | `main_app.c` |
| BQ 转换 | 250 ms | BQ 数据手册 |

### A.2 保护

| 参数 | 值 | 文件 |
| --- | --- | --- |
| `PROT_OCP_CHG_MA/MS` | 5500 mA / 1000 ms | `protection.h` |
| `PROT_OCP_DSG_MA/MS` | 33000 mA / 500 ms | `protection.h` |
| `PROT_OCP_CONFIRM_FRAMES` | 2 | `protection.h` |
| `PROT_OCP_IMPLAUSIBLE_MA` | 60000 mA | `protection.h` |
| `PROT_TEMP_*` | 4.0–54.0 °C，回差 2 °C，2 s | `protection.h` |
| `PROT_CELL_UV_MV` | 2800 mV | `protection.h` |
| `PROT_CELL_UV_RECOVER_MV` | 3000 mV / 2 帧 | `protection.h` |
| `PROT_EARLY_SOC_01` | 1000（10%） | `protection.h` |
| `PROT_EARLY_CELL_MV` | 3100 mV | `protection.h` |
| `PROT_CELL_OV_MV` | 4250 mV / 2 帧 | `protection.h` |
| `PROT_FULL_*` | 98% / 4150 mV / 75 mA / 30 s | `protection.h` |

### A.3 充电策略

| 参数 | 值 | 文件 |
| --- | --- | --- |
| 充电器移除去抖 | 10400 ms | `charge_policy.c` |
| 电流保持 | >30 mA 置位，<20 mA 释放 | `charge_policy.c` |
| 近满进入 | SOC>90%，−20…220 mA | `charge_policy.c` |
| 近满退出 | I>320 mA 或 SOC<85% | `charge_policy.c` |
| 低电 DSG 恢复 | >200 mA/2 帧，≥2.8 V | `charge_policy.c` |
| 低电 DSG 关闭 | <120 mA 或电流无效 | `charge_policy.c` |
| 放电→充电窗口 | 50000 ms，200/160 mA | `charge_policy.c` |

### A.4 LP

| 参数 | 值 | 文件 |
| --- | --- | --- |
| `LP_BASE_CYCLE_MS` | 30000 | `lp_cycle.c` |
| `LP_MIN_SLEEP_MS` | 1000 | `lp_cycle.c` |
| `LP_MARK_TOLERANCE_MS` | 1000 | `lp_cycle.c` |
| `LP_CHARGER_SETTLE_MS` | 30 | `lp_cycle.c` |
| `LP_BOOT_OVERHEAD_MAX_MS` | 5000 | `lp_cycle.c` |
| `LP_HEARTBEAT_MS` | 10 | `lp_cycle.c` |
| 30 min 标记 | 1800 s | `lp_cycle.c` |
| LSI 合理范围 | 26–34 kHz | `lp_cycle.c` |
| IWDG 启动/NORM | ~32.8 s / ~8.2 s | `watchdog.c` |

### A.5 Flash

| 区域 | 地址范围 | 大小 |
| --- | --- | --- |
| 应用 | `0x08000000–0x08017FFF` | 96 KB |
| BMS NVM | `0x08018000–0x08018FFF` | 4 KB |
| StateStore | `0x08019000–0x08019FFF` | 4 KB |
| 黑匣子 | `0x0801A000–0x0801FFFF` | 24 KB |

## 附录 B：故障位、保护原因与质量枚举

### B.1 故障位（`board.h`）

| 位 | 名称 | 含义 | UI |
| --- | --- | --- | --- |
| 0 | `BQ_COMM` | BQ 通信/配置失败 | 红/FAULT |
| 1 | `BQ_XREADY` | BQ 未就绪 | 红/FAULT |
| 2 | `BQ_OV` | BQ 过压闩锁 | 视组合 |
| 3 | `BQ_UV` | BQ 欠压闩锁 | UV-only 允许 CHG |
| 4 | `BQ_SCD` | 放电短路 | 红/FAULT |
| 5 | `BQ_OCD` | 放电过流 | 红/FAULT |
| 6 | `TEMP` | 温度无效/禁止 | 红/FAULT |
| 7 | `LSE` | LSE 故障 | LP 禁用 |
| 8 | `FLASH_LOG` | 黑匣子写失败 | 诊断 |
| 9 | `PROTECTION` | 保护聚合 | 红/FAULT |
| 10 | `POWER` | PVD 欠压 | 红/FAULT（1 s 自动清） |
| 11 | `CLK` | 时钟降级 | 红/降级 |
| 12 | `BQ_STALE` | BQ 数据过期 | 不进入 UI FAULT |
| 13 | `FLASH_STATE` | StateStore/NVM 故障 | 诊断 |
| 14 | `BQ_ADC_STUCK` | ADC 重启失败 | 红/FAULT |
| 15 | `TIMEBASE` | RTC 时基不可用 | LP 禁用 |

### B.2 保护原因位（`protection.h`）

| 位 | 名称 | 位 | 名称 |
| --- | --- | --- | --- |
| 0 | `BQ_OV` | 8 | `SW_CHG_OCP` |
| 1 | `BQ_UV` | 9 | `SW_DSG_OCP` |
| 2 | `BQ_SCD` | 10 | `TEMP_CHG` |
| 3 | `BQ_OCD` | 11 | `TEMP_DSG` |
| 4 | `BQ_XREADY` | 12 | `TEMP_INVALID` |
| 5 | `BQ_NOT_READY` | 13 | `CURRENT_SIGN` |
| 6 | `BOOT_LATCH` | 14 | `SOC_CUTOFF` |
| 7 | `CLEAR_FAILED` | 15 | `CELL_UV` |

### B.3 批次质量与拒绝原因

| `bq_batch_class_t` | 值 | 含义 |
| --- | --- | --- |
| `BQ_BATCH_INVALID` | 0 | 无完整/可信批次 |
| `BQ_BATCH_FULL_CANDIDATE` | 1 | 合理但未完成双帧发布 |
| `BQ_BATCH_FULL_REAL_OK` | 2 | 本批产生真实成功发布 |

| `bq_frame_reject_t` | 值 | 含义 |
| --- | --- | --- |
| `BQ_FRAME_OK` | 0 | 通过 |
| `BQ_FRAME_REJECT_UNSETTLED` | 1 | ADC 未建立 |
| `BQ_FRAME_REJECT_CELL_RANGE` | 2 | VC1/VC2 越界 |
| `BQ_FRAME_REJECT_NOT_CONFIGURED` | 5 | 配置未确认 |
| `BQ_FRAME_REJECT_INCOMPLETE` | 7 | CRC/状态/保护不完整（不按 OOR 重启） |

## 附录 C：存储记录速查

> 详细布局见第 15.5–15.7 节。

| 记录 | 大小 | 页/槽 | 关键字段 |
| --- | --- | --- | --- |
| 黑匣子 | 24 B | 85/页，12 页 | seq、uptime、3×cell、pack、cc_raw、ts1_raw、flags、CRC |
| StateStore | 48 B | 42/页，2 页 | magic、ver、flags、seq、epoch、cell[3]、pack、soc、soh、temp、archive、CRC |
| BMS NVM | 132 B → 136 B | 2 槽（页 48/49） | `BNM1`、ver、seq、CRC、len、容量/R0/基线/计数/EKF |

## 附录 D：日志行字段字典

> 日志每 10 s 一次性输出（`[DIAG]` 等）；`[SOC]`/`[FAULT]`/`[DIAG]`/`[BQ]`/`[PROT]`/`[POL]`/`[VSW]` 顺序固定。

| 行 | 字段顺序 |
| --- | --- |
| `[BOOT]` | app init, HW=, SW=, reset= |
| `[DIAG]` | `sm flow V=c1/c2/c3 P CC I TS ref ref2 flt bq lpblk up` |
| `[SOC]` | `soc soh T TSR TSV fv tv cv ref ref2 upd` |
| `[FAULT]` | `all live sticky test=done/passed fail sm pvd` |
| `[BQ] pre` | `pre=ctrl1/ctrl2 ss bal=pre/post post=ctrl1/ctrl2 ss off=ctrl1/ctrl2 rst a r f` |
| `[BQ] raw` | `rawC3 rawP logC3/valid logP/valid ss rawss ovt uvt c12/c12v` |
| `[BQ] ok` | `ok rej stk fcon/reset vc3 vc4 xr fv=fresh/valid` |
| `[BQ] last` | `last V=c1/c2/c3/pack vc=vc3/vc4 ss lm` |
| `[BQ] oor` | `oor rs sw ep va gp ref2 vd rl vb vbp vbf vbc vbn ovt uvt` |
| `[PROT]` | `state reason allow boot ocp=chg/dsg st=chg/dsg n I T tv inh=chg/dsg inv uvref ref2 lb boost clr vb hold swov ovref` |
| `[POL]` | `st req app chg dis cal cp bd ih cmp I soc rsn lb dsg ref dd dc` |
| `[VSW]` | `an n ok fail busy gate res mask next` |
| `[CAL]` | CSV（约 2 Hz，字段见 `cal_stream.c`） |
| `D` 帧 | `D,V_mV,I_mA,T_0p1C,SOC_0p01,SOH_0p01,Q_mAh,R0_mohm` |

## 附录 E：模块—文件—公开 API 索引

| 模块 | 文件 | 关键 API |
| --- | --- | --- |
| 主流程 | `app/main_app.c` | `App_Boot/App_Init/App_Loop/App_GetUptimeSeconds/App_GetFaultFlags` |
| 电源/时钟 | `app/power_mode.c` | `PowerMode_Init/ClkSwitchToHsePll/LpTimebaseReady/Loop/RequestLp/NoteLpFullWake/ForceDisableAutoLp` |
| BQ | `bsp/bq_ic.c` | `BQ_Init/Poll/GetSnapshot/GetRefCellMv/RequestFetMask/ApplyFetMaskNow/ServiceVoltageBackoff/LpBootPrepare/LpMonitorRun` |
| 保护 | `app/protection.c` | `Protection_Init/Task/Service/GetAllowedFetMask/IsLpBlocked/RequestLatchClear/TakeEvent` |
| 策略 | `app/charge_policy.c` | `ChargePolicy_Init/Task/OnPairHold3/OnLpWake/GetState/IsLpBlocked` |
| 状态机 | `app/state_machine.c` | `StateMachine_Init/Update/GetState/GetFlow` |
| 故障 | `app/faults.c` | `Fault_Init/SetLive/ClearLive/SetSticky/ClearSticky/GetAll/PowerRecoverTask` |
| 自检 | `app/self_test.c` | `SelfTest_Init/Request/Poll/TakeEvent/IsDone/IsPassed` |
| LP | `app/lp_cycle.c` | `LpCycle_ClassifyBoot/Run/RequestStart/ApplyWake/GetPendingMark/AckPendingMark` |
| 会话 | `app/lp_session.c` | `LpSession_Load/Save/Invalidate` |
| RTC | `app/rtc_time.c` | `RtcTime_MspClockSource/Init/Read/DiffMs` |
| IWDG | `app/watchdog.c` | `Watchdog_Init/InitNorm/Feed/SetTimeoutMs` |
| 复位原因 | `app/reset_cause.c` | `ResetCause_Init/GetLatched/RecordHardFaultAndReset` |
| 黑匣子 | `app/black_box.c` | `BlackBox_Init/WritePeriodic/WritePeriodicQualified/WriteWake/WriteEvent/ReadNewest` |
| StateStore | `app/state_store.c` | `StateStore_Init/Commit/CommitArchiveMark/CommitArchiveSnapshot/ClearLatch` |
| SOC/SOH | `detect/soc_est.c` | `SocEst_Init/OnSnapshot/InvalidateInput/Task/GetSnapshot` |
| 算法库 | `detect/bms/*.c` | `BMS_CAL_Init/Update`、`SOC_AhUpdate`、`SOH_Update`、`BMS_NVM_Init/Task` |
| 按键 | `bsp/button.c` | `Button_Init/WakeInit/Poll/GetEvent/OnWake` |
| 手势 | `detect/gesture.c` | `Gesture_Init/OnButtonEvent/Poll/GetEvent` |
| LED | `app/led_status.c` | `LedStatus_Init/SetMode/SetSoc/Tick/Flush` |
| RGB | `bsp/ws2812_uart.c` | `Ws2812_Init/ReInit/DeInitForLp/EncodeLed/Send` |
| 蜂鸣器 | `bsp/buzzer.c` | `Buzzer_Init/StartTone/StartPattern/Poll/Stop` |
| 日志 | `comm/app_log.c` | `App_Log_Init/Printf/FlushSmall/Poll` |
| 遥测 | `comm/app_telemetry.c` | `App_Telemetry_Init/Task` |
| CAL | `app/cal_stream.c` | `CalStream_Init/Task/IsEnabled` |
| Flash | `bsp/flash_store.c` | `Fs_ErasePage/Fs_ProgramDwords` |

## 附录 F：芯片选型数据来源与待补清单

| 器件 | 来源 | 待补 |
| --- | --- | --- |
| STM32L432KBU6 | `DOCS/32L432.pdf`（DS11451 Rev 4）+ ST 产品页 | 实测 STOP1/run 电流 |
| BQ7692003PWR | `DOCS/bq769X0.pdf`（SLUSBK2I） | 板级电流/温度校准 |
| SP40N01AAGTO | 厂商/L-CSC 数据手册 | 实际 Vgs=3.3 V 的 Rds(on) 与温升 |
| AO3400A / AO3401A | AOS 数据手册 | 批次一致性 |
| LMR54410 | TI 数据手册 | 5 V 满载纹波/效率 |
| HT7533 | 厂商数据手册（变体差异大） | 实际型号/满载压差 |
| TJA1044GTK/3Z | NXP 数据手册 | 总线终端/EMC |
| GL5050RGB01H-T | 厂商规格书 | 3.3 V VIH 批量验证 |
| MF52 NTC | 常用规格 + 本板实测 | B 值/公差/上拉模型 |

## 附录 G：现有 DOCS 文档清单与时效性

| 文档 | 时效性 | 使用建议 |
| --- | --- | --- |
| `PINMAP.md` | 硬件权威；LP FET API 行略旧 | 引脚/网络/COMP2 以它为准 |
| `POWER_MODE.md` | LP 权威；§3 partial 段落已过时 | 参考 §4–§8 |
| `SYSTEM_STATES.md` | 状态矩阵权威；§1.6.4 归档段过时 | 参考状态/时钟/外设表 |
| `BATTERY_PROTECTION.md` | §0 当前；§5–6 仍写已删除机制 | 以本文第 10 章为准 |
| `SOC_TELEMETRY.md` | 当前 | 遥测/校准流程 |
| `L1_DEVELOPMENT_PLAN.md` | 历史需求 | 不作为实现依据 |
| `L1_DEVELOPMENT_PLAN_RECONCILED_2026-11-11.md` | 实现核对索引；基线较早 | 查“已实现/未实现/冲突” |
| `BQ_ADC_ANOMALY_INVESTIGATION_2026-11-09.md` | 历史证据 | 只作故障分析参考 |
| `RELEASE_NOTES_v0.0.11_hw0.80.md` | 当前发布说明 | 构建/烧录/限制 |
| `CLAUDE.md` | 本地、git-ignored；部分陈旧 | 快速索引；关键值以源码为准 |

## 附录 H：术语补充

| 术语 | 说明 |
| --- | --- |
| `ref_cell2_only` | VC5/BAT 不可信标志；保护/SOC 只用 VC2 |
| backoff | BQ OV/UV 临时退避，由 MCU VC2 软件 OV/UV 接管 |
| fake switch | 对 `SYS_CTRL2` 同值重写，用于扰动 VC5/BAT 前端 |
| full candidate | 合理但尚未完成双帧发布的批次 |
| real OK | 本批产生真实成功发布的批次 |
| boot overhead | LP 轻启动到 ready 的估算时间，用于 IWDG 标定 |
| MARK_PENDING | 30 min 归档标记尚未完成 |
| safe clear | 在 FET 全关、abs(I) ≤500 mA、持续 2 s 后才允许清锁存 |

---

## 文档变更记录

| 日期 | 版本 | 说明 |
| --- | --- | --- |
| 2026-11-20 | 1.0 | 首次整理：系统/硬件/固件/用户/附录；基线 `4e10d12`、SW0.0.11、HW0.80 |

