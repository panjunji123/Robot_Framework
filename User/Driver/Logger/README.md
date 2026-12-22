# Logger 调试打印

把串口封装成两个用途：格式化文本打印，以及给上位机示波工具看的浮点数组报文。

## 文件

```
Logger/
├── Inc/logger.h
└── Src/logger.c
```

## 依赖

底层用的是 `BSP_UART`。`Logger_Init` 内部会自己准备收发缓冲并调用 `BSP_UART_Init` 与 `BSP_UART_Start`，所以不需要再单独初始化那个串口。

因为走的是异步发送，还需要把 UART 的发送完成回调接到 `BSP_UART_HAL_Tx_Cplt_Handler` 上，否则第一次发送之后队列就推不动了。接收侧本模块不使用，可以不接。

## 用户接口

### Logger_Init

```c
void Logger_Init(UART_HandleTypeDef* huart, uint32_t baudrate);
```

绑定一个 HAL 串口并启动，内部固定使用 128 字节发送缓冲与 32 字节接收缓冲。

传入空指针会直接返回，不做任何事。启动失败时内部置一个“未就绪”标志，之后所有打印调用都会静默返回，不会崩溃，也不会有输出。

### Logger_Printf

```c
void Logger_Printf(const char* fmt, ...);
```

格式化打印，用法同 `printf`。输出进一个 128 字节的静态缓冲，超长会被截断到 127 字节，并补一个结束符。

不会自动加换行，需要换行就在格式串末尾自己写。

发送是异步的，函数返回时数据可能还没发完。

### LOG 宏

```c
#define LOG(fmt, ...) Logger_Printf(fmt "\r\n", ##__VA_ARGS__)
```

在 `Logger_Printf` 的基础上自动追加回车换行。格式串必须是字面量，否则拼接不成立。

这是日常调试最常用的入口：

```c
LOG("can init ret=%d", ret);
```

### Logger_JustFloat

```c
void Logger_JustFloat(float* data, uint8_t size);
```

把一组浮点数按“JustFloat”协议打包发出，供上位机波形工具解析。

协议格式：先依次放 10 个 float 占位，末尾放 4 字节固定尾标记 `00 00 80 7F`。整个报文固定 44 字节，与 `size` 无关。

`size` 只决定前多少个元素被真实填入，其余保持 0。因此 `size` 超过 10 会越界写坏结构体，调用时必须自己保证不超过 10。

`data` 指向的数组至少要能读到 `size` 个元素。

```c
float ch[4] = {a, b, c, d};
Logger_JustFloat(ch, 4);
```

### JustFloat

协议结构体，两个成员：`fdata[10]` 与 `tail[4]`。正常使用不需要自己填，`Logger_JustFloat` 会处理。

## 使用示例

```c
Logger_Init(&huart1, 115200);
LOG("boot ok, tick=%lu", (unsigned long)xTaskGetTickCount());
Logger_Printf("no newline here");
```

## 注意事项

1. 必须先 `Logger_Init`，未就绪时所有打印都是空操作。
2. `Logger_Init` 内部调用 `BSP_UART_Start`，而该函数的断言条件里包含“句柄已初始化”这一项，与它自己的执行顺序冲突。断言开启时初始化会被停机，见 `User/BSP/BSP_UART/README.md`。要么先处理这个问题，要么把断言关掉。
3. 内部格式化缓冲只有一份，且不是线程安全的。多个任务同时打印会互相覆盖内容。需要多任务打印时在调用处加互斥。
4. 缓冲是全局符号 `buf`，名字很通用，工程里不要再定义同名的全局数组，否则会链接冲突。
5. `Logger_JustFloat` 的报文长度固定 44 字节，接收端要按固定长度解析，不能按 `size` 推断。
6. 打印本身走异步队列，队列满时数据会丢，日志密集时注意丢行现象。
