#include "mcp2518.h"
#include "Register.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "bsp_assert.h"     /* BSP_ASSERT */

#define SPI_CMD_ADDR_HIGH(cmd, addr) (((cmd) << 4) | (((addr) >> 8) & 0x0F))
#define SPI_ADDR_LOW(addr)           ((addr) & 0xFF)

/* 报文 RAM 范围：0x400~0xBFF */
#define MCP_RAM_START 0x400U
#define MCP_RAM_END   0xBFFU

/* 单次 SPI 帧最大长度（含命令+地址+数据+CRC） */
#define MCP_SPI_BUF_SIZE 96

static uint8_t mcp_tx_buf[MCP_SPI_BUF_SIZE]
    __attribute__((section(".spi_dma"), aligned(32)));
static uint8_t mcp_rx_buf[MCP_SPI_BUF_SIZE]
    __attribute__((section(".spi_dma"), aligned(32)));


static uint8_t mcp_crc_len(uint32_t addr, uint16_t datasize)
{
    if (addr >= MCP_RAM_START && addr <= MCP_RAM_END)
    {
        return (uint8_t)(datasize >> 2);
    }
    return (uint8_t)datasize;
}

static uint16_t crc16_usb(const uint8_t* data, size_t len);

error_t MCP_Reset(BSP_SPI_Handle_TypeDef* handle)
{
    BSP_ASSERT(handle != NULL,              "handle 参数为空");
    BSP_ASSERT(handle->is_inited,           "handle 未初始化");

    memset(mcp_tx_buf, 0, 2);
    mcp_tx_buf[0] = SPI_CMD_ADDR_HIGH(RESET_CMD, RESET_ADDR);
    mcp_tx_buf[1] = SPI_ADDR_LOW(RESET_ADDR);

    /* ← 原代码此处误用了 sizeof(mcp_tx_buf)，会把 96 字节都发出去 */
    return BSP_SPI_Transmit(handle, mcp_tx_buf, 2, portMAX_DELAY);
}


error_t MCP_Read(BSP_SPI_Handle_TypeDef* handle,
                 uint32_t addr, uint8_t* rxbuf, uint16_t datasize)
{
    BSP_ASSERT(handle != NULL,              "handle 参数为空");
    BSP_ASSERT(handle->is_inited,           "handle 未初始化");
    BSP_ASSERT(rxbuf != NULL,               "rxbuf 参数为空");
    BSP_ASSERT(datasize > 0,                "datasize 必须大于 0");
    BSP_ASSERT(datasize + 2 <= MCP_SPI_BUF_SIZE,
               "datasize 超出内部 SPI 缓冲区上限");

    memset(mcp_tx_buf, 0, datasize + 2);
    memset(mcp_rx_buf, 0, datasize + 2);

    mcp_tx_buf[0] = SPI_CMD_ADDR_HIGH(READ_CMD, addr);
    mcp_tx_buf[1] = SPI_ADDR_LOW(addr);

    error_t ret = BSP_SPI_Transmit_Receive(handle, mcp_rx_buf, mcp_tx_buf,
                                           datasize + 2, portMAX_DELAY);
    if (ret != ERR_NONE) return ret;

    memcpy(rxbuf, &mcp_rx_buf[2], datasize);
    return ERR_NONE;
}


error_t MCP_Write(BSP_SPI_Handle_TypeDef* handle,
                  uint32_t addr, uint8_t* txbuf, uint16_t datasize)
{
    BSP_ASSERT(handle != NULL,              "handle 参数为空");
    BSP_ASSERT(handle->is_inited,           "handle 未初始化");
    BSP_ASSERT(txbuf != NULL,               "txbuf 参数为空");
    BSP_ASSERT(datasize > 0,                "datasize 必须大于 0");
    BSP_ASSERT(datasize + 2 <= MCP_SPI_BUF_SIZE,
               "datasize 超出内部 SPI 缓冲区上限");

    memset(mcp_tx_buf, 0, datasize + 2);
    mcp_tx_buf[0] = SPI_CMD_ADDR_HIGH(WRITE_CMD, addr);
    mcp_tx_buf[1] = SPI_ADDR_LOW(addr);
    memcpy(&mcp_tx_buf[2], txbuf, datasize);

    return BSP_SPI_Transmit(handle, mcp_tx_buf, datasize + 2, portMAX_DELAY);
}

error_t MCP_READ_CRC(BSP_SPI_Handle_TypeDef* handle,
                     uint32_t addr, uint8_t* rxbuf, uint16_t datasize)
{
    BSP_ASSERT(handle != NULL,              "handle 参数为空");
    BSP_ASSERT(handle->is_inited,           "handle 未初始化");
    BSP_ASSERT(rxbuf != NULL,               "rxbuf 参数为空");
    BSP_ASSERT(datasize > 0,                "datasize 必须大于 0");
    BSP_ASSERT(datasize <= 255,             "datasize 超出协议 N<7:0> 上限");
    BSP_ASSERT(datasize + 5 <= MCP_SPI_BUF_SIZE,
               "datasize 超出内部 SPI 缓冲区上限");

    memset(mcp_tx_buf, 0, datasize + 5);
    memset(mcp_rx_buf, 0, datasize + 5);

    mcp_tx_buf[0] = SPI_CMD_ADDR_HIGH(READ_CRC_CMD, addr);
    mcp_tx_buf[1] = SPI_ADDR_LOW(addr);
    mcp_tx_buf[2] = mcp_crc_len(addr, datasize);

    error_t ret = BSP_SPI_Transmit_Receive(handle, mcp_rx_buf, mcp_tx_buf,
                                           datasize + 5, portMAX_DELAY);
    if (ret != ERR_NONE) return ret;

    uint16_t mcp_rx_buf_CRC =
        ((uint16_t)mcp_rx_buf[datasize + 3] << 8) | mcp_rx_buf[datasize + 4];

    uint8_t crcdata[MCP_SPI_BUF_SIZE];
    memcpy(crcdata, mcp_tx_buf, 3);                 /* CMD + ADDR + N */
    memcpy(&crcdata[3], &mcp_rx_buf[3], datasize);  /* DATA */

    if (crc16_usb(crcdata, datasize + 3) != mcp_rx_buf_CRC)
        return ERR_MESSAGE;

    memcpy(rxbuf, &mcp_rx_buf[3], datasize);
    return ERR_NONE;
}


error_t MCP_Write_CRC(BSP_SPI_Handle_TypeDef* handle,
                      uint32_t addr, uint8_t* txbuf, uint16_t datasize)
{
    BSP_ASSERT(handle != NULL,              "handle 参数为空");
    BSP_ASSERT(handle->is_inited,           "handle 未初始化");
    BSP_ASSERT(txbuf != NULL,               "txbuf 参数为空");
    BSP_ASSERT(datasize > 0,                "datasize 必须大于 0");
    BSP_ASSERT(datasize <= 255,             "datasize 超出协议 N<7:0> 上限");
    BSP_ASSERT(datasize + 5 <= MCP_SPI_BUF_SIZE,
               "datasize 超出内部 SPI 缓冲区上限");

    memset(mcp_tx_buf, 0, datasize + 5);

    mcp_tx_buf[0] = SPI_CMD_ADDR_HIGH(WRITE_CRC_CMD, addr);
    mcp_tx_buf[1] = SPI_ADDR_LOW(addr);
    mcp_tx_buf[2] = mcp_crc_len(addr, datasize);
    memcpy(&mcp_tx_buf[3], txbuf, datasize);

    uint16_t crc = crc16_usb(mcp_tx_buf, datasize + 3);
    mcp_tx_buf[datasize + 3] = (uint8_t)((crc >> 8) & 0xFF);
    mcp_tx_buf[datasize + 4] = (uint8_t)( crc       & 0xFF);

    return BSP_SPI_Transmit(handle, mcp_tx_buf, datasize + 5, portMAX_DELAY);
}


error_t MCP_Write_SAFE(BSP_SPI_Handle_TypeDef* handle,
                       uint32_t addr, uint8_t* txbuf, MEMOTY_ADDRESS memory_address)
{
    BSP_ASSERT(handle != NULL,              "handle 参数为空");
    BSP_ASSERT(handle->is_inited,           "handle 未初始化");
    BSP_ASSERT(txbuf != NULL,               "txbuf 参数为空");
    BSP_ASSERT(memory_address == MCP_RAM || memory_address == MCP_SFR,
               "memory_address 参数不合理");

    /* datasize 由 memory_address 决定 */
    uint8_t datasize;
    if (memory_address == MCP_RAM)      datasize = 4;
    else if (memory_address == MCP_SFR) datasize = 1;
    else                                return ERR_FALSE_PARAMETER;   /* release 兜底 */

    memset(mcp_tx_buf, 0, datasize + 4);
    mcp_tx_buf[0] = SPI_CMD_ADDR_HIGH(WRITE_SAFE_CMD, addr);
    mcp_tx_buf[1] = SPI_ADDR_LOW(addr);
    memcpy(&mcp_tx_buf[2], txbuf, datasize);

    uint16_t crc = crc16_usb(mcp_tx_buf, datasize + 2);
    mcp_tx_buf[datasize + 2] = (uint8_t)((crc >> 8) & 0xFF);
    mcp_tx_buf[datasize + 3] = (uint8_t)( crc       & 0xFF);

    return BSP_SPI_Transmit(handle, mcp_tx_buf, datasize + 4, portMAX_DELAY);
}


static uint16_t crc16_usb(const uint8_t* data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++)
    {
        crc ^= (uint16_t)data[i] << 8;
        for (int j = 0; j < 8; j++)
        {
            if (crc & 0x8000) crc = (uint16_t)((crc << 1) ^ 0x8005);
            else              crc <<= 1;
        }
    }
    return crc;
}