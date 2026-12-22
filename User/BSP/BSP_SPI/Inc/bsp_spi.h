#ifndef BSP_SPI_H
#define BSP_SPI_H

#include <stdint.h>
#include <stdbool.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "spi.h"
#include "bsp_assert.h"

#include "errdef.h"
#include "bsp_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_SPI_TX_QUEUE_LEN   8
#define BSP_SPI_RX_QUEUE_LEN   8
#define BSP_SPI_TXRX_QUEUE_LEN 8
#define BSP_SPI_MAX_INSTANCE   5

#define BSP_SPI_RX_POOL_COUNT  4
#define BSP_SPI_RX_POOL_SIZE   64
#define BSP_SPI_TX_POOL_COUNT  4
#define BSP_SPI_TX_POOL_SIZE   64

typedef enum
{
    BSP_SPI_DATASIZE_4BIT  = SPI_DATASIZE_4BIT,
    BSP_SPI_DATASIZE_5BIT  = SPI_DATASIZE_5BIT,
    BSP_SPI_DATASIZE_6BIT  = SPI_DATASIZE_6BIT,
    BSP_SPI_DATASIZE_7BIT  = SPI_DATASIZE_7BIT,
    BSP_SPI_DATASIZE_8BIT  = SPI_DATASIZE_8BIT,
    BSP_SPI_DATASIZE_9BIT  = SPI_DATASIZE_9BIT,
    BSP_SPI_DATASIZE_10BIT = SPI_DATASIZE_10BIT,
    BSP_SPI_DATASIZE_11BIT = SPI_DATASIZE_11BIT,
    BSP_SPI_DATASIZE_12BIT = SPI_DATASIZE_12BIT,
    BSP_SPI_DATASIZE_13BIT = SPI_DATASIZE_13BIT,
    BSP_SPI_DATASIZE_14BIT = SPI_DATASIZE_14BIT,
    BSP_SPI_DATASIZE_15BIT = SPI_DATASIZE_15BIT,
    BSP_SPI_DATASIZE_16BIT = SPI_DATASIZE_16BIT,
    BSP_SPI_DATASIZE_17BIT = SPI_DATASIZE_17BIT,
    BSP_SPI_DATASIZE_18BIT = SPI_DATASIZE_18BIT,
    BSP_SPI_DATASIZE_19BIT = SPI_DATASIZE_19BIT,
    BSP_SPI_DATASIZE_20BIT = SPI_DATASIZE_20BIT,
    BSP_SPI_DATASIZE_21BIT = SPI_DATASIZE_21BIT,
    BSP_SPI_DATASIZE_22BIT = SPI_DATASIZE_22BIT,
    BSP_SPI_DATASIZE_23BIT = SPI_DATASIZE_23BIT,
    BSP_SPI_DATASIZE_24BIT = SPI_DATASIZE_24BIT,
    BSP_SPI_DATASIZE_25BIT = SPI_DATASIZE_25BIT,
    BSP_SPI_DATASIZE_26BIT = SPI_DATASIZE_26BIT,
    BSP_SPI_DATASIZE_27BIT = SPI_DATASIZE_27BIT,
    BSP_SPI_DATASIZE_28BIT = SPI_DATASIZE_28BIT,
    BSP_SPI_DATASIZE_29BIT = SPI_DATASIZE_29BIT,
    BSP_SPI_DATASIZE_30BIT = SPI_DATASIZE_30BIT,
    BSP_SPI_DATASIZE_31BIT = SPI_DATASIZE_31BIT,
    BSP_SPI_DATASIZE_32BIT = SPI_DATASIZE_32BIT,
} BSP_SPI_DataSize_TypeDef;

typedef enum
{
    BSP_SPI_MODE_2LINES        = SPI_DIRECTION_2LINES,
    BSP_SPI_MODE_2LINES_TXONLY = SPI_DIRECTION_2LINES_TXONLY,
    BSP_SPI_MODE_2LINES_RXONLY = SPI_DIRECTION_2LINES_RXONLY,
    BSP_SPI_MODE_1LINE         = SPI_DIRECTION_1LINE,
} BSP_SPI_Mode_TypeDef;

typedef struct
{
    uint8_t  data[BSP_SPI_TX_POOL_SIZE];
    uint16_t size;
    bool     in_use;
} BSP_SPI_TxBuf_TypeDef;

typedef struct
{
    uint8_t  data[BSP_SPI_RX_POOL_SIZE];
    uint16_t size;
    void*    tag;
    bool     in_use;
} BSP_SPI_RxBuf_TypeDef;

typedef struct
{
    uint8_t* data;
    uint16_t size;
    void*    tag;
    void*    owner;
} BSP_SPI_Rx_Event_TypeDef;

typedef struct
{
    BSP_SPI_TxBuf_TypeDef* tx_buf;
    BSP_SPI_RxBuf_TypeDef* rx_buf;
} BSP_SPI_TxRx_Pending_TypeDef;

typedef enum
{
    BSP_SPI_OP_NONE = 0,
    BSP_SPI_OP_TX_SYNC,
    BSP_SPI_OP_RX_SYNC,
    BSP_SPI_OP_TXRX_SYNC,
    BSP_SPI_OP_TX_ASYNC,
    BSP_SPI_OP_RX_ASYNC,
    BSP_SPI_OP_TXRX_ASYNC,
} BSP_SPI_Op_TypeDef;

typedef void (*BSP_SPI_Callback_TypeDef)(void);

typedef struct
{
    SPI_HandleTypeDef*       hspi;
    BSP_GPIO_Handle_TypeDef* cs_gpio;

    bool          is_inited;
    volatile bool is_busy;
    volatile bool is_error;
    bool          is_software;
    bool          is_overflow;

    uint32_t freq;
    uint32_t baud;
    uint16_t psc;

    volatile BSP_SPI_Op_TypeDef current_op;

    StaticSemaphore_t tx_sem_buf;
    SemaphoreHandle_t tx_sem;
    StaticSemaphore_t rx_sem_buf;
    SemaphoreHandle_t rx_sem;
    StaticSemaphore_t txrx_sem_buf;
    SemaphoreHandle_t txrx_sem;

    /* TX 池与排队 */
    BSP_SPI_TxBuf_TypeDef* tx_pool[BSP_SPI_TX_POOL_COUNT];
    BSP_SPI_TxBuf_TypeDef  tx_pool_storage[BSP_SPI_TX_POOL_COUNT];
    BSP_SPI_TxBuf_TypeDef* active_tx_buf;
    StaticQueue_t          tx_pending_queue_buf;
    uint8_t                tx_pending_queue_data[BSP_SPI_TX_QUEUE_LEN * sizeof(BSP_SPI_TxBuf_TypeDef*)];
    QueueHandle_t          tx_pending_queue;

    /* RX 池与排队 */
    BSP_SPI_RxBuf_TypeDef* rx_pool[BSP_SPI_RX_POOL_COUNT];
    BSP_SPI_RxBuf_TypeDef  rx_pool_storage[BSP_SPI_RX_POOL_COUNT];
    BSP_SPI_RxBuf_TypeDef* active_rx_buf;
    StaticQueue_t          rx_pending_queue_buf;
    uint8_t                rx_pending_queue_data[BSP_SPI_RX_QUEUE_LEN * sizeof(BSP_SPI_RxBuf_TypeDef*)];
    QueueHandle_t          rx_pending_queue;
    StaticQueue_t          rx_done_queue_buf;
    uint8_t                rx_done_queue_data[BSP_SPI_RX_QUEUE_LEN * sizeof(BSP_SPI_Rx_Event_TypeDef)];
    QueueHandle_t          rx_done_queue;

    /* TXRX 排队 */
    StaticQueue_t txrx_pending_queue_buf;
    uint8_t       txrx_pending_queue_data[BSP_SPI_TXRX_QUEUE_LEN * sizeof(BSP_SPI_TxRx_Pending_TypeDef)];
    QueueHandle_t txrx_pending_queue;

    BSP_SPI_Callback_TypeDef tx_task;
    BSP_SPI_Callback_TypeDef rx_task;
    BSP_SPI_Callback_TypeDef txrx_task;
} BSP_SPI_Handle_TypeDef;

error_t BSP_SPI_Init(BSP_SPI_Handle_TypeDef* handle, SPI_HandleTypeDef* hspi,
                     BSP_GPIO_Handle_TypeDef* cs_gpio, GPIO_TypeDef* port, uint16_t pin);

error_t BSP_SPI_Start_Software(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Mode_TypeDef mode,
                               BSP_SPI_DataSize_TypeDef size, uint32_t baud_max);
error_t BSP_SPI_Start_Hardware(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Mode_TypeDef mode,
                               BSP_SPI_DataSize_TypeDef size, uint32_t baud_max);
error_t BSP_SPI_Stop(BSP_SPI_Handle_TypeDef* handle);

error_t BSP_SPI_Transmit(BSP_SPI_Handle_TypeDef* handle, uint8_t* data,
                         uint16_t data_size, uint32_t timeout);
error_t BSP_SPI_Receive(BSP_SPI_Handle_TypeDef* handle, uint8_t* data,
                        uint16_t data_size, uint32_t timeout);
error_t BSP_SPI_Transmit_Receive(BSP_SPI_Handle_TypeDef* handle, uint8_t* rx_data,
                                 uint8_t* tx_data, uint16_t data_size, uint32_t timeout);

error_t BSP_SPI_Transmit_Async(BSP_SPI_Handle_TypeDef* handle, uint8_t* data, uint16_t data_size);
error_t BSP_SPI_Receive_Async(BSP_SPI_Handle_TypeDef* handle, uint16_t size, void* tag);
error_t BSP_SPI_Transmit_Receive_Async(BSP_SPI_Handle_TypeDef* handle, uint8_t* rx_data,
                                       uint8_t* tx_data, uint16_t data_size);

error_t BSP_SPI_Rx_Wait(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Rx_Event_TypeDef* ev, uint32_t timeout);
void    BSP_SPI_Rx_Release(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Rx_Event_TypeDef* ev);

error_t BSP_SPI_Set_Tx_Callback(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Callback_TypeDef task);
error_t BSP_SPI_Set_Rx_Callback(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Callback_TypeDef task);
error_t BSP_SPI_Set_TxRx_Callback(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Callback_TypeDef task);

void BSP_SPI_Tx_Callback(SPI_HandleTypeDef* hspi);
void BSP_SPI_Rx_Callback(SPI_HandleTypeDef* hspi);
void BSP_SPI_TxRx_Callback(SPI_HandleTypeDef* hspi);
void BSP_SPI_Error_Callback(SPI_HandleTypeDef* hspi);

#ifdef __cplusplus
}
#endif
#endif // BSP_SPI_H