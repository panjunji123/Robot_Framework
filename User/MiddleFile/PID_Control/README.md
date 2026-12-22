# PID_Control 位置式 PID

带死区、积分分离、变速积分与限幅的位置式 PID，配套一个一阶低通滤波。

## 文件

```
PID_Control/
├── Inc/PID_Control.h
└── Src/PID_Control.c
```

## 数据类型

### PID_Param

控制器状态与参数都放在这个结构体里，调用者提供存储。

参数部分：

| 成员 | 含义 |
| --- | --- |
| `Kp` `Ki` `Kd` | 比例、积分、微分系数 |
| `Dt` | 采样周期，单位秒 |
| `DeadZone` | 死区，误差绝对值小于它时按 0 处理 |
| `OutputLimit` | 总输出限幅，对称上下限 |
| `I_Limit` | 积分输出限幅，对称上下限 |
| `I_Separate_Threshold` | 积分分离阈值，误差超过它时清掉积分 |
| `I_VarSpeed_A` `I_VarSpeed_B` | 变速积分区间的下限与上限 |
| `Speed_ratio` | 变速积分的当前系数，由算法自己维护 |

状态部分：

| 成员 | 含义 |
| --- | --- |
| `Integral_Err` | 积分累加值 |
| `P_Out` `I_Out` `D_Out` | 各项输出 |
| `Expext[3]` `FeedBack[3]` `Output[3]` `Error[3]` | 最近三次的历史值，下标 0 是本次 |
| `Abs_Error` | 本次误差的绝对值 |

注意 `Expext` 是原代码的拼写，引用时照抄。

## 用户接口

### PID_Param_Init

```c
error_t PID_Param_Init(PID_Param* pid_param, float _kp, float _ki, float _kd, float _Dt,
                       float _DeadZone, float _OutputLimit, float _I_limit,
                       float _I_Separate_Threshold, float _I_VarSpeed_A, float _I_VarSpeed_B);
```

清零整个结构体后写入参数，历史值全部归零。

一共 11 个参数，顺序固定，建议用注释标出每个实参的含义，否则很容易传错位。

### PID_Calculate

```c
float PID_Calculate(PID_Param* pid_param, float Expect, float Feedback);
```

执行一次计算，返回限幅后的输出。

内部顺序：

1. 刷新期望、反馈、误差三组历史值，算出本次误差与绝对值。
2. 死区判断，误差绝对值不足死区时把误差与绝对值都清 0。
3. 计算比例项。
4. 计算变速积分系数：误差小于区间下限全速积分，大于上限停止积分，中间线性过渡；两个区间参数有一个不为正时按全速处理。
5. 累加积分并限幅，再对积分输出限幅。
6. 积分分离：误差绝对值超过阈值时清掉积分。阈值为 0 时不启用。
7. 计算微分项，采用反馈值差分而不是误差差分，避免设定值跳变引起的微分冲击。
8. 三项求和后对总输出限幅。

几个边界行为要注意：

- `Ki` 或 `Dt` 为 0 时积分项清零，但后续仍然会走一次积分累加，`Integral_Err` 可能变成非 0 以外的异常值。实际使用时应保证 `Ki` 与 `Dt` 都大于 0。
- `Dt` 为 0 时微分项会在清零后又被计算一次，结果是除零。所以 `Dt` 必须大于 0。
- `I_Limit` 为 0 时积分累加被限在 0，等于没有积分作用。

### low_pass_filtering

```c
float low_pass_filtering(float NOW_Data, float Current_Data, float K);
```

一阶低通滤波，返回 `NOW_Data * K + (1 - K) * Current_Data`。`K` 越小越平滑。

滤波状态需要调用者自己保存，函数本身无状态：

```c
static float filtered = 0.0f;
filtered = low_pass_filtering(raw, filtered, 0.2f);
```

## 使用示例

串级控制里常见的位置环加转速环：

```c
static PID_Param loc_pid;
static PID_Param spd_pid;

PID_Param_Init(&loc_pid, 200, 0, 0, 0.002f, 0, 50, 50, 0, 0, 0);
PID_Param_Init(&spd_pid, 35, 27, 0, 0.002f, 0, 10000, 10000, 0, 0, 0);

void control_loop(float pos_expect, float pos_feedback, float spd_feedback)
{
    float spd_expect = PID_Calculate(&loc_pid, pos_expect, pos_feedback);
    float out        = PID_Calculate(&spd_pid, spd_expect, spd_feedback);
    /* 把 out 交给执行器 */
}
```

## 注意事项

1. `Dt` 必须大于 0，且应与实际调用周期一致，否则积分与微分的量纲会错。
2. 结构体里保存着历史值，同一份 `PID_Param` 不要被多个任务同时调用。
3. 换控制对象或者大幅改参数时，建议重新调用 `PID_Param_Init` 清掉历史，避免旧积分参与运算。
4. 积分限幅是 `I_Limit / Ki`，`Ki` 很小时积分累加值会被限得很大，注意数值范围。
5. 每个返回 `error_t` 的函数都应当检查返回值。
