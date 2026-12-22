#ifndef BSP_GPIO_H
#define BSP_GPIO_H

#include <stdint.h>

#include "gpio.h"
#include "string.h"
#include "stdbool.h"

#include "errdef.h"
#include "bsp_assert.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*BSP_GPIO_Callback_TypeDef)(uint16_t gpio_pin); // 中断回调

typedef struct
{
    GPIO_TypeDef*             port;
    uint16_t                  pin;
    BSP_GPIO_Callback_TypeDef gpio_callback;
    bool                   is_inited;
} BSP_GPIO_Handle_TypeDef;

typedef enum
{
    BSP_GPIO_PIN_LOW   = GPIO_PIN_RESET,
    BSP_GPIO_PIN_HIGH  = GPIO_PIN_SET,
    BSP_GPIO_PIN_ERROR
} BSP_GPIO_State_TypeDef; // GPIO 电平状态

/**
 * @brief 初始化驱动句柄
 * @param gpio 驱动句柄指针
 * @param port GPIO 所处端口
 * @param pin  GPIO 所处引脚
 * @return error_t
 */
error_t BSP_GPIO_Init(BSP_GPIO_Handle_TypeDef* gpio, GPIO_TypeDef* port, uint16_t pin);

/**
 * @brief 更改当前 GPIO 电平
 * @param gpio  驱动句柄指针
 * @param state 引脚电平状态
 * @return error_t
 */
error_t BSP_GPIO_Write(BSP_GPIO_Handle_TypeDef* gpio, BSP_GPIO_State_TypeDef state);

/**
 * @brief 反转当前 GPIO 电平
 * @param gpio 驱动句柄指针
 * @return error_t
 */
error_t BSP_GPIO_Toggle(BSP_GPIO_Handle_TypeDef* gpio);

/**
 * @brief 读取当前 GPIO 电平
 * @param gpio 驱动句柄指针
 * @return BSP_GPIO_State_TypeDef
 */
BSP_GPIO_State_TypeDef BSP_GPIO_Read_Pin(BSP_GPIO_Handle_TypeDef* gpio);

/**
 * @brief 注册 GPIO 外部中断回调
 * @param gpio     驱动句柄指针
 * @param callback 回调函数指针
 * @return error_t
 */
error_t BSP_GPIO_Register_Exti_Callback(BSP_GPIO_Handle_TypeDef* gpio, BSP_GPIO_Callback_TypeDef callback);

/**
 * @brief GPIO 外部中断回调分发
 * @param pin 触发中断的引脚号
 */
void BSP_GPIO_Callback(uint16_t pin);

#ifdef __cplusplus
}
#endif

#endif // BSP_GPIO_H
