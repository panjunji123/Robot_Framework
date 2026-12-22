#ifndef MCP2518_H
#define MCP2518_H

#include "bsp_spi.h"
#include "bsp_assert.h"

typedef enum
{
    MCP_RAM,
    MCP_SFR
}MEMOTY_ADDRESS;

error_t MCP_Reset(BSP_SPI_Handle_TypeDef* handle);
error_t MCP_Read(BSP_SPI_Handle_TypeDef* handle,uint32_t addr,uint8_t* rxbuf,uint16_t datasize);
error_t MCP_Write(BSP_SPI_Handle_TypeDef* handle, uint32_t addr,uint8_t* txbuf,uint16_t datasize);
error_t MCP_READ_CRC(BSP_SPI_Handle_TypeDef* handle,uint32_t addr,uint8_t* rxbuf, uint16_t datasize);//这个只能用于RAM
error_t MCP_Write_CRC(BSP_SPI_Handle_TypeDef* handle,uint32_t addr,uint8_t* txbuf,uint16_t datasize);//这个只能用于RAM
error_t MCP_Write_SAFE(BSP_SPI_Handle_TypeDef* handle,uint32_t addr,uint8_t* txbuf,MEMOTY_ADDRESS memory_address);//这个SFR和RAM都可以


#endif