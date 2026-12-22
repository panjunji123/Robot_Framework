#ifndef BSP_TIMER_H
#define BSP_TIMER_H

#include <stdint.h>

#include "tim.h"
#include "errdef.h"
#include "stdbool.h"
#include "bsp_assert.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_TIMER_MAX_INSTANCE 15

typedef enum
{
    BSP_TIMER_MODE_BASE   = 0x01, // 中断定时器
    BSP_TIMER_MODE_PWM    = 0x02, // PWM 输出
    BSP_TIMER_MODE_PWM_IT = 0x03, // PWM 输出 + 打开 update 中断
} BSP_TIMER_Mode_TypeDef;

/* PWM 通道掩码（原 BSP_PWM_Channel_Mask_TypeDef 挪过来） */
typedef enum
{
    BSP_TIMER_CH_NONE = 0x00,
    BSP_TIMER_CH1     = 0x01,
    BSP_TIMER_CH2     = 0x02,
    BSP_TIMER_CH3     = 0x04,
    BSP_TIMER_CH4     = 0x08,
    BSP_TIMER_CH_ALL  = 0x0F,
} BSP_TIMER_Channel_Mask_TypeDef;

typedef enum
{
    BSP_TIMER_EVENT_UPDATE,
    BSP_TIMER_EVENT_TRIGGER,
} BSP_TIMER_Event_TypeDef;

typedef void (*BSP_TIMER_Event_Handler_TypeDef)(void);

typedef struct
{
    TIM_HandleTypeDef* htim;

    uint32_t tim_freq;   // 定时器输入时钟
    uint32_t freq;       // 实际 PWM/中断频率
    uint16_t psc;
    uint32_t arr;        // 非 32 位定时器使用时应为 <= 0xFFFF

    bool is_inited;
    bool is_error;
    BSP_TIMER_Mode_TypeDef mode;        // BSP_TIMER_Mode_TypeDef
    bool pwm_ch_mask; // 已经 Init 过的通道（PWM 模式）

    BSP_TIMER_Event_Handler_TypeDef update_task;
    BSP_TIMER_Event_Handler_TypeDef trigger_task;
} BSP_TIMER_Handle_TypeDef;


error_t BSP_TIMER_Init(BSP_TIMER_Handle_TypeDef* ptimer,
                       TIM_HandleTypeDef* htim,
                       BSP_TIMER_Mode_TypeDef mode);

error_t BSP_TIMER_Start(BSP_TIMER_Handle_TypeDef* ptimer, uint32_t freq);
error_t BSP_TIMER_Stop (BSP_TIMER_Handle_TypeDef* ptimer);

error_t BSP_TIMER_Set_Update_Event_Handler (BSP_TIMER_Handle_TypeDef* ptimer,
                                            BSP_TIMER_Event_Handler_TypeDef handler);
error_t BSP_TIMER_Set_Trigger_Event_Handler(BSP_TIMER_Handle_TypeDef* ptimer,
                                            BSP_TIMER_Event_Handler_TypeDef handler);

void BSP_TIMER_HAL_Tick_Handler(TIM_HandleTypeDef* htim, BSP_TIMER_Event_TypeDef event);
void BSP_TIMER_Error_Handler  (TIM_HandleTypeDef* htim);

BSP_TIMER_Handle_TypeDef* BSP_TIMER_Find_Instance_By_HAL(TIM_HandleTypeDef* htim);

error_t BSP_TIMER_PWM_Channel_Init(BSP_TIMER_Handle_TypeDef* ptimer,
                                   BSP_TIMER_Channel_Mask_TypeDef channels);
error_t BSP_TIMER_PWM_Start       (BSP_TIMER_Handle_TypeDef* ptimer,
                                   BSP_TIMER_Channel_Mask_TypeDef channels);
error_t BSP_TIMER_PWM_Stop        (BSP_TIMER_Handle_TypeDef* ptimer,
                                   BSP_TIMER_Channel_Mask_TypeDef channels);
error_t BSP_TIMER_PWM_Set_Compare (BSP_TIMER_Handle_TypeDef* ptimer,
                                   float percent,
                                   BSP_TIMER_Channel_Mask_TypeDef channels);

#ifdef __cplusplus
}
#endif
#endif // BSP_TIMER_H