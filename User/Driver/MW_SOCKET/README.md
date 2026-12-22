# MW_SOCKET 网络通信

基于 LwIP 的 TCP 与 UDP 封装。内部用一条静态接收任务把数据搬进环形缓冲区，上层按帧读取，链路状态与错误计数可以查询。

## 文件

```
MW_SOCKET/
├── Inc/mw_socket.h
└── Src/mw_socket.c
```

## 协议约定

两种连接类型共用一套读取接口，区别在报文边界怎么定：

- UDP 依靠数据报本身的边界，一次 `lwip_recv` 就是一帧，驱动在环形缓冲区里给每帧加两字节小端长度前缀。
- TCP 是字节流，靠应用层自己定界。本模块要求对端在每帧前面放两字节小端长度，后面跟等长的数据，长度必须大于 0 且不超过 1460 字节，否则这一帧被丢弃并计入错误计数。

因此用 TCP 时，发送端必须遵守同样的帧格式。

## 容量常量

| 宏 | 值 | 含义 |
| --- | --- | --- |
| `MW_SOCKET_RX_STACK_DEPTH` | 1024 | 接收任务栈深度 |
| `MW_SOCKET_TASK_Priority` | 24 | 接收任务优先级 |
| `MW_SOCKET_TRANSMIT_MAX` | 1460 | 单帧最大长度，避开 IP 分片 |
| `MW_SOCKET_LINK_TIMEOUT_MS` | 1000 | UDP 链路超时判定 |
| `MW_SOCKET_RX_RING_SIZE` | 2048 | 接收环形缓冲区大小 |

## 数据类型

### socket_handle_t

用户只需要提供一块这种类型的变量，内容由模块管理。常看的字段：

| 成员 | 含义 |
| --- | --- |
| `state` | 当前状态，取值见下 |
| `fd` | LwIP 的套接字句柄，未启动时为负 |
| `status` | 错误计数与最近一次错误码 |
| `IsInit` | 初始化标志 |

### mw_socket_state

| 取值 | 含义 |
| --- | --- |
| `MW_SOCKET_IDLE` | 空闲，未启动或已停止 |
| `MW_SOCKET_READY` | 保留，当前流程不会停留在这个状态 |
| `MW_SOCKET_RUNNING` | 运行中 |
| `MW_SOCKET_STOPPING` | 正在停止 |

### mw_socket_status

| 成员 | 含义 |
| --- | --- |
| `last_rx_tick` | 最近一次收到数据的时刻 |
| `errno_last` | 最近一次失败的 LwIP 错误码 |
| `rx_drop` | 驱动内部因缓冲区不足而丢弃的帧数 |
| `rx_err` | 收包失败次数 |
| `tx_err` | 发送失败次数 |
| `state` | 当前状态 |

## 用户接口

### MW_SOCKET_Init

```c
error_t MW_SOCKET_Init(socket_handle_t* handle, uint16_t local_port,
                       const ip4_addr_t* target_ip, uint16_t target_port,
                       uint32_t rx_task_timeout_ms, MW_Socket_Type type);
```

绑定本地端口、目的地址、接收超时与连接类型。只填参数，不建立连接。

本地端口与目的端口都不能传 0，接收超时也不能传 0，否则返回 `ERR_FALSE_PARAMETER`。

### MW_SOCKET_Start

```c
error_t MW_SOCKET_Start(socket_handle_t* handle);
```

建立连接并创建接收任务。

流程：创建套接字、绑定本地端口、等待网线就绪最多 5 秒、连接目的地址、恢复阻塞模式、设置接收超时、TCP 额外开启保活、初始化环形缓冲区与信号量、最后创建接收任务。

TCP 的连接是异步完成的，内部用非阻塞连接加 `select` 等待可写，再查套接字错误码，超时 2 秒。

只有处于空闲状态才能调用，否则返回 `ERR_DEVICE_BUSY`。

失败时内部会关闭套接字并把状态退回空闲，错误码同时写进 `status.errno_last`。

### MW_SOCKET_Send_Async

```c
error_t MW_SOCKET_Send_Async(socket_handle_t* handle, const uint8_t* buf, uint16_t len);
```

非阻塞发送。调用 `lwip_send` 后立刻返回，不做重试。

发送失败或没发完时：UDP 返回 `ERR_LOW_LAYER`，因为数据报要么整个发出去要么就丢了；TCP 返回 `ERR_DEVICE_BUSY`，提示调用者稍后重试。

### MW_SOCKET_Send_Sync

```c
error_t MW_SOCKET_Send_Sync(socket_handle_t* handle, const uint8_t* buf, uint16_t len, uint32_t timeout);
```

带重试的发送，超时单位为毫秒。内部循环直到发完、遇到不可重试的错误或者超时。

TCP 上没发完的部分会接着发，UDP 上不发完直接算失败。

超时返回 `ERR_TASKTIMEOUT`，`timeout` 传 0 时返回 `ERR_DEVICE_BUSY`。缓冲区满这类可重试的情况内部会睡 1 毫秒再试。

### MW_SOCKET_Read

```c
error_t MW_SOCKET_Read(socket_handle_t* handle, uint8_t* buf, uint16_t cap,
                       uint16_t* out_len, uint32_t timeout_ms);
```

从接收缓冲区取一帧。一次只取一帧，取到就返回 `ERR_NONE`，并透过 `out_len` 给出实际长度。

`timeout_ms` 传 0 表示不等待，没有数据返回 `ERR_DEVICE_BUSY`；传 0xFFFFFFFF 表示一直等；其余值按毫秒超时，超时返回 `ERR_TASKTIMEOUT`。

缓冲区不够大时整帧被丢弃并返回 `ERR_OVERSIZE`。这是刻意为之的取舍：丢弃整帧可以保持后续帧边界不错位，但数据确实丢了。`cap` 至少给到 1460 才能保证不丢。

### MW_SOCKET_Stop

```c
error_t MW_SOCKET_Stop(socket_handle_t* handle);
```

通知接收任务退出并等待它结束，然后关闭套接字、清掉信号量、把状态退回空闲。

等待上限是接收超时的两倍再加 100 毫秒，超时返回 `ERR_DEVICE_BUSY`，此时套接字没有被关闭。

已经在空闲状态时直接返回 `ERR_NONE`。

### MW_SOCKET_GetStatus

```c
error_t MW_SOCKET_GetStatus(socket_handle_t* handle, mw_socket_status* status);
```

把当前状态拷进调用者给的结构体。

只填 `state`、`errno_last`、`tx_err`、`rx_drop` 四个字段，`rx_err` 与 `last_rx_tick` 不会被写入，读之前自己清零。

### MW_SOCKET_IsLinkUp

```c
bool MW_SOCKET_IsLinkUp(socket_handle_t* handle);
```

判断链路是否可用。

UDP 没有连接概念，用“最近 1 秒内收到过数据”来近似判断，所以对端不发数据时会被判成断开。

TCP 查询套接字错误码来判断。

未运行或套接字无效时一律返回假。

## 使用示例

UDP 收发：

```c
static socket_handle_t udp;

ip4_addr_t ip;
IP4_ADDR(&ip, 192, 168, 1, 100);

MW_SOCKET_Init(&udp, 8080, &ip, 9090, 100, MW_UDP);
MW_SOCKET_Start(&udp);

uint8_t tx[4] = {1, 2, 3, 4};
MW_SOCKET_Send_Sync(&udp, tx, sizeof(tx), 100);

uint8_t rx[1460];
uint16_t n = 0;
if (MW_SOCKET_Read(&udp, rx, sizeof(rx), &n, 500) == ERR_NONE)
{
    /* 处理 rx 的前 n 字节 */
}
```

TCP 发送时要自己加两字节小端长度前缀。

## 注意事项

1. `MW_SOCKET_Start` 里会等待网线就绪，最多 5 秒，这段时间整个调用是阻塞的。
2. 接收任务与调用者通过信号量配合，读取接口可以在多个任务里调用，但同一帧只会被其中一个拿到。
3. TCP 对端的帧格式必须与驱动一致，长度前缀缺失或超长都会导致该帧被丢弃。
4. 链路判断在 UDP 上依赖收包时间，安静链路上会被误判为断开。
5. 每个返回 `error_t` 的函数都应当检查返回值。
