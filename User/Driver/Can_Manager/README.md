# Can_Manager CAN 总线管理

把四路 CAN 统一成一套接口。上层只关心“哪条总线、哪个 ID”，不需要知道底下是片上 FDCAN 还是 SPI 转接。

## 总线映射

| 枚举 | 值 | 实际通道 |
| --- | --- | --- |
| `CAN_1` | 0 | FDCAN1 |
| `CAN_2` | 1 | FDCAN2 |
| `CAN_3` | 2 | FDCAN3 |
| `CAN_4` | 3 | MCP2518 经 SPI3 |

## 接收回调

```c
typedef void (*CAN_RxCallback)(uint32_t       id,
                               const uint8_t* data,
                               uint8_t        len,
                               void*          user);
```

`data` 是临时缓冲区，只在回调期间有效，要留存自己拷贝。回调运行在该总线的接收任务上下文。

## 接口

```c
error_t CAN_Bus_Start(CAN_Device bus, BSP_FDCAN_Mode_TypeDef mode,
                      BSP_FDCAN_BaudRate_TypeDef baud);
error_t CAN_Bus_Send(CAN_Device bus, uint32_t id,
                     const uint8_t* data, uint8_t len);
error_t CAN_Bus_Subscribe(CAN_Device bus, uint32_t id,
                          CAN_RxCallback cb, void* user);
error_t CAN_Bus_Unsubscribe(CAN_Device bus, uint32_t id);
```

| 接口 | 说明 |
| --- | --- |
| `CAN_Bus_Start` | 启动一条总线，可重复调用。只有第一次真正配硬件，之后传的 `mode` 与 `baud` 不生效 |
| `CAN_Bus_Send` | 标准数据帧，`len` 取 0 到 8。总线未启动返回 `ERR_UNKNOWN` |
| `CAN_Bus_Subscribe` | 订阅某个 ID。每条总线最多 12 个订阅，ID 上限 0x7FF |
| `CAN_Bus_Unsubscribe` | 取消订阅，内部用末项填坑，会打乱订阅顺序 |

订阅同一 ID 时：回调与 `user` 都相同视为重复订阅，返回 `ERR_NONE`；任意一项不同返回 `ERR_FALSE_PARAMETER`，防止两个模块抢同一个 ID。

## 使用示例

```c
static void on_0x201(uint32_t id, const uint8_t* data, uint8_t len, void* user)
{
    /* 处理电机反馈 */
}

CAN_Bus_Start(CAN_1, BSP_FDCAN_MODE_NORMAL, BSP_FDCAN_BAUD_1M);
CAN_Bus_Subscribe(CAN_1, 0x201, on_0x201, NULL);

CAN_Bus_Send(CAN_1, 0x200, payload, 8);
```

## 注意事项

1. 必须先 `CAN_Bus_Start`，再订阅与发送。电机驱动只负责订阅，不会替你启动总线。
2. 同一个 ID 只会被一个回调处理，接收任务线性扫描订阅表，命中第一个就跳出。
3. `CAN_4` 的接收队列来自 `SPI_CAN_Start`，这条路径要求底层 SPI 转 CAN 能正常工作。
4. 只发标准数据帧，扩展帧与远程帧要用底层 BSP_FDCAN 或 SPI_CAN 的接口自己发。
5. `pfdcan1` 到 `pfdcan3` 是导出的底层句柄，`CAN_4` 对应的是 SPI_CAN 里的 `pfdcan4`。
6. 每个返回 `error_t` 的函数都应当检查返回值。
