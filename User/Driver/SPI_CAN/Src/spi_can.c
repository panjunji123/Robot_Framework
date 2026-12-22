#include "spi_can.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "bsp_assert.h"     /* BSP_ASSERT */

/* ==================== 全局句柄 ==================== */
spi_can_handle_t          pfdcan4;
BSP_SPI_Handle_TypeDef    spi3_instance;
BSP_GPIO_Handle_TypeDef   gpio_pd10_rx;
BSP_GPIO_Handle_TypeDef   gpio_pd11_tx;
BSP_GPIO_Handle_TypeDef   gpio_pa15_cs;

/*
 * 报文 RAM 布局（C1CON.TXQEN=0、STEF=0）：
 *   FIFO1（TX）：0x400 起，32 报文 × 16 字节
 *   FIFO2（RX）：0x600 起，32 报文 × 16 字节
 * FIFOUA 读回不可靠，软件维护 TX 头指针 / RX 尾指针。
 */
#define SPI_CAN_TX_FIFO_BASE   0x400U
#define SPI_CAN_RX_FIFO_BASE   0x600U
#define SPI_CAN_FIFO_LEN       32U
#define SPI_CAN_OBJ_SIZE       16U

/* ==================== 内部函数声明 ==================== */
static error_t CAN_OSC(uint8_t MCP_PSC);
static error_t CAN_CIDBTCFG(BSP_FDCAN_BaudRate_TypeDef baud);
static error_t CAN_CICON(SPI_CAN_MODE Mode);
static error_t CAN_CIFIFOCON_TX(void);
static error_t CAN_CIFIFOCON_RX(void);
static error_t CAN_CiMASK(void);
static error_t CAN_CiFLTOBJ(void);
static error_t CAN_CiFLTCON(void);
static error_t CAN_CONFIG_MODE(void);
static error_t GET_MCP_MODE(SPI_CAN_MODE* Mode);
static uint8_t GET_FIFOSTATE(uint32_t READ_ADDRES);
static error_t GET_ISBUSOFF(uint8_t* busoff);
static error_t CONFIG_INT(void);
static void    SPI_CAN_ServiceTask(void* argument);

/*
 * 40 MHz SYSCLK（CAN_OSC 配置 SCLKDIV=0）
 * 位时间 = (1 + TSEG1 + TSEG2) × BRP / Fsys，采样点 75%
 * 1M: 40TQ，500k/250k/125k: 80TQ
 */
static const struct candidatebaud candidates[] = {
    {1000000, 1, 31, 8, 2},
    {500000,  1, 63, 16, 4},
    {250000,  2, 63, 16, 4},
    {125000,  4, 63, 16, 4},
};

/* ==================== 内部工具函数 ==================== */

static error_t GET_MCP_MODE(SPI_CAN_MODE* Mode)
{
    uint8_t MCP_CONFIG[4] = {0};
    error_t ret = MCP_Read(pfdcan4.handle, CICON_1, MCP_CONFIG,
                           sizeof(MCP_CONFIG) / sizeof(MCP_CONFIG[0]));
    if (ret != ERR_NONE) return ret;
    *Mode = (SPI_CAN_MODE)((MCP_CONFIG[2] >> 5) & 0x07);
    return ERR_NONE;
}

static error_t CAN_OSC(uint8_t MCP_PSC)
{
    BSP_ASSERT(MCP_PSC == 1 || MCP_PSC == 2, "MCP_PSC 只允许 1 或 2");

    uint8_t OSC_READ[4] = {0};
    error_t ret = ERR_NONE;

    /* 复位后时钟稳定最长约 3ms，轮询 OSCRDY（OSC 寄存器 bit10） */
    for (uint8_t i = 0; i < 10; i++)
    {
        ret = MCP_Read(pfdcan4.handle, OSC_1, OSC_READ,
                       sizeof(OSC_READ) / sizeof(OSC_READ[0]));
        if (ret != ERR_NONE) return ret;
        if (OSC_READ[1] & 0x04) break;
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    if (!(OSC_READ[1] & 0x04)) return ERR_TASKTIMEOUT;

    OSC_READ[0] |= ((MCP_PSC - 1) << 4);
    return MCP_Write(pfdcan4.handle, OSC_1, &OSC_READ[0], 1);
}

static error_t CAN_CIDBTCFG(BSP_FDCAN_BaudRate_TypeDef baud)
{
    SPI_CAN_MODE Mode;
    error_t ret = GET_MCP_MODE(&Mode);
    if (ret != ERR_NONE) return ret;
    if (Mode != SPI_CAN_CONFIG) return ERR_UNKNOWN;

    struct candidatebaud candidate = {0};
    uint8_t found = 0;
    for (int i = 0; i < (int)(sizeof(candidates) / sizeof(candidates[0])); i++)
    {
        if (baud == candidates[i].baud) { candidate = candidates[i]; found = 1; break; }
    }
    if (!found) return ERR_FALSE_PARAMETER;

    uint8_t CIDBTCFG_SEND[4] = {0};
    CIDBTCFG_SEND[3] = (candidate.psc - 1) & 0xFF;
    CIDBTCFG_SEND[2] = (candidate.ts1 - 1) & 0xFF;
    CIDBTCFG_SEND[1] = (candidate.ts2 - 1) & 0x7F;
    CIDBTCFG_SEND[0] = (candidate.sjw - 1) & 0x7F;
    pfdcan4.baudRate = candidate.baud;

    return MCP_Write(pfdcan4.handle, C1NBTCFG, CIDBTCFG_SEND,
                     sizeof(CIDBTCFG_SEND) / sizeof(CIDBTCFG_SEND[0]));
}

static error_t CAN_CICON(SPI_CAN_MODE Mode)
{
    SPI_CAN_MODE CONFIG_MODE;
    error_t ret = GET_MCP_MODE(&CONFIG_MODE);
    if (ret != ERR_NONE) return ret;
    if (CONFIG_MODE != SPI_CAN_CONFIG) return ERR_UNKNOWN;

    uint8_t CICON_SEND[4] = {0};
    CICON_SEND[3]  = Mode & 0x07;
    CICON_SEND[2] |= 0x01;
    CICON_SEND[2] |= 0x01 << 1;
    CICON_SEND[2] |= 0x01 << 2;
    CICON_SEND[2] |= 0x00 << 3;
    CICON_SEND[2] |= 0x00 << 4;
    CICON_SEND[1] |= 0x01 << 4;
    return MCP_Write(pfdcan4.handle, CICON_1, CICON_SEND,
                     sizeof(CICON_SEND) / sizeof(CICON_SEND[0]));
}

static error_t CAN_CiFLTCON(void)
{
    SPI_CAN_MODE CONFIG_MODE;
    error_t ret = GET_MCP_MODE(&CONFIG_MODE);
    if (ret != ERR_NONE) return ret;
    if (CONFIG_MODE != SPI_CAN_CONFIG) return ERR_UNKNOWN;

    uint8_t CiFLTCON_SEND[4] = {0};
    CiFLTCON_SEND[0] = 0x82;
    return MCP_Write(pfdcan4.handle, C1FLTCON0, CiFLTCON_SEND,
                     sizeof(CiFLTCON_SEND) / sizeof(CiFLTCON_SEND[0]));
}

static error_t CAN_CIFIFOCON_TX(void)
{
    SPI_CAN_MODE CONFIG_MODE;
    error_t ret = GET_MCP_MODE(&CONFIG_MODE);
    if (ret != ERR_NONE) return ret;
    if (CONFIG_MODE != SPI_CAN_CONFIG) return ERR_UNKNOWN;

    uint8_t CIFIFOCON1_SEND[4] = {0};
    CIFIFOCON1_SEND[3]  = 0x1F;
    CIFIFOCON1_SEND[2]  = 0x01 << 5;
    CIFIFOCON1_SEND[1] |= 0x01 << 2;
    CIFIFOCON1_SEND[0]  = 0x84;
    return MCP_Write(pfdcan4.handle, C1FIFOCON1, CIFIFOCON1_SEND,
                     sizeof(CIFIFOCON1_SEND) / sizeof(CIFIFOCON1_SEND[0]));
}

static error_t CAN_CIFIFOCON_RX(void)
{
    SPI_CAN_MODE CONFIG_MODE;
    error_t ret = GET_MCP_MODE(&CONFIG_MODE);
    if (ret != ERR_NONE) return ret;
    if (CONFIG_MODE != SPI_CAN_CONFIG) return ERR_UNKNOWN;

    uint8_t CIFIFOCON2_SEND[4] = {0};
    CIFIFOCON2_SEND[3]  = 0x1F;
    CIFIFOCON2_SEND[2]  = 0x00;
    CIFIFOCON2_SEND[1] |= 0x01 << 2;
    CIFIFOCON2_SEND[0]  = 0x01;
    return MCP_Write(pfdcan4.handle, C1FIFOCON2, CIFIFOCON2_SEND,
                     sizeof(CIFIFOCON2_SEND) / sizeof(CIFIFOCON2_SEND[0]));
}

static error_t CAN_CiMASK(void)
{
    SPI_CAN_MODE CONFIG_MODE;
    error_t ret = GET_MCP_MODE(&CONFIG_MODE);
    if (ret != ERR_NONE) return ret;
    if (CONFIG_MODE != SPI_CAN_CONFIG) return ERR_UNKNOWN;

    uint8_t CiMASK_SEND[4] = {0};
    CiMASK_SEND[3] |= 0x01 << 6;
    return MCP_Write(pfdcan4.handle, C1MASK0, CiMASK_SEND,
                     sizeof(CiMASK_SEND) / sizeof(CiMASK_SEND[0]));
}

static error_t  CAN_CiFLTOBJ(void)
{
    SPI_CAN_MODE CONFIG_MODE;
    error_t ret = GET_MCP_MODE(&CONFIG_MODE);
    if (ret != ERR_NONE) return ret;
    if (CONFIG_MODE != SPI_CAN_CONFIG) return ERR_UNKNOWN;

    uint8_t CiFLTOBJ_SEND[4] = {0};
    return MCP_Write(pfdcan4.handle, C1FLTOBJ0, CiFLTOBJ_SEND,
                     sizeof(CiFLTOBJ_SEND) / sizeof(CiFLTOBJ_SEND[0]));
}

static error_t CAN_CONFIG_MODE(void)
{
    error_t ret = ERR_NONE;
    uint8_t CONFIG_NOLMAL[4] = {0};

    ret = MCP_Read(pfdcan4.handle, CICON_1, CONFIG_NOLMAL,
                   sizeof(CONFIG_NOLMAL) / sizeof(CONFIG_NOLMAL[0]));
    if (ret != ERR_NONE) return ret;

    CONFIG_NOLMAL[3] |= 0x04;   /* REQOP=100，请求进入配置模式 */
    ret = MCP_Write(pfdcan4.handle, CICON_1, CONFIG_NOLMAL,
                    sizeof(CONFIG_NOLMAL) / sizeof(CONFIG_NOLMAL[0]));
    if (ret != ERR_NONE) return ret;

    for (uint8_t i = 0; i < 10; i++)
    {
        ret = MCP_Read(pfdcan4.handle, CICON_1, CONFIG_NOLMAL,
                       sizeof(CONFIG_NOLMAL) / sizeof(CONFIG_NOLMAL[0]));
        if (ret != ERR_NONE) return ret;
        if (((CONFIG_NOLMAL[2] >> 5) & 0x07) == SPI_CAN_CONFIG) return ERR_NONE;
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    return ERR_TASKTIMEOUT;
}

static uint8_t GET_FIFOSTATE(uint32_t READ_ADDRES)
{
    uint8_t FIFO_STATE[4] = {0};
    if (MCP_Read(pfdcan4.handle, READ_ADDRES, FIFO_STATE,
                 sizeof(FIFO_STATE) / sizeof(FIFO_STATE[0])) != ERR_NONE)
        return 0xFF;
    return FIFO_STATE[0] & 0x01;
}

static error_t Fill_FIFOtask(void)
{
    error_t ret = ERR_NONE;
    while (GET_FIFOSTATE(C1FIFOSTA1))
    {
        BSP_FDCAN_Msg_TypeDef msg;
        if (xQueueReceive(pfdcan4.txQueue, &msg, 0) != pdPASS) break;
        ret = SPI_CAN_Transmit(&msg);
        if (ret != ERR_NONE) return ret;
    }
    return ERR_NONE;
}

static error_t GET_ISBUSOFF(uint8_t* busoff)
{
    uint8_t ISBUSOFF[4] = {0};
    error_t ret = MCP_READ_CRC(pfdcan4.handle, CITREC, ISBUSOFF,
                               sizeof(ISBUSOFF) / sizeof(ISBUSOFF[0]));
    if (ret != ERR_NONE) return ret;
    *busoff = (ISBUSOFF[2] >> 5) & 0x01;
    return ERR_NONE;
}

static error_t CONFIG_INT(void)
{
    uint8_t IOCON_READ = 0;
    error_t ret = MCP_Write(pfdcan4.handle, IOCON_4, &IOCON_READ, sizeof(IOCON_READ));
    if (ret != ERR_NONE) return ret;

    uint8_t C1INT_SEND[4] = {0};
    C1INT_SEND[2] = 0x03;
    return MCP_Write(pfdcan4.handle, CIINT, C1INT_SEND,
                     sizeof(C1INT_SEND) / sizeof(C1INT_SEND[0]));
}

/* ==================== 公开 API ==================== */

error_t SPI_CAN_Init(void)
{
    memset(&pfdcan4, 0, sizeof(spi_can_handle_t));
    error_t ret = ERR_NONE;

    ret = BSP_GPIO_Init(&gpio_pd10_rx, GPIOD, GPIO_PIN_10);
    if (ret != ERR_NONE) return ret;
    pfdcan4.rx_gpio = &gpio_pd10_rx;

    ret = BSP_GPIO_Init(&gpio_pd11_tx, GPIOD, GPIO_PIN_11);
    if (ret != ERR_NONE) return ret;
    pfdcan4.tx_gpio = &gpio_pd11_tx;

    ret = BSP_SPI_Init(&spi3_instance, &hspi3, &gpio_pa15_cs, GPIOA, GPIO_PIN_15);
    if (ret != ERR_NONE) return ret;
    pfdcan4.handle = &spi3_instance;

    pfdcan4.isInited = true;
    return ERR_NONE;
}

error_t SPI_CAN_Start(BSP_FDCAN_Mode_TypeDef Mode, BSP_FDCAN_BaudRate_TypeDef baud)
{
    BSP_ASSERT(pfdcan4.isInited, "SPI-CAN 未初始化，请先调用 SPI_CAN_Init");

    error_t ret = ERR_NONE;

    ret = BSP_SPI_Start_Software(pfdcan4.handle, BSP_SPI_MODE_2LINES,
                                 BSP_SPI_DATASIZE_8BIT, 17000000);
    if (ret != ERR_NONE) return ret;

    ret = MCP_Reset(pfdcan4.handle);
    if (ret != ERR_NONE) return ret;
    ret = CAN_OSC(1);
    if (ret != ERR_NONE) return ret;
    ret = CAN_CIDBTCFG(baud);
    if (ret != ERR_NONE) return ret;
    ret = CAN_CIFIFOCON_TX();
    if (ret != ERR_NONE) return ret;
    ret = CAN_CIFIFOCON_RX();
    if (ret != ERR_NONE) return ret;

    pfdcan4.txHead = 0;
    pfdcan4.rxTail = 0;

    ret = CAN_CiFLTOBJ();
    if (ret != ERR_NONE) return ret;
    ret = CAN_CiFLTCON();
    if (ret != ERR_NONE) return ret;
    ret = CAN_CiMASK();
    if (ret != ERR_NONE) return ret;

    if (!(pfdcan4.txQueue = xQueueGenericCreateStatic(
              BSP_FDCAN_TX_QUEUE_LEN, sizeof(BSP_FDCAN_Msg_TypeDef),
              pfdcan4._txQueueData, &pfdcan4._txQueue, queueQUEUE_TYPE_BASE)))
    {
        (void)MCP_Reset(pfdcan4.handle);
        return ERR_LOW_LAYER;
    }

    if (!(pfdcan4.rxQueue = xQueueGenericCreateStatic(
              BSP_FDCAN_RX_QUEUE_LEN, sizeof(BSP_FDCAN_Msg_TypeDef),
              pfdcan4._rxQueueData, &pfdcan4._rxQueue, queueQUEUE_TYPE_BASE)))
    {
        (void)MCP_Reset(pfdcan4.handle);
        return ERR_LOW_LAYER;
    }

    SPI_CAN_MODE mcp_mode;
    switch (Mode)
    {
    case BSP_FDCAN_MODE_NORMAL:
        mcp_mode = SPI_CAN; break;
    case BSP_FDCAN_MODE_RESTRICTED_OPERATION:
        mcp_mode = SPI_CAN_RESTRICTED_OPERATION; break;
    case BSP_FDCAN_MODE_BUS_MONITORING:
        mcp_mode = SPI_CAN_BUS_MONITORING; break;
    case BSP_FDCAN_MODE_INTERNAL_LOOPBACK:
        mcp_mode = SPI_CAN_INTERNAL_LOOPBACK; break;
    case BSP_FDCAN_MODE_EXTERNAL_LOOPBACK:
        mcp_mode = SPI_CAN_EXTERNAL; break;
    default:
        BSP_ASSERT(false, "传入 FDCAN 模式参数不合理");
        return ERR_FALSE_PARAMETER;
    }

    ret = CAN_CICON(mcp_mode);
    if (ret != ERR_NONE) return ret;

    if (pfdcan4.serviceTask == NULL)
    {
        pfdcan4.serviceTask = xTaskCreateStatic(SPI_CAN_ServiceTask,
                                                "SPI_CAN",
                                                SPI_CAN_TASK_STACK_DEPTH,
                                                &pfdcan4,
                                                SPI_CAN_TASK_PRIORITY,
                                                pfdcan4._serviceStack,
                                                &pfdcan4._serviceTaskBuf);
        if (pfdcan4.serviceTask == NULL) return ERR_LOW_LAYER;
        vTaskSuspend(pfdcan4.serviceTask);
    }

    ret = CONFIG_INT();
    vTaskResume(pfdcan4.serviceTask);
    if (ret != ERR_NONE) return ret;

    pfdcan4.isbusoff      = false;
    pfdcan4.isrxoverflow  = false;
    pfdcan4.istxoverflow  = false;
    return ERR_NONE;
}

error_t SPI_CAN_STOP(void)
{
    if (pfdcan4.serviceTask != NULL)
    {
        TaskHandle_t serviceTask = pfdcan4.serviceTask;
        pfdcan4.serviceTask = NULL;
        vTaskDelete(serviceTask);
    }

    error_t ret = CAN_CONFIG_MODE();
    if (ret != ERR_NONE) return ret;
    ret = MCP_Reset(pfdcan4.handle);
    if (ret != ERR_NONE) return ret;
    ret = BSP_SPI_Stop(pfdcan4.handle);
    if (ret != ERR_NONE) return ret;

    memset(&pfdcan4, 0, sizeof(spi_can_handle_t));
    return ERR_NONE;
}

error_t SPI_CAN_Transmit(const BSP_FDCAN_Msg_TypeDef* msg)
{
    BSP_ASSERT(msg != NULL,"msg 参数为空");
    error_t ret = ERR_NONE;
    uint8_t busoff = 0;
    ret = GET_ISBUSOFF(&busoff);
    if (ret != ERR_NONE) return ret;
    pfdcan4.isbusoff = busoff;
    if (busoff) return ERR_DEVICE_BUSY;

    uint32_t address = SPI_CAN_TX_FIFO_BASE +
                       (uint32_t)(pfdcan4.txHead % SPI_CAN_FIFO_LEN) * SPI_CAN_OBJ_SIZE;

    uint8_t dlc = (msg->len > 8) ? 8 : msg->len;
    uint8_t TX_DATA[16] = {0};
    if(!msg->is_extended)
    {
        TX_DATA[1] = (msg->id >> 8) & 0x07;
        TX_DATA[0] = (msg->id) & 0xFF;
        TX_DATA[4] = dlc & 0x0F;
    }
    else 
    {
        uint32_t sid = (msg->id >> 18) & 0x7FF;  // 取高 11 位
        uint32_t eid = msg->id & 0x3FFFF;        // 取低 18 位

        uint32_t word0 = (eid << 11) | sid;

        TX_DATA[0] = word0 & 0xFF;
        TX_DATA[1] = (word0 >> 8) & 0xFF;
        TX_DATA[2] = (word0 >> 16) & 0xFF;
        TX_DATA[3] = (word0 >> 24) & 0xFF;

        TX_DATA[4] = dlc & 0x0F;
        TX_DATA[4] |= (1 << 4); // 设置 IDE = 1，表示扩展帧
        
    }
        TX_DATA[4] |= (msg->is_remote << 5); //设置远程帧
        memcpy(&TX_DATA[8], msg->data, dlc);

    ret = MCP_Write_CRC(pfdcan4.handle, address, TX_DATA,
                        sizeof(TX_DATA) / sizeof(TX_DATA[0]));
    if (ret != ERR_NONE) return ret;

    /* 回读 ID 字段，避免写失败后发到未初始化的 FIFO RAM */
    uint8_t verify[4] = {0};
    ret = MCP_Read(pfdcan4.handle, address, verify,
                   sizeof(verify) / sizeof(verify[0]));
    if (ret != ERR_NONE) return ret;
    if (verify[0] != TX_DATA[0] || verify[1] != TX_DATA[1] ||
        verify[2] != TX_DATA[2] || verify[3] != TX_DATA[3])
    {
        return ERR_MESSAGE;
    }

    uint8_t fifocon[4];
    ret = MCP_Read(pfdcan4.handle, C1FIFOCON1, fifocon, 4);
    if (ret != ERR_NONE) return ret;
    fifocon[1] |= (1 << 0);
    fifocon[1] |= (1 << 1);
    ret = MCP_Write(pfdcan4.handle, C1FIFOCON1, fifocon, 4);
    if (ret != ERR_NONE) return ret;

    pfdcan4.txHead = (pfdcan4.txHead + 1U) % SPI_CAN_FIFO_LEN;
    return ERR_NONE;
}

error_t SPI_CAN_Receive(BSP_FDCAN_Msg_TypeDef* msg)
{
    BSP_ASSERT(msg != NULL, "msg 参数为空");

    error_t ret = ERR_NONE;
    uint8_t busoff = 0;
    ret = GET_ISBUSOFF(&busoff);
    if (ret != ERR_NONE) return ret;
    pfdcan4.isbusoff = busoff;
    if (busoff) return ERR_DEVICE_BUSY;

    uint32_t address = SPI_CAN_RX_FIFO_BASE +
                       (uint32_t)(pfdcan4.rxTail % SPI_CAN_FIFO_LEN) * SPI_CAN_OBJ_SIZE;

    uint8_t RX_DATA[16] = {0};
    ret = MCP_READ_CRC(pfdcan4.handle, address, RX_DATA,
                       sizeof(RX_DATA) / sizeof(RX_DATA[0]));
    if (ret != ERR_NONE) return ret;
    uint32_t r0 = ((uint32_t)RX_DATA[3] << 24) | 
                  ((uint32_t)RX_DATA[2] << 16) | 
                  ((uint32_t)RX_DATA[1] << 8)  | 
                  ((uint32_t)RX_DATA[0]);

    msg->is_extended = (RX_DATA[4] >> 4) & 0x01;
    msg->is_remote   = (RX_DATA[4] >> 5) & 0x01;
    msg->len         = RX_DATA[4] & 0x0F;
    if (msg->len > 8) msg->len = 8;
    
    if (msg->is_extended) 
    {
        uint32_t sid = r0 & 0x7FF;           // bit 10-0
        uint32_t eid = (r0 >> 11) & 0x3FFFF; // bit 28-11
        
        // 组合为标准 29 位 ID: (SID << 18) | EID
        msg->id = (sid << 18) | eid; 
    } 
    else 
    {
        msg->id = r0 & 0x7FF; 
    }
    if (!msg->is_remote) 
    {
        memcpy(msg->data, &RX_DATA[8], msg->len);
    } 
    else 
    {
        memset(msg->data, 0, sizeof(msg->data));
    }
    if (msg->len > 8) msg->len = 8;
    if (!msg->is_remote) memcpy(msg->data, &RX_DATA[8], msg->len);
    else  memset(msg->data, 0, sizeof(msg->data));

    uint8_t fifocon[4];
    ret = MCP_Read(pfdcan4.handle, C1FIFOCON2, fifocon, 4);
    if (ret != ERR_NONE) return ret;
    fifocon[1] |= (1 << 0);
    ret = MCP_Write(pfdcan4.handle, C1FIFOCON2, fifocon, 4);
    if (ret != ERR_NONE) return ret;

    pfdcan4.rxTail = (pfdcan4.rxTail + 1U) % SPI_CAN_FIFO_LEN;
    return ERR_NONE;
}

error_t SPI_CAN_Transmit_ASNY(const BSP_FDCAN_Msg_TypeDef* msg)
{
    BSP_ASSERT(msg != NULL,                          "msg 参数为空");
    BSP_ASSERT(pfdcan4.txQueue != NULL,              "SPI-CAN TX 队列未创建，请先调用 SPI_CAN_Start");
    BSP_ASSERT(pfdcan4.serviceTask != NULL,          "SPI-CAN 服务任务未创建，请先调用 SPI_CAN_Start");

    if (xQueueSend(pfdcan4.txQueue, msg, 0) != pdPASS)
    {
        pfdcan4.istxoverflow = 1;
        return ERR_OVERSIZE;
    }

    xTaskNotifyGive(pfdcan4.serviceTask);
    return ERR_NONE;
}


void SPI_CAN_HALRXHandler(uint16_t pin)
{
    (void)pin;
    if (pfdcan4.serviceTask == NULL) return;  

    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(pfdcan4.serviceTask, &woken);
    portYIELD_FROM_ISR(woken);
}

void SPI_CAN_HALTXHandler(uint16_t pin)
{
    (void)pin;
    if (pfdcan4.serviceTask == NULL) return;

    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(pfdcan4.serviceTask, &woken);
    portYIELD_FROM_ISR(woken);
}

/* ==================== RX FIFO → rxQueue ==================== */
static void SPI_CAN_ServiceRx(void)
{
    BSP_FDCAN_Msg_TypeDef msg;
    if (pfdcan4.rxQueue == NULL) return;

    while (GET_FIFOSTATE(C1FIFOSTA2) == 1)
    {
        if (SPI_CAN_Receive(&msg) != ERR_NONE) break;
        if (xQueueSend(pfdcan4.rxQueue, &msg, 0) != pdPASS)
        {
            pfdcan4.isrxoverflow = true;
            break;
        }
    }
}


static void SPI_CAN_ServiceTask(void* argument)
{
    (void)argument;
    for (;;)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (!pfdcan4.isInited) continue;   

        SPI_CAN_ServiceRx();
        (void)Fill_FIFOtask();
    }
}