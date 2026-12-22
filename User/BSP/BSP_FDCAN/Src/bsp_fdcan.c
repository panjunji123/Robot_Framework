#include "bsp_fdcan.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "bsp_assert.h"     /* BSP_ASSERT */

static BSP_FDCAN_Handle_TypeDef* s_inited_fdcan_handle[BSP_FDCAN_MAX_INSTANCE] = {0};

static uint64_t                  BSP_FDCAN_Abs_Diff_U64(uint64_t a, uint64_t b);
static uint32_t                  BSP_FDCAN_Get_Clock_Freq(void);
static error_t                   BSP_FDCAN_Calculate_Baud_Params(uint32_t baud, uint32_t* p_prescaler, uint32_t* p_ts1, uint32_t* p_ts2);
static error_t                   BSP_FDCAN_Register_Instance(BSP_FDCAN_Handle_TypeDef* pfdcan);
static error_t                   BSP_FDCAN_Unregister_Instance(BSP_FDCAN_Handle_TypeDef* pfdcan);
static BSP_FDCAN_Handle_TypeDef* BSP_FDCAN_Find_Instance_By_HAL(FDCAN_HandleTypeDef* hfdcan);
static FDCAN_TxHeaderTypeDef     BSP_FDCAN_Build_Header(const BSP_FDCAN_Msg_TypeDef* msg);
static error_t                   BSP_FDCAN_Fill_Fifo_Task(BSP_FDCAN_Handle_TypeDef* pfdcan);

static const uint32_t BSP_FDCAN_PSC_MIN = 1U;
static const uint32_t BSP_FDCAN_PSC_MAX = 512U;

static const uint32_t BSP_FDCAN_TS1_MIN = 1U;
static const uint32_t BSP_FDCAN_TS1_MAX = 256U;

static const uint32_t BSP_FDCAN_TS2_MIN = 1U;
static const uint32_t BSP_FDCAN_TS2_MAX = 128U;

static const uint32_t BSP_FDCAN_TOTAL_MIN = 1U + BSP_FDCAN_TS1_MIN + BSP_FDCAN_TS2_MIN;
static const uint32_t BSP_FDCAN_TOTAL_MAX = 1U + BSP_FDCAN_TS1_MAX + BSP_FDCAN_TS2_MAX;

static const uint32_t BSP_FDCAN_SAMPLE_NUM = 752U;
static const uint32_t BSP_FDCAN_SAMPLE_DEN = 1000U;

static uint32_t BSP_FDCAN_Get_Clock_Freq(void)
{
    RCC_PeriphCLKInitTypeDef periph_clk_init;
    HAL_RCCEx_GetPeriphCLKConfig(&periph_clk_init);

    uint32_t fdcan_clock = 0;

    switch (periph_clk_init.FdcanClockSelection)
    {
        case RCC_FDCANCLKSOURCE_PLL2:
        {
            PLL2_ClocksTypeDef pll2;
            HAL_RCCEx_GetPLL2ClockFreq(&pll2);
            fdcan_clock = pll2.PLL2_Q_Frequency;
            break;
        }
        case RCC_FDCANCLKSOURCE_PLL:
        {
            PLL1_ClocksTypeDef pll1;
            HAL_RCCEx_GetPLL1ClockFreq(&pll1);
            fdcan_clock = pll1.PLL1_Q_Frequency;
            break;
        }
        case RCC_FDCANCLKSOURCE_HSE:
            fdcan_clock = HSE_VALUE;
            break;
        default:
            fdcan_clock = 0;
            break;
    }
    return fdcan_clock;
}

static uint64_t BSP_FDCAN_Abs_Diff_U64(uint64_t a, uint64_t b)
{
    return (a > b) ? (a - b) : (b - a);
}

static error_t BSP_FDCAN_Calculate_Baud_Params(uint32_t baud, uint32_t* p_prescaler, uint32_t* p_ts1, uint32_t* p_ts2)
{
    BSP_ASSERT(baud != 0U,          "baud 不能为 0");
    BSP_ASSERT(p_prescaler != NULL, "p_prescaler 参数为空");
    BSP_ASSERT(p_ts1 != NULL,       "p_ts1 参数为空");
    BSP_ASSERT(p_ts2 != NULL,       "p_ts2 参数为空");

    if ((baud == 0U) || (p_prescaler == NULL) || (p_ts1 == NULL) || (p_ts2 == NULL))
    {
        return ERR_FALSE_PARAMETER;
    }

    uint32_t fdcan_clock = BSP_FDCAN_Get_Clock_Freq();
    if (fdcan_clock == 0U)
    {
        return ERR_LOW_LAYER;
    }

    uint32_t best_psc   = 0U;
    uint32_t best_ts1   = 0U;
    uint32_t best_ts2   = 0U;
    uint32_t best_total = 0U;

    uint64_t best_baud_diff_num = ~0ULL;
    uint64_t best_baud_den      = 1ULL;
    uint64_t best_sample_err    = ~0ULL;

    for (uint32_t psc = BSP_FDCAN_PSC_MIN; psc <= BSP_FDCAN_PSC_MAX; psc++)
    {
        uint64_t base_den = (uint64_t)psc * baud;
        if (base_den == 0ULL)
        {
            continue;
        }

        uint64_t total_floor = (uint64_t)fdcan_clock / base_den;

        for (uint32_t k = 0U; k <= 1U; k++)
        {
            uint64_t total64 = total_floor + k;

            if ((total64 < BSP_FDCAN_TOTAL_MIN) || (total64 > BSP_FDCAN_TOTAL_MAX))
            {
                continue;
            }

            uint32_t total = (uint32_t)total64;
            uint64_t denom = (uint64_t)psc * total;

            uint64_t target_product = (uint64_t)baud * denom;
            uint64_t baud_diff_num  = BSP_FDCAN_Abs_Diff_U64((uint64_t)fdcan_clock, target_product);

            uint32_t sum_ts = total - 1U;

            uint32_t ts1_min = 1U;
            if (sum_ts > BSP_FDCAN_TS2_MAX)
            {
                ts1_min = sum_ts - BSP_FDCAN_TS2_MAX;
            }

            uint32_t ts1_max = sum_ts - BSP_FDCAN_TS2_MIN;
            if (ts1_max > BSP_FDCAN_TS1_MAX)
            {
                ts1_max = BSP_FDCAN_TS1_MAX;
            }

            if (ts1_min > ts1_max)
            {
                continue;
            }

            uint64_t desired_plus_ts1 =
                ((uint64_t)BSP_FDCAN_SAMPLE_NUM * total + BSP_FDCAN_SAMPLE_DEN / 2U) / BSP_FDCAN_SAMPLE_DEN;

            uint32_t ts1 = (desired_plus_ts1 > 0ULL) ? (uint32_t)(desired_plus_ts1 - 1ULL) : BSP_FDCAN_TS1_MIN;

            if (ts1 < ts1_min) ts1 = ts1_min;
            if (ts1 > ts1_max) ts1 = ts1_max;

            uint32_t ts2 = sum_ts - ts1;

            uint64_t sample_err = BSP_FDCAN_Abs_Diff_U64(
                (uint64_t)(1U + ts1) * BSP_FDCAN_SAMPLE_DEN,
                (uint64_t)BSP_FDCAN_SAMPLE_NUM * total);

            uint8_t better = 0U;

            if (best_psc == 0U)
            {
                better = 1U;
            }
            else
            {
                uint64_t lhs = baud_diff_num * best_baud_den;
                uint64_t rhs = best_baud_diff_num * denom;

                if (lhs < rhs)
                {
                    better = 1U;
                }
                else if (lhs == rhs)
                {
                    if (sample_err < best_sample_err)
                    {
                        better = 1U;
                    }
                    else if (sample_err == best_sample_err)
                    {
                        if ((psc < best_psc) || ((psc == best_psc) && (total > best_total)))
                        {
                            better = 1U;
                        }
                    }
                }
            }

            if (better)
            {
                best_psc   = psc;
                best_ts1   = ts1;
                best_ts2   = ts2;
                best_total = total;

                best_baud_diff_num = baud_diff_num;
                best_baud_den      = denom;
                best_sample_err    = sample_err;
            }
        }
    }

    if (best_psc == 0U)
    {
        return ERR_FALSE_PARAMETER;
    }

    *p_prescaler = best_psc;
    *p_ts1       = best_ts1;
    *p_ts2       = best_ts2;

    return ERR_NONE;
}

static error_t BSP_FDCAN_Register_Instance(BSP_FDCAN_Handle_TypeDef* pfdcan)
{
    for (uint8_t i = 0; i < BSP_FDCAN_MAX_INSTANCE; i++)
    {
        if (s_inited_fdcan_handle[i] == pfdcan) return ERR_UNKNOWN;
        if (s_inited_fdcan_handle[i] == NULL)
        {
            s_inited_fdcan_handle[i] = pfdcan;
            return ERR_NONE;
        }
    }
    return ERR_UNKNOWN;
}

static error_t BSP_FDCAN_Unregister_Instance(BSP_FDCAN_Handle_TypeDef* pfdcan)
{
    for (uint8_t i = 0; i < BSP_FDCAN_MAX_INSTANCE; i++)
    {
        if (s_inited_fdcan_handle[i] == pfdcan)
        {
            s_inited_fdcan_handle[i] = NULL;
            return ERR_NONE;
        }
    }
    return ERR_UNKNOWN;
}

static BSP_FDCAN_Handle_TypeDef* BSP_FDCAN_Find_Instance_By_HAL(FDCAN_HandleTypeDef* hfdcan)
{
    for (uint8_t i = 0; i < BSP_FDCAN_MAX_INSTANCE; i++)
    {
        if (s_inited_fdcan_handle[i] && s_inited_fdcan_handle[i]->hfdcan == hfdcan)
        {
            return s_inited_fdcan_handle[i];
        }
    }
    return NULL;
}

static FDCAN_TxHeaderTypeDef BSP_FDCAN_Build_Header(const BSP_FDCAN_Msg_TypeDef* msg)
{
    FDCAN_TxHeaderTypeDef tx_header;
    tx_header.Identifier          = msg->id;
    tx_header.IdType              = msg->is_extended ? FDCAN_EXTENDED_ID : FDCAN_STANDARD_ID;
    tx_header.TxFrameType         = msg->is_remote ? FDCAN_REMOTE_FRAME : FDCAN_DATA_FRAME;
    tx_header.DataLength          = msg->len;
    tx_header.ErrorStateIndicator = FDCAN_ESI_PASSIVE;
    tx_header.BitRateSwitch       = FDCAN_BRS_OFF;
    tx_header.FDFormat            = FDCAN_CLASSIC_CAN;
    tx_header.MessageMarker       = 0;
    tx_header.TxEventFifoControl  = FDCAN_NO_TX_EVENTS;
    return tx_header;
}

/* ============================================================
 *  初始化 / 启动 / 停止
 * ============================================================ */
error_t BSP_FDCAN_Init(BSP_FDCAN_Handle_TypeDef* pfdcan, FDCAN_HandleTypeDef* hfdcan)
{
    BSP_ASSERT(pfdcan != NULL,     "pfdcan 参数为空");
    BSP_ASSERT(hfdcan != NULL,     "hfdcan 参数为空");
    BSP_ASSERT(!pfdcan->is_inited, "pfdcan 已初始化，请勿重复 Init（Init 前请将 pfdcan 清零）");

    taskENTER_CRITICAL();
    if (BSP_FDCAN_Register_Instance(pfdcan) != ERR_NONE)
    {
        taskEXIT_CRITICAL();
        return ERR_UNKNOWN;
    }
    taskEXIT_CRITICAL();

    memset(pfdcan, 0, sizeof(BSP_FDCAN_Handle_TypeDef));
    pfdcan->hfdcan    = hfdcan;
    pfdcan->is_inited = 1;
    return ERR_NONE;
}

error_t BSP_FDCAN_Start(BSP_FDCAN_Handle_TypeDef* pfdcan,
                        BSP_FDCAN_BaudRate_TypeDef baud,
                        BSP_FDCAN_Mode_TypeDef mode)
{
    BSP_ASSERT(pfdcan != NULL,               "pfdcan 参数为空");
    BSP_ASSERT(pfdcan->hfdcan != NULL,       "hfdcan 未绑定，请先调用 Init");
    BSP_ASSERT(pfdcan->is_inited,            "pfdcan 未初始化，请先调用 Init");
    BSP_ASSERT(pfdcan->tx_queue == NULL &&
               pfdcan->rx_queue == NULL,     "Start 已调用过，请勿重复 Start");


    if (!(pfdcan->tx_queue = xQueueGenericCreateStatic(BSP_FDCAN_TX_QUEUE_LEN,
                                                       sizeof(BSP_FDCAN_Msg_TypeDef),
                                                       pfdcan->tx_queue_data,
                                                       &pfdcan->tx_queue_buf,
                                                       queueQUEUE_TYPE_BASE)))
    {
        pfdcan->tx_queue = NULL;
        return ERR_LOW_LAYER;
    }

    if (!(pfdcan->rx_queue = xQueueGenericCreateStatic(BSP_FDCAN_RX_QUEUE_LEN,
                                                       sizeof(BSP_FDCAN_Msg_TypeDef),
                                                       pfdcan->rx_queue_data,
                                                       &pfdcan->rx_queue_buf,
                                                       queueQUEUE_TYPE_BASE)))
    {
        /* 失败清理：不删除 static 队列，但显式置空，允许用户重试 Start */
        pfdcan->rx_queue = NULL;
        pfdcan->tx_queue = NULL;
        return ERR_LOW_LAYER;
    }

    uint32_t prescaler, ts1, ts2;
    error_t  ret = BSP_FDCAN_Calculate_Baud_Params(baud, &prescaler, &ts1, &ts2);
    if (ret == ERR_NONE)
    {
        pfdcan->hfdcan->Init.NominalPrescaler = prescaler;
        pfdcan->hfdcan->Init.NominalTimeSeg1  = ts1;
        pfdcan->hfdcan->Init.NominalTimeSeg2  = ts2;
        pfdcan->baud_rate                     = baud;
    }
    else
    {
        uint32_t fdcan_clock = BSP_FDCAN_Get_Clock_Freq();
        if (fdcan_clock > 0)
        {
            uint32_t tq_per_bit = 1 + pfdcan->hfdcan->Init.NominalTimeSeg1 + pfdcan->hfdcan->Init.NominalTimeSeg2;
            pfdcan->baud_rate   = fdcan_clock / tq_per_bit;
        }
        else
        {
            return ERR_LOW_LAYER;
        }
    }
    pfdcan->hfdcan->Init.Mode               = mode;
    pfdcan->hfdcan->Init.FrameFormat        = FDCAN_FRAME_CLASSIC;
    pfdcan->hfdcan->Init.AutoRetransmission = ENABLE;
    pfdcan->hfdcan->Init.TransmitPause      = DISABLE;
    pfdcan->hfdcan->Init.ProtocolException  = DISABLE;
    pfdcan->hfdcan->Init.DataPrescaler      = 1;
    pfdcan->hfdcan->Init.DataSyncJumpWidth  = 1;
    pfdcan->hfdcan->Init.DataTimeSeg1       = 1;
    pfdcan->hfdcan->Init.DataTimeSeg2       = 1;

    if (pfdcan->hfdcan->Instance == FDCAN1)
    {
        pfdcan->hfdcan->Init.MessageRAMOffset = 0;
    }
    else if (pfdcan->hfdcan->Instance == FDCAN2)
    {
        pfdcan->hfdcan->Init.MessageRAMOffset = 853;
    }
    else if (pfdcan->hfdcan->Instance == FDCAN3)
    {
        pfdcan->hfdcan->Init.MessageRAMOffset = 1706;
    }
    pfdcan->hfdcan->Init.StdFiltersNbr       = 128;
    pfdcan->hfdcan->Init.ExtFiltersNbr       = 64;
    pfdcan->hfdcan->Init.TxBuffersNbr        = 0;
    pfdcan->hfdcan->Init.TxFifoQueueElmtsNbr = 32;
    pfdcan->hfdcan->Init.TxFifoQueueMode     = FDCAN_TX_FIFO_OPERATION;
    pfdcan->hfdcan->Init.TxElmtSize          = FDCAN_DATA_BYTES_8;
    pfdcan->hfdcan->Init.RxFifo0ElmtsNbr     = 8;
    pfdcan->hfdcan->Init.RxFifo0ElmtSize     = FDCAN_DATA_BYTES_8;
    pfdcan->hfdcan->Init.RxFifo1ElmtsNbr     = 8;
    pfdcan->hfdcan->Init.RxFifo1ElmtSize     = FDCAN_DATA_BYTES_8;
    if (HAL_FDCAN_Init(pfdcan->hfdcan) != HAL_OK)
    {
        BSP_FDCAN_Stop(pfdcan);
        return ERR_LOW_LAYER;
    }
    BSP_FDCAN_Config_Filter_Ext_Accept_All(pfdcan, 0, 1);
    BSP_FDCAN_Config_Filter_Std_Accept_All(pfdcan, 0, 0);
    if (HAL_FDCAN_Start(pfdcan->hfdcan) != HAL_OK)
    {
        BSP_FDCAN_Stop(pfdcan);
        return ERR_LOW_LAYER;
    }
    if (HAL_FDCAN_ActivateNotification(pfdcan->hfdcan,
                                       FDCAN_IT_RX_FIFO0_NEW_MESSAGE |
                                       FDCAN_IT_RX_FIFO1_NEW_MESSAGE |
                                       FDCAN_IT_BUS_OFF,
                                       0) != HAL_OK)
    {
        BSP_FDCAN_Stop(pfdcan);
        return ERR_LOW_LAYER;
    }
    if (HAL_FDCAN_ActivateNotification(pfdcan->hfdcan,
                                       FDCAN_IT_TX_COMPLETE,
                                       0xFFFFFFFF) != HAL_OK)
    {
        BSP_FDCAN_Stop(pfdcan);
        return ERR_LOW_LAYER;
    }
    pfdcan->is_bus_off     = 0;
    pfdcan->is_rx_overflow = 0;
    pfdcan->is_tx_overflow = 0;
    return ERR_NONE;
}

error_t BSP_FDCAN_Stop(BSP_FDCAN_Handle_TypeDef* pfdcan)
{
    BSP_ASSERT(pfdcan != NULL,   "pfdcan 参数为空");
    BSP_ASSERT(pfdcan->is_inited,"pfdcan 未初始化");


    if (HAL_FDCAN_Stop(pfdcan->hfdcan) != HAL_OK)
    {
        return ERR_LOW_LAYER;
    }

    if (HAL_FDCAN_DeactivateNotification(pfdcan->hfdcan,
                                         FDCAN_IT_RX_FIFO0_NEW_MESSAGE |
                                         FDCAN_IT_RX_FIFO1_NEW_MESSAGE |
                                         FDCAN_IT_TX_COMPLETE |
                                         FDCAN_IT_BUS_OFF) != HAL_OK)
    {
        return ERR_LOW_LAYER;
    }
    taskENTER_CRITICAL();
    if (BSP_FDCAN_Unregister_Instance(pfdcan) != ERR_NONE)
    {
        taskEXIT_CRITICAL();
        return ERR_UNKNOWN;
    }
    taskEXIT_CRITICAL();
    if (HAL_FDCAN_DeInit(pfdcan->hfdcan) != HAL_OK)
    {
        return ERR_LOW_LAYER;
    }
    pfdcan->tx_queue = NULL;
    pfdcan->rx_queue = NULL;

    pfdcan->is_inited      = 0;
    pfdcan->is_bus_off     = 0;
    pfdcan->is_rx_overflow = 0;
    pfdcan->is_tx_overflow = 0;

    return ERR_NONE;
}

/* ============================================================
 *  过滤器配置
 * ============================================================ */
error_t BSP_FDCAN_Config_Filter_Std_Accept_All(BSP_FDCAN_Handle_TypeDef* pfdcan,
                                               uint32_t                  filter_index,
                                               uint8_t                   fifo)
{
    BSP_ASSERT(pfdcan != NULL,     "pfdcan 参数为空");
    BSP_ASSERT(pfdcan->is_inited,  "pfdcan 未初始化");


    FDCAN_FilterTypeDef filter = {
        .IdType       = FDCAN_STANDARD_ID,
        .FilterIndex  = filter_index,
        .FilterType   = FDCAN_FILTER_MASK,
        .FilterConfig = (!fifo) ? FDCAN_FILTER_TO_RXFIFO0 : FDCAN_FILTER_TO_RXFIFO1,
        .FilterID1    = 0x000,
        .FilterID2    = 0x000,
    };

    if (HAL_FDCAN_ConfigFilter(pfdcan->hfdcan, &filter) != HAL_OK)
    {
        return ERR_LOW_LAYER;
    }

    return ERR_NONE;
}

error_t BSP_FDCAN_Config_Filter_Ext_Accept_All(BSP_FDCAN_Handle_TypeDef* pfdcan,
                                               uint32_t                  filter_index,
                                               uint8_t                   fifo)
{
    BSP_ASSERT(pfdcan != NULL,     "pfdcan 参数为空");
    BSP_ASSERT(pfdcan->is_inited,  "pfdcan 未初始化");


    FDCAN_FilterTypeDef filter = {
        .IdType       = FDCAN_EXTENDED_ID,
        .FilterIndex  = filter_index,
        .FilterType   = FDCAN_FILTER_MASK,
        .FilterConfig = (!fifo) ? FDCAN_FILTER_TO_RXFIFO0 : FDCAN_FILTER_TO_RXFIFO1,
        .FilterID1    = 0x00000000,
        .FilterID2    = 0x00000000,
    };

    if (HAL_FDCAN_ConfigFilter(pfdcan->hfdcan, &filter) != HAL_OK)
    {
        return ERR_LOW_LAYER;
    }
    return ERR_NONE;
}

/* ============================================================
 *  内部发送 / 接收
 * ============================================================ */
static error_t BSP_FDCAN_Fill_Fifo_Task(BSP_FDCAN_Handle_TypeDef* pfdcan)
{

    FDCAN_ProtocolStatusTypeDef psr;
    if (HAL_FDCAN_GetProtocolStatus(pfdcan->hfdcan, &psr) != HAL_OK) return ERR_LOW_LAYER;
    if (psr.BusOff) return ERR_LOW_LAYER;
    while (HAL_FDCAN_GetTxFifoFreeLevel(pfdcan->hfdcan) > 0)
    {
        BSP_FDCAN_Msg_TypeDef msg;
        if (xQueueReceive(pfdcan->tx_queue, &msg, 0) != pdPASS)
        {
            break;
        }
        taskENTER_CRITICAL();
        FDCAN_TxHeaderTypeDef tx_header = BSP_FDCAN_Build_Header(&msg);
        if (HAL_FDCAN_AddMessageToTxFifoQ(pfdcan->hfdcan, &tx_header, msg.data) != HAL_OK)
        {
            taskEXIT_CRITICAL();
            xQueueSendToFront(pfdcan->tx_queue, &msg, 0);
            break;
        }
        taskEXIT_CRITICAL();
    }
    return ERR_NONE;
}

error_t BSP_FDCAN_Transmit_Async(BSP_FDCAN_Handle_TypeDef* pfdcan, const BSP_FDCAN_Msg_TypeDef* msg)
{
    BSP_ASSERT(pfdcan != NULL,           "pfdcan 参数为空");
    BSP_ASSERT(msg != NULL,              "msg 参数为空");
    BSP_ASSERT(pfdcan->is_inited,        "pfdcan 未初始化");
    BSP_ASSERT(pfdcan->tx_queue != NULL, "tx_queue 未创建，请先调用 Start");

    error_t ret = ERR_NONE;
    if (xQueueSend(pfdcan->tx_queue, msg, 0) != pdPASS)
    {
        taskENTER_CRITICAL();
        pfdcan->is_tx_overflow = 1;
        ret                    = ERR_OVERSIZE;
        taskEXIT_CRITICAL();
        return ret;
    }
    else
    {
        ret = BSP_FDCAN_Fill_Fifo_Task(pfdcan);
        return ret;
    }
}

static error_t BSP_FDCAN_Read_Message(BSP_FDCAN_Handle_TypeDef* pfdcan, uint32_t fifo, BaseType_t* px_higher_priority_task_woken)
{
    FDCAN_RxHeaderTypeDef rx_header;
    uint8_t               data[8];
    BSP_FDCAN_Msg_TypeDef msg;
    memset(data, 0, 8);
    memset(&msg, 0, sizeof(msg));

    if (HAL_FDCAN_GetRxMessage(pfdcan->hfdcan, fifo, &rx_header, data) != HAL_OK)
    {
        return ERR_LOW_LAYER;
    }
    msg.id          = rx_header.Identifier;
    msg.len         = rx_header.DataLength;
    msg.is_extended = (rx_header.IdType == FDCAN_EXTENDED_ID);
    msg.is_remote   = (rx_header.RxFrameType == FDCAN_REMOTE_FRAME);
    memcpy(msg.data, data, rx_header.DataLength);

    if (xQueueSendFromISR(pfdcan->rx_queue, &msg, px_higher_priority_task_woken) != pdPASS)
    {
        pfdcan->is_rx_overflow = 1;
        return ERR_OVERSIZE;
    }
    return ERR_NONE;
}


void BSP_FDCAN_HAL_Rx_Handler_FIFO0(FDCAN_HandleTypeDef* hfdcan)
{
    BaseType_t                x_higher_priority_task_woken = pdFALSE;
    BSP_FDCAN_Handle_TypeDef* pfdcan                       = BSP_FDCAN_Find_Instance_By_HAL(hfdcan);

    if (!pfdcan || !pfdcan->is_inited)
    {
        return;
    }

    while (HAL_FDCAN_GetRxFifoFillLevel(pfdcan->hfdcan, FDCAN_RX_FIFO0) > 0)
    {
        if (BSP_FDCAN_Read_Message(pfdcan, FDCAN_RX_FIFO0, &x_higher_priority_task_woken) != ERR_NONE)
        {
            break;
        }
    }
    portYIELD_FROM_ISR(x_higher_priority_task_woken);
}

void BSP_FDCAN_HAL_Rx_Handler_FIFO1(FDCAN_HandleTypeDef* hfdcan)
{
    BaseType_t                x_higher_priority_task_woken = pdFALSE;
    BSP_FDCAN_Handle_TypeDef* pfdcan                       = BSP_FDCAN_Find_Instance_By_HAL(hfdcan);
    if (!pfdcan || !pfdcan->is_inited)
    {
        return;
    }

    while (HAL_FDCAN_GetRxFifoFillLevel(pfdcan->hfdcan, FDCAN_RX_FIFO1) > 0)
    {
        if (BSP_FDCAN_Read_Message(pfdcan, FDCAN_RX_FIFO1, &x_higher_priority_task_woken) != ERR_NONE)
        {
            break;
        }
    }
    portYIELD_FROM_ISR(x_higher_priority_task_woken);
}

void BSP_FDCAN_HAL_Tx_Handler(FDCAN_HandleTypeDef* hfdcan)
{
    BaseType_t                x_higher_priority_task_woken = pdFALSE;
    BSP_FDCAN_Handle_TypeDef* pfdcan                       = BSP_FDCAN_Find_Instance_By_HAL(hfdcan);

    if (!pfdcan || !pfdcan->is_inited)
    {
        return;
    }
    FDCAN_ProtocolStatusTypeDef psr;
    if (HAL_FDCAN_GetProtocolStatus(pfdcan->hfdcan, &psr) != HAL_OK) return;
    if (psr.BusOff) return;
    while (HAL_FDCAN_GetTxFifoFreeLevel(pfdcan->hfdcan) > 0)
    {
        BSP_FDCAN_Msg_TypeDef msg;
        if (xQueueReceiveFromISR(pfdcan->tx_queue, &msg, &x_higher_priority_task_woken) != pdPASS)
        {
            break;
        }

        FDCAN_TxHeaderTypeDef tx_header = BSP_FDCAN_Build_Header(&msg);
        if (HAL_FDCAN_AddMessageToTxFifoQ(pfdcan->hfdcan, &tx_header, msg.data) != HAL_OK)
        {
            xQueueSendToFrontFromISR(pfdcan->tx_queue, &msg, &x_higher_priority_task_woken);
            break;
        }
    }

    portYIELD_FROM_ISR(x_higher_priority_task_woken);
}

void BSP_FDCAN_Error_Handler(FDCAN_HandleTypeDef* hfdcan)
{
    BSP_FDCAN_Handle_TypeDef* pfdcan = BSP_FDCAN_Find_Instance_By_HAL(hfdcan);
    uint32_t error_code=hfdcan->ErrorCode;
    if (pfdcan == NULL || pfdcan->is_inited == 0) return;

    if (error_code & FDCAN_FLAG_BUS_OFF)
    {
        pfdcan->is_bus_off = 1;
        __HAL_FDCAN_CLEAR_FLAG(pfdcan->hfdcan, FDCAN_FLAG_BUS_OFF);
        CLEAR_BIT(hfdcan->Instance->CCCR, FDCAN_CCCR_INIT);
    }
    __HAL_FDCAN_CLEAR_FLAG(hfdcan, error_code & ~FDCAN_FLAG_BUS_OFF);
}