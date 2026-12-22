# MTMotor 瑞尔电机

瑞尔 RMD 协议，当前只适配 X4 36。支持力矩、速度、位置、力位混合控制，以及编码器与状态读取。

## 两级结构

```c
typedef struct
{
    Motor_Transport* transport;
    uint32_t         id_bitmap;   /* bit (id-1) 表示该 ID 已占用 */
} MT_BusController;
```

一个 `MT_BusController` 对应一条总线。反馈 ID 是电机 ID 加 0x240，所以同一条总线上 ID 不能重复，冲突时 `MT_Init` 返回 `ERR_DEVICE_BUSY`。

## 接口

```c
error_t MT_Bus_Init(MT_BusController* bus, Motor_Transport* transport);
error_t MT_Init(MT_t* motor, MT_BusController* bus, MT_ID id, MT_Type type);
```

| 分组 | 接口 |
| --- | --- |
| 启停 | `MT_Motor_Shutdown`、`MT_Motor_Stop`、`MT_System_Reset` |
| 抱闸 | `MT_Brake_Release`、`MT_Brake_Lock` |
| 控制 | `MT_Torque_Control`、`MT_Velocity_Control`、`MT_Absolute_Position_Control`、`MT_SingleTurn_Position_Control`、`MT_Increment_Position_Control`、`MT_Force_Position_Control` |
| 读取 | `MT_Read_MultiTurn_Encoder`、`MT_Read_MultiTurn_Encoder_Raw`、`MT_Read_MultiTurn_Angle`、`MT_Read_SingleTurn_Angle`、`MT_Read_Status1`、`MT_Read_Status2`、`MT_Read_Status3`、`MT_Read_System_Mode` |
| 参数 | `MT_Write_PID_Param`、`MT_Write_Accel`、`MT_Set_MultiTurn_Zero`、`MT_Set_Current_Encoder_As_Zero` |
| 主动上报 | `MT_Set_Feedback_Function`、`MT_Misc_Function_Control` |

## 协议要点

- 发送帧 ID 是电机 ID 加 0x140，反馈帧是加 0x240。
- 帧首字节是命令码，浮点参数小端写入。
- 速度与位置内部乘 100 编码，分辨率 0.01，角度单位是度。

## 反馈

反馈不会主动推送，必须调用读取函数，回帧后 `Feedback` 才更新。不想轮询就用 `MT_Set_Feedback_Function` 让电机定时上报，间隔以 10 毫秒为单位。

## 使用示例

```c
static Motor_Transport   bus0;
static MT_BusController  ctrl;
static MT_t              motor;

Motor_Transport_Bind_CAN(&bus0, 0);
MT_Bus_Init(&ctrl, &bus0);

CAN_Bus_Start(CAN_1, BSP_FDCAN_MODE_NORMAL, BSP_FDCAN_BAUD_1M);

MT_Init(&motor, &ctrl, MT_1, MT_RMD_X4_36);
MT_Motor_Stop(&motor);
MT_Brake_Release(&motor);
MT_Velocity_Control(&motor, 100.0f, 50);

MT_Read_Status2(&motor);
float cur = motor.Feedback.Current;
```

## 注意事项

1. 顺序是 transport 绑定、总线启动、`MT_Bus_Init`、`MT_Init`。电机驱动只订阅，不会启动总线。
2. 控制与读取都是非阻塞入队，函数返回不代表电机已执行。
3. 同一 controller 上 ID 不能重复，否则返回 `ERR_DEVICE_BUSY`。
4. 每个返回 `error_t` 的函数都应当检查返回值。
