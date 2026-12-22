#include "bsp_gpio.h"


#define BSP_GPIO_PIN_INDEX_INVALID 0xFF

static BSP_GPIO_Handle_TypeDef* s_exti_instances[16] = {NULL};

static uint8_t BSP_GPIO_Get_Pin_Index(uint16_t pin)
{
    for (int i = 0; i < 16; i++)
    {
        if (pin == (1 << i))
        {
            return (uint8_t)i;
        }
    }
    return BSP_GPIO_PIN_INDEX_INVALID;
}

error_t BSP_GPIO_Init(BSP_GPIO_Handle_TypeDef* gpio, GPIO_TypeDef* port, uint16_t pin)
{
    BSP_ASSERT(gpio!=NULL&&port!=NULL,"传入参数为空指针");
    if (BSP_GPIO_Get_Pin_Index(pin) == BSP_GPIO_PIN_INDEX_INVALID) return ERR_FALSE_PARAMETER;
    memset(gpio, 0, sizeof(BSP_GPIO_Handle_TypeDef));
    gpio->port      = port;
    gpio->pin       = pin;
    gpio->is_inited = true;
    return ERR_NONE;
}

error_t BSP_GPIO_Write(BSP_GPIO_Handle_TypeDef* gpio, BSP_GPIO_State_TypeDef state)
{
    BSP_ASSERT(gpio!=NULL,"传入参数为空指针");
    if (state != BSP_GPIO_PIN_HIGH && state != BSP_GPIO_PIN_LOW) return ERR_FALSE_PARAMETER;
    if (!gpio->is_inited) return ERR_UNKNOWN;
    HAL_GPIO_WritePin(gpio->port, gpio->pin, (GPIO_PinState)state);
    return ERR_NONE;
}

error_t BSP_GPIO_Toggle(BSP_GPIO_Handle_TypeDef* gpio)
{
    BSP_ASSERT(gpio!=NULL,"传入参数为空指针");
    BSP_ASSERT(!gpio->is_inited,"句柄未初始化");
    HAL_GPIO_TogglePin(gpio->port, gpio->pin);
    return ERR_NONE;
}

BSP_GPIO_State_TypeDef BSP_GPIO_Read_Pin(BSP_GPIO_Handle_TypeDef* gpio)
{
    BSP_ASSERT(gpio!=NULL&&gpio->is_inited,"传入参数为空指针或者句柄未初始化");
    GPIO_PinState          pin_state = HAL_GPIO_ReadPin(gpio->port, gpio->pin);
    BSP_GPIO_State_TypeDef state     = (pin_state == GPIO_PIN_RESET) ? BSP_GPIO_PIN_LOW : BSP_GPIO_PIN_HIGH;
    return state;
}

error_t BSP_GPIO_Register_Exti_Callback(BSP_GPIO_Handle_TypeDef* gpio, BSP_GPIO_Callback_TypeDef callback)
{
    BSP_ASSERT(gpio!=NULL&&gpio->is_inited,"传入参数为空或者未初始化");
    uint8_t pin_index           = BSP_GPIO_Get_Pin_Index(gpio->pin);
    s_exti_instances[pin_index] = gpio;
    gpio->gpio_callback         = callback;
    return ERR_NONE;
}

void BSP_GPIO_Callback(uint16_t pin)
{
    uint8_t pin_index = BSP_GPIO_Get_Pin_Index(pin);
    if (pin_index < 16 && s_exti_instances[pin_index] != NULL)
    {
        BSP_GPIO_Handle_TypeDef* gpio = s_exti_instances[pin_index];
        if (gpio->gpio_callback != NULL)
        {
            gpio->gpio_callback(pin);
        }
    }
}
