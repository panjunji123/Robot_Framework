# Motor_transport 电机传输抽象

电机驱动不再直接依赖 `Can_Manager`，而是通过这张函数指针表收发。好处是换总线、换实现、写假收发做单测，都不用改电机代码。

## 结构

```c
typedef struct Motor_Transport
{
    error_t (*send)(Motor_Transport* self, uint32_t frame_id,
                    const uint8_t* data, uint8_t len);
    error_t (*subscribe)(Motor_Transport* self, uint32_t frame_id,
                         Motor_Transport_RxCB cb, void* user);
    error_t (*unsubscribe)(Motor_Transport* self, uint32_t frame_id);
    void* impl;
} Motor_Transport;
```

`impl` 是具体实现的私有数据，调用方不要碰。

## 接口

| 接口 | 说明 |
| --- | --- |
| `Motor_Transport_Bind_CAN` | 把 `t` 绑定到某条 CAN 总线，`bus_index` 取 0 到 3，对应 `CAN_1` 到 `CAN_4` |
| `Motor_Transport_Bind_Loopback` | 头文件里有声明，源文件里没有实现。要用回环测试需要自己补，否则会链接失败 |

## 使用示例

```c
static Motor_Transport bus0;

Motor_Transport_Bind_CAN(&bus0, 0);        /* 绑定 CAN_1 */
DJI_Bus_Init(&gimbal_ctrl, &bus0);          /* 电机驱动只认 transport */
```

## 说明

1. 一个 `Motor_Transport` 对应一条物理总线。同一条总线上挂多个电机时，共用一个 transport，并交给电机模块自己的 `xxx_BusController` 管理。
2. 收发仍然走 `Can_Manager`，`Bind_CAN` 只是把总线号记进内部实现结构里。
3. 订阅回调的签名与 `CAN_RxCallback` 形状一致，内部直接强转，不要改动其中一边的参数顺序。
4. 每个返回 `error_t` 的函数都应当检查返回值。
