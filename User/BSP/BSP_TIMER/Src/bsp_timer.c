#include "bsp_timer.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

static const uint32_t s_ch_map[] = {
    0, TIM_CHANNEL_1, TIM_CHANNEL_2, TIM_CHANNEL_3, TIM_CHANNEL_4,
};

static BSP_TIMER_Handle_TypeDef* s_inited_timer_handle[BSP_TIMER_MAX_INSTANCE] = {0};

/* ---------------- 内部工具 ---------------- */

static inline uint8_t BSP_TIMER_Is_32Bit_Arr(TIM_TypeDef* tim)
{
    return (tim == TIM2) || (tim == TIM5) || (tim == TIM23) || (tim == TIM24);
}

static error_t BSP_TIMER_Register_Instance(BSP_TIMER_Handle_TypeDef* ptimer)
{
    for (uint8_t i = 0; i < BSP_TIMER_MAX_INSTANCE; i++)
    {
        if (s_inited_timer_handle[i] == ptimer) return ERR_UNKNOWN;
        if (s_inited_timer_handle[i] == NULL)
        {
            s_inited_timer_handle[i] = ptimer;
            return ERR_NONE;
        }
    }
    return ERR_UNKNOWN;
}

static error_t BSP_TIMER_Unregister_Instance(BSP_TIMER_Handle_TypeDef* ptimer)
{
    for (uint8_t i = 0; i < BSP_TIMER_MAX_INSTANCE; i++)
    {
        if (s_inited_timer_handle[i] == ptimer)
        {
            s_inited_timer_handle[i] = NULL;
            return ERR_NONE;
        }
    }
    return ERR_UNKNOWN;
}

BSP_TIMER_Handle_TypeDef* BSP_TIMER_Find_Instance_By_HAL(TIM_HandleTypeDef* htim)
{
    for (uint8_t i = 0; i < BSP_TIMER_MAX_INSTANCE; i++)
    {
        if (s_inited_timer_handle[i] && s_inited_timer_handle[i]->htim == htim)
            return s_inited_timer_handle[i];
    }
    return NULL;
}

static uint32_t BSP_TIMER_Get_Clock_Freq(TIM_HandleTypeDef* htim)
{
    uint32_t     hclk = HAL_RCC_GetHCLKFreq();
    TIM_TypeDef* tim  = htim->Instance;
    uint32_t     pclk;

    if (tim == TIM1 || tim == TIM8 || tim == TIM15 || tim == TIM16 || tim == TIM17)
        pclk = HAL_RCC_GetPCLK2Freq();
    else
        pclk = HAL_RCC_GetPCLK1Freq();

    return (pclk == hclk) ? pclk : (pclk * 2);
}

static error_t BSP_TIMER_Calculate(uint32_t tim_freq, TIM_TypeDef* tim,
                                   uint32_t freq,
                                   uint16_t* out_psc, uint32_t* out_arr,
                                   uint32_t* out_real_freq)
{
    if (freq == 0) return ERR_FALSE_PARAMETER;

    uint32_t arr_max = BSP_TIMER_Is_32Bit_Arr(tim) ? 0xFFFFFFFFu : 0xFFFFu;
    uint16_t best_psc = 0;
    uint32_t best_arr = 0;

    for (uint32_t psc = 0; psc <= 0xFFFFu; ++psc)
    {
        uint64_t denom = (uint64_t)freq * (psc + 1);
        if ((uint64_t)tim_freq < denom) return ERR_FALSE_PARAMETER;

        uint64_t arr = (uint64_t)tim_freq / denom - 1;
        if (arr < 1) return ERR_FALSE_PARAMETER;
        if (arr <= arr_max)
        {
            best_arr = (uint32_t)arr;
            best_psc = (uint16_t)psc;
            break;
        }
    }

    if (best_arr == 0 || best_psc == 0)
    {
        /* 允许 psc=0 但 arr != 0 的合法情况；如果真没找到也要报错 */
        if (best_arr == 0) return ERR_FALSE_PARAMETER;
    }

    *out_psc       = best_psc;
    *out_arr       = best_arr;
    *out_real_freq = tim_freq / ((best_arr + 1) * (best_psc + 1));
    return ERR_NONE;
}

static error_t BSP_TIMER_Config_Base(BSP_TIMER_Handle_TypeDef* ptimer)
{
    TIM_HandleTypeDef* htim = ptimer->htim;

    htim->Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    htim->Init.Prescaler         = ptimer->psc;
    htim->Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim->Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim->Init.Period            = ptimer->arr;
    htim->Init.RepetitionCounter = 0;

    if (HAL_TIM_Base_Init(htim) != HAL_OK) return ERR_LOW_LAYER;

    TIM_ClockConfigTypeDef csc = {0};
    csc.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    if (HAL_TIM_ConfigClockSource(htim, &csc) != HAL_OK) return ERR_LOW_LAYER;

    return ERR_NONE;
}



error_t BSP_TIMER_Init(BSP_TIMER_Handle_TypeDef* ptimer,
                       TIM_HandleTypeDef* htim,
                       BSP_TIMER_Mode_TypeDef mode)
{
    BSP_ASSERT(ptimer!=NULL&&htim!=NULL,"传入参数为空");

    memset(ptimer, 0, sizeof(*ptimer));
    ptimer->htim = htim;
    ptimer->mode = (uint8_t)mode;

    taskENTER_CRITICAL();
    if (BSP_TIMER_Register_Instance(ptimer) != ERR_NONE)
    {
        taskEXIT_CRITICAL();
        return ERR_UNKNOWN;
    }
    ptimer->is_inited = true;
    taskEXIT_CRITICAL();
    return ERR_NONE;
}

error_t BSP_TIMER_Start(BSP_TIMER_Handle_TypeDef* ptimer, uint32_t freq)
{
    BSP_ASSERT(ptimer!=NULL&&ptimer->htim!=NULL,"传入参数为空");
    BSP_ASSERT(ptimer->is_inited,"传入参数未初始化");

    ptimer->tim_freq = BSP_TIMER_Get_Clock_Freq(ptimer->htim);

    if (BSP_TIMER_Calculate(ptimer->tim_freq, ptimer->htim->Instance,
                            freq, &ptimer->psc, &ptimer->arr,
                            &ptimer->freq) != ERR_NONE)
        return ERR_FALSE_PARAMETER;

    if (BSP_TIMER_Config_Base(ptimer) != ERR_NONE)
    {
        return BSP_TIMER_Stop(ptimer);;
    }

    if (ptimer->mode & BSP_TIMER_MODE_PWM)
    {
        /* PWM 模式：需要 PWM Init，但不在这里启动通道 */
        if (HAL_TIM_PWM_Init(ptimer->htim) != HAL_OK)
        {
            return BSP_TIMER_Stop(ptimer);
        }

        TIM_MasterConfigTypeDef mc = {0};
        mc.MasterOutputTrigger  = TIM_TRGO_RESET;
        mc.MasterOutputTrigger2 = TIM_TRGO2_RESET;
        mc.MasterSlaveMode      = TIM_MASTERSLAVEMODE_DISABLE;
        if (HAL_TIMEx_MasterConfigSynchronization(ptimer->htim, &mc) != HAL_OK)
        {
            return  BSP_TIMER_Stop(ptimer);
        }
    }
    __HAL_TIM_SET_COUNTER(ptimer->htim, 0);

    /* BASE 模式或 PWM_IT 模式：启动 update 中断 */
    if ((ptimer->mode & BSP_TIMER_MODE_BASE) ||
        (ptimer->mode == BSP_TIMER_MODE_PWM_IT))
    {
        if (HAL_TIM_Base_Start_IT(ptimer->htim) != HAL_OK)
        {
           
            return BSP_TIMER_Stop(ptimer);
        }
    }
    return ERR_NONE;
}

error_t BSP_TIMER_Stop(BSP_TIMER_Handle_TypeDef* ptimer)
{
    BSP_ASSERT(ptimer!=NULL&&ptimer->htim!=NULL,"传入参数为空");
    BSP_ASSERT(ptimer->is_inited,"传入参数未初始化");

    /* 先把 update/trigger 中断关掉 */
    if ((ptimer->mode & BSP_TIMER_MODE_BASE) ||
        (ptimer->mode == BSP_TIMER_MODE_PWM_IT))
    {
        HAL_TIM_Base_Stop_IT(ptimer->htim);
    }

    /* PWM 模式下要先把所有启动中的通道关掉 */
    if (ptimer->mode & BSP_TIMER_MODE_PWM)
    {
        for (int i = 1; i < 5; i++)
        {
            if (ptimer->pwm_ch_mask & (1u << (i - 1)))
                HAL_TIM_PWM_Stop(ptimer->htim, s_ch_map[i]);
        }
        HAL_TIM_PWM_DeInit(ptimer->htim);
    }

    HAL_TIM_Base_DeInit(ptimer->htim);

    taskENTER_CRITICAL();
    BSP_TIMER_Unregister_Instance(ptimer);
    taskEXIT_CRITICAL();

    ptimer->tim_freq     = 0;
    ptimer->freq         = 0;
    ptimer->psc          = 0;
    ptimer->arr          = 0;
    ptimer->is_error     = 0;
    ptimer->pwm_ch_mask  = 0;
    ptimer->trigger_task = NULL;
    ptimer->update_task  = NULL;
    ptimer->is_inited    = 0;
    return ERR_NONE;
}

error_t BSP_TIMER_Set_Update_Event_Handler(BSP_TIMER_Handle_TypeDef* ptimer,
                                           BSP_TIMER_Event_Handler_TypeDef handler)
{
    BSP_ASSERT(ptimer!=NULL&&handler!=NULL,"传入参数为空");
    ptimer->update_task = handler;
    return ERR_NONE;
}

error_t BSP_TIMER_Set_Trigger_Event_Handler(BSP_TIMER_Handle_TypeDef* ptimer,
                                            BSP_TIMER_Event_Handler_TypeDef handler)
{
    BSP_ASSERT(ptimer!=NULL&&handler!=NULL,"传入参数为空");
    ptimer->trigger_task = handler;
    return ERR_NONE;
}

void BSP_TIMER_HAL_Tick_Handler(TIM_HandleTypeDef* htim, BSP_TIMER_Event_TypeDef event)
{
    BSP_TIMER_Handle_TypeDef* ptimer = BSP_TIMER_Find_Instance_By_HAL(htim);
    if (!ptimer) return;

    if (event == BSP_TIMER_EVENT_UPDATE)
    {
        if (ptimer->update_task) ptimer->update_task();
    }
    else if (event == BSP_TIMER_EVENT_TRIGGER)
    {
        if (ptimer->trigger_task) ptimer->trigger_task();
    }
}

void BSP_TIMER_Error_Handler(TIM_HandleTypeDef* htim)
{
    BSP_TIMER_Handle_TypeDef* ptimer = BSP_TIMER_Find_Instance_By_HAL(htim);
    if (!ptimer || !ptimer->is_inited) return;
    ptimer->is_error     = 1;

    if (__HAL_TIM_GET_FLAG(htim, TIM_FLAG_CC1OF) != RESET) __HAL_TIM_CLEAR_FLAG(htim, TIM_FLAG_CC1OF);
    if (__HAL_TIM_GET_FLAG(htim, TIM_FLAG_CC2OF) != RESET) __HAL_TIM_CLEAR_FLAG(htim, TIM_FLAG_CC2OF);
    if (__HAL_TIM_GET_FLAG(htim, TIM_FLAG_CC3OF) != RESET) __HAL_TIM_CLEAR_FLAG(htim, TIM_FLAG_CC3OF);
    if (__HAL_TIM_GET_FLAG(htim, TIM_FLAG_CC4OF) != RESET) __HAL_TIM_CLEAR_FLAG(htim, TIM_FLAG_CC4OF);
    if (__HAL_TIM_GET_FLAG(htim, TIM_FLAG_BREAK) != RESET) __HAL_TIM_CLEAR_FLAG(htim, TIM_FLAG_BREAK);
}

/* ---------------- PWM  API ---------------- */

error_t BSP_TIMER_PWM_Channel_Init(BSP_TIMER_Handle_TypeDef* ptimer,
                                   BSP_TIMER_Channel_Mask_TypeDef channels)
{
    BSP_ASSERT(ptimer!=NULL&&ptimer->is_inited,"传入参数为空或者未初始化");
    BSP_ASSERT(ptimer->mode & BSP_TIMER_MODE_PWM,"当前模式不是PWM 输出模式");

    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode     = TIM_OCMODE_PWM1;
    oc.Pulse      = 0;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;

    for (int i = 1; i < 5; i++)
    {
        if (channels & (1u << (i - 1)))
        {
            if (HAL_TIM_PWM_ConfigChannel(ptimer->htim, &oc, s_ch_map[i]) != HAL_OK)
                return ERR_LOW_LAYER;
            ptimer->pwm_ch_mask |= (1u << (i - 1));
        }
    }
    return ERR_NONE;
}

error_t BSP_TIMER_PWM_Start(BSP_TIMER_Handle_TypeDef* ptimer,
                            BSP_TIMER_Channel_Mask_TypeDef channels)
{
    BSP_ASSERT(ptimer!=NULL&&ptimer->is_inited,"传入参数为空或者未初始化");
    BSP_ASSERT(ptimer->mode & BSP_TIMER_MODE_PWM,"当前模式不是PWM 输出模式");

    for (int i = 1; i < 5; i++)
    {
        if (channels & (1u << (i - 1)))
        {
            if (!(ptimer->pwm_ch_mask & (1u << (i - 1))))
                return ERR_FALSE_PARAMETER; // 未 Init 的通道禁止启动
            if (HAL_TIM_PWM_Start(ptimer->htim, s_ch_map[i]) != HAL_OK)
                return ERR_LOW_LAYER;
        }
    }
    return ERR_NONE;
}

error_t BSP_TIMER_PWM_Stop(BSP_TIMER_Handle_TypeDef* ptimer,
                           BSP_TIMER_Channel_Mask_TypeDef channels)
{
    BSP_ASSERT(ptimer!=NULL&&ptimer->is_inited,"传入参数为空或者未初始化");
    BSP_ASSERT(ptimer->mode & BSP_TIMER_MODE_PWM,"当前模式不是PWM 输出模式");

    for (int i = 1; i < 5; i++)
    {
        if (channels & (1u << (i - 1)))
        {
            if (HAL_TIM_PWM_Stop(ptimer->htim, s_ch_map[i]) != HAL_OK)
                return ERR_LOW_LAYER;
        }
    }
    return ERR_NONE;
}

error_t BSP_TIMER_PWM_Set_Compare(BSP_TIMER_Handle_TypeDef* ptimer,
                                  float percent,
                                  BSP_TIMER_Channel_Mask_TypeDef channels)
{
    BSP_ASSERT(ptimer!=NULL&&ptimer->is_inited,"传入参数为空或者未初始化");
    BSP_ASSERT(percent<=1.0f&&percent>=0.0f,"传入参数不合理");
    BSP_ASSERT(ptimer->mode & BSP_TIMER_MODE_PWM,"当前模式不是PWM 输出模式");

    uint32_t ticks = (uint32_t)((double)(ptimer->arr + 1) * percent);
    for (int i = 1; i < 5; i++)
    {
        if (channels & (1u << (i - 1)))
            __HAL_TIM_SET_COMPARE(ptimer->htim, s_ch_map[i], ticks);
    }
    return ERR_NONE;
}