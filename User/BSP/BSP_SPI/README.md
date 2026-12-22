# BSP_SPI 高速串行总线

对 HAL SPI 的 DMA 封装。提供同步与异步两组收发接口，异步侧用对象池加队列做缓冲，片选可以走软件 GPIO 也可以走硬件 NSS。

## 文件

```
BSP_SPI/
├── Inc/bsp_spi.h
└── Src/bsp_spi.c
```

## 容量常量

| 宏 | 值 | 含义 |
| --- | --- | --- |
| `BSP_SPI_MAX_INSTANCE` | 5 | 同时可登记的实例数 |
| `BSP_SPI_TX_QUEUE_LEN` | 8 | 异步发送排队深度 |
| `BSP_SPI_RX_QUEUE_LEN` | 8 | 异步接收排队深度 |
| `BSP_SPI_TXRX_QUEUE_LEN` | 8 | 异步全双工排队深度 |
| `BSP_SPI_TX_POOL_COUNT` | 4 | 发送缓冲池块数 |
| `BSP_SPI_TX_POOL_SIZE` | 64 | 单块发送缓冲字节数 |
| `BSP_SPI_RX_POOL_COUNT` | 4 | 接收缓冲池块数 |
| `BSP_SPI_RX_POOL_SIZE` | 64 | 单块接收缓冲字节数 |

异步接口一次能处理的数据量受池块大小限制。三个异步接口在超长时的表现并不一致：

| 接口 | 长度超过池块时返回 |
| --- | --- |
| `BSP_SPI_Transmit_Async` | `ERR_OVERSIZE` |
| `BSP_SPI_Receive_Async` | `ERR_FALSE_PARAMETER` |
| `BSP_SPI_Transmit_Receive_Async` | `ERR_OVERSIZE` |

需要更长的报文就改池尺寸宏，或者改用同步接口。

## 数据类型

### BSP_SPI_Handle_TypeDef

用户只负责提供一个这种类型的变量，内容由模块管理。头文件把内部字段全部公开了，正常使用不需要碰。

### BSP_SPI_Mode_TypeDef

取值复用 HAL：两线全双工、两线只发、两线只收、单线。

### BSP_SPI_DataSize_TypeDef

4 到 32 位的数据宽度，取值与 HAL 的 `SPI_DATASIZE_*` 一一对应。常规外设用 8 位。

### BSP_SPI_Rx_Event_TypeDef

异步接收完成事件：

| 成员 | 含义 |
| --- | --- |
| `data` | 接收到的数据地址，指向内部池 |
| `size` | 接收长度 |
| `tag` | 调用 `Receive_Async` 时传入的标记，原样带回 |
| `owner` | 内部归属指针，不要改写 |

### BSP_SPI_Callback_TypeDef

```c
typedef void (*BSP_SPI_Callback_TypeDef)(void);
```

无参数回调，运行在中断上下文。

## 初始化与启停

### BSP_SPI_Init

```c
error_t BSP_SPI_Init(BSP_SPI_Handle_TypeDef* handle, SPI_HandleTypeDef* hspi,
                     BSP_GPIO_Handle_TypeDef* cs_gpio, GPIO_TypeDef* port, uint16_t pin);
```

清零句柄、绑定 HAL SPI、绑定片选句柄并把片选引脚初始化成普通 GPIO。这一步只登记，不配置 SPI 也不上电。

`cs_gpio` 由调用者提供存储，函数内部会调用 `BSP_GPIO_Init` 把它和后面的端口、引脚绑起来。

### BSP_SPI_Start_Software

```c
error_t BSP_SPI_Start_Software(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Mode_TypeDef mode,
                               BSP_SPI_DataSize_TypeDef size, uint32_t baud_max);
```

软件片选模式。片选引脚保持普通推挽输出，由驱动在每次传输前后自己拉低拉高。

`baud_max` 是波特率上限，驱动会从 256 分频往上找第一个不超过该值的分频比。找不到返回 `ERR_UNKNOWN`。

固定配置：主机模式，低电平空闲，第一个边沿采样，MSB 先行，禁用 TI 模式与硬件 CRC，FIFO 阈值 1 个数据，收发 CRC 初值全零，片选脉冲关闭。

### BSP_SPI_Start_Hardware

```c
error_t BSP_SPI_Start_Hardware(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Mode_TypeDef mode,
                               BSP_SPI_DataSize_TypeDef size, uint32_t baud_max);
```

硬件 NSS 模式。SPI 使用硬件片选输出，片选引脚会被切换成复用推挽并配上对应 SPI 的复用号。

### BSP_SPI_Stop

```c
error_t BSP_SPI_Stop(BSP_SPI_Handle_TypeDef* handle);
```

拉高片选、中止并反初始化 SPI、归还所有池块、清空四个队列、注销实例，最后把句柄整体清零。

清零意味着 `hspi`、`cs_gpio` 都会丢，停止后要继续用必须重新 `Init` 加 `Start`。

## 同步接口

三个同步函数都是阻塞式，内部用静态信号量等待 DMA 完成，超时单位为毫秒。

### BSP_SPI_Transmit

```c
error_t BSP_SPI_Transmit(BSP_SPI_Handle_TypeDef* handle, uint8_t* data, uint16_t data_size, uint32_t timeout);
```

发送一段数据。软件片选模式下会自动包住片选。

### BSP_SPI_Receive

```c
error_t BSP_SPI_Receive(BSP_SPI_Handle_TypeDef* handle, uint8_t* data, uint16_t data_size, uint32_t timeout);
```

接收一段数据。

### BSP_SPI_Transmit_Receive

```c
error_t BSP_SPI_Transmit_Receive(BSP_SPI_Handle_TypeDef* handle, uint8_t* rx_data,
                                 uint8_t* tx_data, uint16_t data_size, uint32_t timeout);
```

全双工，收发等长。注意参数顺序是先接收缓冲区后发送缓冲区，与很多库相反。

三者共同的返回约定：

| 返回值 | 含义 |
| --- | --- |
| `ERR_NONE` | 成功 |
| `ERR_FALSE_PARAMETER` | 指针为空、长度为 0 或超时为 0 |
| `ERR_DEVICE_BUSY` | 总线上已有传输在进行 |
| `ERR_TASKTIMEOUT` | 等待超时，内部已中止 DMA 并释放片选 |
| `ERR_LOW_LAYER` | DMA 启动失败，或传输期间发生了总线错误 |

同一时刻只允许一个传输，同步与异步之间也互斥。

## 异步接口

异步接口把数据拷进内部池后立刻返回，完成情况通过回调或者接收事件队列通知。

### BSP_SPI_Transmit_Async

```c
error_t BSP_SPI_Transmit_Async(BSP_SPI_Handle_TypeDef* handle, uint8_t* data, uint16_t data_size);
```

拷贝到发送池后启动。长度超过 `BSP_SPI_TX_POOL_SIZE` 返回 `ERR_OVERSIZE`，池块用完返回 `ERR_DEVICE_BUSY`，队列满了返回 `ERR_OVERSIZE` 并置 `is_overflow`。### BSP_SPI_Receive_Async

```c
error_t BSP_SPI_Receive_Async(BSP_SPI_Handle_TypeDef* handle, uint16_t size, void* tag);
```

启动一次异步接收。接收完成后事件会带着 `tag` 出现在接收完成队列里。

### BSP_SPI_Transmit_Receive_Async

```c
error_t BSP_SPI_Transmit_Receive_Async(BSP_SPI_Handle_TypeDef* handle, uint8_t* rx_data,
                                       uint8_t* tx_data, uint16_t data_size);
```

异步全双工。数据同样先拷进池，长度上限按接收池的大小判断。

### BSP_SPI_Rx_Wait

```c
error_t BSP_SPI_Rx_Wait(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Rx_Event_TypeDef* ev, uint32_t timeout);
```

等待一个接收完成事件。参数 `timeout` 的单位是 FreeRTOS 时钟节拍，本工程节拍率配成 1000，也就是 1 个节拍等于 1 毫秒，数值上可以直接当毫秒用。超时返回 `ERR_TASKTIMEOUT`，传 `portMAX_DELAY` 表示一直等。

事件里的 `data` 指向内部池，必须在用完之后调用 `BSP_SPI_Rx_Release` 归还，否则池块会耗尽。

### BSP_SPI_Rx_Release

```c
void BSP_SPI_Rx_Release(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Rx_Event_TypeDef* ev);
```

归还池块并清空事件里的指针。

## 回调注册

### BSP_SPI_Set_Tx_Callback

```c
error_t BSP_SPI_Set_Tx_Callback(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Callback_TypeDef task);
```

注册异步发送完成回调，每次异步发送结束时在中断里调用一次。

### BSP_SPI_Set_Rx_Callback

```c
error_t BSP_SPI_Set_Rx_Callback(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Callback_TypeDef task);
```

注册异步接收完成回调。

### BSP_SPI_Set_TxRx_Callback

```c
error_t BSP_SPI_Set_TxRx_Callback(BSP_SPI_Handle_TypeDef* handle, BSP_SPI_Callback_TypeDef task);
```

注册异步全双工完成回调。

回调只是通知，真正取数据仍然要走 `BSP_SPI_Rx_Wait`。

## HAL 回调接线

四个函数要自己接到工程里的 HAL 回调：

```c
void BSP_SPI_Tx_Callback(SPI_HandleTypeDef* hspi);
void BSP_SPI_Rx_Callback(SPI_HandleTypeDef* hspi);
void BSP_SPI_TxRx_Callback(SPI_HandleTypeDef* hspi);
void BSP_SPI_Error_Callback(SPI_HandleTypeDef* hspi);
```

对应关系：

| 本模块函数 | 应放进 |
| --- | --- |
| `BSP_SPI_Tx_Callback` | `HAL_SPI_TxCpltCallback` |
| `BSP_SPI_Rx_Callback` | `HAL_SPI_RxCpltCallback` |
| `BSP_SPI_TxRx_Callback` | `HAL_SPI_TxRxCpltCallback` |
| `BSP_SPI_Error_Callback` | `HAL_SPI_ErrorCallback` |

当前仓库里没有任何文件实现这四个 HAL 回调，所以必须自己补上，否则同步接口会一直等到超时，异步接口永远收不到完成事件。

错误回调会清上溢与模式错误标志、中止 DMA、归还所有池块、清空待处理队列，并唤醒所有正在等待的同步调用者。

## 使用示例

同步收发的常见写法：

```c
static BSP_SPI_Handle_TypeDef spi3;
static BSP_GPIO_Handle_TypeDef cs;

BSP_SPI_Init(&spi3, &hspi3, &cs, GPIOA, GPIO_PIN_15);
BSP_SPI_Start_Software(&spi3, BSP_SPI_MODE_2LINES, BSP_SPI_DATASIZE_8BIT, 17000000);

uint8_t tx[2] = {0x03, 0x00};
uint8_t rx[4] = {0};
BSP_SPI_Transmit_Receive(&spi3, rx, tx, 2, 100);
```

## 注意事项

1. 顺序固定为 `Init`、`Start_Software` 或 `Start_Hardware`，之后才能收发。
2. `Stop` 会清空整个句柄，不能当成“暂停”使用。
3. 异步接收事件里的缓冲区必须归还，否则四次之后池就空了。
4. 异步数据的最大长度是 64 字节，超长请走同步接口或加大池尺寸。
5. SPI 走 DMA，收发缓冲区必须在 DMA 可访问的 RAM 区。本工程链接脚本把 `.data` 与 `.bss` 放在 RAM_D1，普通全局变量可以直接用；本模块把内部收发缓冲放在栈上或驱动自带的池里，不涉及该问题。
6. 每个返回 `error_t` 的函数都应当检查返回值。
