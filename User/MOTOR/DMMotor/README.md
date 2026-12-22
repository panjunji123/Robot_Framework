# DMMotor 达妙电机

达妙 CAN 协议，支持 MIT、位置、速度、力位混合四种控制。

## 两级结构

```c
typedef struct
{
    Motor_Transport* transport;
    uint32_t         can_id_bitmap;   /* 控制 ID 占用 */
    uint32_t         mst_id_bitmap;   /* 主反馈 ID 占用 */
} DM_BusController;
```

一个 `DM_BusController` 对应一条总线，用两张位图记录已占用的控制 ID 与反馈 ID。重复占用时 `DM_Init` 返回 `ERR_DEVICE_BUSY`，订阅失败会把位图回滚。

## 接口

```c
error_t DM_Bus_Init(DM_BusController* bus, Motor_Transport* transport);
error_t DM_Init(DM_t* motor, DM_BusController* bus,
                uint32_t mst_id, uint32_t can_id, DM_Type type);
```

| 接口 | 说明 |
| --- | --- |
| `DM_Enable` / `DM_Disable` | 使能与失能，上电后必须先使能 |
| `DM_Control_MIT` | 一帧给位置、速度、Kp、Kd、力矩 |
| `DM_Control_Pos` | 位置模式，浮点小端写入 |
| `DM_Control_Speed` | 速度模式 |
| `DM_Control_FORCE_POS` | 力位混合，仅 DM10010 可用 |

ID 范围：主反馈 `0x40` 到 `0x49`，控制 `0x00` 到 `0x09`，超出触发断言。

## 参数与反馈

参数表 `DM_Characterparam` 存位置、速度、力矩与 Kp、Kd 的上下限。力矩已改成浮点，单位牛米，上下限为 ±10。

反馈在 `Msg` 里：`Pos`、`Speed`、`Torque` 都是按参数表映射后的浮点值，`Status` 给出电机状态，见 `DM_Status` 枚举。

## 使用示例

```c
static Motor_Transport   bus0;
static DM_BusController  ctrl;
static DM_t              motor;

Motor_Transport_Bind_CAN(&bus0, 0);
DM_Bus_Init(&ctrl, &bus0);

CAN_Bus_Start(CAN_1, BSP_FDCAN_MODE_NORMAL, BSP_FDCAN_BAUD_1M);

DM_Init(&motor, &ctrl, 0x11, 0x01, DM4310);
DM_Enable(&motor);
DM_Control_MIT(&motor, 0.0f, 0.0f, 30.0f, 1.0f, 0.0f);
```

## 注意事项

1. 顺序是 transport 绑定、总线启动、`DM_Bus_Init`、`DM_Init`。电机驱动只订阅，不会启动总线。
2. MIT 的五个量会先按参数表夹到合法范围再编码，超范围不会报错，只会被夹掉。
3. `DM_Control_FORCE_POS` 只对 DM10010 有效，其他型号触发断言。
4. 同一个 controller 上的控制 ID 与反馈 ID 都不能重复，冲突时返回 `ERR_DEVICE_BUSY`。
5. 每个返回 `error_t` 的函数都应当检查返回值。
