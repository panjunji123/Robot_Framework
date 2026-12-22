# Driver 设备驱动层

与具体硬件型号相关的驱动。这一层依赖 BSP，向上给 `MOTOR`、`Machine`、`APP` 提供设备级接口。

## 目录中的模块

| 目录 | 作用 | 文档 |
| --- | --- | --- |
| `Can_Manager` | 四路 CAN 统一管理，片上 FDCAN 与 SPI 转 CAN 混合 | [README](./Can_Manager/README.md) |
| `Logger` | 串口调试打印与示波协议 | [README](./Logger/README.md) |
| `MCP2518` | MCP2518 的寄存器与 SPI 命令层 | [README](./MCP2518/README.md) |
| `MW_SOCKET` | 基于 LwIP 的 TCP 与 UDP 封装 | [README](./MW_SOCKET/README.md) |
| `SPI_CAN` | MCP2518 驱动的 CAN 收发引擎 | [README](./SPI_CAN/README.md) |

## 依赖关系

```
Can_Manager ──┬── BSP_FDCAN
              └── SPI_CAN ──┬── MCP2518 ── BSP_SPI
                            └── BSP_GPIO

Logger ── BSP_UART
MW_SOCKET ── LwIP
```

典型使用顺序是：先初始化 BSP 层，再调用 `Can_Manager` 与 `MW_SOCKET`，最后由电机驱动或业务任务收发。

## 共同约定

### 返回值

所有接口返回 `error_t`，取值见 `User/BSP/ErrDef`。约定是每个调用点都要判断。

### 句柄

除 `Can_Manager` 与 `SPI_CAN` 内部自己持有句柄外，其余模块都要求调用者提供句柄存储，通常是全局或静态变量。

### 中断接线

`MCP2518` 与 `SPI_CAN` 依赖 SPI 的 HAL 完成回调，`Logger` 依赖 UART 的发送完成回调。这些回调当前都还没有接到 BSP 的转发函数上，使用前需要自己补，具体名字在各模块文档里。

### 静态内存

驱动层同样不使用动态内存，队列与任务栈都是静态分配的。容量的宏都在头文件里，按需修改。
