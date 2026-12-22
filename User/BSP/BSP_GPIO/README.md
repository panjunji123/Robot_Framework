# BSP_GPIO 引脚控制

对 HAL 的 GPIO 读写做一层薄封装，把端口号与引脚号绑进一个句柄，并为外部中断提供回调分发。

## 文件

```
BSP_GPIO/
├── Inc/bsp_gpio.h
└── Src/bsp_gpio.c
```

## 数据类型

### BSP_GPIO_Handle_TypeDef

| 成员 | 含义 |
| --- | --- |
| `port` | 端口基地址，例如 `GPIOA` |
| `pin` | 引脚掩码，必须是单个引脚，例如 `GPIO_PIN_5` |
| `gpio_callback` | 外部中断回调，可为空 |
| `is_inited` | 初始化标志 |

### BSP_GPIO_State_TypeDef

电平枚举，三个取值：`BSP_GPIO_PIN_LOW`、`BSP_GPIO_PIN_HIGH`、`BSP_GPIO_PIN_ERROR`。前两个的数值直接复用 `GPIO_PIN_RESET` 与 `GPIO_PIN_SET`，所以可以和 HAL 的引脚状态互相强制转换。`BSP_GPIO_PIN_ERROR` 只在枚举里占位，现有函数不会返回它。

### BSP_GPIO_Callback_TypeDef

```c
typedef void (*BSP_GPIO_Callback_TypeDef)(uint16_t gpio_pin);
```

回调参数是触发中断的引脚掩码，不是句柄。

## 用户接口

### BSP_GPIO_Init

```c
error_t BSP_GPIO_Init(BSP_GPIO_Handle_TypeDef* gpio, GPIO_TypeDef* port, uint16_t pin);
```

绑定端口与引脚并清零句柄。`pin` 必须是 2 的整数次幂，也就是单个引脚，同时传多个引脚会返回 `ERR_FALSE_PARAMETER`。

这个函数不配置引脚模式，复用、上下拉、输出类型、中断线依旧由 CubeMX 生成的 `MX_GPIO_Init` 负责。

### BSP_GPIO_Write

```c
error_t BSP_GPIO_Write(BSP_GPIO_Handle_TypeDef* gpio, BSP_GPIO_State_TypeDef state);
```

写电平。`state` 只能是高或低，传 `BSP_GPIO_PIN_ERROR` 返回 `ERR_FALSE_PARAMETER`，句柄未初始化返回 `ERR_UNKNOWN`。

### BSP_GPIO_Toggle

```c
error_t BSP_GPIO_Toggle(BSP_GPIO_Handle_TypeDef* gpio);
```

翻转电平，返回 `ERR_NONE`。

调用前请注意：当前实现里的断言条件写成了“未初始化才放行”，也就是句柄已经正常初始化后调用这个函数反而会触发断言。断言处于开启状态时会被停机，所以这个函数在使用前需要先确认断言策略，或者改用两次 `BSP_GPIO_Write`。

### BSP_GPIO_Read_Pin

```c
BSP_GPIO_State_TypeDef BSP_GPIO_Read_Pin(BSP_GPIO_Handle_TypeDef* gpio);
```

读引脚电平，返回 `BSP_GPIO_PIN_LOW` 或 `BSP_GPIO_PIN_HIGH`。没有错误码，参数非法时靠断言拦截。

### BSP_GPIO_Register_Exti_Callback

```c
error_t BSP_GPIO_Register_Exti_Callback(BSP_GPIO_Handle_TypeDef* gpio, BSP_GPIO_Callback_TypeDef callback);
```

给某个引脚登记外部中断回调，返回 `ERR_NONE`。

内部是一张以引脚编号为下标的全局表，共 16 项，对应 PXn 的 n。因此同一编号的引脚在整个芯片上只能登记一个，例如登记了 PA11 之后，再登记 PB11 会覆盖前者。这是硬件中断线的限制，不是实现缺陷。

### BSP_GPIO_Callback

```c
void BSP_GPIO_Callback(uint16_t pin);
```

中断分发入口。需要在工程里自己实现 `HAL_GPIO_EXTI_Callback`，把 HAL 传进来的引脚掩码转交给这个函数：

```c
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    BSP_GPIO_Callback(GPIO_Pin);
}
```

当前仓库里没有任何文件实现 `HAL_GPIO_EXTI_Callback`，也没有调用 `BSP_GPIO_Callback`，所以外部中断回调要自己接上才会生效。回调运行在中断上下文，内部不要再做阻塞调用。

## 使用示例

```c
static BSP_GPIO_Handle_TypeDef led;

BSP_GPIO_Init(&led, GPIOB, GPIO_PIN_0);
BSP_GPIO_Write(&led, BSP_GPIO_PIN_HIGH);
```

## 注意事项

1. 先 `BSP_GPIO_Init` 再调用其余接口，未初始化时返回 `ERR_UNKNOWN` 或触发断言。
2. 本模块只做电平读写，引脚方向与复用配置在 CubeMX 里完成。
3. 外部中断回调需要自己把 `HAL_GPIO_EXTI_Callback` 接到 `BSP_GPIO_Callback`。
4. 每个返回 `error_t` 的函数都应当检查返回值，这是本工程的统一约定。
