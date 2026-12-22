#ifndef SPI_CAN_H
#define SPI_CAN_H

#include"mcp2518.h"
#include"bsp_fdcan.h"
#include"bsp_gpio.h"
#include"Register.h"
#include <queue.h>
#include <task.h>
#include"FreeRTOS.h"
#include "stdbool.h"

#define MCP_CLOCK 40000000

/*
 * SPI 服务任务：MCP2518 的所有 SPI 读写都只在这个任务里执行。
 * EXTI 中断只负责通知该任务，不再直接碰 SPI。
 */
#ifndef SPI_CAN_TASK_STACK_DEPTH
#define SPI_CAN_TASK_STACK_DEPTH   512
#endif
#ifndef SPI_CAN_TASK_PRIORITY
#define SPI_CAN_TASK_PRIORITY      26
#endif

typedef enum
{
    SPI_CAN_FD=0x00,   //支持混用FDCAN帧和CAN2.0帧
    SPI_CAN_SLEEP=0x01,//休眠模式
    SPI_CAN_INTERNAL_LOOPBACK=0x02,//内部回环
    SPI_CAN_BUS_MONITORING=0x03,//总线监听模式
    SPI_CAN_CONFIG=0x04,//MCP配置模式
    SPI_CAN_EXTERNAL=0x05,//外部回环模式
    SPI_CAN=0x06,//CAN2.0模式，不支持FDCAN帧和CAN2.0混用
    SPI_CAN_RESTRICTED_OPERATION=0x07 //受限工作模式
}SPI_CAN_MODE;

struct candidatebaud
{
    uint32_t baud;
    uint32_t psc;
    uint32_t ts1;
    uint32_t ts2;
    uint32_t sjw;
};

typedef struct
{
    BSP_SPI_Handle_TypeDef* handle;

    BSP_GPIO_Handle_TypeDef* tx_gpio;
    BSP_GPIO_Handle_TypeDef* rx_gpio;
    // 发送队列
    QueueHandle_t txQueue;
    StaticQueue_t _txQueue;
    uint8_t _txQueueData[BSP_FDCAN_TX_QUEUE_LEN * sizeof(BSP_FDCAN_Msg_TypeDef)];
    volatile bool istxoverflow; // 发送队列溢出标志

    // 接收队列
    QueueHandle_t rxQueue;
    StaticQueue_t _rxQueue;
    uint8_t _rxQueueData[BSP_FDCAN_RX_QUEUE_LEN * sizeof(BSP_FDCAN_Msg_TypeDef)];
    volatile bool isrxoverflow; // 接收队列溢出标志

    volatile bool isInited;   
    volatile bool isbusoff;      //总线离线标志   

    uint32_t baudRate;           // 当前波特率

    //TX/RX FIFO 的软件读写指针（FIFOUA 读回不可靠，按 Linux mcp251xfd 的做法自己维护）
    uint8_t txHead;
    uint8_t rxTail;

    // SPI 服务任务（独占 MCP2518 的 SPI 访问）
    TaskHandle_t serviceTask;
    StaticTask_t _serviceTaskBuf;
    StackType_t  _serviceStack[SPI_CAN_TASK_STACK_DEPTH];

}spi_can_handle_t;


extern spi_can_handle_t pfdcan4;
error_t SPI_CAN_Init();

error_t SPI_CAN_Start(BSP_FDCAN_Mode_TypeDef Mode,BSP_FDCAN_BaudRate_TypeDef  baud);
error_t SPI_CAN_Transmit(const BSP_FDCAN_Msg_TypeDef* msg);
error_t SPI_CAN_Receive(BSP_FDCAN_Msg_TypeDef* msg);
error_t SPI_CAN_Transmit_ASNY(const BSP_FDCAN_Msg_TypeDef* msg);
error_t SPI_CAN_Stop();
void SPI_CAN_HALRXHandler(uint16_t pin);
void SPI_CAN_HALTXHandler(uint16_t pin);



#endif