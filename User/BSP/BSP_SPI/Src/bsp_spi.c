#include "bsp_spi.h"

#include <string.h>

#include "task.h"

static BSP_SPI_Handle_TypeDef* s_inited_spi_handle[BSP_SPI_MAX_INSTANCE] = {0};

static const uint16_t      s_spi_psc[8]     = {2, 4, 8, 16, 32, 64, 128, 256};
static const unsigned long s_spi_hal_psc[8] = {
    SPI_BAUDRATEPRESCALER_2,   SPI_BAUDRATEPRESCALER_4,
    SPI_BAUDRATEPRESCALER_8,   SPI_BAUDRATEPRESCALER_16,
    SPI_BAUDRATEPRESCALER_32,  SPI_BAUDRATEPRESCALER_64,
    SPI_BAUDRATEPRESCALER_128, SPI_BAUDRATEPRESCALER_256,
};

static error_t                 BSP_SPI_Register_Instance(BSP_SPI_Handle_TypeDef* h);
static error_t                 BSP_SPI_Unregister_Instance(BSP_SPI_Handle_TypeDef* h);
static BSP_SPI_Handle_TypeDef* BSP_SPI_Find_Instance_By_HAL(SPI_HandleTypeDef* hspi);
static uint8_t                 BSP_SPI_Calculate_Prescaler(BSP_SPI_Handle_TypeDef* h, uint32_t baud_max);
static uint32_t                BSP_SPI_Get_AF(BSP_SPI_Handle_TypeDef* h);

/* ---------- 实例注册表 ---------- */

static error_t BSP_SPI_Register_Instance(BSP_SPI_Handle_TypeDef* h)
{
    for (uint8_t i = 0; i < BSP_SPI_MAX_INSTANCE; i++)
    {
        if (s_inited_spi_handle[i] == h) return ERR_UNKNOWN;
        if (s_inited_spi_handle[i] == NULL) { s_inited_spi_handle[i] = h; return ERR_NONE; }
    }
    return ERR_UNKNOWN;
}

static error_t BSP_SPI_Unregister_Instance(BSP_SPI_Handle_TypeDef* h)
{
    for (uint8_t i = 0; i < BSP_SPI_MAX_INSTANCE; i++)
    {
        if (s_inited_spi_handle[i] == h) { s_inited_spi_handle[i] = NULL; return ERR_NONE; }
    }
    return ERR_UNKNOWN;
}

static BSP_SPI_Handle_TypeDef* BSP_SPI_Find_Instance_By_HAL(SPI_HandleTypeDef* hspi)
{
    for (uint8_t i = 0; i < BSP_SPI_MAX_INSTANCE; i++)
        if (s_inited_spi_handle[i] && s_inited_spi_handle[i]->hspi == hspi)
            return s_inited_spi_handle[i];
    return NULL;
}

/* ---------- 时钟与预分频 ---------- */

static error_t BSP_SPI_Get_Clock_Freq(BSP_SPI_Handle_TypeDef* h)
{
    BSP_ASSERT(h != NULL && h->is_inited, "句柄为空或未初始化");
    if (!h || !h->is_inited || !h->hspi) return ERR_FALSE_PARAMETER;

    SPI_TypeDef* inst = h->hspi->Instance;
    if      (inst == SPI1) h->freq = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_SPI1);
    else if (inst == SPI2) h->freq = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_SPI2);
    else if (inst == SPI3) h->freq = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_SPI3);
    else if (inst == SPI4) h->freq = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_SPI4);
#ifdef RCC_PERIPHCLK_SPI5
    else if (inst == SPI5) h->freq = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_SPI5);
#endif
#ifdef RCC_PERIPHCLK_SPI6
    else if (inst == SPI6) h->freq = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_SPI6);
#endif
    else return ERR_UNKNOWN;

    return (h->freq == 0) ? ERR_UNKNOWN : ERR_NONE;
}

static uint8_t BSP_SPI_Calculate_Prescaler(BSP_SPI_Handle_TypeDef* h, uint32_t baud_max)
{
    BSP_ASSERT(h != NULL && h->is_inited, "句柄为空或未初始化");
    BSP_ASSERT(baud_max != 0, "baud_max 不能为 0");
    if (!h || !h->is_inited || baud_max == 0) return 0xFF;

    if (BSP_SPI_Get_Clock_Freq(h) != ERR_NONE) return 0xFF;

    for (int i = 0; i < (int)(sizeof(s_spi_psc) / sizeof(s_spi_psc[0])); i++)
    {
        if ((float)h->freq / s_spi_psc[i] <= baud_max)
        {
            h->baud = (uint32_t)((float)h->freq / s_spi_psc[i]);
            h->psc  = s_spi_psc[i];
            return (uint8_t)i;
        }
    }
    return 0xFF;
}

static uint32_t BSP_SPI_Get_AF(BSP_SPI_Handle_TypeDef* h)
{
    if (h->hspi->Instance == SPI1) return GPIO_AF5_SPI1;
    if (h->hspi->Instance == SPI2) return GPIO_AF5_SPI2;
    if (h->hspi->Instance == SPI3) return GPIO_AF5_SPI3;
    if (h->hspi->Instance == SPI4) return GPIO_AF5_SPI4;
    return GPIO_AF5_SPI6;
}

/* ---------- TX / RX 池 ---------- */

static BSP_SPI_TxBuf_TypeDef* BSP_SPI_TxPool_Alloc(BSP_SPI_Handle_TypeDef* h)
{
    BSP_SPI_TxBuf_TypeDef* ret = NULL;
    taskENTER_CRITICAL();
    for (int i = 0; i < BSP_SPI_TX_POOL_COUNT; i++)
    {
        if (!h->tx_pool_storage[i].in_use)
        {
            h->tx_pool_storage[i].in_use = true;
            ret = &h->tx_pool_storage[i];
            break;
        }
    }
    taskEXIT_CRITICAL();
    return ret;
}

static void BSP_SPI_TxPool_Free(BSP_SPI_Handle_TypeDef* h, BSP_SPI_TxBuf_TypeDef* buf)
{
    if (!buf) return;
    taskENTER_CRITICAL();
    buf->in_use = false;
    taskEXIT_CRITICAL();
}

static BSP_SPI_RxBuf_TypeDef* BSP_SPI_RxPool_Alloc(BSP_SPI_Handle_TypeDef* h)
{
    BSP_SPI_RxBuf_TypeDef* ret = NULL;
    taskENTER_CRITICAL();
    for (int i = 0; i < BSP_SPI_RX_POOL_COUNT; i++)
    {
        if (!h->rx_pool_storage[i].in_use)
        {
            h->rx_pool_storage[i].in_use = true;
            ret = &h->rx_pool_storage[i];
            break;
        }
    }
    taskEXIT_CRITICAL();
    return ret;
}

static void BSP_SPI_RxPool_Free(BSP_SPI_Handle_TypeDef* h, BSP_SPI_RxBuf_TypeDef* buf)
{
    if (!buf) return;
    taskENTER_CRITICAL();
    buf->in_use = false;
    taskEXIT_CRITICAL();
}

/* ---------- 初始化 ---------- */

error_t BSP_SPI_Init(BSP_SPI_Handle_TypeDef* handle, SPI_HandleTypeDef* hspi,
                     BSP_GPIO_Handle_TypeDef* cs_gpio, GPIO_TypeDef* port, uint16_t pin)
{
    BSP_ASSERT(handle != NULL && hspi != NULL && cs_gpio != NULL, "传入参数为空");
    if (!handle || !hspi || !cs_gpio) return ERR_FALSE_PARAMETER;

    memset(handle, 0, sizeof(*handle));
    handle->hspi    = hspi;
    handle->cs_gpio = cs_gpio;

    error_t ret = BSP_GPIO_Init(cs_gpio, port, pin);
    if (ret != ERR_NONE) return ret;

    taskENTER_CRITICAL();
    ret = BSP_SPI_Register_Instance(handle);
    taskEXIT_CRITICAL();
    if (ret != ERR_NONE) return ret;

    handle->is_inited = true;
    return ERR_NONE;
}

static error_t BSP_SPI_Fill_Init(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Mode_TypeDef mode,
                                 BSP_SPI_DataSize_TypeDef size, uint32_t baud_max, uint32_t nss_mode)
{
    BSP_ASSERT(handle != NULL && handle->is_inited, "句柄为空或未初始化");
    if (!handle || !handle->is_inited) return ERR_FALSE_PARAMETER;

    uint8_t psc_index = BSP_SPI_Calculate_Prescaler(handle, baud_max);
    if (psc_index == 0xFF) return ERR_UNKNOWN;

    handle->tx_sem = xSemaphoreCreateBinaryStatic(&handle->tx_sem_buf);
    if (!handle->tx_sem) return ERR_LOW_LAYER;
    handle->rx_sem = xSemaphoreCreateBinaryStatic(&handle->rx_sem_buf);
    if (!handle->rx_sem) return ERR_LOW_LAYER;
    handle->txrx_sem = xSemaphoreCreateBinaryStatic(&handle->txrx_sem_buf);
    if (!handle->txrx_sem) return ERR_LOW_LAYER;

    handle->tx_pending_queue = xQueueCreateStatic(
        BSP_SPI_TX_QUEUE_LEN, sizeof(BSP_SPI_TxBuf_TypeDef*),
        handle->tx_pending_queue_data, &handle->tx_pending_queue_buf);
    if (!handle->tx_pending_queue) return ERR_LOW_LAYER;

    handle->rx_pending_queue = xQueueCreateStatic(
        BSP_SPI_RX_QUEUE_LEN, sizeof(BSP_SPI_RxBuf_TypeDef*),
        handle->rx_pending_queue_data, &handle->rx_pending_queue_buf);
    if (!handle->rx_pending_queue) return ERR_LOW_LAYER;

    handle->rx_done_queue = xQueueCreateStatic(
        BSP_SPI_RX_QUEUE_LEN, sizeof(BSP_SPI_Rx_Event_TypeDef),
        handle->rx_done_queue_data, &handle->rx_done_queue_buf);
    if (!handle->rx_done_queue) return ERR_LOW_LAYER;

    handle->txrx_pending_queue = xQueueCreateStatic(
        BSP_SPI_TXRX_QUEUE_LEN, sizeof(BSP_SPI_TxRx_Pending_TypeDef),
        handle->txrx_pending_queue_data, &handle->txrx_pending_queue_buf);
    if (!handle->txrx_pending_queue) return ERR_LOW_LAYER;

    SPI_InitTypeDef* init            = &handle->hspi->Init;
    init->Mode                       = SPI_MODE_MASTER;
    init->Direction                  = mode;
    init->DataSize                   = size;
    init->CLKPolarity                = SPI_POLARITY_LOW;
    init->CLKPhase                   = SPI_PHASE_1EDGE;
    init->NSS                        = nss_mode;
    init->BaudRatePrescaler          = s_spi_hal_psc[psc_index];
    init->FirstBit                   = SPI_FIRSTBIT_MSB;
    init->TIMode                     = SPI_TIMODE_DISABLE;
    init->CRCCalculation             = SPI_CRCCALCULATION_DISABLE;
    init->CRCPolynomial              = 0x0;
    init->NSSPMode                   = SPI_NSS_PULSE_DISABLE;
    init->NSSPolarity                = SPI_NSS_POLARITY_LOW;
    init->FifoThreshold              = SPI_FIFO_THRESHOLD_01DATA;
    init->TxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
    init->RxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
    init->MasterSSIdleness           = SPI_MASTER_SS_IDLENESS_00CYCLE;
    init->MasterInterDataIdleness    = SPI_MASTER_INTERDATA_IDLENESS_00CYCLE;
    init->MasterReceiverAutoSusp     = SPI_MASTER_RX_AUTOSUSP_DISABLE;
    init->MasterKeepIOState          = SPI_MASTER_KEEP_IO_STATE_ENABLE;
    init->IOSwap                     = SPI_IO_SWAP_DISABLE;
    return ERR_NONE;
}

static error_t BSP_SPI_Start_Fail(BSP_SPI_Handle_TypeDef* handle)
{
    taskENTER_CRITICAL();
    BSP_SPI_Unregister_Instance(handle);
    taskEXIT_CRITICAL();
    handle->is_inited = false;
    return ERR_LOW_LAYER;
}

error_t BSP_SPI_Start_Software(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Mode_TypeDef mode,
                               BSP_SPI_DataSize_TypeDef size, uint32_t baud_max)
{
    error_t ret = BSP_SPI_Fill_Init(handle, mode, size, baud_max, SPI_NSS_SOFT);
    if (ret != ERR_NONE) return ret;

    if (HAL_SPI_Init(handle->hspi) != HAL_OK) return BSP_SPI_Start_Fail(handle);

    GPIO_InitTypeDef g = {0};
    g.Pin       = handle->cs_gpio->pin;
    g.Mode      = GPIO_MODE_OUTPUT_PP;
    g.Pull      = GPIO_NOPULL;
    g.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(handle->cs_gpio->port, &g);

    handle->is_software = true;
    return BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);
}

error_t BSP_SPI_Start_Hardware(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Mode_TypeDef mode,
                               BSP_SPI_DataSize_TypeDef size, uint32_t baud_max)
{
    error_t ret = BSP_SPI_Fill_Init(handle, mode, size, baud_max, SPI_NSS_HARD_OUTPUT);
    if (ret != ERR_NONE) return ret;

    if (HAL_SPI_Init(handle->hspi) != HAL_OK) return BSP_SPI_Start_Fail(handle);

    GPIO_InitTypeDef g = {0};
    g.Pin       = handle->cs_gpio->pin;
    g.Mode      = GPIO_MODE_AF_PP;
    g.Pull      = GPIO_NOPULL;
    g.Speed     = GPIO_SPEED_FREQ_LOW;
    g.Alternate = BSP_SPI_Get_AF(handle);
    HAL_GPIO_Init(handle->cs_gpio->port, &g);

    handle->is_software = false;
    return ERR_NONE;
}

error_t BSP_SPI_Stop(BSP_SPI_Handle_TypeDef* handle)
{
    BSP_ASSERT(handle != NULL && handle->is_inited, "句柄为空或未初始化");
    if (!handle || !handle->is_inited) return ERR_FALSE_PARAMETER;

    if (handle->cs_gpio) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);

    HAL_SPI_Abort(handle->hspi);
    HAL_SPI_DeInit(handle->hspi);

    /* 归还所有 pool buffer */
    taskENTER_CRITICAL();
    for (int i = 0; i < BSP_SPI_TX_POOL_COUNT; i++) handle->tx_pool_storage[i].in_use = false;
    for (int i = 0; i < BSP_SPI_RX_POOL_COUNT; i++) handle->rx_pool_storage[i].in_use = false;
    handle->active_tx_buf = NULL;
    handle->active_rx_buf = NULL;
    handle->is_busy       = false;
    handle->is_error      = false;
    handle->current_op    = BSP_SPI_OP_NONE;
    taskEXIT_CRITICAL();

    /* 清空队列 */
    if (handle->tx_pending_queue)   xQueueReset(handle->tx_pending_queue);
    if (handle->rx_pending_queue)   xQueueReset(handle->rx_pending_queue);
    if (handle->rx_done_queue)      xQueueReset(handle->rx_done_queue);
    if (handle->txrx_pending_queue) xQueueReset(handle->txrx_pending_queue);

    taskENTER_CRITICAL();
    error_t ret = BSP_SPI_Unregister_Instance(handle);
    taskEXIT_CRITICAL();
    if (ret != ERR_NONE) return ret;

    memset(handle, 0, sizeof(*handle));
    return ERR_NONE;
}

/* ---------- 同步 API ---------- */

error_t BSP_SPI_Transmit(BSP_SPI_Handle_TypeDef* handle, uint8_t* data,
                         uint16_t data_size, uint32_t timeout)
{
    BSP_ASSERT(handle != NULL && handle->is_inited, "句柄为空或未初始化");
    BSP_ASSERT(data != NULL && data_size > 0 && timeout > 0, "参数不合理");
    if (!handle || !handle->is_inited || !data || data_size == 0 || timeout == 0)
        return ERR_FALSE_PARAMETER;
    if (!handle->tx_sem) return ERR_LOW_LAYER;

    taskENTER_CRITICAL();
    if (handle->is_busy) { taskEXIT_CRITICAL(); return ERR_DEVICE_BUSY; }
    handle->is_busy    = true;
    handle->is_error   = false;
    handle->current_op = BSP_SPI_OP_TX_SYNC;
    taskEXIT_CRITICAL();

    while (xSemaphoreTake(handle->tx_sem, 0) == pdPASS) { /* 清残留 */ }

    if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_LOW);
    if (HAL_SPI_Transmit_DMA(handle->hspi, data, data_size) != HAL_OK)
    {
        handle->is_busy    = false;
        handle->current_op = BSP_SPI_OP_NONE;
        if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);
        return ERR_LOW_LAYER;
    }

    if (xSemaphoreTake(handle->tx_sem, timeout) != pdPASS)
    {
        HAL_SPI_Abort(handle->hspi);
        handle->is_busy    = false;
        handle->current_op = BSP_SPI_OP_NONE;
        if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);
        return ERR_TASKTIMEOUT;
    }
    if (handle->is_error) { handle->is_error = false; return ERR_LOW_LAYER; }
    return ERR_NONE;
}

error_t BSP_SPI_Receive(BSP_SPI_Handle_TypeDef* handle, uint8_t* data,
                        uint16_t data_size, uint32_t timeout)
{
    BSP_ASSERT(handle != NULL && handle->is_inited, "句柄为空或未初始化");
    BSP_ASSERT(data != NULL && data_size > 0 && timeout > 0, "参数不合理");
    if (!handle || !handle->is_inited || !data || data_size == 0 || timeout == 0)
        return ERR_FALSE_PARAMETER;
    if (!handle->rx_sem) return ERR_LOW_LAYER;

    taskENTER_CRITICAL();
    if (handle->is_busy) { taskEXIT_CRITICAL(); return ERR_DEVICE_BUSY; }
    handle->is_busy    = true;
    handle->is_error   = false;
    handle->current_op = BSP_SPI_OP_RX_SYNC;
    taskEXIT_CRITICAL();

    while (xSemaphoreTake(handle->rx_sem, 0) == pdPASS) { }

    if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_LOW);
    if (HAL_SPI_Receive_DMA(handle->hspi, data, data_size) != HAL_OK)
    {
        handle->is_busy    = false;
        handle->current_op = BSP_SPI_OP_NONE;
        if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);
        return ERR_LOW_LAYER;
    }

    if (xSemaphoreTake(handle->rx_sem, timeout) != pdPASS)
    {
        HAL_SPI_Abort(handle->hspi);
        handle->is_busy    = false;
        handle->current_op = BSP_SPI_OP_NONE;
        if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);
        return ERR_TASKTIMEOUT;
    }
    if (handle->is_error) { handle->is_error = false; return ERR_LOW_LAYER; }
    return ERR_NONE;
}

error_t BSP_SPI_Transmit_Receive(BSP_SPI_Handle_TypeDef* handle, uint8_t* rx_data,
                                 uint8_t* tx_data, uint16_t data_size, uint32_t timeout)
{
    BSP_ASSERT(handle != NULL && handle->is_inited, "句柄为空或未初始化");
    BSP_ASSERT(rx_data != NULL && tx_data != NULL && data_size > 0 && timeout > 0, "参数不合理");
    if (!handle || !handle->is_inited || !rx_data || !tx_data || data_size == 0 || timeout == 0)
        return ERR_FALSE_PARAMETER;
    if (!handle->txrx_sem) return ERR_LOW_LAYER;

    taskENTER_CRITICAL();
    if (handle->is_busy) { taskEXIT_CRITICAL(); return ERR_DEVICE_BUSY; }
    handle->is_busy    = true;
    handle->is_error   = false;
    handle->current_op = BSP_SPI_OP_TXRX_SYNC;
    taskEXIT_CRITICAL();

    while (xSemaphoreTake(handle->txrx_sem, 0) == pdPASS) { }

    if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_LOW);
    if (HAL_SPI_TransmitReceive_DMA(handle->hspi, tx_data, rx_data, data_size) != HAL_OK)
    {
        handle->is_busy    = false;
        handle->current_op = BSP_SPI_OP_NONE;
        if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);
        return ERR_LOW_LAYER;
    }

    if (xSemaphoreTake(handle->txrx_sem, timeout) != pdPASS)
    {
        HAL_SPI_Abort(handle->hspi);
        handle->is_busy    = false;
        handle->current_op = BSP_SPI_OP_NONE;
        if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);
        return ERR_TASKTIMEOUT;
    }
    if (handle->is_error) { handle->is_error = false; return ERR_LOW_LAYER; }
    return ERR_NONE;
}

/* ---------- 异步 API ---------- */

error_t BSP_SPI_Transmit_Async(BSP_SPI_Handle_TypeDef* handle, uint8_t* data, uint16_t data_size)
{
    BSP_ASSERT(handle != NULL && handle->is_inited, "句柄为空或未初始化");
    BSP_ASSERT(data != NULL && data_size > 0, "参数不合理");
    if (!handle || !handle->is_inited || !data || data_size == 0) return ERR_FALSE_PARAMETER;
    if (data_size > BSP_SPI_TX_POOL_SIZE) return ERR_OVERSIZE;

    BSP_SPI_TxBuf_TypeDef* buf = BSP_SPI_TxPool_Alloc(handle);
    if (!buf) return ERR_DEVICE_BUSY;
    memcpy(buf->data, data, data_size);
    buf->size = data_size;

    taskENTER_CRITICAL();
    if (handle->is_busy)
    {
        if (xQueueSend(handle->tx_pending_queue, &buf, 0) != pdPASS)
        {
            taskEXIT_CRITICAL();
            BSP_SPI_TxPool_Free(handle, buf);
            handle->is_overflow = true;
            return ERR_OVERSIZE;
        }
        taskEXIT_CRITICAL();
        return ERR_NONE;
    }
    handle->is_busy       = true;
    handle->is_error      = false;
    handle->current_op    = BSP_SPI_OP_TX_ASYNC;
    handle->active_tx_buf = buf;

    if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_LOW);
    if (HAL_SPI_Transmit_DMA(handle->hspi, buf->data, buf->size) != HAL_OK)
    {
        handle->active_tx_buf = NULL;
        handle->is_busy       = false;
        handle->current_op    = BSP_SPI_OP_NONE;
        taskEXIT_CRITICAL();
        BSP_SPI_TxPool_Free(handle, buf);
        if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);
        return ERR_LOW_LAYER;
    }
    taskEXIT_CRITICAL();
    return ERR_NONE;
}

error_t BSP_SPI_Receive_Async(BSP_SPI_Handle_TypeDef* handle, uint16_t size, void* tag)
{
    BSP_ASSERT(handle != NULL && handle->is_inited, "句柄为空或未初始化");
    if (!handle || !handle->is_inited || size == 0 || size > BSP_SPI_RX_POOL_SIZE)
        return ERR_FALSE_PARAMETER;

    BSP_SPI_RxBuf_TypeDef* buf = BSP_SPI_RxPool_Alloc(handle);
    if (!buf) return ERR_DEVICE_BUSY;
    buf->size = size;
    buf->tag  = tag;

    taskENTER_CRITICAL();
    if (handle->is_busy)
    {
        if (xQueueSend(handle->rx_pending_queue, &buf, 0) != pdPASS)
        {
            taskEXIT_CRITICAL();
            BSP_SPI_RxPool_Free(handle, buf);
            handle->is_overflow = true;
            return ERR_OVERSIZE;
        }
        taskEXIT_CRITICAL();
        return ERR_NONE;
    }
    handle->is_busy       = true;
    handle->is_error      = false;
    handle->current_op    = BSP_SPI_OP_RX_ASYNC;
    handle->active_rx_buf = buf;

    if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_LOW);
    if (HAL_SPI_Receive_DMA(handle->hspi, buf->data, size) != HAL_OK)
    {
        handle->active_rx_buf = NULL;
        handle->is_busy       = false;
        handle->current_op    = BSP_SPI_OP_NONE;
        taskEXIT_CRITICAL();
        BSP_SPI_RxPool_Free(handle, buf);
        if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);
        return ERR_LOW_LAYER;
    }
    taskEXIT_CRITICAL();
    return ERR_NONE;
}

error_t BSP_SPI_Transmit_Receive_Async(BSP_SPI_Handle_TypeDef* handle, uint8_t* rx_data,
                                       uint8_t* tx_data, uint16_t data_size)
{
    BSP_ASSERT(handle != NULL && handle->is_inited, "句柄为空或未初始化");
    BSP_ASSERT(rx_data != NULL && tx_data != NULL && data_size > 0, "参数不合理");
    if (!handle || !handle->is_inited || !rx_data || !tx_data || data_size == 0)
        return ERR_FALSE_PARAMETER;
    if (data_size > BSP_SPI_RX_POOL_SIZE) return ERR_OVERSIZE;

    BSP_SPI_TxBuf_TypeDef* tx = BSP_SPI_TxPool_Alloc(handle);
    if (!tx) return ERR_DEVICE_BUSY;
    if (data_size <= BSP_SPI_TX_POOL_SIZE) memcpy(tx->data, tx_data, data_size);
    tx->size = data_size;

    BSP_SPI_RxBuf_TypeDef* rx = BSP_SPI_RxPool_Alloc(handle);
    if (!rx)
    {
        BSP_SPI_TxPool_Free(handle, tx);
        return ERR_DEVICE_BUSY;
    }
    rx->size = data_size;

    BSP_SPI_TxRx_Pending_TypeDef entry = { tx, rx };

    taskENTER_CRITICAL();
    if (handle->is_busy)
    {
        if (xQueueSend(handle->txrx_pending_queue, &entry, 0) != pdPASS)
        {
            taskEXIT_CRITICAL();
            BSP_SPI_TxPool_Free(handle, tx);
            BSP_SPI_RxPool_Free(handle, rx);
            handle->is_overflow = true;
            return ERR_OVERSIZE;
        }
        taskEXIT_CRITICAL();
        return ERR_NONE;
    }
    handle->is_busy       = true;
    handle->is_error      = false;
    handle->current_op    = BSP_SPI_OP_TXRX_ASYNC;
    handle->active_tx_buf = tx;
    handle->active_rx_buf = rx;

    if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_LOW);
    if (HAL_SPI_TransmitReceive_DMA(handle->hspi, tx->data, rx->data, data_size) != HAL_OK)
    {
        handle->active_tx_buf = NULL;
        handle->active_rx_buf = NULL;
        handle->is_busy       = false;
        handle->current_op    = BSP_SPI_OP_NONE;
        taskEXIT_CRITICAL();
        BSP_SPI_TxPool_Free(handle, tx);
        BSP_SPI_RxPool_Free(handle, rx);
        if (handle->is_software) BSP_GPIO_Write(handle->cs_gpio, BSP_GPIO_PIN_HIGH);
        return ERR_LOW_LAYER;
    }
    taskEXIT_CRITICAL();
    return ERR_NONE;
}

error_t BSP_SPI_Rx_Wait(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Rx_Event_TypeDef* ev, uint32_t timeout)
{
    BSP_ASSERT(handle != NULL && ev != NULL, "参数为空");
    if (!handle || !handle->is_inited || !ev || !handle->rx_done_queue) return ERR_FALSE_PARAMETER;

    if (xQueueReceive(handle->rx_done_queue, ev, timeout) != pdPASS)
        return ERR_TASKTIMEOUT;
    return ERR_NONE;
}

void BSP_SPI_Rx_Release(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Rx_Event_TypeDef* ev)
{
    if (!handle || !ev || !ev->owner) return;
    BSP_SPI_RxPool_Free(handle, (BSP_SPI_RxBuf_TypeDef*)ev->owner);
    ev->data  = NULL;
    ev->owner = NULL;
}


void BSP_SPI_Tx_Callback(SPI_HandleTypeDef* hspi)
{
    BaseType_t              woken = pdFALSE;
    BSP_SPI_Handle_TypeDef* h     = BSP_SPI_Find_Instance_By_HAL(hspi);
    if (!h) return;

    if (h->is_software) BSP_GPIO_Write(h->cs_gpio, BSP_GPIO_PIN_HIGH);

    if (h->current_op == BSP_SPI_OP_TX_SYNC)
    {
        h->is_busy    = false;
        h->current_op = BSP_SPI_OP_NONE;
        xSemaphoreGiveFromISR(h->tx_sem, &woken);
    }
    else if (h->current_op == BSP_SPI_OP_TX_ASYNC)
    {
        if (h->active_tx_buf)
        {
            BSP_SPI_TxPool_Free(h, h->active_tx_buf);
            h->active_tx_buf = NULL;
        }
        if (h->tx_task) h->tx_task();

        BSP_SPI_TxBuf_TypeDef* next = NULL;
        if (xQueueReceiveFromISR(h->tx_pending_queue, &next, &woken) == pdPASS)
        {
            h->active_tx_buf = next;
            if (h->is_software) BSP_GPIO_Write(h->cs_gpio, BSP_GPIO_PIN_LOW);
            if (HAL_SPI_Transmit_DMA(h->hspi, next->data, next->size) != HAL_OK)
            {
                BSP_SPI_TxPool_Free(h, next);
                h->active_tx_buf = NULL;
                h->is_busy       = false;
                h->current_op    = BSP_SPI_OP_NONE;
                if (h->is_software) BSP_GPIO_Write(h->cs_gpio, BSP_GPIO_PIN_HIGH);
            }
        }
        else
        {
            h->is_busy    = false;
            h->current_op = BSP_SPI_OP_NONE;
        }
    }
    else
    {
        h->is_busy    = false;
        h->current_op = BSP_SPI_OP_NONE;
    }
    portYIELD_FROM_ISR(woken);
}

void BSP_SPI_Rx_Callback(SPI_HandleTypeDef* hspi)
{
    BaseType_t              woken = pdFALSE;
    BSP_SPI_Handle_TypeDef* h     = BSP_SPI_Find_Instance_By_HAL(hspi);
    if (!h) return;

    if (h->is_software) BSP_GPIO_Write(h->cs_gpio, BSP_GPIO_PIN_HIGH);

    if (h->current_op == BSP_SPI_OP_RX_SYNC)
    {
        h->is_busy    = false;
        h->current_op = BSP_SPI_OP_NONE;
        xSemaphoreGiveFromISR(h->rx_sem, &woken);
    }
    else if (h->current_op == BSP_SPI_OP_RX_ASYNC)
    {
        if (h->active_rx_buf)
        {
            BSP_SPI_Rx_Event_TypeDef ev = {
                h->active_rx_buf->data, h->active_rx_buf->size,
                h->active_rx_buf->tag,  h->active_rx_buf
            };
            if (xQueueSendFromISR(h->rx_done_queue, &ev, &woken) != pdPASS)
            {
                /* done 队列满：丢弃本次结果，立即归还，避免池泄漏 */
                BSP_SPI_RxPool_Free(h, h->active_rx_buf);
            }
            h->active_rx_buf = NULL;
        }
        if (h->rx_task) h->rx_task();

        BSP_SPI_RxBuf_TypeDef* next = NULL;
        if (xQueueReceiveFromISR(h->rx_pending_queue, &next, &woken) == pdPASS)
        {
            h->active_rx_buf = next;
            if (h->is_software) BSP_GPIO_Write(h->cs_gpio, BSP_GPIO_PIN_LOW);
            if (HAL_SPI_Receive_DMA(h->hspi, next->data, next->size) != HAL_OK)
            {
                BSP_SPI_RxPool_Free(h, next);
                h->active_rx_buf = NULL;
                h->is_busy       = false;
                h->current_op    = BSP_SPI_OP_NONE;
                if (h->is_software) BSP_GPIO_Write(h->cs_gpio, BSP_GPIO_PIN_HIGH);
            }
        }
        else
        {
            h->is_busy    = false;
            h->current_op = BSP_SPI_OP_NONE;
        }
    }
    else
    {
        h->is_busy    = false;
        h->current_op = BSP_SPI_OP_NONE;
    }
    portYIELD_FROM_ISR(woken);
}

void BSP_SPI_TxRx_Callback(SPI_HandleTypeDef* hspi)
{
    BaseType_t              woken = pdFALSE;
    BSP_SPI_Handle_TypeDef* h     = BSP_SPI_Find_Instance_By_HAL(hspi);
    if (!h) return;

    if (h->is_software) BSP_GPIO_Write(h->cs_gpio, BSP_GPIO_PIN_HIGH);

    if (h->current_op == BSP_SPI_OP_TXRX_SYNC)
    {
        h->is_busy    = false;
        h->current_op = BSP_SPI_OP_NONE;
        xSemaphoreGiveFromISR(h->txrx_sem, &woken);
    }
    else if (h->current_op == BSP_SPI_OP_TXRX_ASYNC)
    {
        if (h->active_tx_buf)
        {
            BSP_SPI_TxPool_Free(h, h->active_tx_buf);
            h->active_tx_buf = NULL;
        }
        if (h->active_rx_buf)
        {
            BSP_SPI_Rx_Event_TypeDef ev = {
                h->active_rx_buf->data, h->active_rx_buf->size,
                h->active_rx_buf->tag,  h->active_rx_buf
            };
            if (xQueueSendFromISR(h->rx_done_queue, &ev, &woken) != pdPASS)
                BSP_SPI_RxPool_Free(h, h->active_rx_buf);
            h->active_rx_buf = NULL;
        }
        if (h->txrx_task) h->txrx_task();

        BSP_SPI_TxRx_Pending_TypeDef next;
        if (xQueueReceiveFromISR(h->txrx_pending_queue, &next, &woken) == pdPASS)
        {
            h->active_tx_buf = next.tx_buf;
            h->active_rx_buf = next.rx_buf;
            if (h->is_software) BSP_GPIO_Write(h->cs_gpio, BSP_GPIO_PIN_LOW);
            if (HAL_SPI_TransmitReceive_DMA(h->hspi, next.tx_buf->data,
                                            next.rx_buf->data, next.rx_buf->size) != HAL_OK)
            {
                BSP_SPI_TxPool_Free(h, next.tx_buf);
                BSP_SPI_RxPool_Free(h, next.rx_buf);
                h->active_tx_buf = NULL;
                h->active_rx_buf = NULL;
                h->is_busy       = false;
                h->current_op    = BSP_SPI_OP_NONE;
                if (h->is_software) BSP_GPIO_Write(h->cs_gpio, BSP_GPIO_PIN_HIGH);
            }
        }
        else
        {
            h->is_busy    = false;
            h->current_op = BSP_SPI_OP_NONE;
        }
    }
    else
    {
        h->is_busy    = false;
        h->current_op = BSP_SPI_OP_NONE;
    }
    portYIELD_FROM_ISR(woken);
}

void BSP_SPI_Error_Callback(SPI_HandleTypeDef* hspi)
{
    BaseType_t              woken = pdFALSE;
    BSP_SPI_Handle_TypeDef* h     = BSP_SPI_Find_Instance_By_HAL(hspi);
    if (!h) return;

    if (__HAL_SPI_GET_FLAG(hspi, SPI_FLAG_OVR))  __HAL_SPI_CLEAR_OVRFLAG(hspi);
    if (__HAL_SPI_GET_FLAG(hspi, SPI_FLAG_MODF)) __HAL_SPI_CLEAR_MODFFLAG(hspi);
#ifdef SPI_FLAG_UDR
    if (__HAL_SPI_GET_FLAG(hspi, SPI_FLAG_UDR))  __HAL_SPI_CLEAR_UDRFLAG(hspi);
#endif

    if (hspi->hdmatx) HAL_DMA_Abort_IT(hspi->hdmatx);
    if (hspi->hdmarx) HAL_DMA_Abort_IT(hspi->hdmarx);

    /* 归还活动 buffer */
    if (h->active_tx_buf) { BSP_SPI_TxPool_Free(h, h->active_tx_buf); h->active_tx_buf = NULL; }
    if (h->active_rx_buf) { BSP_SPI_RxPool_Free(h, h->active_rx_buf); h->active_rx_buf = NULL; }

    /* 清空 pending 队列并归还 */
    BSP_SPI_TxBuf_TypeDef* tx;
    while (xQueueReceiveFromISR(h->tx_pending_queue, &tx, NULL) == pdPASS)
        BSP_SPI_TxPool_Free(h, tx);

    BSP_SPI_RxBuf_TypeDef* rx;
    while (xQueueReceiveFromISR(h->rx_pending_queue, &rx, NULL) == pdPASS)
        BSP_SPI_RxPool_Free(h, rx);

    BSP_SPI_TxRx_Pending_TypeDef txrx;
    while (xQueueReceiveFromISR(h->txrx_pending_queue, &txrx, NULL) == pdPASS)
    {
        BSP_SPI_TxPool_Free(h, txrx.tx_buf);
        BSP_SPI_RxPool_Free(h, txrx.rx_buf);
    }

    h->is_error   = true;
    h->is_busy    = false;
    h->current_op = BSP_SPI_OP_NONE;

    /* 唤醒所有 sync 调用者（sync 内会检查 is_error） */
    xSemaphoreGiveFromISR(h->tx_sem, &woken);
    xSemaphoreGiveFromISR(h->rx_sem, &woken);
    xSemaphoreGiveFromISR(h->txrx_sem, &woken);

    hspi->State     = HAL_SPI_STATE_READY;
    hspi->ErrorCode = HAL_SPI_ERROR_NONE;

    if (h->is_software) BSP_GPIO_Write(h->cs_gpio, BSP_GPIO_PIN_HIGH);

    portYIELD_FROM_ISR(woken);
}

/* ---------- 回调注册 ---------- */

error_t BSP_SPI_Set_Tx_Callback(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Callback_TypeDef task)
{
    BSP_ASSERT(handle != NULL && task != NULL, "参数指针为空");
    if (!handle || !task) return ERR_FALSE_PARAMETER;
    handle->tx_task = task;
    return ERR_NONE;
}

error_t BSP_SPI_Set_Rx_Callback(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Callback_TypeDef task)
{
    BSP_ASSERT(handle != NULL && task != NULL, "参数指针为空");
    if (!handle || !task) return ERR_FALSE_PARAMETER;
    handle->rx_task = task;
    return ERR_NONE;
}

error_t BSP_SPI_Set_TxRx_Callback(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Callback_TypeDef task)
{
    BSP_ASSERT(handle != NULL && task != NULL, "参数指针为空");
    if (!handle || !task) return ERR_FALSE_PARAMETER;
    handle->txrx_task = task;
    return ERR_NONE;
}