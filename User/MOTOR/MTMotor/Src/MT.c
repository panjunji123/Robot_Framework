#include "MT.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "bsp_assert.h"

/* ==================== 参数表 ==================== */
const RMD_Limits RMD_limits[MT_Motor_End - MT_Motor_Begin] = {
    {
        .accelAbsMax = 60000, .accelAbsMin = 100,
        .reductionRatio = 36,
        .peakTorque = 34.0f,
        .torqueConstant = 1.9f,
        .polarPairs = 14,
        .maxStallCurrent = 30.0f,
        .maxSpeed = 2500.0f,
        .motorTimeoutTicks = 100,
        .PID_loc_MaxKp = 500, .PID_loc_MaxKi = 500, .PID_loc_MaxKd = 500,
        .PID_spd_MaxKp = 500, .PID_spd_MaxKi = 500,
        .PID_torq_MaxKp = 500, .PID_torq_MaxKi = 500,
        .MIT_MaxKp = 500.0f, .MIT_MaxKd = 5.0f,
    },
};

/* ==================== 内部工具 ==================== */
static inline int32_t MT_Float_To_Int32(float v)
{
    return (int32_t)(v >= 0.0f ? (v + 0.5f) : (v - 0.5f));
}
static inline int16_t MT_Float_To_Int16(float v)
{
    return (int16_t)(v >= 0.0f ? (v + 0.5f) : (v - 0.5f));
}

/* 统一发送入口，便于审计与日志 */
static inline error_t MT_Send(MT_t* m, uint32_t frame_id,
                              const uint8_t* data, uint8_t len)
{
    return m->bus->transport->send(m->bus->transport, frame_id, data, len,false,false);
}

/* 仅指令字节、DATA[1..7] 全 0 的命令 */
static error_t MT_Send_NoData(MT_t* motor, RMD_Command command)
{
    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)command;
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

/* ==================== 各命令的解析 ==================== */
static void MT_Write_PID_Param_Callback(MT_t* motor, const uint8_t* data)
{
    float temp = 0.0f;
    memcpy(&temp, &data[4], sizeof(float));
    switch (data[1])
    {
    case CURRENT_KP:  motor->Feedback.Read_PID_Param.Current_Kp = temp; break;
    case CURRENT_KI:  motor->Feedback.Read_PID_Param.Current_Ki = temp; break;
    case SPEED_KP:    motor->Feedback.Read_PID_Param.Speed_Kp   = temp; break;
    case SPEED_KI:    motor->Feedback.Read_PID_Param.Speed_Ki   = temp; break;
    case POSITION_KP: motor->Feedback.Read_PID_Param.Pos_Kp     = temp; break;
    case POSITION_KI: motor->Feedback.Read_PID_Param.Pos_Ki     = temp; break;
    case POSITION_KD: motor->Feedback.Read_PID_Param.Pos_Kd     = temp; break;
    default: break;
    }
}

static void MT_Write_Accel_Callback(MT_t* motor, const uint8_t* data)
{
    float temp = 0.0f;
    memcpy(&temp, &data[4], sizeof(float));
    switch (data[1])
    {
    case POSITION_PLANNING_ACCELERATION:
        motor->Feedback.MT_Acceleration.Position_Acceleration = temp; break;
    case POSITION_PLANNING_DECELERATION:
        motor->Feedback.MT_Acceleration.Position_Deceleration = temp; break;
    case VELOCITY_PLANNING_ACCELERATION:
        motor->Feedback.MT_Acceleration.Velocity_Acceleration = temp; break;
    case VELOCITY_PLANNING_DECELERATION:
        motor->Feedback.MT_Acceleration.Velocity_Deceleration = temp; break;
    default: break;
    }
}

static void MT_Status1_Callback(MT_t* motor, const uint8_t* data)
{
    uint16_t v = 0;
    motor->Feedback.Temperature     = (int8_t)data[1];
    motor->Feedback.MOS_Temperature = (int8_t)data[2];
    motor->Feedback.Brake_Released  = (data[3] != 0);
    memcpy(&v, &data[4], sizeof(uint16_t));
    motor->Feedback.Voltage = (float)v * 0.1f;
    memcpy(&motor->Feedback.Error_State, &data[6], sizeof(uint16_t));
}

static void MT_Status2_Callback(MT_t* motor, const uint8_t* data)
{
    int16_t iq = 0, spd = 0, deg = 0;
    memcpy(&iq,  &data[2], sizeof(int16_t));
    memcpy(&spd, &data[4], sizeof(int16_t));
    memcpy(&deg, &data[6], sizeof(int16_t));
    motor->Feedback.Temperature = (int8_t)data[1];
    motor->Feedback.Current     = (float)iq  * 0.01f;
    motor->Feedback.Speed       = (float)spd;
    motor->Feedback.Angle       = (float)deg;
}

static void MT_Status3_Callback(MT_t* motor, const uint8_t* data)
{
    int16_t ia = 0, ib = 0, ic = 0;
    memcpy(&ia, &data[2], sizeof(int16_t));
    memcpy(&ib, &data[4], sizeof(int16_t));
    memcpy(&ic, &data[6], sizeof(int16_t));
    motor->Feedback.Temperature     = (int8_t)data[1];
    motor->Feedback.Phase_Current_A = (float)ia * 0.01f;
    motor->Feedback.Phase_Current_B = (float)ib * 0.01f;
    motor->Feedback.Phase_Current_C = (float)ic * 0.01f;
}

static void MT_SingleTurn_Pos_Callback(MT_t* motor, const uint8_t* data)
{
    int16_t  iq = 0, spd = 0;
    uint16_t enc = 0;
    memcpy(&iq,  &data[2], sizeof(int16_t));
    memcpy(&spd, &data[4], sizeof(int16_t));
    memcpy(&enc, &data[6], sizeof(uint16_t));
    motor->Feedback.Temperature        = (int8_t)data[1];
    motor->Feedback.Current            = (float)iq * 0.01f;
    motor->Feedback.Speed              = (float)spd;
    motor->Feedback.SingleTurn_Encoder = enc;
}

/* ==================== 接收回调 ==================== */
static void MT_RxHandler(uint32_t id, const uint8_t* data,
                         uint8_t len, void* user)
{
    (void)id;
    MT_t* motor = (MT_t*)user;
    if (!motor || !motor->IsInit || !data || len < 8) return;

    switch (data[0])
    {
    case READ_MULTITURN_ENC:
        memcpy(&motor->Feedback.MultiTurn_Encoder, &data[4], sizeof(int32_t));
        break;
    case READ_MULTITURN_ENC_RAW:
        memcpy(&motor->Feedback.MultiTurn_Encoder_Raw, &data[4], sizeof(int32_t));
        break;
    case READ_MULTITURN_ANGLE:
    {
        int32_t v = 0;
        memcpy(&v, &data[4], sizeof(int32_t));
        motor->Feedback.MultiTurn_Angle = (float)v * 0.01f;
        break;
    }
    case READ_SINGLETURN_ANGLE:
    {
        int32_t v = 0;
        memcpy(&v, &data[4], sizeof(int32_t));
        motor->Feedback.SingleTurn_Angle = (float)v * 0.01f;
        break;
    }
    case READ_STATUS1: MT_Status1_Callback(motor, data); break;
    case READ_STATUS2: MT_Status2_Callback(motor, data); break;
    case READ_STATUS3: MT_Status3_Callback(motor, data); break;

    case TORQUE_CTRL:
    case VELOCITY_CTRL:
    case ABS_POS_CTRL:
    case INCREMENT_POS_CTRL:
    case FORCE_POS_CTRL:
        MT_Status2_Callback(motor, data); break;
    case SINGLETURN_POS_CTRL:
        MT_SingleTurn_Pos_Callback(motor, data); break;

    case SYS_MODE:
        motor->Feedback.Run_Mode = (RMD_ControlMode)data[7]; break;

    case WRITE_PID_TO_RAM:
    case WRITE_PID_TO_ROM:
        MT_Write_PID_Param_Callback(motor, data); break;
    case WRITE_ACCEL:
        MT_Write_Accel_Callback(motor, data); break;

    default: break;
    }
}

/* ==================== 初始化 ==================== */
error_t MT_Bus_Init(MT_BusController* bus, Motor_Transport* transport)
{
    if (!bus || !transport) return ERR_FALSE_PARAMETER;
    memset(bus, 0, sizeof(*bus));
    bus->transport = transport;
    return ERR_NONE;
}

error_t MT_Init(MT_t* motor, MT_BusController* bus, MT_ID id, MT_Type type)
{
    /* 契约：调用者传错是 bug */
    BSP_ASSERT(motor != NULL,                                "motor is NULL");
    BSP_ASSERT(bus != NULL && bus->transport != NULL,        "bus or transport is NULL");
    BSP_ASSERT(id >= MT_1 && id < MT_End,                    "id out of [MT_1, MT_32]");
    BSP_ASSERT(type >= MT_Motor_Begin && type < MT_Motor_End,"type invalid");

    /* 同总线 ID 冲突检测：反馈 ID = ID + RX，必须唯一 */
    uint32_t bit = 1u << (id - MT_1);

    taskENTER_CRITICAL();
    if (bus->id_bitmap & bit)
    {
        taskEXIT_CRITICAL();
        return ERR_DEVICE_BUSY;
    }
    bus->id_bitmap |= bit;
    taskEXIT_CRITICAL();

    memset(motor, 0, sizeof(*motor));
    motor->bus    = bus;
    motor->ID     = id;
    motor->Type   = type;
    motor->limits = &RMD_limits[type];

    /* 订阅反馈帧：user = motor，无全局表、无 NULL 解引用 */
    error_t ret = bus->transport->subscribe(bus->transport,
                                            (uint32_t)(id + RX),
                                            MT_RxHandler, motor);
    if (ret != ERR_NONE)
    {
        taskENTER_CRITICAL();
        bus->id_bitmap &= ~bit;
        taskEXIT_CRITICAL();
        return ret;
    }

    motor->IsInit = true;
    return ERR_NONE;
}

/* ==================== PID / 加减速写入 ==================== */
error_t MT_Write_PID_Param(MT_t* motor, RMD_PIDParamType index, float param, WRITE_PID position)
{
    BSP_ASSERT(motor != NULL, "motor is NULL");
    if (!motor || !motor->IsInit) return ERR_FALSE_PARAMETER;

    const RMD_Limits* L = motor->limits;
    switch ((uint8_t)index)
    {
    case CURRENT_KP:  Absolute_Limit(&param, L->PID_torq_MaxKp, 0); break;
    case CURRENT_KI:  Absolute_Limit(&param, L->PID_torq_MaxKi, 0); break;
    case SPEED_KP:    Absolute_Limit(&param, L->PID_spd_MaxKp,  0); break;
    case SPEED_KI:    Absolute_Limit(&param, L->PID_spd_MaxKi,  0); break;
    case POSITION_KP: Absolute_Limit(&param, L->PID_loc_MaxKp,  0); break;
    case POSITION_KI: Absolute_Limit(&param, L->PID_loc_MaxKi,  0); break;
    case POSITION_KD: Absolute_Limit(&param, L->PID_loc_MaxKd,  0); break;
    default:          return ERR_FALSE_PARAMETER;
    }

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)position;
    frame[1] = (uint8_t)index;
    memcpy(&frame[4], &param, sizeof(float));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

error_t MT_Write_Accel(MT_t* motor, float accel, RMD_AccelLimitType index)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    if (index < POSITION_PLANNING_ACCELERATION ||
        index > VELOCITY_PLANNING_DECELERATION) return ERR_FALSE_PARAMETER;

    const RMD_Limits* L = motor->limits;
    float abs_val = accel >= 0.0f ? accel : -accel;
    if (abs_val < (float)L->accelAbsMin) abs_val = (float)L->accelAbsMin;
    if (abs_val > (float)L->accelAbsMax) abs_val = (float)L->accelAbsMax;
    accel = (accel >= 0.0f) ? abs_val : -abs_val;

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)WRITE_ACCEL;
    frame[1] = (uint8_t)index;
    memcpy(&frame[4], &accel, sizeof(float));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

/* ==================== 编码器/角度读取 ==================== */
error_t MT_Read_MultiTurn_Encoder(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, READ_MULTITURN_ENC);
}

error_t MT_Read_MultiTurn_Encoder_Raw(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, READ_MULTITURN_ENC_RAW);
}

error_t MT_Set_MultiTurn_Zero(MT_t* motor, int32_t encoder_offset)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)SET_MULTITURN_ZERO;
    memcpy(&frame[4], &encoder_offset, sizeof(int32_t));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

error_t MT_Set_Current_Encoder_As_Zero(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, SET_CURRENT_ENC_AS_ZERO);
}

error_t MT_Read_MultiTurn_Angle(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, READ_MULTITURN_ANGLE);
}

error_t MT_Read_SingleTurn_Angle(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, READ_SINGLETURN_ANGLE);
}

/* ==================== 状态读取 ==================== */
error_t MT_Read_Status1(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, READ_STATUS1);
}

error_t MT_Read_Status2(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, READ_STATUS2);
}

error_t MT_Read_Status3(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, READ_STATUS3);
}

/* ==================== 启停 ==================== */
error_t MT_Motor_Shutdown(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, MOTOR_SHUTDOWN);
}

error_t MT_Motor_Stop(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, MOTOR_STOP);
}

/* ==================== 控制命令 ==================== */
error_t MT_Torque_Control(MT_t* motor, float current)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");

    Absolute_Limit(&current, motor->limits->maxStallCurrent, -motor->limits->maxStallCurrent);
    int16_t iq = MT_Float_To_Int16(current * 100.0f);

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)TORQUE_CTRL;
    memcpy(&frame[4], &iq, sizeof(int16_t));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

error_t MT_Velocity_Control(MT_t* motor, float speed, uint8_t max_torque)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");

    Absolute_Limit(&speed, motor->limits->maxSpeed, -motor->limits->maxSpeed);
    int32_t spd = MT_Float_To_Int32(speed * 100.0f);

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)VELOCITY_CTRL;
    frame[1] = max_torque;
    memcpy(&frame[4], &spd, sizeof(int32_t));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

error_t MT_Absolute_Position_Control(MT_t* motor, float angle, uint16_t max_speed)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");

    int32_t ang = MT_Float_To_Int32(angle * 100.0f);

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)ABS_POS_CTRL;
    memcpy(&frame[2], &max_speed, sizeof(uint16_t));
    memcpy(&frame[4], &ang,       sizeof(int32_t));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

error_t MT_SingleTurn_Position_Control(MT_t* motor, float angle,
                                       RMD__Direction direction, uint16_t max_speed)
{
    BSP_ASSERT(motor != NULL, "motor is NULL");
    BSP_ASSERT(angle >= 0.0f && angle <= 360.0f, "angle out of [0,360]");
    BSP_ASSERT(direction == CLOCKWISE || direction == COUNTERCLOCKWISE, "direction invalid");

    uint16_t ang = (uint16_t)MT_Float_To_Int32(angle * 100.0f);

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)SINGLETURN_POS_CTRL;
    frame[1] = (uint8_t)direction;
    memcpy(&frame[2], &max_speed, sizeof(uint16_t));
    memcpy(&frame[4], &ang,       sizeof(uint16_t));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

error_t MT_Increment_Position_Control(MT_t* motor, float angle, uint16_t max_speed)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");

    int32_t ang = MT_Float_To_Int32(angle * 100.0f);

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)INCREMENT_POS_CTRL;
    memcpy(&frame[2], &max_speed, sizeof(uint16_t));
    memcpy(&frame[4], &ang,       sizeof(int32_t));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

error_t MT_Force_Position_Control(MT_t* motor, float angle,
                                  uint16_t max_speed, uint8_t max_torque)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");

    int32_t ang = MT_Float_To_Int32(angle * 100.0f);

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)FORCE_POS_CTRL;
    frame[1] = max_torque;
    memcpy(&frame[2], &max_speed, sizeof(uint16_t));
    memcpy(&frame[4], &ang,       sizeof(int32_t));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

/* ==================== 系统 / 抱闸 ==================== */
error_t MT_Read_System_Mode(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, SYS_MODE);
}

error_t MT_System_Reset(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, SYSTEM_REset);
}

error_t MT_Brake_Release(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, BRAKE_RELEASE);
}

error_t MT_Brake_Lock(MT_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return MT_Send_NoData(motor, BRAKE_LOCK);
}

/* ==================== 主动回复 ==================== */
error_t MT_Set_Feedback_Function(MT_t* motor, RMD_Command command,
                                 bool enable, uint32_t interval_ms)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");

    switch (command)
    {
    case READ_MULTITURN_ENC:
    case READ_MULTITURN_ENC_RAW:
    case READ_MULTITURN_ANGLE:
    case READ_SINGLETURN_ANGLE:
    case READ_STATUS1:
    case READ_STATUS2:
    case READ_STATUS3:
        break;
    default:
        return ERR_FALSE_PARAMETER;    /* 不再断言 false，改返回码 */
    }

    uint16_t interval = (interval_ms > 655350u) ? 65535u : (uint16_t)(interval_ms / 10u);

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)FEEDBACK_FUNCTION;
    frame[1] = (uint8_t)command;
    frame[2] = enable ? 1 : 0;
    memcpy(&frame[3], &interval, sizeof(uint16_t));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}

/* ==================== 功能控制 ==================== */
error_t MT_Misc_Function_Control(MT_t* motor, RMD_MiscFuncionIndex index, int32_t value)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    BSP_ASSERT(index >= CLEAR_MULTI_ENC && index <= ERROR_AUTO_RECOVERY_EN,"电机索引错误");

    uint8_t frame[8] = {0};
    frame[0] = (uint8_t)MISC_FUNCTION_CONTROL;
    frame[1] = (uint8_t)index;
    memcpy(&frame[4], &value, sizeof(int32_t));
    return MT_Send(motor, motor->ID + TX_SINGLE, frame, 8);
}