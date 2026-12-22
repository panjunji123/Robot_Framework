# BSP 板级支持层

与本块开发板强绑定的外设封装。这一层只负责把 HAL 用起来，不做业务逻辑。

## 目录中的模块

| 目录 | 作用 | 文档 |
| --- | --- | --- |
| `BSP_Assert` | 可裁剪断言，全工程统一的参数检查 | [README](./BSP_Assert/README.md) |
| `BSP_FDCAN` | 片上 FDCAN，队列化收发 | [README](./BSP_FDCAN/README.md) |
| `BSP_GPIO` | 引脚读写与外部中断回调分发 | [README](./BSP_GPIO/README.md) |
| `BSP_SPI` | SPI 的 DMA 收发，支持软硬件片选 | [README](./BSP_SPI/README.md) |
| `BSP_TIMER` | 定时中断与 PWM 输出 | [README](./BSP_TIMER/README.md) |
| `BSP_UART` | 串口的同步与异步收发 | [README](./BSP_UART/README.md) |
| `ErrDef` | 统一错误码与错误码转字符串 | [README](./ErrDef/README.md) |
| `Ringbuf` | 面向 DMA 的字节环形缓冲区 | [README](./Ringbuf/README.md) |
| `Template` | 新建库的目录模板，不参与编译 | [README](./Template/README.md) |

## 共同约定

### 返回值

除少数立即返回数值的查询函数外，所有接口都返回 `error_t`，取值见 `ErrDef`。约定是每个调用点都要判断返回值。

### 句柄

每个外设都有各自的句柄结构体，由调用者提供存储，通常是全局变量或静态变量。句柄必须先 `Init` 再 `Start`，未初始化时调用其余接口会返回 `ERR_UNKNOWN` 或触发断言。

### 生命周期

各模块的停止函数语义不完全一致，使用前请查对应文档：

- `BSP_TIMER_Stop` 与 `BSP_SPI_Stop` 会注销整个句柄，之后要重新 `Init`。
- `BSP_UART_Stop` 与 `BSP_FDCAN_Stop` 只反初始化外设，句柄需重新 `Init` 才能再次使用。
- `BSP_GPIO` 没有停止函数。

### 中断接线

HAL 的弱回调需要自己实现并转发到 BSP。当前仓库里只有 `main.c` 实现了 `HAL_TIM_PeriodElapsedCallback`，UART、FDCAN、SPI、GPIO 的 HAL 回调都还没有接，各模块文档里都写了对应的转发函数名。

### 并发

延时阻塞类接口都基于 FreeRTOS 信号量，运行在任务上下文。所有中断回调里只能做非阻塞操作，不要在 HAL 回调里调用会阻塞的接口。

### 内存

本层不使用动态内存，队列、信号量、缓冲池全部静态分配，句柄里自带存储。因此编译期就要把容量宏按实际需求调好，见各模块文档里的容量表。

## 添加新模块

新建目录时照抄 `Template`，把里面的 `CMakeLists.txt` 第一行 `MODULE_NAME` 改成新目录名，再在 `User/BSP/CMakeLists.txt` 里加一行 `add_subdirectory(新目录名)`。目录内部按 `Inc` 放头文件、`Src` 放源文件，CMake 会自动递归收集。
