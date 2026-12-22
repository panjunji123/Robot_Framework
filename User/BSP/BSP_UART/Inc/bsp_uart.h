#ifndef BSP_UART_H
#define BSP_UART_H

#include <stdint.h>
#include "stdbool.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "usart.h"
#include "bsp_assert.h"

#include "errdef.h"
#include "ringbuf.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_UART_TX_QUEUE_MAX (16)
#define BSP_UART_MAX_INSTANCE (8)

// UART 事件类型
typedef enum
{
    BSP_UART_ERROR_OCCUR,       // 发生了无法自动清除的错误
    BSP_UART_TRANSMIT_COMPLETE, // 传输完成
    BSP_UART_ON_RECEIVE,        // 接收事件触发
} BSP_UART_Event_TypeDef;

// 事件回调函数的原型
typedef void (*BSP_UART_Event_Handler_TypeDef)(BSP_UART_Event_TypeDef event);
// 接收回调函数原型（返回 1 表示继续使能接收）
typedef int (*BSP_UART_Rx_Handler_TypeDef)(uint16_t nbytes_avail);

// 内部队列用的发送事件
typedef struct
{
    uint8_t* data;
    uint16_t size;
} BSP_UART_TxEvent_TypeDef;

typedef struct
{
    UART_HandleTypeDef* huart_managed; // HAL 库中 UART 的句柄
    // 自动 HAL 错误清除的标志位，err & mask != 0 则会自动清除错误
    uint32_t err_auto_clr_mask;
    // 缓冲区
    RingBuf_TypeDef rx_ringbuf; // 接收环形缓冲区
    RingBuf_TypeDef tx_ringbuf; // 发送环形缓冲区
    // 信号量句柄
    SemaphoreHandle_t sem_tx; // 用于阻塞发送的信号量
    SemaphoreHandle_t sem_rx; // 用于阻塞接收的信号量
    // 发送队列相关
    QueueHandle_t tx_queue_handle; // 发送队列
    StaticQueue_t tx_queue_buf;    // 发送队列静态控制块
    uint8_t       tx_queue_data[BSP_UART_TX_QUEUE_MAX * sizeof(BSP_UART_TxEvent_TypeDef)];
    // 回调函数
    BSP_UART_Event_Handler_TypeDef event_handler; // 事件回调函数
    BSP_UART_Rx_Handler_TypeDef    rx_handler;    // 接收事件处理函数
    // 标志位
    bool  is_inited;         // 是否已经初始化
    bool  is_busy_async_tx;  // 是否正在异步发送数据
    bool  is_busy_sync_tx;   // 是否正在阻塞发送数据
    bool  is_busy_sync_rx;   // 是否正在阻塞接收数据
    bool  is_busy_async_rx;  // 是否正在异步接收数据
    bool  is_rx_dma_launched;// 接收 DMA 是否已经启动
    bool  is_rx_aborting;    // 是否正在强行停止 RX
    uint16_t tx_inflight_size;
    // 接收目标相关
    uint16_t rx_fifo_thresh;
} BSP_UART_Handle_TypeDef;

/**
 * @brief 初始化 UART 结构体
 * @param handle      结构体指针
 * @param phuart      HAL UART 句柄指针
 * @param rx_buf      接收内部缓冲区（可以为空指针）
 * @param rx_buf_size 接收内部缓冲区大小
 * @param tx_buf      发送内部缓冲区（可以为空指针）
 * @param tx_buf_size 发送内部缓冲区大小
 * @return error_t
 */
error_t BSP_UART_Init(BSP_UART_Handle_TypeDef* handle,
                      UART_HandleTypeDef*      phuart,
                      uint8_t* rx_buf, uint16_t rx_buf_size,
                      uint8_t* tx_buf, uint16_t tx_buf_size);

/**
 * @brief 启动 UART 设备
 * @param handle   结构体句柄
 * @param baudrate UART 运行波特率
 * @return error_t
 */
error_t BSP_UART_Start(BSP_UART_Handle_TypeDef* handle, uint32_t baudrate);

/**
 * @brief 关闭 UART 设备
 * @param handle 结构体句柄
 * @return error_t
 */
error_t BSP_UART_Stop(BSP_UART_Handle_TypeDef* handle);

/**
 * @brief 设置事件回调函数
 * @param handle  结构体句柄
 * @param handler 回调函数
 */
void BSP_UART_Set_Event_Handler(BSP_UART_Handle_TypeDef* handle, BSP_UART_Event_Handler_TypeDef handler);

/**
 * @brief 设置串口的自动错误清除，具体错误码和 HAL 库的相同
 * @param handle     结构体指针
 * @param error_mask 错误码掩码，表明哪些错误发生后自动清除
 */
void BSP_UART_Set_Err_Auto_Clr(BSP_UART_Handle_TypeDef* handle, uint32_t error_mask);

/**
 * @brief 同步阻塞发送数据
 * @param handle  结构体指针
 * @param data    需要发送的数据
 * @param size    发送的数据字节数
 * @param timeout 超时时间，单位为 ms
 * @return error_t
 */
error_t BSP_UART_Transmit_Sync(BSP_UART_Handle_TypeDef* handle, uint8_t* data, uint16_t size, uint32_t timeout);

/**
 * @brief 异步发送数据，先将外部数据复制到内部缓冲区再发送出去
 * @param handle 结构体指针
 * @param data   要发送的数据
 * @param size   发送的数据字节数
 * @return error_t
 */
error_t BSP_UART_Transmit_Async(BSP_UART_Handle_TypeDef* handle, const uint8_t* data, uint16_t size);

/**
 * @brief 异步发送数据，直接使用指针进行发送（0 拷贝），调用者需保证外部数据在发送期间不变
 * @param handle 结构体指针
 * @param data   数据地址
 * @param size   发送的字节数
 * @return error_t
 */
error_t BSP_UART_Transmit_Ex_Async(BSP_UART_Handle_TypeDef* handle, uint8_t* data, uint16_t size);

/*====================================
数据接收机制说明：
数据接收统一由 DMA 进行，
阻塞模式是通过信号量让出 CPU 来实现当前任务在超时/可用数据量超过 fifo_thresh 前保持阻塞，
异步模式是在可用数据量超过 fifo_thresh 后，触发回调函数。
**接收不可以并发进行，发送可以在一定范围内并发进行**
=======================================*/

/**
 * @brief 同步阻塞接收数据，详见数据接收说明
 * @param handle      结构体指针
 * @param fifo_thresh 接收多少字节后才能返回，实际接收数量由于 IDLE 中断可能会大于期望字节数
 * @param timeout     超时时间，单位为 ms
 * @return error_t
 */
error_t BSP_UART_Receive_Sync(BSP_UART_Handle_TypeDef* handle, uint16_t fifo_thresh, uint32_t timeout);

/**
 * @brief 启动异步数据接收
 * @param handle      结构体指针
 * @param fifo_thresh 接收多少字节后才能触发回调，实际接收数量由于 IDLE 中断可能会大于期望字节数
 * @param rx_cb_func  接收回调处理函数，会传入当前 FIFO 中有多少字节可用
 * @return error_t
 */
error_t BSP_UART_Receive_Async(BSP_UART_Handle_TypeDef* handle, uint16_t fifo_thresh, BSP_UART_Rx_Handler_TypeDef rx_cb_func);

/**
 * @brief 停止当前的接收操作，适用于同步和异步
 * @param handle 结构体指针
 * @return error_t
 */
error_t BSP_UART_Abort_Receive(BSP_UART_Handle_TypeDef* handle);

/**
 * @brief 获取当前 FIFO 中的可用字节数量
 * @param handle       结构体指针
 * @param nbytes_avail FIFO 中可用字节数
 * @return error_t
 */
error_t BSP_UART_Get_FIFO_Avail(BSP_UART_Handle_TypeDef* handle, uint16_t* nbytes_avail);

/**
 * @brief 读取 FIFO 中的数据，同时释放其在 FIFO 中的空间
 * @param handle       结构体指针
 * @param dest         目标内存区域
 * @param readout_size 需要取出的数据数量（记得判定缓冲区大小）
 * @return error_t
 */
error_t BSP_UART_Read_FIFO(BSP_UART_Handle_TypeDef* handle, uint8_t* dest, uint16_t readout_size);

/**
 * @brief 清除所有外设错误
 * @param handle 结构体指针
 * @return error_t
 */
error_t BSP_UART_Clr_Error(BSP_UART_Handle_TypeDef* handle);

/**
 * @brief 将此函数放在 HAL_UART 的错误回调函数内，将会尝试自动处理 UART 错误
 * @param huart HAL UART 句柄指针
 */
void BSP_UART_HAL_Error_Handler(UART_HandleTypeDef* huart);

/**
 * @brief 将此函数放在 HAL_UART 的接收事件回调函数内，将会自动处理接收回调事件
 * @param huart HAL UART 句柄指针
 * @param size  当前 DMA 接收位置
 */
void BSP_UART_HAL_Rx_Event_Handler(UART_HandleTypeDef* huart, uint16_t size);

/**
 * @brief 将此函数放在 HAL_UART 的传输完成回调函数内，将会自动处理传输完成事件
 * @param huart HAL UART 句柄指针
 */
void BSP_UART_HAL_Tx_Cplt_Handler(UART_HandleTypeDef* huart);

#ifdef __cplusplus
}
#endif

#endif // BSP_UART_H
