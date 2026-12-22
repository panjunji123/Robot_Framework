# BSP_TIMER 定时器与 PWM

一个定时器模块同时承担三件事：定时中断、PWM 输出、带更新中断的 PWM 输出。原先独立的 PWM 模块已经合并进来，通道操作直接挂在定时器句柄上。

## 文件

```
BSP_TIMER/
├── Inc/bsp_timer.h
└── Src/bsp_timer.c
```

## 工作模式

`BSP_TIMER_Mode_TypeDef` 决定 `Start` 之后定时器干什么：

| 取值 | 数值 | 含义 |
| --- | --- | --- |
| `BSP_TIMER_MODE_BASE` | 0x01 | 只开更新中断，做普通定时器 |
| `BSP_TIMER_MODE_PWM` | 0x02 | 只做 PWM 输出，不开中断 |
| `BSP_TIMER_MODE_PWM_IT` | 0x03 | PWM 输出同时开更新中断 |

模式是位掩码形式，判断时用的是按位与，所以 0x03 同时满足 PWM 与中断两个条件。

## 数据类型

### BSP_TIMER_Handle_TypeDef

| 成员 | 含义 |
| --- | --- |
| `htim` | HAL 定时器句柄指针，例如 `&htim3` |
| `tim_freq` | 定时器输入时钟，由 `Start` 根据 PCLK 算出来 |
| `freq` | 实际达到的频率，可能略低于期望值 |
| `psc` | 计算出的预分频值 |
| `arr` | 计算出的自动重装载值，非 32 位定时器上不超过 0xFFFF |
| `error_flags` | 累计的错误标志 |
| `is_inited` | 初始化标志 |
| `is_error` | 发生过错误 |
| `mode` | 工作模式 |
| `update_task` | 更新中断回调 |
| `trigger_task` | 触发事件回调 |
| `pwm_ch_mask` | 已经初始化的 PWM 通道 |

### BSP_TIMER_Channel_Mask_TypeDef

通道掩码，可以按位或组合：`BSP_TIMER_CH1` 到 `BSP_TIMER_CH4`，以及 `BSP_TIMER_CH_ALL`。

### BSP_TIMER_Event_TypeDef

事件类型：`BSP_TIMER_EVENT_UPDATE` 与 `BSP_TIMER_EVENT_TRIGGER`。

### BSP_TIMER_Event_Handler_TypeDef

```c
typedef void (*BSP_TIMER_Event_Handler_TypeDef)(void);
```

回调没有参数，需要区分是哪一个定时器时，在回调里自己记。

## 用户接口

### BSP_TIMER_Init

```c
error_t BSP_TIMER_Init(BSP_TIMER_Handle_TypeDef* ptimer, TIM_HandleTypeDef* htim, BSP_TIMER_Mode_TypeDef mode);
```

清零句柄、绑定 HAL 句柄、登记模式，把句柄放进内部的实例表。这个阶段不碰硬件，也不启动计数。

同一个句柄重复初始化会被实例表拒绝并返回 `ERR_UNKNOWN`。

### BSP_TIMER_Start

```c
error_t BSP_TIMER_Start(BSP_TIMER_Handle_TypeDef* ptimer, uint32_t freq);
```

按目标频率算出 `psc` 与 `arr`，配置时基并启动。

内部流程是：取时钟、算分频、`HAL_TIM_Base_Init`、配置内部时钟源；如果是 PWM 模式再加 `HAL_TIM_PWM_Init` 和主从模式配置；最后在 BASE 模式与 PWM_IT 模式下调用 `HAL_TIM_Base_Start_IT`。

频率达不到时返回 `ERR_FALSE_PARAMETER`，底层 HAL 出错时返回 `ERR_LOW_LAYER`，并且内部会把句柄停掉。

频率计算会优先让 `arr` 尽量大，以便占空比有足够的分辨率。H7 上只有 TIM2、TIM5、TIM23、TIM24 支持 32 位 `arr`，其余定时器的 `arr` 被限制在 0xFFFF。

### BSP_TIMER_Stop

```c
error_t BSP_TIMER_Stop(BSP_TIMER_Handle_TypeDef* ptimer);
```

停止中断、停止已启动的 PWM 通道、反初始化定时器、从实例表注销，并把句柄里的频率、分频、回调全部清零。

它注销的是整个句柄，不是“暂停计数”。停止后再想用，必须重新 `Init` 加 `Start`。

### BSP_TIMER_Set_Update_Event_Handler

```c
error_t BSP_TIMER_Set_Update_Event_Handler(BSP_TIMER_Handle_TypeDef* ptimer, BSP_TIMER_Event_Handler_TypeDef handler);
```

设置更新中断回调，在 `BSP_TIMER_EVENT_UPDATE` 时被调用。

### BSP_TIMER_Set_Trigger_Event_Handler

```c
error_t BSP_TIMER_Set_Trigger_Event_Handler(BSP_TIMER_Handle_TypeDef* ptimer, BSP_TIMER_Event_Handler_TypeDef handler);
```

设置触发事件回调，在 `BSP_TIMER_EVENT_TRIGGER` 时被调用。

### BSP_TIMER_HAL_Tick_Handler

```c
void BSP_TIMER_HAL_Tick_Handler(TIM_HandleTypeDef* htim, BSP_TIMER_Event_TypeDef event);
```

中断分发入口，按 HAL 句柄找到对应句柄再调用回调。回调运行在中断上下文，里面不要做阻塞操作。

这个函数当前没有被任何地方调用。要让它生效，需要在工程里实现 `HAL_TIM_PeriodElapsedCallback`，把本模块关心的定时器转发进来：

```c
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef* htim)
{
    if (htim->Instance == TIM6) { HAL_IncTick(); return; }   /* 时基 */
    BSP_TIMER_HAL_Tick_Handler(htim, BSP_TIMER_EVENT_UPDATE);
}
```

注意 `main.c` 里已经有一个只处理 TIM6 的实现，补转发时要合并进去，不要重复定义。

### BSP_TIMER_Error_Handler

```c
void BSP_TIMER_Error_Handler(TIM_HandleTypeDef* htim, uint32_t error);
```

记录错误并清除捕获比较溢出、刹车等标志位。同样需要自己在 HAL 的错误回调里转发。

### BSP_TIMER_Find_Instance_By_HAL

```c
BSP_TIMER_Handle_TypeDef* BSP_TIMER_Find_Instance_By_HAL(TIM_HandleTypeDef* htim);
```

由 HAL 句柄反查模块句柄，找不到返回 `NULL`。

## PWM 接口

以下四个函数只能在 `BSP_TIMER_MODE_PWM` 或 `BSP_TIMER_MODE_PWM_IT` 下调用，模式不对会触发断言。

### BSP_TIMER_PWM_Channel_Init

```c
error_t BSP_TIMER_PWM_Channel_Init(BSP_TIMER_Handle_TypeDef* ptimer, BSP_TIMER_Channel_Mask_TypeDef channels);
```

把指定通道配置成 PWM1 模式、高电平有效、初始占空比为 0，并把通道记进 `pwm_ch_mask`。必须先调用它，否则 `PWM_Start` 会拒绝启动。

### BSP_TIMER_PWM_Start

```c
error_t BSP_TIMER_PWM_Start(BSP_TIMER_Handle_TypeDef* ptimer, BSP_TIMER_Channel_Mask_TypeDef channels);
```

启动指定通道。通道没有 `Init` 过时返回 `ERR_FALSE_PARAMETER`。

### BSP_TIMER_PWM_Stop

```c
error_t BSP_TIMER_PWM_Stop(BSP_TIMER_Handle_TypeDef* ptimer, BSP_TIMER_Channel_Mask_TypeDef channels);
```

停止指定通道。停止不会清掉已经写入的比较值，重新 `Start` 会接着上次的占空比输出。

### BSP_TIMER_PWM_Set_Compare

```c
error_t BSP_TIMER_PWM_Set_Compare(BSP_TIMER_Handle_TypeDef* ptimer, float percent, BSP_TIMER_Channel_Mask_TypeDef channels);
```

按占空比设置比较值，`percent` 取 0.0 到 1.0。内部按 `(arr + 1) * percent` 换算成计数值，可以一次给多个通道设同一个占空比。

## 使用示例

普通定时中断：

```c
static BSP_TIMER_Handle_TypeDef t_ctrl;

static void ctrl_loop(void) { /* 1kHz 控制环 */ }

BSP_TIMER_Init(&t_ctrl, &htim1, BSP_TIMER_MODE_BASE);
BSP_TIMER_Set_Update_Event_Handler(&t_ctrl, ctrl_loop);
BSP_TIMER_Start(&t_ctrl, 1000);
```

PWM 输出：

```c
static BSP_TIMER_Handle_TypeDef t_pwm;

BSP_TIMER_Init(&t_pwm, &htim3, BSP_TIMER_MODE_PWM);
BSP_TIMER_Start(&t_pwm, 20000);
BSP_TIMER_PWM_Channel_Init(&t_pwm, BSP_TIMER_CH1);
BSP_TIMER_PWM_Start(&t_pwm, BSP_TIMER_CH1);
BSP_TIMER_PWM_Set_Compare(&t_pwm, 0.5f, BSP_TIMER_CH1);
```

## 注意事项

1. 顺序固定为 `Init`、`Start`、通道 `Init`、通道 `Start`、`Set_Compare`。顺序反了要么被返回值拦住，要么触发断言。
2. 同一个 HAL 定时器只应当绑定一个 `BSP_TIMER_Handle_TypeDef`。实例表按句柄指针判重，不按硬件实例判重，两套句柄绑同一个 `htim` 不会报错，会互相踩配置。
3. `Stop` 之后句柄被注销且回调被清空，不能直接再 `Start`。
4. 更新中断频率与 PWM 频率由同一个 `psc` 与 `arr` 决定，二者必然相等。需要不同频率时只能用两路定时器，或者在中断里软件分频。
5. `pwm_ch_mask` 在头文件里被声明成 `bool`，而代码里按位写掩码。这会导致只有 CH1 能被正确记住，操作 CH2 到 CH4 时 `PWM_Start` 会误报 `ERR_FALSE_PARAMETER`。目前只用到 CH1 时不受影响；要用多通道，需要把该成员的类型改成 `uint8_t` 或 `uint32_t`。
6. 每个返回 `error_t` 的函数都应当检查返回值。
