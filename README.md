# Robot_Framework

面向 **STM32H723** 的机器人电控可复用框架：把板级外设、现场总线、电机协议、控制算法和机构逻辑拆成相互独立的层，让一套代码可以复用到不同的机器人上。

框架基于 STM32 HAL、FreeRTOS 和 LwIP，使用 C 语言和 CMake 构建。

## 设计思路

- **分层**：上层只表达“要做什么”，底层负责“具体怎么做”。更换电机、总线或开发板时，尽量不改动上层业务。
- **面向句柄**：模块通常由调用者提供句柄和静态缓冲区，模块负责挂接 HAL、创建队列或任务，容量在编译期确定。
- **统一返回码**：需要报告结果的接口返回 `error_t`；空指针、越界等调用方错误由 `BSP_ASSERT` 拦截。
- **传输抽象**：电机驱动通过 `Motor_Transport` 的函数指针收发，不直接依赖某个具体的 CAN 实现。
- **一总线一控制器**：同一总线上的多个电机共用一个总线控制器，由它统一组帧、管理 ID 占用并检查冲突。

## 整体架构

```text
APP                 应用层：业务任务、状态机、模式切换
  │
Machine             机构层：把电机与算法组合成云台、底盘等机构
  │
MOTOR               电机层：各厂商电机的协议与控制
  │  Motor_Transport
Driver              设备层：总线管理、外挂 CAN、网络、日志
  │
BSP                 板级层：UART / FDCAN / SPI / GPIO / TIMER 等外设封装
  │
STM32 HAL / FreeRTOS / LwIP

MiddleFile          与硬件无关的算法与工具，可供上面任意一层复用
```

`Motor_Transport` 是电机层与设备层之间的分界线：电机驱动只认识 `send`、`subscribe`、`unsubscribe` 三个操作，底层可以是片上 CAN、SPI 扩展 CAN，或将来替换成其他传输方式。

## 目录结构

```text
Robot_Framework/
├─ Core/              STM32CubeMX 生成的启动、时钟与外设初始化代码
├─ Drivers/           STM32 HAL、CMSIS 及板级组件
├─ Middlewares/       FreeRTOS、LwIP
├─ cmake/             交叉编译工具链与 CubeMX 生成的构建脚本
├─ CMakeLists.txt     工程入口，汇总 Core 与 User 各模块
└─ User/              框架代码
   ├─ APP/            应用与回调适配
   ├─ Machine/        机构层
   ├─ MOTOR/          电机协议与传输抽象
   ├─ Driver/         设备驱动
   ├─ BSP/            板级支持与基础工具
   └─ MiddleFile/     通用算法与协议工具
```

`User` 下的每个模块基本都采用同一种结构：`Inc` 放头文件、`Src` 放源文件、`CMakeLists.txt` 把源文件加入主目标，`README.md` 说明接口和注意事项。当前构建系统通过 `file(GLOB_RECURSE ... CONFIGURE_DEPENDS ...)` 自动收集源文件。

## 各层内容

### BSP：板级支持

直接与当前开发板和外设打交道，不包含业务逻辑。

| 模块 | 作用 |
| --- | --- |
| `BSP_UART` | 串口收发，提供同步、异步、DMA 接收和内部环形缓冲 |
| `BSP_FDCAN` | 片上 FDCAN，带发送/接收队列、滤波器和错误处理 |
| `BSP_SPI` | SPI 同步与异步收发，支持软件/硬件片选和 DMA |
| `BSP_GPIO` | 引脚读写、翻转和外部中断回调注册 |
| `BSP_TIMER` | 定时中断、PWM 输出与事件回调 |
| `Ringbuf` | 字节环形缓冲区，可供 DMA 接收与协议解析使用 |
| `ErrDef` | 统一错误码 `error_t` 及错误码转字符串 |
| `BSP_Assert` | 可裁剪的断言，用于统一参数检查 |
| `Template` | 新建 BSP 模块时使用的目录模板，不参与编译 |

### Driver：设备驱动

连接 BSP 与上层设备语义，对电机层和业务层提供更直接的设备接口。

| 模块 | 作用 |
| --- | --- |
| `Can_Manager` | 统一管理四路 CAN：`CAN_1`～`CAN_3` 为片上 FDCAN，`CAN_4` 为 SPI 转 CAN；提供发送、订阅和取消订阅 |
| `SPI_CAN` | 基于 MCP2518 的第四路 CAN，内部用服务任务串行化 SPI 访问 |
| `MCP2518` | MCP2518 芯片的寄存器读写与 SPI 命令封装 |
| `Logger` | 串口格式化打印与 JustFloat 浮点波形输出 |
| `MW_SOCKET` | 基于 LwIP 的 TCP/UDP 封装，带接收任务、环形缓冲和状态查询 |
| `IMU` | 预留目录，目前尚未实现 |

### MOTOR：电机协议与传输

按厂商划分的电机驱动，共享同一套传输抽象。

| 模块 | 内容 |
| --- | --- |
| `Motor_transport` | 定义 `Motor_Transport` 函数指针表，并提供 CAN 绑定实现 |
| `DJIMotor` | 大疆电机，支持 GM2006、GM3508、GM6020 |
| `DMMotor` | 达妙电机，支持 DM2325、DM3519、DM4310、DM10010 |
| `MTMotor` | 瑞尔 RMD 电机，当前适配 RMD X4 36 |
| `VESC` | VESC 电调，支持多种控制指令与状态帧解析 |

每种电机都有自己的总线控制器，例如 `DJI_BusController`、`DM_BusController`。一条物理总线对应一个控制器；同一总线上的电机要共用这个控制器。控制器会记录 ID 和组帧槽位，重复占用时返回错误。

### MiddleFile：通用算法与协议

与具体硬件无关、可以直接复用的工具。

| 模块 | 内容 |
| --- | --- |
| `PID_Control` | 位置式 PID、积分限幅/分离、变速积分、死区与一阶低通滤波 |
| `MW_MATH` | 限幅、绝对值、RPM/弧度转换、定点数换算等数学工具 |
| `crsf` | CRSF 遥控协议中通道、电池和飞行模式等数据的打包与解包 |
| `chksum` | 异或校验、通用 CRC8 / CRC16 及常用参数预设 |

### Machine 与 APP：机构与业务

`Machine` 把多条电机或传感器组合成有含义的动作。目前仓库里的 `Axis_Gimbal` 是一个双 2006 云台轴示例：内部维护两个电机、位置环和速度环，对外提供启动、按 Yaw 转动和标定接口。它代表机构层的写法，并不是一个已经调好的通用云台产品。

`APP/Callback` 是 HAL 回调的转发层，把 FDCAN、UART、SPI、TIMER 的 HAL 回调接到各 BSP 模块的处理器上。业务任务和模式切换将来应放在 `APP` 的其他模块里。`Machine/daplink` 目前也是预留目录。

## API 使用速览

### 先记住三个约定

1. 需要判断结果的接口返回 `error_t`，成功为 `ERR_NONE`，失败时按模块约定返回具体错误码。
2. 句柄通常由调用者用全局变量或静态变量提供。大多数模块的基本顺序是 **Init → Start → 运行 → Stop**，具体以模块头文件为准。
3. 阻塞接口在任务里调用；中断回调只做非阻塞操作。很多发送接口是异步入队，返回成功仅表示数据已经交给驱动。

### CAN：发送、接收与订阅

```c
#include "can_manager.h"

static void on_feedback(uint32_t id, const uint8_t *data, uint8_t len, void *user)
{
    (void)id;
    (void)user;
    /* data 只在回调期间有效；这里做解析或拷贝 */
    if (len >= 2) {
        /* ... */
    }
}

void can_demo(void)
{
    uint8_t payload[8] = {0};

    if (CAN_Bus_Start(CAN_1, BSP_FDCAN_MODE_NORMAL, BSP_FDCAN_BAUD_1M) != ERR_NONE)
        return;

    if (CAN_Bus_Subscribe(CAN_1, 0x201, on_feedback, NULL) != ERR_NONE)
        return;

    (void)CAN_Bus_Send(CAN_1, 0x200, payload, sizeof(payload), false, false);
}
```

`CAN_Bus_Start` 会完成底层初始化并创建接收任务；`CAN_Bus_Subscribe` 的回调在该接收任务中执行。`CAN_Bus_Send` 的参数依次为总线、ID、数据、长度、是否扩展帧、是否远程帧。

### 电机：绑定总线、初始化、周期控制

以一台大疆 GM2006 为例，使用 CAN_1：

```c
#include "DJI.h"

static Motor_Transport  can1;
static DJI_BusController dji_bus;
static DJI_t             motor;

void motor_init(void)
{
    if (CAN_Bus_Start(CAN_1, BSP_FDCAN_MODE_NORMAL, BSP_FDCAN_BAUD_1M) != ERR_NONE)
        return;

    if (Motor_Transport_Bind_CAN(&can1, 0) != ERR_NONE) return; /* 0 对应 CAN_1 */
    if (DJI_Bus_Init(&dji_bus, &can1) != ERR_NONE) return;
    if (DJI_Init(&motor, &dji_bus, DJI_1, GM_2006) != ERR_NONE) return;
}

void motor_control_once(void)
{
    /* 在固定周期任务里调用 */
    (void)DJI_Control_Current(&motor, 1000);
}
```

这里 `dji_bus` 是 CAN_1 的电机总线控制器，同一总线上的其他大疆电机也要传给同一个 `dji_bus`。`DJI_Control_Current` 将控制量写入共享发送帧并入队发送。接收到的反馈位于 `motor.Msg`，例如编码器、转速、电流和温度；多任务读取时注意临界区保护。

切换到达妙、瑞尔或 VESC 时，整体流程相同：**绑定 `Motor_Transport` → 对应电机总线初始化 → 对应电机初始化 → 调用其控制函数**。发送前必须先启动总线，电机驱动不会替调用者启动 CAN。

### PID：先初始化，再按固定周期计算

```c
#include "PID_Control.h"

static PID_Param pid;

void pid_init(void)
{
    if (PID_Param_Init(&pid,
                       1.0f, 0.1f, 0.0f,   /* Kp、Ki、Kd */
                       0.001f,             /* 采样周期 Dt */
                       0.0f,               /* 死区 */
                       1000.0f,            /* 输出限幅 */
                       500.0f,             /* 积分限幅 */
                       0.2f,               /* 积分分离阈值 */
                       0.05f, 0.2f         /* 变速积分区间 */
                       ) != ERR_NONE)
        return;
}

float pid_step(float target, float feedback)
{
    /* 在固定周期任务里调用，目标值和反馈值由调用者提供 */
    return PID_Calculate(&pid, target, feedback);
}
```

`PID_Calculate` 会原地更新 `PID_Param` 中的历史误差、积分等状态；每个控制对象应持有自己独立的 PID 结构体。上例只演示调用方式，参数需要按实际被控对象整定。

### 日志与调试

```c
#include "logger.h"

Logger_Init(&huart1, 115200);
LOG("can started, ret=%d", ret);

float channels[3] = {target, feedback, output};
Logger_JustFloat(channels, 3);
```

`LOG` 会自动追加换行；`Logger_JustFloat` 将最多 10 个浮点数打包成 JustFloat 帧，供上位机波形工具显示。日志发送是异步的，初始化后不要在中断里调用阻塞式串口接口。

### 网络通信

`MW_SOCKET` 用同一套接口支持 TCP 和 UDP：

- `MW_SOCKET_Init`：填写本地端口、目标地址、超时和连接类型；
- `MW_SOCKET_Start`：建立连接并创建接收任务；
- `MW_SOCKET_Send_Sync` / `MW_SOCKET_Send_Async`：发送数据；
- `MW_SOCKET_Read`：按帧读取接收数据；
- `MW_SOCKET_Stop`：停止接收任务并关闭套接字。

TCP 使用两字节小端长度前缀加 payload 的帧格式，单帧最大 1460 字节；UDP 保留数据报边界。详细约束见 [MW_SOCKET 说明](User/Driver/MW_SOCKET/README.md)。

## 扩展一个模块

1. 在对应分组的目录下新建模块目录，采用 `Inc/`、`Src/`、`CMakeLists.txt`、`README.md` 的结构；可以直接参考 `User/BSP/Template`。
2. 修改模块 `CMakeLists.txt` 中的 `MODULE_NAME`，在上级目录的 `CMakeLists.txt` 中添加 `add_subdirectory(你的模块)`。
3. 头文件放 `Inc/`，源文件放 `Src/`；构建脚本会把它们加入同一个可执行目标。
4. 新设备遵循 `error_t`、句柄、Init/Start 的约定；新电机实现自己的协议层并通过 `Motor_Transport` 收发，新传输方式实现同样的函数指针表即可。

## 当前状态与文档

这是一个持续完善中的框架底座，而不是完整的机器人应用。`Core/Src/freertos.c` 中的任务保留了 VESC 与 Logger 的联调示例，正式业务建议放到 `APP` 中独立组织；`Driver/IMU` 和 `Machine/daplink` 目前只是预留目录。

每个模块目录下都有对应的 `README.md`，写明了更具体的接口、容量参数和使用限制。开始使用某个模块前，建议先读该模块的文档；若文档与当前头文件或实现不一致，以代码为准。
