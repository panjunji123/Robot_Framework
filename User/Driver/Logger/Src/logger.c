#include "logger.h"

#include "logger.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define LOG_BUF_SIZE     128  
#define LOG_TX_TIMEOUT   500 
#define LOG_RX_BUF_SIZE  32  

static BSP_UART_Handle_TypeDef s_log;
static uint8_t         s_rxbuf[LOG_RX_BUF_SIZE];
static uint8_t         s_txbuf[LOG_BUF_SIZE];
static volatile uint8_t s_ready = 0;
__attribute__((aligned(32))) char buf[LOG_BUF_SIZE];

void Logger_Init(UART_HandleTypeDef* huart, uint32_t baudrate)
{
    if (!huart) return;

    BSP_UART_Init(&s_log, huart,
                 s_rxbuf, sizeof(s_rxbuf),
                 s_txbuf, sizeof(s_txbuf));

    if (BSP_UART_Start(&s_log, baudrate) != ERR_NONE) {
        s_ready = 0;
        return;
    }

    s_ready = 1;
}

void Logger_Printf(const char* fmt, ...)
{
    if (!s_ready || !fmt) return;

    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    if (n <= 0) return;
    if (n >= (int)sizeof(buf)) n = sizeof(buf) - 1;

    BSP_UART_Transmit_Async(&s_log, (uint8_t*)buf, (uint16_t)n);
}

void Logger_JustFloat(float* data,uint8_t size)
{
    JustFloat buffer;
    memset(&buffer,0,sizeof(buffer));
    buffer.tail[0]=0x00;
    buffer.tail[1]=0x00;
    buffer.tail[2]=0x80;
    buffer.tail[3]=0x7f;
    for(int i=0;i<size;i++)
    {
        buffer.fdata[i]=*(data+i);
    }
    BSP_UART_Transmit_Async(&s_log, (uint8_t*)&buffer, sizeof(buffer));
}