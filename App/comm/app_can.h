/**
 ******************************************************************************
 * @file    app_can.h
 * @brief   BMC 电池节点 CAN 协议：0x351 故障 / 0x370 命令 / 0x371 数据 / 0x372 预留。
 *
 * 总线约定（见 DOCS/总体通信协议.md）：经典 CAN、11 位标准 ID、数据帧、
 * DLC<=8、多字节小端、500 kbit/s、87.5% 采样点。ESP32 是唯一业务主控，
 * 本节点只响应 0x370/0x372，不参与枚举或总线仲裁。
 *
 * 上报语义：
 *   - 0x370 Byte0=0x01 开启 10 Hz 0x371，保持到显式 0x00；0x02 立即单帧；
 *   - 高优先级故障 0x351 与 0x370 使能无关：变化立即发，非 0 每 100 ms 重发，
 *     恢复时发一帧 0；
 *   - 上报状态只在 RAM，复位/auto-LP 后清零，主控需重新发 0x01。
 *
 * 分层说明：comm 层为 host-reporting 例外，读取 app/protection、
 * app/charge_policy、app/state_machine、detect/soc_est 与 bsp/bq_ic 的只读
 * 状态；detect 不反向依赖本模块。
 ******************************************************************************
 */
#ifndef APP_APP_CAN_H
#define APP_APP_CAN_H

#include <stdint.h>

#include "bsp/bq_ic.h"
#include "detect/soc_est.h"

/* 11 位标准 ID。0x34x-0x37x 在总体通信协议中未分配。 */
#define APP_CAN_ID_FAULT        0x351u  /* BMC -> ESP，DLC=1，故障位图 */
#define APP_CAN_ID_CMD          0x370u  /* ESP -> BMC，DLC=1，上报控制 */
#define APP_CAN_ID_DATA         0x371u  /* BMC -> ESP，DLC=8，电池数据 */
#define APP_CAN_ID_CTRL         0x372u  /* ESP -> BMC，DLC=4，预留控制 */

/* 0x370 Byte0 命令。 */
#define APP_CAN_CMD_STOP        0x00u   /* 停止 10 Hz 周期上报 */
#define APP_CAN_CMD_START       0x01u   /* 开启 10 Hz，保持到显式 STOP */
#define APP_CAN_CMD_ONCE        0x02u   /* 立即单帧，不改变周期状态 */

void App_Can_Init(void);

/* 主循环调用；必须在 Protection/StateMachine/ChargePolicy 更新之后、
 * App_UpdateLedMode 之前。只做非阻塞队列处理与邮箱写入。 */
void App_Can_Task(uint32_t now_ms, const bq_snapshot_t *bq_snap,
                  const soc_est_snapshot_t *soc_snap);

/* 周期上报是否已由 0x01 使能（供 DISCHARGE 灯效）。 */
uint8_t App_Can_IsLinked(void);

/* 主循环 10 s 诊断：输出一行 [CAN] 计数与状态。 */
void App_Can_LogDiag(void);

#endif /* APP_APP_CAN_H */
