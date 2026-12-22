#include "bsp_uart.h"

#include <string.h>

#include "task.h"

static BSP_UART_Handle_TypeDef* s_inited_uart_handle[BSP_UART_MAX_INSTANCE] = {0};

error_t BSP_UART_Init(BSP_UART_Handle_TypeDef* handle,
                      UART_HandleTypeDef*      phuart,
                      uint8_t* rx_buf, uint16_t rx_buf_size,
                      uint8_t* tx_buf, uint16_t tx_buf_size)
{
    memset(handle, 0, sizeof(BSP_UART_Handle_TypeDef));

    handle->huart_managed         = phuart;
    handle->rx_ringbuf.buf        = rx_buf;
    handle->rx_ringbuf.total_size = rx_buf ? rx_buf_size : 0;
    handle->tx_ringbuf.buf        = tx_buf;
    handle->tx_ringbuf.total_size = tx_buf ? tx_buf_size : 0;
    handle->is_inited=true;

    return ERR_NONE;
}

error_t BSP_UART_Start(BSP_UART_Handle_TypeDef* handle, uint32_t baudrate)
{
    error_t ret                 = ERR_NONE;
    int     registry_free_index = -1;
    BSP_ASSERT(handle!=NULL&&handle->huart_managed!=NULL&&handle->is_inited,"传入参数为空或者未初始化");

    for (uint8_t i = 0; i < BSP_UART_MAX_INSTANCE; i++)
    {
        if (!s_inited_uart_handle[i])
        {
            s_inited_uart_handle[i] = handle;
            registry_free_index     = i;
            break;
        }
    }
    if (registry_free_index < 0) return ERR_OVERSIZE;

    handle->huart_managed->Init.BaudRate     = baudrate;
    handle->huart_managed->Init.WordLength   = UART_WORDLENGTH_8B;
    handle->huart_managed->Init.StopBits     = UART_STOPBITS_1;
    handle->huart_managed->Init.Parity       = UART_PARITY_NONE;
    handle->huart_managed->Init.Mode         = UART_MODE_TX_RX;
    handle->huart_managed->Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    handle->huart_managed->Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(handle->huart_managed) != HAL_OK)
    {
        s_inited_uart_handle[registry_free_index] = NULL;
        return ERR_UNKNOWN;
    }

    handle->tx_queue_handle = xQueueGenericCreateStatic(
        BSP_UART_TX_QUEUE_MAX,
        sizeof(BSP_UART_TxEvent_TypeDef),
        handle->tx_queue_data,
        &handle->tx_queue_buf,
        queueQUEUE_TYPE_BASE);
    if (!handle->tx_queue_handle)
    {
        s_inited_uart_handle[registry_free_index] = NULL;
        HAL_UART_DeInit(handle->huart_managed);
        return ERR_UNKNOWN;
    }

    handle->is_inited = 1;

    return ret;
}

error_t BSP_UART_Stop(BSP_UART_Handle_TypeDef* handle)
{
    BSP_ASSERT(handle!=NULL&&handle->huart_managed!=NULL&&handle->is_inited,"传入参数为空或者未初始化");
    HAL_UART_DeInit(handle->huart_managed);

    for (uint8_t i = 0; i < BSP_UART_MAX_INSTANCE; i++)
    {
        if (s_inited_uart_handle[i] == handle)
        {
            s_inited_uart_handle[i] = NULL;
            return ERR_NONE;
        }
    }
    return ERR_FALSE_PARAMETER;
}

void BSP_UART_Set_Event_Handler(BSP_UART_Handle_TypeDef* handle, BSP_UART_Event_Handler_TypeDef handler)
{
    handle->event_handler = handler;
}

void BSP_UART_Set_Err_Auto_Clr(BSP_UART_Handle_TypeDef* handle, uint32_t error_mask)
{
    handle->err_auto_clr_mask = error_mask;
}

error_t BSP_UART_Transmit_Sync(BSP_UART_Handle_TypeDef* handle, uint8_t* data, uint16_t size, uint32_t timeout)
{
    StaticSemaphore_t tx_sem;
    BaseType_t        ret_rtos = pdTRUE;
    HAL_StatusTypeDef ret_hal  = HAL_OK;
    error_t           ret      = ERR_NONE;

    taskENTER_CRITICAL();
    if (handle->is_busy_async_tx || handle->is_busy_sync_tx)
    {
        taskEXIT_CRITICAL();
        return ERR_DEVICE_BUSY;
    }
    handle->is_busy_sync_tx = 1;
    taskEXIT_CRITICAL();

    handle->sem_tx = xSemaphoreCreateBinaryStatic(&tx_sem);
    if (!handle->sem_tx)
    {
        ret = ERR_LOW_LAYER;
        goto bsp_uart_tx_sync_end;
    }

    SCB_CleanDCache_by_Addr(data, size);
    ret_hal = HAL_UART_Transmit_DMA(handle->huart_managed, data, size);
    if (ret_hal != HAL_OK)
    {
        ret = ERR_LOW_LAYER;
        goto bsp_uart_tx_sync_end;
    }

    ret_rtos = xSemaphoreTake(handle->sem_tx, timeout);
    if (ret_rtos != pdPASS) ret = ERR_TASKTIMEOUT;

bsp_uart_tx_sync_end:
    handle->is_busy_sync_tx = 0;
    handle->sem_tx          = NULL;

    return ret;
}

error_t BSP_UART_Transmit_Async(BSP_UART_Handle_TypeDef* handle, const uint8_t* data, uint16_t size)
{
    error_t  ret;
    uint8_t* rb_ptr;
    uint16_t part1;
    uint16_t part2 = 0;

    taskENTER_CRITICAL();
    if (RingBuf_Is_Empty(&handle->tx_ringbuf))
    {
        RingBuf_Clear(&handle->tx_ringbuf);
    }

    part1 = handle->tx_ringbuf.total_size - handle->tx_ringbuf.head_ptr;
    if (part1 < size)
    {
        part2 = size - part1;
    }
    else
    {
        part1 = size;
    }

    rb_ptr = &handle->tx_ringbuf.buf[handle->tx_ringbuf.head_ptr];
    ret    = RingBuf_Push(&handle->tx_ringbuf, data, size);
    taskEXIT_CRITICAL();
    if (ret != ERR_NONE) return ret;

    ret = BSP_UART_Transmit_Ex_Async(handle, rb_ptr, part1);
    if (part2)
    {
        ret = BSP_UART_Transmit_Ex_Async(handle, handle->tx_ringbuf.buf, part2);
    }

    return ret;
}

error_t BSP_UART_Transmit_Ex_Async(BSP_UART_Handle_TypeDef* handle, uint8_t* data, uint16_t size)
{
    BaseType_t               ret_rtos = pdTRUE;
    HAL_StatusTypeDef        ret_hal  = HAL_OK;
    BSP_UART_TxEvent_TypeDef tx_event;

    tx_event.data = data;
    tx_event.size = size;

    taskENTER_CRITICAL();
    if (handle->is_busy_sync_tx)
    {
        taskEXIT_CRITICAL();
        return ERR_DEVICE_BUSY;
    }

    if (handle->is_busy_async_tx)
    {
        ret_rtos = xQueueSend(handle->tx_queue_handle, &tx_event, 0);
    }
    else
    {
        SCB_CleanDCache_by_Addr(data, size);
        ret_hal = HAL_UART_Transmit_DMA(handle->huart_managed, data, size);
        if (ret_hal == HAL_OK)
        {
            handle->tx_inflight_size = size;
            handle->is_busy_async_tx = 1;
        }
    }
    taskEXIT_CRITICAL();

    if (ret_rtos != pdPASS) return ERR_UNKNOWN;
    if (ret_hal != HAL_OK) return ERR_UNKNOWN;

    return ERR_NONE;
}

static error_t BSP_UART_Setup_Rx_FIFO(BSP_UART_Handle_TypeDef* handle)
{
    error_t           ret;
    HAL_StatusTypeDef hal_ret = HAL_OK;

    taskENTER_CRITICAL();
    if (handle->is_rx_aborting)
    {
        ret = ERR_DEVICE_BUSY;
    }
    else if (!handle->is_rx_dma_launched)
    {
        hal_ret = HAL_UARTEx_ReceiveToIdle_DMA(
            handle->huart_managed,
            handle->rx_ringbuf.buf,
            handle->rx_ringbuf.total_size);
        if (hal_ret == HAL_OK)
        {
            handle->is_rx_dma_launched = 1;
            ret                        = ERR_NONE;
        }
        else
        {
            ret = ERR_LOW_LAYER;
        }
    }
    else
    {
        ret = ERR_DEVICE_BUSY;
    }
    taskEXIT_CRITICAL();

    return ret;
}

error_t BSP_UART_Receive_Sync(BSP_UART_Handle_TypeDef* handle, uint16_t fifo_thresh, uint32_t timeout)
{
    error_t           ret      = ERR_NONE;
    BaseType_t        ret_rtos = pdPASS;
    StaticSemaphore_t rx_sem;

    taskENTER_CRITICAL();
    if (handle->is_rx_aborting || handle->is_busy_async_rx || handle->is_busy_sync_rx)
    {
        taskEXIT_CRITICAL();
        return ERR_DEVICE_BUSY;
    }
    handle->is_busy_sync_rx = 1;
    handle->sem_rx          = xSemaphoreCreateBinaryStatic(&rx_sem);
    taskEXIT_CRITICAL();

    if (!handle->sem_rx)
    {
        handle->is_busy_sync_rx = 0;
        return ERR_LOW_LAYER;
    }

    if (!handle->is_rx_dma_launched)
    {
        ret = BSP_UART_Setup_Rx_FIFO(handle);
    }

    if (ret == ERR_NONE)
    {
        handle->rx_fifo_thresh = fifo_thresh;
        if (handle->rx_ringbuf.used_size < handle->rx_fifo_thresh)
        {
            ret_rtos = xSemaphoreTake(handle->sem_rx, timeout);
        }
        if (ret_rtos != pdPASS) ret = ERR_TASKTIMEOUT;
    }

    taskENTER_CRITICAL();
    handle->is_busy_sync_rx = 0;
    handle->sem_rx          = NULL;
    taskEXIT_CRITICAL();

    return ret;
}

error_t BSP_UART_Receive_Async(BSP_UART_Handle_TypeDef* handle, uint16_t fifo_thresh, BSP_UART_Rx_Handler_TypeDef rx_cb_func)
{
    error_t ret = ERR_NONE;
    taskENTER_CRITICAL();
    if (handle->is_rx_aborting || handle->is_busy_async_rx || handle->is_busy_sync_rx)
    {
        taskEXIT_CRITICAL();
        return ERR_DEVICE_BUSY;
    }
    handle->is_busy_async_rx = 1;
    taskEXIT_CRITICAL();

    handle->rx_handler     = rx_cb_func;
    handle->rx_fifo_thresh = fifo_thresh;
    if (!handle->is_rx_dma_launched)
    {
        ret = BSP_UART_Setup_Rx_FIFO(handle);
    }

    return ret;
}

error_t BSP_UART_Abort_Receive(BSP_UART_Handle_TypeDef* handle)
{
    error_t ret = ERR_NONE;

    taskENTER_CRITICAL();
    handle->is_rx_aborting = 1;
    taskEXIT_CRITICAL();

    HAL_UART_AbortReceive(handle->huart_managed);

    taskENTER_CRITICAL();
    if (handle->is_busy_sync_rx)
    {
        if (handle->sem_rx) xSemaphoreGive(handle->sem_rx);
    }

    handle->is_busy_async_rx   = 0;
    handle->rx_handler         = NULL;
    handle->rx_fifo_thresh     = 0;
    handle->is_rx_dma_launched = 0;
    handle->is_rx_aborting     = 0;
    taskEXIT_CRITICAL();

    return ret;
}

static void BSP_UART_Check_Tx_Queue(BSP_UART_Handle_TypeDef* handle)
{
    int is_in_isr = xPortIsInsideInterrupt() ? 1 : 0;
    if (handle->huart_managed->gState == HAL_UART_STATE_READY)
    {
        BSP_UART_TxEvent_TypeDef tx_event;
        if (is_in_isr)
        {
            if (xQueueReceiveFromISR(handle->tx_queue_handle, &tx_event, NULL) != pdPASS) return;
        }
        else
        {
            if (xQueueReceive(handle->tx_queue_handle, &tx_event, 0) != pdPASS) return;
        }
        SCB_CleanDCache_by_Addr(tx_event.data, tx_event.size);
        HAL_UART_Transmit_DMA(handle->huart_managed, tx_event.data, tx_event.size);
        handle->tx_inflight_size = tx_event.size;
    }
}

static void BSP_UART_Try_Recover_Rx(BSP_UART_Handle_TypeDef* handle)
{
    if (handle->is_busy_async_rx || handle->is_busy_sync_rx)
    {
        RingBuf_Clear(&handle->rx_ringbuf);
        HAL_UARTEx_ReceiveToIdle_DMA(handle->huart_managed, handle->rx_ringbuf.buf, handle->rx_ringbuf.total_size);
    }
}

void BSP_UART_HAL_Rx_Event_Handler(UART_HandleTypeDef* huart, uint16_t size)
{
    BaseType_t               px_higher_priority_task_woken = pdFALSE;
    BSP_UART_Handle_TypeDef* handle                        = NULL;
    for (uint8_t i = 0; i < BSP_UART_MAX_INSTANCE; i++)
    {
        if (s_inited_uart_handle[i]->huart_managed == huart)
        {
            handle = s_inited_uart_handle[i];
            break;
        }
    }
    if (!handle) return;
    if (!handle->is_inited) return;

    if (HAL_UARTEx_GetRxEventType(huart) == HAL_UART_RXEVENT_IDLE)
    {
        if (!handle->rx_ringbuf.buf) return;
        SCB_InvalidateDCache_by_Addr((uint32_t*)handle->rx_ringbuf.buf, size);
        RingBuf_Change_Head(&handle->rx_ringbuf, size);
        if (handle->is_busy_async_rx)
        {
            uint16_t nbytes_avail = (uint16_t)RingBuf_Used_Size(&handle->rx_ringbuf);
            if (handle->rx_fifo_thresh <= nbytes_avail)
            {
                if (handle->rx_handler)
                {
                    handle->rx_handler(nbytes_avail);
                }
            }
        }
        else if (handle->is_busy_sync_rx)
        {
            if (handle->sem_rx)
            {
                xSemaphoreGiveFromISR(handle->sem_rx, &px_higher_priority_task_woken);
            }
        }
    }

    portYIELD_FROM_ISR(px_higher_priority_task_woken);
}

error_t BSP_UART_Get_FIFO_Avail(BSP_UART_Handle_TypeDef* handle, uint16_t* nbytes_avail)
{
    if (handle->rx_ringbuf.buf)
    {
        if (nbytes_avail) *nbytes_avail = (uint16_t)RingBuf_Used_Size(&handle->rx_ringbuf);
        return ERR_NONE;
    }
    else
    {
        if (nbytes_avail) *nbytes_avail = 0;
        return ERR_FALSE_PARAMETER;
    }
}

error_t BSP_UART_Read_FIFO(BSP_UART_Handle_TypeDef* handle, uint8_t* dest, uint16_t readout_size)
{
    return RingBuf_Pop(&handle->rx_ringbuf, dest, readout_size, NULL);
}

error_t BSP_UART_Clr_Error(BSP_UART_Handle_TypeDef* handle)
{
    const uint32_t rx_err =
        HAL_UART_ERROR_PE |
        HAL_UART_ERROR_NE |
        HAL_UART_ERROR_FE |
        HAL_UART_ERROR_ORE;
    uint32_t err_to_be_clr = handle->err_auto_clr_mask & handle->huart_managed->ErrorCode;
    if (err_to_be_clr)
    {
        if (err_to_be_clr & rx_err)
        {
            __HAL_UART_CLEAR_PEFLAG(handle->huart_managed);
        }
        __HAL_UART_CLEAR_FLAG(handle->huart_managed, err_to_be_clr);
    }
    if (handle->huart_managed->ErrorCode != err_to_be_clr)
    {
        if (handle->event_handler) handle->event_handler(BSP_UART_ERROR_OCCUR);
    }
    BSP_UART_Try_Recover_Rx(handle);
    return ERR_NONE;
}

void BSP_UART_HAL_Tx_Cplt_Handler(UART_HandleTypeDef* huart)
{
    BaseType_t               px_higher_priority_task_woken = pdFALSE;
    BSP_UART_Handle_TypeDef* handle                        = NULL;

    for (uint8_t i = 0; i < BSP_UART_MAX_INSTANCE; i++)
    {
        if (s_inited_uart_handle[i]->huart_managed == huart)
        {
            handle = s_inited_uart_handle[i];
            break;
        }
    }
    if (!handle) return;
    if (!handle->is_inited) return;

    uint32_t basepri = taskENTER_CRITICAL_FROM_ISR();
    if (handle->is_busy_sync_tx)
    {
        if (handle->sem_tx)
        {
            xSemaphoreGiveFromISR(handle->sem_tx, &px_higher_priority_task_woken);
        }
    }
    else if (handle->is_busy_async_tx)
    {
        if (handle->tx_inflight_size)
        {
            RingBuf_Drop(&handle->tx_ringbuf, handle->tx_inflight_size);
            handle->tx_inflight_size = 0;
        }
        if (uxQueueMessagesWaitingFromISR(handle->tx_queue_handle))
        {
            BSP_UART_Check_Tx_Queue(handle);
        }
        else
        {
            handle->is_busy_async_tx = 0;
        }
    }
    taskEXIT_CRITICAL_FROM_ISR(basepri);
    portYIELD_FROM_ISR(px_higher_priority_task_woken);
}

void BSP_UART_HAL_Error_Handler(UART_HandleTypeDef* huart)
{
    BSP_UART_Handle_TypeDef* handle = NULL;

    for (uint8_t i = 0; i < BSP_UART_MAX_INSTANCE; i++)
    {
        if (s_inited_uart_handle[i]->huart_managed == huart)
        {
            handle = s_inited_uart_handle[i];
            break;
        }
    }
    if (!handle) return;
    if (!handle->is_inited) return;

    BSP_UART_Clr_Error(handle);
}
