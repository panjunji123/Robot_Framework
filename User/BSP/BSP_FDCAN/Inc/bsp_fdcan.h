#ifndef BSP_FDCAN_H
#define BSP_FDCAN_H

#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "fdcan.h"
#include "stdbool.h"

#include "errdef.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_FDCAN_TX_QUEUE_LEN 16 // 发送队列深度
#define BSP_FDCAN_RX_QUEUE_LEN 16 // 接收队列深度
#define BSP_FDCAN_MAX_INSTANCE 3  // 最大实例数

typedef struct
{
    uint32_t id;          // CAN ID（标准帧 11 位，扩展帧 29 位）
    uint8_t  data[8];     // 数据
    uint8_t  len;         // 实际数据长度
    bool  is_extended; // 0: 标准帧, 1: 扩展帧
    bool  is_remote;   // 0: 数据帧, 1: 远程帧
} BSP_FDCAN_Msg_TypeDef;

typedef struct
{
    uint32_t baud_rate;
    uint32_t prescaler;
    uint32_t bs1_value;
    uint32_t bs2_value;
} BSP_FDCAN_TimingCandidate_TypeDef;

typedef enum
{
    BSP_FDCAN_MODE_NORMAL               = FDCAN_MODE_NORMAL,               // 正常模式
    BSP_FDCAN_MODE_RESTRICTED_OPERATION = FDCAN_MODE_RESTRICTED_OPERATION, // 受限操作模式
    BSP_FDCAN_MODE_BUS_MONITORING       = FDCAN_MODE_BUS_MONITORING,       // 总线监听
    BSP_FDCAN_MODE_INTERNAL_LOOPBACK    = FDCAN_MODE_INTERNAL_LOOPBACK,    // 内部回环
    BSP_FDCAN_MODE_EXTERNAL_LOOPBACK    = FDCAN_MODE_EXTERNAL_LOOPBACK,    // 外部回环
} BSP_FDCAN_Mode_TypeDef;

typedef enum
{
    BSP_FDCAN_BAUD_125K = 125000,
    BSP_FDCAN_BAUD_250K = 250000,
    BSP_FDCAN_BAUD_500K = 500000,
    BSP_FDCAN_BAUD_1M   = 1000000
} BSP_FDCAN_BaudRate_TypeDef;

typedef struct
{
    FDCAN_HandleTypeDef* hfdcan;

    // 发送队列
    QueueHandle_t tx_queue;
    StaticQueue_t tx_queue_buf;
    uint8_t       tx_queue_data[BSP_FDCAN_TX_QUEUE_LEN * sizeof(BSP_FDCAN_Msg_TypeDef)];
    volatile uint8_t is_tx_overflow; // 发送队列溢出标志

    // 接收队列
    QueueHandle_t rx_queue;
    StaticQueue_t rx_queue_buf;
    uint8_t       rx_queue_data[BSP_FDCAN_RX_QUEUE_LEN * sizeof(BSP_FDCAN_Msg_TypeDef)];
    volatile uint8_t is_rx_overflow; // 接收队列溢出标志

    volatile uint8_t is_inited;
    volatile uint8_t is_bus_off; // 总线离线标志

    uint32_t baud_rate; // 当前波特率
} BSP_FDCAN_Handle_TypeDef;

/**
 * @brief 初始化驱动句柄
 * @param pfdcan 驱动句柄指针
 * @param hfdcan HAL FDCAN 句柄指针
 * @return error_t
 */
error_t BSP_FDCAN_Init(BSP_FDCAN_Handle_TypeDef* pfdcan, FDCAN_HandleTypeDef* hfdcan);

/**
 * @brief 启动驱动
 * @param pfdcan 驱动句柄指针
 * @param baud   波特率
 * @param mode   工作模式
 * @return error_t
 */
error_t BSP_FDCAN_Start(BSP_FDCAN_Handle_TypeDef* pfdcan, BSP_FDCAN_BaudRate_TypeDef baud, BSP_FDCAN_Mode_TypeDef mode);

/**
 * @brief 停止驱动
 * @param pfdcan 驱动句柄指针
 * @return error_t
 */
error_t BSP_FDCAN_Stop(BSP_FDCAN_Handle_TypeDef* pfdcan);

/**
 * @brief 异步发送 CAN 消息
 * @param pfdcan 驱动句柄指针
 * @param msg    待发送消息指针
 * @return error_t
 */
error_t BSP_FDCAN_Transmit_Async(BSP_FDCAN_Handle_TypeDef* pfdcan, const BSP_FDCAN_Msg_TypeDef* msg);

/**
 * @brief 配置一条“接受所有标准帧”的滤波器
 * @param pfdcan       驱动句柄
 * @param filter_index 滤波器索引（0 ~ StdFiltersNbr-1）
 * @param fifo         分配到哪个 FIFO（0 或 1）
 * @return error_t
 */
error_t BSP_FDCAN_Config_Filter_Std_Accept_All(BSP_FDCAN_Handle_TypeDef* pfdcan, uint32_t filter_index, uint8_t fifo);

/**
 * @brief 配置一条“接受所有扩展帧”的滤波器
 * @param pfdcan       驱动句柄
 * @param filter_index 滤波器索引（0 ~ ExtFiltersNbr-1）
 * @param fifo         分配到哪个 FIFO（0 或 1）
 * @return error_t
 */
error_t BSP_FDCAN_Config_Filter_Ext_Accept_All(BSP_FDCAN_Handle_TypeDef* pfdcan, uint32_t filter_index, uint8_t fifo);

/**
 * @brief FDCAN 的 FIFO0 回调函数，FIFO0 接收标准帧并放入接收队列
 * @param hfdcan HAL FDCAN 句柄指针
 */
void BSP_FDCAN_HAL_Rx_Handler_FIFO0(FDCAN_HandleTypeDef* hfdcan);

/**
 * @brief FDCAN 的 FIFO1 回调函数，FIFO1 接收扩展帧并放入接收队列
 * @param hfdcan HAL FDCAN 句柄指针
 */
void BSP_FDCAN_HAL_Rx_Handler_FIFO1(FDCAN_HandleTypeDef* hfdcan);

/**
 * @brief FDCAN 发送回调函数，将队列中数据取出放入 FIFO 发送
 * @param hfdcan HAL FDCAN 句柄指针
 */
void BSP_FDCAN_HAL_Tx_Handler(FDCAN_HandleTypeDef* hfdcan);

/**
 * @brief FDCAN 错误回调函数，只处理 bus-off 错误，其他错误仅清除标志位
 * @param hfdcan     HAL FDCAN 句柄指针
 * @param error_code 错误码
 */
void BSP_FDCAN_Error_Handler(FDCAN_HandleTypeDef* hfdcan);

#ifdef __cplusplus
}
#endif

#endif // BSP_FDCAN_H
