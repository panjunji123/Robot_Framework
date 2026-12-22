# BSP_UART 串口

在 HAL 之上提供同步与异步两种收发方式，全部走 DMA，收发都用环形缓冲区与信号量，适合 FreeRTOS 下多任务共享一个串口。

## 文件

```
BSP_UART/
├── Inc/bsp_uart.h
└── Src/bsp_uart.c
```

## 设计要点

- 发送两条路径：同步阻塞与异步。异步再分内部缓冲区与外部缓冲区两种，前者把数据拷进内部环形缓冲区，后者直接用调用者的指针做零拷贝。
- 接收统一走 DMA 环形缓冲区，靠 `HAL_UARTEx_ReceiveToIdle_DMA` 的 IDLE 事件推进头部指针。
- 同一时刻只允许一个发送操作、一个接收操作，冲突时返回 `ERR_DEVICE_BUSY`。
- 接收不可并发，发送在一定范围内可以并发，异步发送排队在内部队列里。

## 数据类型

### BSP_UART_Handle_TypeDef

用户不需要填任何成员，`BSP_UART_Init` 会清零并绑定。常看的几个字段：

| 成员 | 含义 |
| --- | --- |
| `huart_managed` | 绑定的 HAL 串口句柄 |
| `rx_ringbuf` / `tx_ringbuf` | 收发环形缓冲区 |
| `err_auto_clr_mask` | 允许自动清除的错误掩码 |
| `event_handler` | 事件回调 |
| `rx_handler` | 异步接收回调 |
| `rx_fifo_thresh` | 接收触发阈值 |

### BSP_UART_Event_TypeDef

| 取值 | 含义 |
| --- | --- |
| `BSP_UART_ERROR_OCCUR` | 出现了无法自动清除的错误 |
| `BSP_UART_TRANSMIT_COMPLETE` | 发送完成 |
| `BSP_UART_ON_RECEIVE` | 触发接收事件 |

### 回调类型

```c
typedef void (*BSP_UART_Event_Handler_TypeDef)(BSP_UART_Event_TypeDef event);
typedef int  (*BSP_UART_Rx_Handler_TypeDef)(uint16_t nbytes_avail);
```

接收回调的返回值当前没有被使用，返回 1 即可。回调都运行在中断上下文。

## 用户接口

### BSP_UART_Init

```c
error_t BSP_UART_Init(BSP_UART_Handle_TypeDef* handle,
                      UART_HandleTypeDef* phuart,
                      uint8_t* rx_buf, uint16_t rx_buf_size,
                      uint8_t* tx_buf, uint16_t tx_buf_size);
```

清零句柄，绑定 HAL 串口与收发缓冲区。缓冲区可以传空指针，此时对应的收发能力不可用。

这一步不碰硬件，也不置初始化标志。

### BSP_UART_Start

```c
error_t BSP_UART_Start(BSP_UART_Handle_TypeDef* handle, uint32_t baudrate);
```

登记实例、配置 8 位数据宽度、1 位停止位、无校验、收发模式、无硬件流控、16 倍过采样，调用 `HAL_UART_Init`，再创建发送队列。

实例表最多 8 个，满了返回 `ERR_OVERSIZE`。

重要：这个函数的断言条件里包含 `handle->is_inited`，而这个标志要等函数执行到最后才被置位，`Init` 又刚把句柄清零，所以第一次调用 `Start` 时断言必然不成立。断言开启时会被停机；要正常使用，要么关掉断言，要么先把这个问题修掉。这一篇只描述现状，不涉及改动。

### BSP_UART_Stop

```c
error_t BSP_UART_Stop(BSP_UART_Handle_TypeDef* handle);
```

反初始化串口并从实例表移除，返回 `ERR_NONE`；句柄不在表里时返回 `ERR_FALSE_PARAMETER`。

### BSP_UART_Set_Event_Handler

```c
void BSP_UART_Set_Event_Handler(BSP_UART_Handle_TypeDef* handle, BSP_UART_Event_Handler_TypeDef handler);
```

登记事件回调。目前只有自动清错流程里会在有错误没能清掉时回调 `BSP_UART_ERROR_OCCUR`。

### BSP_UART_Set_Err_Auto_Clr

```c
void BSP_UART_Set_Err_Auto_Clr(BSP_UART_Handle_TypeDef* handle, uint32_t error_mask);
```

设置哪些错误允许自动清除。掩码取值沿用 HAL 的 `HAL_UART_ERROR_*`。清除后会顺带把接收 DMA 重启一次。

### BSP_UART_Transmit_Sync

```c
error_t BSP_UART_Transmit_Sync(BSP_UART_Handle_TypeDef* handle, uint8_t* data, uint16_t size, uint32_t timeout);
```

同步发送，超时单位为毫秒。函数会清一次数据缓存、启动 DMA 发送、再等发送完成信号量。

返回 `ERR_NONE` 成功，`ERR_DEVICE_BUSY` 表示已有发送在进行，`ERR_TASKTIMEOUT` 表示超时，`ERR_LOW_LAYER` 表示底层启动失败。

超时后函数会直接返回，但底层 DMA 没有被主动中止，缓冲区内容在超时期间不能复用。

### BSP_UART_Transmit_Async

```c
error_t BSP_UART_Transmit_Async(BSP_UART_Handle_TypeDef* handle, const uint8_t* data, uint16_t size);
```

异步发送，先把数据复制进内部发送环形缓冲区再发出。数据可能被拆成两段以处理环绕，两段都成功才返回 `ERR_NONE`。

缓冲区不够时返回 `ERR_OVERSIZE`，此时不会有任何数据被写入。

### BSP_UART_Transmit_Ex_Async

```c
error_t BSP_UART_Transmit_Ex_Async(BSP_UART_Handle_TypeDef* handle, uint8_t* data, uint16_t size);
```

异步发送的零拷贝版本，直接发送调用者给的指针。调用者必须保证数据在整个发送期间不被改写。

如果当前已有发送在跑，这次请求会进发送队列排队而不是立即失败。

### BSP_UART_Receive_Sync

```c
error_t BSP_UART_Receive_Sync(BSP_UART_Handle_TypeDef* handle, uint16_t fifo_thresh, uint32_t timeout);
```

阻塞接收。函数在缓冲区里可读字节数达到 `fifo_thresh` 之前一直阻塞，超时单位为毫秒。

返回 `ERR_NONE` 表示已经可以读，`ERR_TASKTIMEOUT` 表示超时，`ERR_DEVICE_BUSY` 表示已有接收在进行或正在中止。

注意：它只负责“等到有数据”，真正的数据要用 `BSP_UART_Get_FIFO_Avail` 查长度再 `BSP_UART_Read_FIFO` 取出来。

由于 IDLE 事件的存在，实际可读字节数可能大于阈值。

### BSP_UART_Receive_Async

```c
error_t BSP_UART_Receive_Async(BSP_UART_Handle_TypeDef* handle, uint16_t fifo_thresh, BSP_UART_Rx_Handler_TypeDef rx_cb_func);
```

异步接收。可用字节数达到阈值后调用 `rx_cb_func`，参数是当前可用字节数。回调里应当把数据读走，否则缓冲区会一直涨到满。

### BSP_UART_Abort_Receive

```c
error_t BSP_UART_Abort_Receive(BSP_UART_Handle_TypeDef* handle);
```

中止当前接收，同步与异步都适用。会中止 HAL 接收、唤醒正阻塞的同步接收者，并清掉接收状态。

### BSP_UART_Get_FIFO_Avail

```c
error_t BSP_UART_Get_FIFO_Avail(BSP_UART_Handle_TypeDef* handle, uint16_t* nbytes_avail);
```

查询缓冲区里可读的字节数。没有配置接收缓冲区时返回 `ERR_FALSE_PARAMETER`。

### BSP_UART_Read_FIFO

```c
error_t BSP_UART_Read_FIFO(BSP_UART_Handle_TypeDef* handle, uint8_t* dest, uint16_t readout_size);
```

从缓冲区读走数据并释放空间。请求长度大于可读量时只取走现有的部分，不做等长保证。

### BSP_UART_Clr_Error

```c
error_t BSP_UART_Clr_Error(BSP_UART_Handle_TypeDef* handle);
```

按 `err_auto_clr_mask` 清除外设错误，清不掉的通过事件回调上报，然后尝试重启接收 DMA。

## HAL 回调接线

三个函数必须自己接到 HAL 的回调里才会生效，本仓库目前还没有接：

```c
void BSP_UART_HAL_Rx_Event_Handler(UART_HandleTypeDef* huart, uint16_t size);
void BSP_UART_HAL_Tx_Cplt_Handler(UART_HandleTypeDef* huart);
void BSP_UART_HAL_Error_Handler(UART_HandleTypeDef* huart);
```

对应关系：

| 本模块函数 | 应放进 |
| --- | --- |
| `BSP_UART_HAL_Rx_Event_Handler` | `HAL_UARTEx_RxEventCallback` |
| `BSP_UART_HAL_Tx_Cplt_Handler` | `HAL_UART_TxCpltCallback` |
| `BSP_UART_HAL_Error_Handler` | `HAL_UART_ErrorCallback` |

写法示例：

```c
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef* huart, uint16_t Size)
{
    BSP_UART_HAL_Rx_Event_Handler(huart, Size);
}
```

这三个处理函数在遍历实例表时没有先判断表项是否为空，直接解引用 `s_inited_uart_handle[i]->huart_managed`。表里只要有一格是空的就会访问空指针。使用前要留意这一点。

## 使用示例

```c
static BSP_UART_Handle_TypeDef uart2;
static uint8_t rx_buf[256];
static uint8_t tx_buf[256];

BSP_UART_Init(&uart2, &huart2, rx_buf, sizeof(rx_buf), tx_buf, sizeof(tx_buf));
BSP_UART_Start(&uart2, 115200);

BSP_UART_Transmit_Async(&uart2, (uint8_t*)"hello\r\n", 7);

uint16_t n = 0;
if (BSP_UART_Get_FIFO_Avail(&uart2, &n) == ERR_NONE && n > 0)
{
    uint8_t tmp[32];
    BSP_UART_Read_FIFO(&uart2, tmp, n > sizeof(tmp) ? sizeof(tmp) : n);
}
```

## 注意事项

1. 必须依次 `Init`、`Start`，之后才能收发。
2. 接收缓冲区要足够大。缓冲区满后旧数据不会撑爆内存，但也意味着数据会丢。
3. 同步发送与异步发送互斥，不要在同一串口上并发调用。
4. 串口发送走 DMA，数据缓冲区必须放在 DMA 可访问的 RAM 区。本工程的链接脚本里 `.data` 与 `.bss` 都放在 RAM_D1，DMA 可以访问，普通全局变量即可。
5. 每个返回 `error_t` 的函数都应当检查返回值。
