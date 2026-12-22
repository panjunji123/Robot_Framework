# BSP_FDCAN 片上 CAN

对片上 FDCAN 外设的封装。用 FreeRTOS 静态队列在发送与接收两侧做缓冲，波特率由参数自适应计算，错误处理只关心总线离线。

## 文件

```
BSP_FDCAN/
├── Inc/bsp_fdcan.h
└── Src/bsp_fdcan.c
```

## 数据类型

### BSP_FDCAN_Msg_TypeDef

一帧报文，收发共用：

| 成员 | 含义 |
| --- | --- |
| `id` | 帧 ID，标准帧 11 位，扩展帧 29 位 |
| `data[8]` | 数据域，经典 CAN 最长 8 字节 |
| `len` | 实际数据长度 |
| `is_extended` | 真为扩展帧 |
| `is_remote` | 真为远程帧 |

### BSP_FDCAN_Mode_TypeDef

取值直接复用 HAL 的 `FDCAN_MODE_*`：正常、受限、总线监听、内部回环、外部回环。

### BSP_FDCAN_BaudRate_TypeDef

只提供四档：125k、250k、500k、1M。

### BSP_FDCAN_Handle_TypeDef

用户只负责提供一个这种类型的变量，内容由模块管理。常用的可读成员：

| 成员 | 含义 |
| --- | --- |
| `tx_queue` / `rx_queue` | 内部收发队列句柄 |
| `is_tx_overflow` | 发送队列曾溢出 |
| `is_rx_overflow` | 接收队列曾溢出 |
| `is_bus_off` | 总线离线 |
| `baud_rate` | 当前波特率 |

## 用户接口

### BSP_FDCAN_Init

```c
error_t BSP_FDCAN_Init(BSP_FDCAN_Handle_TypeDef* pfdcan, FDCAN_HandleTypeDef* hfdcan);
```

绑定 HAL 句柄并登记实例。实例表最多 3 个，对应 FDCAN1 到 FDCAN3。

调用前句柄必须已经清零，否则会触发“重复初始化”的断言并返回 `ERR_UNKNOWN`。全局变量本身就是零初始化，机脚上定义即可。

### BSP_FDCAN_Start

```c
error_t BSP_FDCAN_Start(BSP_FDCAN_Handle_TypeDef* pfdcan, BSP_FDCAN_BaudRate_TypeDef baud, BSP_FDCAN_Mode_TypeDef mode);
```

创建收发队列、计算波特率参数、填充 HAL 初始化结构、启动外设、开中断。

波特率参数是按实际 FDCAN 时钟搜索得到的，不依赖 CubeMX 里的预分频配置。搜索失败时会退回用现有的 HAL 参数反推实际波特率，并在末尾把 `baud_rate` 更新为真实值。

固定配置：经典帧格式，自动重传开启，标准滤波器 128 条，扩展滤波器 64 条，发送 FIFO 32 个元素，收发 FIFO 各 8 个元素，帧数据长度 8 字节。三路 FDCAN 的报文 RAM 偏移分别写成 0、853、1706。

启动时会自动加两条接受全部的滤波器：扩展帧进 FIFO1，标准帧进 FIFO0。

重复 `Start` 会触发断言并返回 `ERR_UNKNOWN`。

### BSP_FDCAN_Stop

```c
error_t BSP_FDCAN_Stop(BSP_FDCAN_Handle_TypeDef* pfdcan);
```

停外设、关中断、注销实例、反初始化，并清空两个队列句柄与溢出标志。句柄的 `is_inited` 会被清零，再次使用要重新 `Init`。

### BSP_FDCAN_Transmit_Async

```c
error_t BSP_FDCAN_Transmit_Async(BSP_FDCAN_Handle_TypeDef* pfdcan, const BSP_FDCAN_Msg_TypeDef* msg);
```

异步发送。先把消息压进发送队列，再把队列里的消息尽量塞进硬件发送 FIFO。

返回 `ERR_NONE` 表示已经入队，`ERR_OVERSIZE` 表示队列已满并会置起 `is_tx_overflow`。

数据是拷贝进队列的，函数返回后调用者可以立即复用原缓冲区。

### BSP_FDCAN_Config_Filter_Std_Accept_All

```c
error_t BSP_FDCAN_Config_Filter_Std_Accept_All(BSP_FDCAN_Handle_TypeDef* pfdcan, uint32_t filter_index, uint8_t fifo);
```

配置一条接受全部标准帧的滤波器。`filter_index` 取 0 到 127，`fifo` 传 0 进 FIFO0，非 0 进 FIFO1。

### BSP_FDCAN_Config_Filter_Ext_Accept_All

```c
error_t BSP_FDCAN_Config_Filter_Ext_Accept_All(BSP_FDCAN_Handle_TypeDef* pfdcan, uint32_t filter_index, uint8_t fifo);
```

同上，接受全部扩展帧，`filter_index` 取 0 到 63。

### 中断回调

```c
void BSP_FDCAN_HAL_Rx_Handler_FIFO0(FDCAN_HandleTypeDef* hfdcan);
void BSP_FDCAN_HAL_Rx_Handler_FIFO1(FDCAN_HandleTypeDef* hfdcan);
void BSP_FDCAN_HAL_Tx_Handler(FDCAN_HandleTypeDef* hfdcan);
void BSP_FDCAN_Error_Handler(FDCAN_HandleTypeDef* hfdcan, uint32_t error_code);
```

这四个函数要在工程里接到 HAL 的对应回调上：

| 本模块函数 | 应放进 |
| --- | --- |
| `BSP_FDCAN_HAL_Rx_Handler_FIFO0` | `HAL_FDCAN_RxFifo0Callback` |
| `BSP_FDCAN_HAL_Rx_Handler_FIFO1` | `HAL_FDCAN_RxFifo1Callback` |
| `BSP_FDCAN_HAL_Tx_Handler` | `HAL_FDCAN_TxBufferCompleteCallback` |
| `BSP_FDCAN_Error_Handler` | `HAL_FDCAN_ErrorCallback` |

接收回调把 FIFO 里的消息搬进接收队列，队列满时置 `is_rx_overflow` 并丢弃这一帧。发送回调在硬件 FIFO 有空位时继续把队列里的消息搬进去。

错误回调只对总线离线做处理：置 `is_bus_off` 并清掉离线的初始位，其余错误只清标志。

当前仓库里这四个 HAL 回调都没有实现，`User/Driver/Can_Manager` 只是调用了本模块的收发接口。要真正收发到帧，必须自己补上这四段转发。

## 使用示例

```c
static BSP_FDCAN_Handle_TypeDef can1;

BSP_FDCAN_Init(&can1, &hfdcan1);
BSP_FDCAN_Start(&can1, BSP_FDCAN_BAUD_1M, BSP_FDCAN_MODE_NORMAL);

BSP_FDCAN_Msg_TypeDef msg = {0};
msg.id = 0x201;
msg.len = 8;
BSP_FDCAN_Transmit_Async(&can1, &msg);

BSP_FDCAN_Msg_TypeDef rx;
if (xQueueReceive(can1.rx_queue, &rx, portMAX_DELAY) == pdTRUE)
{
    /* 处理 rx */
}
```

## 注意事项

1. 句柄必须零初始化后再 `Init`。
2. 收发都走队列，数据是拷贝的，但队列深度有限，高频发送要关注 `is_tx_overflow`。
3. 本模块是经典 CAN 格式，不支持 CAN FD 的比特率切换与大帧，数据长度固定按 8 字节处理。
4. 四段 HAL 回调需要自己接，否则收发队列永远不会有数据。
5. 每个返回 `error_t` 的函数都应当检查返回值。
