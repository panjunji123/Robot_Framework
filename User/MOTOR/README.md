# MOTOR 电机驱动

按厂商分组的电机协议驱动，统一建立在 `Motor_transport` 之上。

## 目录

| 目录 | 作用 | 文档 |
| --- | --- | --- |
| `Motor_transport` | 传输抽象，电机驱动只认它，不直接依赖 Can_Manager | [README](./Motor_transport/README.md) |
| `DJIMotor` | 大疆 GM2006、GM3508、GM6020 | [README](./DJIMotor/README.md) |
| `DMMotor` | 达妙 DM2325、DM3519、DM4310、DM10010 | [README](./DMMotor/README.md) |
| `MTMotor` | 瑞尔 RMD X4 36 | [README](./MTMotor/README.md) |
| `VESC` | VESC 电调，走扩展帧 | [README](./VESC/README.md) |

## 分层

```
Can_Manager          统一四路总线
    ↑
Motor_transport      函数指针表，send / subscribe / unsubscribe
    ↑
DJI / DM / MT        只管协议组帧与解析
```

电机驱动不直接调用 `Can_Manager`，而是通过 `Motor_Transport` 的三个函数指针收发。换总线、换实现、写假收发做单测，都不用改电机代码。

## 每级一个控制器

三家都有一个 `xxx_BusController`，一个控制器对应一条物理总线：

| 模块 | 控制器 | 记录什么 |
| --- | --- | --- |
| DJI | `DJI_BusController` | 6 组发送帧的槽位、三段 ID 的型号占用 |
| DM | `DM_BusController` | 控制 ID 与反馈 ID 的位图 |
| MT | `MT_BusController` | 电机 ID 的位图 |
| VESC | `VESC_BusController` | 电调 ID 的位图 |

同一条总线上的电机必须共用一个控制器。控制器负责冲突检测，重复占用返回 `ERR_DEVICE_BUSY`。

## 统一的使用顺序

```c
static Motor_Transport  bus0;

Motor_Transport_Bind_CAN(&bus0, 0);        /* 1. 绑定总线 */
CAN_Bus_Start(CAN_1, BSP_FDCAN_MODE_NORMAL, BSP_FDCAN_BAUD_1M);   /* 2. 启动总线 */

DJI_Bus_Init(&ctrl, &bus0);                /* 3. 初始化控制器 */
DJI_Init(&motor, &ctrl, DJI_1, GM_2006);   /* 4. 初始化电机 */
DJI_Control_Current(&motor, 2000);         /* 5. 周期控制 */
```

## 注意事项

1. 电机驱动只负责订阅反馈与组帧，不会替你启动总线，`CAN_Bus_Start` 必须自己调。
2. 一个控制器对应一条总线，跨总线的电机要各建一个控制器。
3. 反馈由接收任务在后台写入句柄，写入时有临界区，读取建议也放临界区里。
4. 控制帧都是异步入队，返回 `ERR_NONE` 只代表入队成功。
5. 每个返回 `error_t` 的函数都应当检查返回值。
