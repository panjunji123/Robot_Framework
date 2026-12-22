# VESC 电调

VESC 通过 CAN 接受控制指令，并按配置的状态帧上报转速、电流、温度等数据。本模块只做协议编解码，总线走 `Motor_transport`。

## 两级结构

```c
typedef struct
{
    Motor_Transport* transport;
    uint32_t         id_bitmap[8];   /* bit (id & 0xFF) 表示控制器 ID 已占用 */
} VESC_BusController;
```

一个控制器对应一条总线，用位图记录已占用的电调 ID。同一条总线上重复占用返回 `ERR_DEVICE_BUSY`。

## 接口

```c
error_t VESC_Bus_Init(VESC_BusController* bus, Motor_Transport* transport);
error_t VESC_Init(VESC_t* handle, VESC_BusController* bus, uint32_t vesc_id,
                  vesc_status_command status1, vesc_status_command status2,
                  vesc_motor_type motor_type);
error_t VESC_Control(VESC_t* handle, vesc_command command, float data);
```

| 接口 | 说明 |
| --- | --- |
| `VESC_Bus_Init` | 绑定一条总线 |
| `VESC_Init` | 绑定电调 ID、型号与两路状态帧，订阅反馈 |
| `VESC_Control` | 下发一条指令，`command` 取 `vesc_set_*` |

控制量按各指令的有效范围夹紧，不会因为超范围停机。`status2` 传与 `status1` 相同的值表示只订阅一路。

## ID 布局

VESC 官方固件用扩展帧，ID 是 `controller_id | (packet << 8)`。本模块把这个位移抽成 `VESC_ID_SHIFT`，默认 8。如果你的固件把命令放在 bit16，改成 16 即可。

## 支持的指令

| 指令 | 含义 | 编码比例 |
| --- | --- | --- |
| `vesc_set_duty` | 占空比，-1 到 1 | 100000 |
| `vesc_set_current` | 电机电流，安培 | 1000 |
| `vesc_set_current_brake` | 刹车电流，安培 | 1000 |
| `vesc_set_rpm` | 电转速 ERPM | 1 |
| `vesc_set_pos` | 位置，0 到 360 度 | 1000000 |
| `vesc_set_current_rel` | 相对最大电流占比，-1 到 1 | 100000 |
| `vesc_set_current_brake_rel` | 相对最大刹车电流占比 | 100000 |
| `vesc_set_current_handbrake` | 手刹电流，安培 | 1000 |
| `vesc_set_current_handbrake_rel` | 相对最大手刹电流占比 | 100000 |

## 反馈

`VESC_Init` 订阅两路状态帧，解析结果分别放在 `Msg1` 与 `Msg2` 里。两块缓冲是同一个联合体，按 `status1`、`status2` 取对应成员。

| 状态命令 | 内容 |
| --- | --- |
| `vesc_can_status1` | ERPM、输入电流、占空比 |
| `vesc_can_status2` | 累计放电与充电，Ah |
| `vesc_can_status3` | 累计放电与充电，Wh |
| `vesc_can_status4` | MOS 温度、电机温度、输入电流、PID 位置 |
| `vesc_can_status5` | 机械圈数与输入电压 |
| `vesc_can_status6` | 三路输出电压与 PPM 输入 |

## 使用示例

```c
static Motor_Transport  bus0;
static VESC_BusController ctrl;
static VESC_t           esc;

Motor_Transport_Bind_CAN(&bus0, 0);
VESC_Bus_Init(&ctrl, &bus0);
CAN_Bus_Start(CAN_1, BSP_FDCAN_MODE_NORMAL, BSP_FDCAN_BAUD_1M);

VESC_Init(&esc, &ctrl, 0x01, vesc_can_status1, vesc_can_status4, vesc_2006);
VESC_Control(&esc, vesc_set_current, 2.0f);

float erpm = esc.Msg1.fb1.vesc_erpm;
float temp = esc.Msg2.fb4.vesc_motor_temperature;
```

## 注意事项

1. 顺序是 transport 绑定、总线启动、`VESC_Bus_Init`、`VESC_Init`。电机驱动只订阅，不会启动总线。
2. `vesc_erpm` 是电转速，折算到输出轴还要除以极对数与减速比。
3. 反馈在接收任务里解析，读取建议放在临界区里，或者接受偶尔的半更新数据。
4. 每个返回 `error_t` 的函数都应当检查返回值。
