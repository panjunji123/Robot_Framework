# DJIMotor 大疆电机

大疆 CAN 协议，支持 GM2006、GM3508，以及 GM6020 的电流与电压两种控制。

## 两级结构

```c
typedef struct
{
    Motor_Transport* transport;
    int16_t          output[6][4];   /* 6 组帧，每组 4 个槽 */
    uint8_t          seg_type[3];    /* 三段 ID 的占用类型 */
} DJI_BusController;
```

一个 `DJI_BusController` 对应一条总线，组帧缓冲与 ID 段占用都记在这里。电机句柄 `DJI_t` 只持有它的指针，所以同一条总线上的多个电机必须共用一个 controller。

## 接口

```c
error_t DJI_Bus_Init(DJI_BusController* ctrl, Motor_Transport* transport);
error_t DJI_Init(DJI_t* motor, DJI_BusController* ctrl, DJI_ID id, GM_Type type);
error_t DJI_Control_Current(DJI_t* motor, int16_t current);
error_t DJI_Control_Votage(DJI_t* motor, int16_t voltage);   /* 仅 GM_6020 */
```

| 接口 | 说明 |
| --- | --- |
| `DJI_Bus_Init` | 绑定一条总线，清零组帧缓冲 |
| `DJI_Init` | 绑定电机、订阅反馈帧，并检查 ID 段与型号是否匹配 |
| `DJI_Control_Current` | 电流控制，先按型号满量程限幅 |
| `DJI_Control_Votage` | 电压控制，仅 GM6020。`Votage` 是原拼写 |

参数为空、ID 越界、型号非法由断言拦截，属于调用方的 bug；ID 段与型号冲突则返回 `ERR_FALSE_PARAMETER`。

## ID 段约束

| ID 段 | 允许的型号 | 说明 |
| --- | --- | --- |
| 0x201 到 0x204 | GM2006、GM3508 | 6020 不能放这一段 |
| 0x205 到 0x208 | 三者都可 | 同一条总线上这一段不能混用 |
| 0x209 到 0x20B | GM6020 | 其他型号不能放这一段 |

违反时 `DJI_Init` 返回 `ERR_FALSE_PARAMETER`。

## 反馈

| 字段 | 含义 |
| --- | --- |
| `Msg.Encoder` | 单圈 0 到 8191 的原始值 |
| `Msg.RPM` | 转子转速，转每分钟，有符号 |
| `Msg.Current` | 按满量程换算的毫安整数 |
| `Msg.Temperature` | 只有 3508 与 6020 会更新 |

## 使用示例

```c
static Motor_Transport       bus0;
static DJI_BusController     ctrl;
static DJI_t                 motor_l, motor_r;

Motor_Transport_Bind_CAN(&bus0, 0);
DJI_Bus_Init(&ctrl, &bus0);                 /* 先建总线控制器 */

CAN_Bus_Start(CAN_1, BSP_FDCAN_MODE_NORMAL, BSP_FDCAN_BAUD_1M);

DJI_Init(&motor_l, &ctrl, DJI_1, GM_2006);
DJI_Init(&motor_r, &ctrl, DJI_2, GM_2006);

DJI_Control_Current(&motor_l, 2000);
```

## 注意事项

1. 顺序是 transport 绑定、总线启动、`DJI_Bus_Init`、电机 `DJI_Init`。电机驱动只订阅，不会替你启动总线。
2. 组帧是共享的：一段总线上的四个电机共用一帧，每次控制都会重发整组，同组里没接电机的槽位会一直是 0。
3. 一个 controller 对应一条总线，不要把两条总线的电机塞进同一个 controller。
4. 每个返回 `error_t` 的函数都应当检查返回值。
