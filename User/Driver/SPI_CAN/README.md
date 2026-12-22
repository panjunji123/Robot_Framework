# SPI_CAN 外挂 CAN 控制器

用 SPI 接一颗 MCP2518 扩展出第四路 CAN 总线，对上层呈现与片上 FDCAN 一致的消息结构，`Can_Manager` 直接把它当成 CAN_4 使用。

## 文件

```
SPI_CAN/
├── Inc/spi_can.h
└── Src/spi_can.c
```

## 设计

SPI 是独占资源，MCP2518 的所有寄存器访问都不能和别的事务并发。因此本模块把全部 SPI 读写收拢到一个静态创建的服务任务里，外部中断只负责唤醒这个任务，不直接碰 SPI。

报文 RAM 的布局按发送 FIFO1 从 0x400 起、接收 FIFO2 从 0x600 起，每个报文对象 16 字节，各 32 个。

FIFO 的读写指针由软件自己维护，因为读回 FIFOUA 寄存器不可靠。

## 用户接口

### SPI_CAN_Init

```c
error_t SPI_CAN_Init(void);
```

绑定硬件资源并登记句柄：GPIO 用 PD10 作为中断输入、PD11 作为发送中断输入，SPI 用 SPI3 加 PA15 软件片选。

这些引脚是写死的，换板子要改这里。

只做绑定，不启动 SPI 也不配置芯片。

### SPI_CAN_Start

```c
error_t SPI_CAN_Start(BSP_FDCAN_Mode_TypeDef Mode, BSP_FDCAN_BaudRate_TypeDef baud);
```

完整的上电流程：启动 SPI、复位芯片、配置振荡器、配置波特率、配置收发 FIFO、配置滤波器与中断、建收发队列、创建服务任务。

波特率只支持四档，驱动内部用的是固定候选表：1M 用 40 个时间份额，其余三档用 80 个时间份额，采样点都约 75%。传入表外的值返回 `ERR_FALSE_PARAMETER`。

模式映射关系：

| 传入 | 实际 |
| --- | --- |
| `BSP_FDCAN_MODE_NORMAL` | CAN 2.0 正常模式 |
| `BSP_FDCAN_MODE_RESTRICTED_OPERATION` | 受限工作模式 |
| `BSP_FDCAN_MODE_BUS_MONITORING` | 总线监听 |
| `BSP_FDCAN_MODE_INTERNAL_LOOPBACK` | 内部回环 |
| `BSP_FDCAN_MODE_EXTERNAL_LOOPBACK` | 外部回环 |

注意正常模式走的是纯 CAN 2.0 而不是 CAN FD，与片上 FDCAN 侧的行为保持一致，两边不会出现帧格式不兼容。

重复调用 `Start` 不会重建服务任务，但会重新配置芯片。

### SPI_CAN_Stop

```c
error_t SPI_CAN_Stop(void);
```

删除服务任务、切到配置模式、复位芯片、停掉 SPI，最后把整个句柄清零。

头文件里只有 `SPI_CAN_Stop` 的声明，而实现文件里定义的符号是 `SPI_CAN_STOP`，全大写。两者名字不一致，按头文件调用会链接失败。要用这个函数，得先确认签名，暂时不要在业务代码里依赖它。

### SPI_CAN_Transmit_STD

```c
error_t SPI_CAN_Transmit_STD(const BSP_FDCAN_Msg_TypeDef* msg);
```

同步发送一帧标准数据帧。

只接受标准帧与数据帧，扩展帧、远程帧、大于 0x7FF 的 ID 都会返回 `ERR_FALSE_PARAMETER`。长度大于 8 会被截到 8。

写入报文 RAM 后会回读 ID 字段做校验，不匹配返回 `ERR_MESSAGE`。总线离线时返回 `ERR_DEVICE_BUSY`。

这个接口在任务上下文里直接做 SPI 事务，和内部服务任务之间存在竞争风险，业务代码应当优先用下面的异步接口。

### SPI_CAN_Transmit_ASNY

```c
error_t SPI_CAN_Transmit_ASNY(const BSP_FDCAN_Msg_TypeDef* msg);
```

异步发送。把消息压进发送队列后唤醒服务任务，由服务任务统一做 SPI 事务。

队列满时置 `istxoverflow` 并返回 `ERR_OVERSIZE`。

函数名里的 `ASNY` 是原代码的拼写，引用时照抄。

### SPI_CAN_Receive_STD

```c
error_t SPI_CAN_Receive_STD(BSP_FDCAN_Msg_TypeDef* msg);
```

同步从接收 FIFO 取一帧。同样是任务级的 SPI 事务，建议由服务任务内部使用。

### SPI_CAN_HALRXHandler

```c
void SPI_CAN_HALRXHandler(uint16_t pin);
```

接收中断入口。应接到 `HAL_GPIO_EXTI_Callback` 里，由 MCP2518 的 INT 引脚触发。函数内部只是唤醒服务任务，然后在服务任务里收帧。

### SPI_CAN_HALTXHandler

```c
void SPI_CAN_HALTXHandler(uint16_t pin);
```

发送中断入口，处理方式同上。

这两个函数当前在仓库里都没有被调用，`HAL_GPIO_EXTI_Callback` 还没有实现，用之前要自己接上。

## 服务任务

服务任务在收到通知后依次做两件事：把接收 FIFO 里能取的全部取出来压进接收队列，再把发送队列里能塞的全部塞进发送 FIFO。

`Can_Manager` 通过 `pfdcan4.rxQueue` 读这个接收队列，队列深度为 16。

## 依赖

底层依赖三个模块，缺一个都跑不起来：

| 模块 | 用途 |
| --- | --- |
| `BSP_SPI` | 所有 SPI 传输，并且需要把 HAL 的 SPI 完成回调接好 |
| `BSP_GPIO` | 中断输入脚与片选脚 |
| `MCP2518` | 寄存器读写命令 |

## 使用示例

```c
if (SPI_CAN_Init() != ERR_NONE) { /* 处理错误 */ }
if (SPI_CAN_Start(BSP_FDCAN_MODE_NORMAL, BSP_FDCAN_BAUD_1M) != ERR_NONE) { /* 处理错误 */ }

BSP_FDCAN_Msg_TypeDef msg = {0};
msg.id = 0x123;
msg.len = 2;
msg.data[0] = 0xAA;
msg.data[1] = 0x55;
SPI_CAN_Transmit_ASNY(&msg);
```

## 注意事项

1. 引脚固定为 PD10、PD11 与 PA15，与当前开发板绑定。
2. 只能发标准数据帧，长度上限 8 字节。
3. SPI 事务集中在服务任务里，业务代码不要绕过队列直接调同步接口。
4. `SPI_CAN_Stop` 的声明与定义名字不一致，需要修好之后再使用。
5. 每个返回 `error_t` 的函数都应当检查返回值。
