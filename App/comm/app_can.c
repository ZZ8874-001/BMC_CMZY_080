/**
 ******************************************************************************
 * @file    app_can.c
 * @brief   BMC 电池节点 CAN 收发与 0x351/0x370/0x371/0x372 协议。
 *
 * 关键约束：
 *   - CubeMX 在 HSI16 下生成 100 kbit/s 的 CAN1 初始化（Prescaler 10 /
 *     BS1 13TQ / BS2 2TQ），App_Init 切到 80 MHz 后同一组时序即 500 kbit/s
 *     （16 TQ，采样点 87.5%）。本模块在主循环初始化阶段显式重写 Init 字段，
 *     不依赖 .ioc 的标称波特率，也不在 Core/ 生成代码里手改。
 *   - 接收中断只把 0x370/0x372 拷进 4 项小环；协议解析、数据组帧和发送全部
 *     留在主循环，符合 App 的 ISR 约束。
 *   - NART（AutoRetransmission=DISABLE）+ ABOM：无主控时不长期占用邮箱，
 *     bus-off 由硬件自动恢复；CAN 错误只进本模块计数，不映射为电池故障位。
 *
 * 0x371 数据帧（小端）：
 *   Byte0-1 int16 电流 mA，放电为正；0x8000 无效
 *   Byte2   状态 bit0-1 0=充电 1=放电 2=故障；bit2 SOC<30%
 *   Byte3   总电压 (pack_mv-2500)/100，0.1 V/LSB；0 无效
 *   Byte4   温度 int8，0.5 °C/LSB；0x80 无效
 *   Byte5   SOH uint8，0.5%/LSB；0xFF 无效
 *   Byte6   SOC uint8，1%/LSB；0xFF 无效
 *   Byte7   数据质量位（见 APP_CAN_QUAL_*）
 ******************************************************************************
 */
#include "comm/app_can.h"

#include "board.h"
#include "app/charge_policy.h"
#include "app/faults.h"
#include "app/protection.h"
#include "app/state_machine.h"
#include "comm/app_log.h"

#include <stddef.h>
#include <string.h>

/* 80 MHz PCLK1 / 10 = 8 MHz；16 TQ -> 500 kbit/s；采样点 (1+13)/16 = 87.5%。 */
#define APP_CAN_PRESCALER           10u
#define APP_CAN_BS1                 CAN_BS1_13TQ
#define APP_CAN_BS2                 CAN_BS2_2TQ

#define APP_CAN_DATA_PERIOD_MS      100u    /* 0x371 10 Hz */
#define APP_CAN_FAULT_REPEAT_MS     100u    /* 0x351 持续故障重发 */
#define APP_CAN_RX_RING_SIZE        4u
#define APP_CAN_ESR_HISTORY         8u      /* 最近 8 次 SCE 的 ESR 快照 */
#define APP_CAN_NVIC_PRIORITY       3u      /* 只入队；低于 TIM2(2) */

/* 0x371 Byte7 数据质量位。 */
#define APP_CAN_QUAL_BQ              (1u << 0)  /* BQ 帧 valid+fresh */
#define APP_CAN_QUAL_CURRENT         (1u << 1)  /* CC 新鲜 */
#define APP_CAN_QUAL_TEMP            (1u << 2)  /* TS1 有效 */
#define APP_CAN_QUAL_SOC             (1u << 3)  /* SOC 有效 */
#define APP_CAN_QUAL_SOH             (1u << 4)  /* SOH 有效 */
#define APP_CAN_QUAL_PACK_REAL       (1u << 5)  /* BAT 实测可信 */
#define APP_CAN_QUAL_CELL3_REAL      (1u << 6)  /* VC5 实测可信 */

/* 0x351 故障位图。 */
#define APP_CAN_FLT_PROTECTION       (1u << 0)
#define APP_CAN_FLT_BQ_DATA          (1u << 1)
#define APP_CAN_FLT_BQ_HW            (1u << 2)
#define APP_CAN_FLT_TEMP             (1u << 3)
#define APP_CAN_FLT_CELL_UV          (1u << 4)
#define APP_CAN_FLT_POWER_CLK        (1u << 5)
#define APP_CAN_FLT_FLASH_TIME       (1u << 6)

/* 0x371 Byte2 状态。 */
#define APP_CAN_STATE_CHARGE         0u
#define APP_CAN_STATE_DISCHARGE      1u
#define APP_CAN_STATE_FAULT          2u
#define APP_CAN_STATE_LOW_BATT       (1u << 2)

#define APP_CAN_INVALID_CURRENT      0x8000
#define APP_CAN_INVALID_TEMP         0x80u
#define APP_CAN_INVALID_PERCENT      0xFFu
#define APP_CAN_LOW_BATT_SOC01       3000    /* 30.00% */

typedef struct
{
    uint16_t id;
    uint8_t  dlc;
    uint8_t  data[4];
} app_can_rx_frame_t;

static struct
{
    /* ---- 主循环状态 ---- */
    uint8_t  initialized;
    uint8_t  reporting_enabled;
    uint8_t  single_pending;
    uint8_t  bq_seen_valid;      /* 首次有效 BQ 帧后才把 BQ_STALE 当故障上报 */
    uint8_t  last_cmd;
    uint8_t  last_ctrl[4];
    uint8_t  last_ctrl_valid;
    uint8_t  fault_bitmap;
    uint8_t  last_sent_fault_bitmap;
    uint32_t last_data_ms;
    uint32_t last_fault_ms;
    uint32_t invalid_cmd_count;
    uint32_t tx_count;
    uint32_t tx_busy_count;
    uint32_t init_error_count;

    /* ---- ISR 更新字段 ---- */
    volatile uint8_t  rx_head;
    volatile uint8_t  rx_tail;
    volatile uint32_t rx_count;
    volatile uint32_t rx_drop_count;
    volatile uint32_t error_count;
    volatile uint32_t busoff_count;
    volatile uint32_t last_error_code;
    /* SCE 中断入口、HAL 清 LEC 之前的 ESR 快照：
     * TEC=bit23:16、REC=bit31:24、LEC=bit6:4、BOFF=bit2、EPVF=bit1、EWGF=bit0。 */
    volatile uint32_t last_esr;
    volatile uint32_t esr_history[APP_CAN_ESR_HISTORY];
    volatile uint8_t  esr_history_idx;
    volatile uint8_t  esr_history_count;
    volatile app_can_rx_frame_t rx_ring[APP_CAN_RX_RING_SIZE];
} s_can;

/* ------------------------------------------------------------------------- */
/* CAN 底层                                                                  */
/* ------------------------------------------------------------------------- */

static uint8_t App_Can_ConfigFilter(uint32_t bank, uint32_t std_id)
{
    CAN_FilterTypeDef filter;

    (void)memset(&filter, 0, sizeof(filter));
    filter.FilterIdHigh = (uint16_t)((std_id << 5) & 0xFFFFu);
    filter.FilterIdLow = 0u;
    filter.FilterMaskIdHigh = (uint16_t)((0x7FFu << 5) & 0xFFFFu);
    filter.FilterMaskIdLow = 0u;
    filter.FilterFIFOAssignment = CAN_FILTER_FIFO0;
    filter.FilterBank = bank;
    filter.FilterMode = CAN_FILTERMODE_IDMASK;
    filter.FilterScale = CAN_FILTERSCALE_32BIT;
    filter.FilterActivation = CAN_FILTER_ENABLE;
    filter.SlaveStartFilterBank = 14u;   /* 单 CAN 实例时 HAL 不使用 */

    return (HAL_CAN_ConfigFilter(&hcan1, &filter) == HAL_OK) ? 1u : 0u;
}

static uint8_t App_Can_BusInit(void)
{
    /* 80 MHz PCLK1 下的 500 kbit/s、87.5% 采样点。CubeMX 生成的 100 kbit/s
     * 只是 16 MHz 启动时钟下的中间状态；这里显式覆盖，避免 .ioc 重生成后
     * 依赖隐含的时钟比例。 */
    hcan1.Instance = CAN1;
    hcan1.Init.Prescaler = APP_CAN_PRESCALER;
    hcan1.Init.Mode = CAN_MODE_NORMAL;
    hcan1.Init.SyncJumpWidth = CAN_SJW_1TQ;
    hcan1.Init.TimeSeg1 = APP_CAN_BS1;
    hcan1.Init.TimeSeg2 = APP_CAN_BS2;
    hcan1.Init.TimeTriggeredMode = DISABLE;
    hcan1.Init.AutoBusOff = ENABLE;
    hcan1.Init.AutoWakeUp = DISABLE;
    /* NART：无主控/无 ACK 时单次发送失败即释放邮箱，由周期帧自然重试。 */
    hcan1.Init.AutoRetransmission = DISABLE;
    hcan1.Init.ReceiveFifoLocked = DISABLE;
    hcan1.Init.TransmitFifoPriority = DISABLE;

    /* 正常情况下 CubeMX 已在上电时 HAL_CAN_Init，State=READY；这里再次
     * HAL_CAN_Init 会重写 BTR。若将来有代码先启动过 CAN，先 Stop。 */
    if (hcan1.State == HAL_CAN_STATE_LISTENING)
    {
        (void)HAL_CAN_Stop(&hcan1);
    }
    if (hcan1.State == HAL_CAN_STATE_ERROR)
    {
        (void)HAL_CAN_DeInit(&hcan1);
    }
    if (HAL_CAN_Init(&hcan1) != HAL_OK)
    {
        return 0u;
    }

    /* 只接收 0x370 和 0x372；0x371/0x351 是本节点发送，不需要回环。 */
    if (App_Can_ConfigFilter(0u, APP_CAN_ID_CMD) == 0u)
    {
        return 0u;
    }
    if (App_Can_ConfigFilter(1u, APP_CAN_ID_CTRL) == 0u)
    {
        return 0u;
    }

    /* 必须同时打开 CAN_IT_ERROR(ERRIE)；否则 HAL_CAN_IRQHandler 中的
     * 错误子位（BOF/EWG/EPV/LEC）不会被检查。 */
    if (HAL_CAN_ActivateNotification(&hcan1,
                                     CAN_IT_RX_FIFO0_MSG_PENDING |
                                     CAN_IT_ERROR |
                                     CAN_IT_BUSOFF |
                                     CAN_IT_ERROR_WARNING |
                                     CAN_IT_ERROR_PASSIVE |
                                     CAN_IT_LAST_ERROR_CODE) != HAL_OK)
    {
        return 0u;
    }

    if (HAL_CAN_Start(&hcan1) != HAL_OK)
    {
        return 0u;
    }

    HAL_NVIC_SetPriority(CAN1_RX0_IRQn, APP_CAN_NVIC_PRIORITY, 0u);
    HAL_NVIC_ClearPendingIRQ(CAN1_RX0_IRQn);
    HAL_NVIC_EnableIRQ(CAN1_RX0_IRQn);
    HAL_NVIC_SetPriority(CAN1_SCE_IRQn, APP_CAN_NVIC_PRIORITY, 0u);
    HAL_NVIC_ClearPendingIRQ(CAN1_SCE_IRQn);
    HAL_NVIC_EnableIRQ(CAN1_SCE_IRQn);
    return 1u;
}

/* HAL_CAN_AddTxMessage 会无条件读取 aData[0..7]；DLC<8 时也必须传 8 字节
 * 缓冲区，否则会读到栈上越界数据。 */
static uint8_t App_Can_SendFrame(uint16_t std_id, const uint8_t *data, uint8_t dlc)
{
    CAN_TxHeaderTypeDef header;
    uint8_t buf[8];
    uint32_t mailbox;
    uint8_t i;

    if ((s_can.initialized == 0u) || (dlc > 8u))
    {
        return 0u;
    }
    if (HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0u)
    {
        s_can.tx_busy_count++;
        return 0u;
    }

    for (i = 0u; i < 8u; i++)
    {
        buf[i] = (i < dlc) ? data[i] : 0u;
    }

    header.StdId = std_id;
    header.ExtId = 0u;
    header.IDE = CAN_ID_STD;
    header.RTR = CAN_RTR_DATA;
    header.DLC = dlc;
    header.TransmitGlobalTime = DISABLE;

    if (HAL_CAN_AddTxMessage(&hcan1, &header, buf, &mailbox) != HAL_OK)
    {
        s_can.tx_busy_count++;
        /* AddTxMessage 失败会置 HAL_CAN_ERROR_PARAM；不要让它污染 SCE 错误计数。 */
        hcan1.ErrorCode &= (uint32_t)~HAL_CAN_ERROR_PARAM;
        return 0u;
    }

    s_can.tx_count++;
    return 1u;
}

/* ------------------------------------------------------------------------- */
/* 接收：ISR 只入队，主循环解析                                               */
/* ------------------------------------------------------------------------- */

static void App_Can_PushRx(const CAN_RxHeaderTypeDef *header, const uint8_t *data)
{
    uint8_t next;
    uint8_t i;
    volatile app_can_rx_frame_t *slot;

    if ((header->IDE != CAN_ID_STD) || (header->RTR != CAN_RTR_DATA))
    {
        return;
    }
    if ((header->StdId != APP_CAN_ID_CMD) &&
        (header->StdId != APP_CAN_ID_CTRL))
    {
        return;
    }
    if ((header->StdId == APP_CAN_ID_CMD) && (header->DLC != 1u))
    {
        return;
    }
    if ((header->StdId == APP_CAN_ID_CTRL) && (header->DLC != 4u))
    {
        return;
    }

    next = (uint8_t)((s_can.rx_head + 1u) % APP_CAN_RX_RING_SIZE);
    if (next == s_can.rx_tail)
    {
        s_can.rx_drop_count++;
        return;
    }

    slot = &s_can.rx_ring[s_can.rx_head];
    slot->id = (uint16_t)header->StdId;
    slot->dlc = (uint8_t)header->DLC;
    for (i = 0u; i < 4u; i++)
    {
        slot->data[i] = (i < header->DLC) ? data[i] : 0u;
    }
    s_can.rx_head = next;
    s_can.rx_count++;
}

void CAN1_RX0_IRQHandler(void)
{
    HAL_CAN_IRQHandler(&hcan1);
}

void CAN1_SCE_IRQHandler(void)
{
    /* 必须在 HAL_CAN_IRQHandler() 清 LEC 之前抓完整 ESR；否则事后读 CAN1->ESR
     * 常常只剩 0（LEC 被清、TEC/REC 已被后续成功帧减回 0）。 */
    uint32_t esr = CAN1->ESR;

    s_can.last_esr = esr;
    s_can.esr_history[s_can.esr_history_idx] = esr;
    s_can.esr_history_idx =
        (uint8_t)((s_can.esr_history_idx + 1u) % APP_CAN_ESR_HISTORY);
    if (s_can.esr_history_count < APP_CAN_ESR_HISTORY)
    {
        s_can.esr_history_count++;
    }
    HAL_CAN_IRQHandler(&hcan1);
}

void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef header;
    uint8_t data[8];

    if (hcan->Instance != CAN1)
    {
        return;
    }

    /* 一次中断内排空 FIFO0，避免残留消息不再触发 pending 中断。 */
    while (HAL_CAN_GetRxFifoFillLevel(hcan, CAN_RX_FIFO0) > 0u)
    {
        if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &header, data) != HAL_OK)
        {
            break;
        }
        App_Can_PushRx(&header, data);
    }
}

void HAL_CAN_ErrorCallback(CAN_HandleTypeDef *hcan)
{
    if (hcan->Instance != CAN1)
    {
        return;
    }

    s_can.error_count++;
    s_can.last_error_code = hcan->ErrorCode;
    if ((hcan->ErrorCode & HAL_CAN_ERROR_BOF) != 0u)
    {
        s_can.busoff_count++;
    }
    /* ABOM 负责 bus-off 自动恢复；这里只清 HAL 累计错误位，不重启外设。 */
    hcan->ErrorCode = HAL_CAN_ERROR_NONE;
}

/* ------------------------------------------------------------------------- */
/* 协议层                                                                    */
/* ------------------------------------------------------------------------- */

static uint8_t App_Can_SocDataValid(const soc_est_snapshot_t *soc)
{
    /* 与 Protection 的 SOC 告警门控一致：只信真实帧 + 真实质量 + 标定 +
     * 温度有效 + 非历史估算。 */
    if ((soc->frame_valid != 0u) &&
        (soc->quality == SOC_EST_QUALITY_REAL) &&
        (soc->cal_valid != 0u) &&
        (soc->temp_valid != 0u) &&
        (soc->soc_estimated == 0u))
    {
        return 1u;
    }
    return 0u;
}

static uint8_t App_Can_BuildStatus(const soc_est_snapshot_t *soc, uint8_t soc_valid)
{
    uint8_t status;
    charge_policy_state_t policy = ChargePolicy_GetState();

    if ((StateMachine_GetState() == SM_STATE_FAULT) ||
        (policy == CHARGE_POLICY_FAULT))
    {
        status = APP_CAN_STATE_FAULT;
    }
    else if ((policy == CHARGE_POLICY_CHARGE) ||
             (policy == CHARGE_POLICY_LOW_BATTERY_CHARGE))
    {
        status = APP_CAN_STATE_CHARGE;
    }
    else
    {
        /* DISCHARGE / IDLE / CAL：机器人供电场景按放电上报。 */
        status = APP_CAN_STATE_DISCHARGE;
    }

    if ((soc_valid != 0u) && (soc->soc01 < APP_CAN_LOW_BATT_SOC01))
    {
        status |= APP_CAN_STATE_LOW_BATT;
    }
    return status;
}

static uint8_t App_Can_CalcFaultBitmap(void)
{
    uint16_t live = Fault_GetLive();
    uint16_t reasons = Protection_GetReasons();
    uint8_t bitmap = 0u;

    if ((live & FAULT_BIT_PROTECTION) != 0u)
    {
        bitmap |= APP_CAN_FLT_PROTECTION;
    }
    /* BQ_STALE 在首帧有效 BQ 数据之前只是启动过渡，不上报为故障；
     * 真实通信/ADC/XREADY 故障仍立即上报。 */
    if ((live & (FAULT_BIT_BQ_COMM | FAULT_BIT_BQ_XREADY |
                 FAULT_BIT_BQ_ADC_STUCK)) != 0u)
    {
        bitmap |= APP_CAN_FLT_BQ_DATA;
    }
    if ((s_can.bq_seen_valid != 0u) &&
        ((live & FAULT_BIT_BQ_STALE) != 0u))
    {
        bitmap |= APP_CAN_FLT_BQ_DATA;
    }
    if ((live & (FAULT_BIT_BQ_OV | FAULT_BIT_BQ_UV |
                 FAULT_BIT_BQ_SCD | FAULT_BIT_BQ_OCD)) != 0u)
    {
        bitmap |= APP_CAN_FLT_BQ_HW;
    }
    if (((live & FAULT_BIT_TEMP) != 0u) ||
        ((reasons & (PROT_RSN_TEMP_CHG | PROT_RSN_TEMP_DSG |
                     PROT_RSN_TEMP_INVALID)) != 0u))
    {
        bitmap |= APP_CAN_FLT_TEMP;
    }
    if (Protection_IsCellUvActive() != 0u)
    {
        bitmap |= APP_CAN_FLT_CELL_UV;
    }
    if ((live & (FAULT_BIT_POWER | FAULT_BIT_CLK)) != 0u)
    {
        bitmap |= APP_CAN_FLT_POWER_CLK;
    }
    if ((live & (FAULT_BIT_FLASH_LOG | FAULT_BIT_FLASH_STATE |
                 FAULT_BIT_LSE | FAULT_BIT_TIMEBASE)) != 0u)
    {
        bitmap |= APP_CAN_FLT_FLASH_TIME;
    }
    return bitmap;
}

static void App_Can_UpdateFault(uint32_t now_ms)
{
    uint8_t bitmap = App_Can_CalcFaultBitmap();
    uint8_t changed = (bitmap != s_can.last_sent_fault_bitmap) ? 1u : 0u;
    uint8_t due = ((bitmap != 0u) &&
                   ((now_ms - s_can.last_fault_ms) >= APP_CAN_FAULT_REPEAT_MS)) ?
                  1u : 0u;

    s_can.fault_bitmap = bitmap;

    if ((changed != 0u) || (due != 0u))
    {
        if (App_Can_SendFrame(APP_CAN_ID_FAULT, &bitmap, 1u) != 0u)
        {
            s_can.last_sent_fault_bitmap = bitmap;
            s_can.last_fault_ms = now_ms;
        }
    }
}

static void App_Can_BuildData(uint8_t *data, uint32_t now_ms,
                              const bq_snapshot_t *bq_snap,
                              const soc_est_snapshot_t *soc_snap)
{
    uint8_t bq_ok;
    uint8_t cc_ok;
    uint8_t soc_valid;
    uint8_t quality = 0u;
    uint8_t status;
    int16_t current_raw = (int16_t)APP_CAN_INVALID_CURRENT;
    uint8_t voltage_raw = 0u;
    uint8_t temp_raw = APP_CAN_INVALID_TEMP;
    uint8_t soh_raw = APP_CAN_INVALID_PERCENT;
    uint8_t soc_raw = APP_CAN_INVALID_PERCENT;

    bq_ok = ((bq_snap->valid != 0u) && (bq_snap->fresh != 0u) &&
             (BQ_IsFresh(now_ms) != 0u)) ? 1u : 0u;
    cc_ok = ((bq_ok != 0u) && (BQ_IsCcFresh(now_ms) != 0u)) ? 1u : 0u;
    soc_valid = App_Can_SocDataValid(soc_snap);

    if (cc_ok != 0u)
    {
        int32_t i_ma = bq_snap->current_ma * (int32_t)BQ_CC_DISCHARGE_SIGN;

        if (i_ma > 32767)
        {
            i_ma = 32767;
        }
        else if (i_ma < -32767)
        {
            i_ma = -32767;
        }
        current_raw = (int16_t)i_ma;
        quality |= APP_CAN_QUAL_CURRENT;
    }

    if (bq_ok != 0u)
    {
        quality |= APP_CAN_QUAL_BQ;
        if ((bq_snap->pack_mv >= 3000u) && (bq_snap->pack_mv <= 15000u))
        {
            int32_t raw = ((int32_t)bq_snap->pack_mv - 2500 + 50) / 100;

            if (raw < 0)
            {
                raw = 0;
            }
            else if (raw > 255)
            {
                raw = 255;
            }
            voltage_raw = (uint8_t)raw;
        }
        if (bq_snap->log_pack_valid != 0u)
        {
            quality |= APP_CAN_QUAL_PACK_REAL;
        }
        if (bq_snap->log_cell3_valid != 0u)
        {
            quality |= APP_CAN_QUAL_CELL3_REAL;
        }
    }

    if (soc_snap->temp_valid != 0u)
    {
        int32_t raw = ((int32_t)soc_snap->temp_dc +
                       ((soc_snap->temp_dc >= 0) ? 2 : -2)) / 5;

        if (raw < -127)
        {
            raw = -127;
        }
        else if (raw > 127)
        {
            raw = 127;
        }
        temp_raw = (uint8_t)raw;
        quality |= APP_CAN_QUAL_TEMP;
    }

    if (soc_valid != 0u)
    {
        int32_t soh = (soc_snap->soh01 + 25) / 50;
        int32_t soc = (soc_snap->soc01 + 50) / 100;

        if (soh < 0)
        {
            soh = 0;
        }
        else if (soh > 200)
        {
            soh = 200;
        }
        if (soc < 0)
        {
            soc = 0;
        }
        else if (soc > 100)
        {
            soc = 100;
        }
        soh_raw = (uint8_t)soh;
        soc_raw = (uint8_t)soc;
        quality |= APP_CAN_QUAL_SOC | APP_CAN_QUAL_SOH;
    }

    status = App_Can_BuildStatus(soc_snap, soc_valid);

    data[0] = (uint8_t)((uint16_t)current_raw & 0xFFu);
    data[1] = (uint8_t)(((uint16_t)current_raw >> 8) & 0xFFu);
    data[2] = status;
    data[3] = voltage_raw;
    data[4] = temp_raw;
    data[5] = soh_raw;
    data[6] = soc_raw;
    data[7] = quality;
}

static void App_Can_DrainRx(void)
{
    uint8_t i;

    while (s_can.rx_tail != s_can.rx_head)
    {
        app_can_rx_frame_t frame;

        frame.id = s_can.rx_ring[s_can.rx_tail].id;
        frame.dlc = s_can.rx_ring[s_can.rx_tail].dlc;
        for (i = 0u; i < 4u; i++)
        {
            frame.data[i] = s_can.rx_ring[s_can.rx_tail].data[i];
        }
        s_can.rx_tail = (uint8_t)((s_can.rx_tail + 1u) % APP_CAN_RX_RING_SIZE);

        if ((frame.id == APP_CAN_ID_CMD) && (frame.dlc == 1u))
        {
            s_can.last_cmd = frame.data[0];
            switch (frame.data[0])
            {
            case APP_CAN_CMD_STOP:
                s_can.reporting_enabled = 0u;
                s_can.single_pending = 0u;
                break;

            case APP_CAN_CMD_START:
                s_can.reporting_enabled = 1u;
                s_can.single_pending = 1u;   /* 首帧立即，之后 10 Hz */
                break;

            case APP_CAN_CMD_ONCE:
                s_can.single_pending = 1u;
                break;

            default:
                s_can.invalid_cmd_count++;
                break;
            }
        }
        else if ((frame.id == APP_CAN_ID_CTRL) && (frame.dlc == 4u))
        {
            for (i = 0u; i < 4u; i++)
            {
                s_can.last_ctrl[i] = frame.data[i];
            }
            s_can.last_ctrl_valid = 1u;
        }
    }
}

/* ------------------------------------------------------------------------- */
/* 对外接口                                                                  */
/* ------------------------------------------------------------------------- */

void App_Can_Init(void)
{
    (void)memset(&s_can, 0, sizeof(s_can));

    if (App_Can_BusInit() == 0u)
    {
        s_can.init_error_count++;
        s_can.initialized = 0u;
        App_Log_Printf("[CAN] init failed, err=0x%08lX\r\n",
                       (unsigned long)hcan1.ErrorCode);
        return;
    }

    s_can.initialized = 1u;
    App_Log_Printf("[CAN] ready, 500k 87.5%%, id=%03X/%03X/%03X/%03X\r\n",
                   (unsigned)APP_CAN_ID_FAULT, (unsigned)APP_CAN_ID_CMD,
                   (unsigned)APP_CAN_ID_DATA, (unsigned)APP_CAN_ID_CTRL);
}

void App_Can_Task(uint32_t now_ms, const bq_snapshot_t *bq_snap,
                  const soc_est_snapshot_t *soc_snap)
{
    if ((s_can.initialized == 0u) || (bq_snap == NULL) || (soc_snap == NULL))
    {
        return;
    }

    App_Can_DrainRx();

    if ((bq_snap->valid != 0u) && (bq_snap->fresh != 0u))
    {
        s_can.bq_seen_valid = 1u;
    }

    /* 高优先级故障始终生效，与 0x370 上报使能无关。 */
    App_Can_UpdateFault(now_ms);

    if ((s_can.single_pending != 0u) ||
        ((s_can.reporting_enabled != 0u) &&
         ((now_ms - s_can.last_data_ms) >= APP_CAN_DATA_PERIOD_MS)))
    {
        uint8_t data[8];

        App_Can_BuildData(data, now_ms, bq_snap, soc_snap);
        if (App_Can_SendFrame(APP_CAN_ID_DATA, data, 8u) != 0u)
        {
            s_can.last_data_ms = now_ms;
            s_can.single_pending = 0u;
        }
    }
}

uint8_t App_Can_IsLinked(void)
{
    return s_can.reporting_enabled;
}

void App_Can_LogDiag(void)
{
    /* 0x372 的 4 字节负载保留在 s_can.last_ctrl[]，Ozone 查看；日志只记有效标志。 */
    App_Log_Printf("[CAN] rx=%lu tx=%lu drop=%lu busy=%lu err=%lu bo=%lu "
                   "cmd=%02X ctrl=%u en=%u ie=%lu\r\n",
                   (unsigned long)s_can.rx_count,
                   (unsigned long)s_can.tx_count,
                   (unsigned long)s_can.rx_drop_count,
                   (unsigned long)s_can.tx_busy_count,
                   (unsigned long)s_can.error_count,
                   (unsigned long)s_can.busoff_count,
                   (unsigned)s_can.last_cmd,
                   (unsigned)s_can.last_ctrl_valid,
                   (unsigned)s_can.reporting_enabled,
                   (unsigned long)s_can.init_error_count);

    /* 最近一次 SCE 的 ESR 快照：TEC=bit23:16、REC=bit31:24、LEC=bit6:4、
     * BOFF=bit2、EPVF=bit1、EWGF=bit0。 */
    {
        uint32_t esr = s_can.last_esr;

        App_Log_Printf("[CAN] esr=%08lX tec=%u rec=%u lec=%u bo=%u ep=%u "
                       "ew=%u n=%u last=%08lX\r\n",
                       (unsigned long)esr,
                       (unsigned)((esr >> 16) & 0xFFu),
                       (unsigned)((esr >> 24) & 0xFFu),
                       (unsigned)((esr >> 4) & 0x07u),
                       (unsigned)((esr >> 2) & 0x01u),
                       (unsigned)((esr >> 1) & 0x01u),
                       (unsigned)(esr & 0x01u),
                       (unsigned)s_can.esr_history_count,
                       (unsigned long)s_can.last_error_code);
    }
}
