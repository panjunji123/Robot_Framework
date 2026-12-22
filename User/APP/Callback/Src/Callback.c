#include "Callback.h"
//can
void HAL_FDCAN_TxBufferCompleteCallback(FDCAN_HandleTypeDef *hfdcan, uint32_t BufferIndexes)
{
    BSP_FDCAN_HAL_Tx_Handler(hfdcan);
}
void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *hfdcan, uint32_t RxFifo0ITs)
{
    BSP_FDCAN_HAL_Rx_Handler_FIFO0(hfdcan);
}
void HAL_FDCAN_RxFifo1Callback(FDCAN_HandleTypeDef *hfdcan, uint32_t RxFifo0ITs)
{
    BSP_FDCAN_HAL_Rx_Handler_FIFO1(hfdcan);
}
void HAL_FDCAN_ErrorCallback(FDCAN_HandleTypeDef *hfdcan)
{
    BSP_FDCAN_Error_Handler(hfdcan);
}
//uart
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    BSP_UART_HAL_Tx_Cplt_Handler(huart);
}
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    BSP_UART_HAL_Rx_Event_Handler(huart,Size);
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    BSP_UART_HAL_Error_Handler(huart);
}

//SPI

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
    BSP_SPI_Tx_Callback(hspi);
}

void HAL_SPI_RxCpltCallback(SPI_HandleTypeDef *hspi)
{
    BSP_SPI_Rx_Callback(hspi);
}

void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *hspi)
{
    BSP_SPI_TxRx_Callback(hspi);
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)
{
    BSP_SPI_Error_Callback(hspi);
}

//TIMER
//HAL_TIM_PeriodElapsedCallback回调被freertos基准定时器占用，这里就不在这里重写了

void HAL_TIM_TriggerCallback(TIM_HandleTypeDef *htim)
{
    BSP_TIMER_HAL_Tick_Handler(htim,BSP_TIMER_EVENT_TRIGGER);
}
void HAL_TIM_ErrorCallback(TIM_HandleTypeDef *htim)
{
    BSP_TIMER_Error_Handler(htim);
}