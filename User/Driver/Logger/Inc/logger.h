#ifndef LOGGER_H
#define LOGGER_H

#include "bsp_uart.h"
#include "usart.h"
#include "stdint.h"
#include "string.h"
#define datanum 10
typedef struct 
{
    float fdata[datanum];
    unsigned char tail[4];
}JustFloat;

void Logger_Init(UART_HandleTypeDef* huart, uint32_t baudrate);

/* 格式化打印 */
void Logger_Printf(const char* fmt, ...);

/* 常用接口：自动追加 \r\n，fmt 必须是字面量 */
#define LOG(fmt, ...)  Logger_Printf(fmt "\r\n", ##__VA_ARGS__)
void Logger_JustFloat(float* data,uint8_t size);

#endif