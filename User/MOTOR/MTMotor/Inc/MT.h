#ifndef MT_H
#define MT_H

#include <stdint.h>
#include <stdbool.h>

#include "motor_transport.h"
#include "mw_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== 电机型号 ==================== */
typedef enum
{
    MT_Motor_Begin = 0x00,
    MT_RMD_X4_36   = 0x00,
    MT_Motor_End,
} MT_Type;

/* ==================== 错误状态位 ==================== */
typedef enum
{
    MOTOR_STALL         = 0x0002,
    UNDER_VOLTAGE       = 0x0004,
    OVER_VOLTAGE        = 0x0008,
    PHASE_CURRENT_OVER  = 0x0010,
    POWER_OVERLIMIT     = 0x0040,
    CALIB_WRITE_ERROR   = 0x0080,
    OVERSPEED           = 0x0100,
    COMPONENT_OVERTEMP  = 0x0800,
    MOTOR_OVERTEMP      = 0x1000,
    ENCODER_CALIB_ERROR = 0x2000,
    ENCODER_DATA_ERROR  = 0x4000,
} RMD_ErrBits;

/* ==================== 控制模式 ==================== */
typedef enum
{
    INVALID  = 0x00,
    CURRENT  = 0x01,
    SPEED    = 0x02,
    POSITION = 0x03,
    MIT      = 0x04,
} RMD_ControlMode;

typedef enum
{
    CLOCKWISE        = 0x00,
    COUNTERCLOCKWISE = 0x01,
} RMD__Direction;

/* ==================== CAN ID 基址 ==================== */
typedef enum
{
    TX_SINGLE     = 0x140,
    RX            = 0x240,
    TX_MULTI      = 0x280,
    TX_MIT_SINGLE = 0x400,
} RMD_CAN_ID_Base;

/* ==================== 电机 ID ==================== */
typedef enum
{
    MT_Begin = 0x00,
    MT_1 = 0x01,
    MT_2,  MT_3,  MT_4,  MT_5,  MT_6,  MT_7,  MT_8,
    MT_9,  MT_10, MT_11, MT_12, MT_13, MT_14, MT_15, MT_16,
    MT_17, MT_18, MT_19, MT_20, MT_21, MT_22, MT_23, MT_24,
    MT_25, MT_26, MT_27, MT_28, MT_29, MT_30, MT_31, MT_32,
    MT_End = 0x33,
} MT_ID;

/* ==================== 指令枚举 ==================== */
typedef enum
{
    WRITE_PID_TO_RAM        = 0x31,
    WRITE_PID_TO_ROM        = 0x32,
    WRITE_ACCEL             = 0x43,

    READ_MULTITURN_ENC      = 0x60,
    READ_MULTITURN_ENC_RAW  = 0x61,
    SET_MULTITURN_ZERO      = 0x63,
    SET_CURRENT_ENC_AS_ZERO = 0x64,
    READ_SINGLETURN_ENC     = 0x90,
    READ_MULTITURN_ANGLE    = 0x92,
    READ_SINGLETURN_ANGLE   = 0x94,

    READ_STATUS1            = 0x9A,
    READ_STATUS2            = 0x9C,
    READ_STATUS3            = 0x9D,

    MOTOR_SHUTDOWN          = 0x80,
    MOTOR_STOP              = 0x81,

    TORQUE_CTRL             = 0xA1,
    VELOCITY_CTRL           = 0xA2,
    ABS_POS_CTRL            = 0xA4,
    SINGLETURN_POS_CTRL     = 0xA6,
    INCREMENT_POS_CTRL      = 0xA8,
    FORCE_POS_CTRL          = 0xA9,

    SYS_MODE                = 0x70,
    SYSTEM_REset            = 0x76,

    BRAKE_RELEASE           = 0x77,
    BRAKE_LOCK              = 0x78,

    FEEDBACK_FUNCTION       = 0xB6,
    MISC_FUNCTION_CONTROL   = 0x20,
} RMD_Command;

typedef enum
{
    CLEAR_MULTI_ENC        = 0x01,
    CANID_FILTER_EN        = 0x02,
    ERROR_STATE_SEND_EN    = 0x03,
    POWEROFF_ENC_SAVE_EN   = 0x04,
    SET_CANID              = 0x05,
    SET_POS_MAX_POS_ANGLE  = 0x06,
    SET_POS_MAX_NEG_ANGLE  = 0x07,
    ERROR_AUTO_RECOVERY_EN = 0x08,
} RMD_MiscFuncionIndex;

typedef enum
{
    POSITION_PLANNING_ACCELERATION = 0x00,
    POSITION_PLANNING_DECELERATION = 0x01,
    VELOCITY_PLANNING_ACCELERATION = 0x02,
    VELOCITY_PLANNING_DECELERATION = 0x03,
} RMD_AccelLimitType;

typedef enum
{
    CURRENT_KP  = 0x01,
    CURRENT_KI  = 0x02,
    SPEED_KP    = 0x04,
    SPEED_KI    = 0x05,
    POSITION_KP = 0x07,
    POSITION_KI = 0x08,
    POSITION_KD = 0x09,
} RMD_PIDParamType;

typedef enum
{
    WRITE_RAM = 0x31,
    WRITE_ROM = 0x32,
} WRITE_PID;

/* ==================== 参数与反馈 ==================== */
typedef struct RMD_X4_36_Limits
{
    uint32_t accelAbsMax;
    uint32_t accelAbsMin;

    uint16_t reductionRatio;
    float    peakTorque;
    float    torqueConstant;
    float    polarPairs;

    float    maxStallCurrent;
    float    maxSpeed;

    uint16_t motorTimeoutTicks;

    float    PID_loc_MaxKp;
    float    PID_loc_MaxKi;
    float    PID_loc_MaxKd;

    float    PID_spd_MaxKp;
    float    PID_spd_MaxKi;

    float    PID_torq_MaxKp;
    float    PID_torq_MaxKi;

    float    MIT_MaxKp;
    float    MIT_MaxKd;
} RMD_Limits;

typedef struct
{
    float Current_Kp;
    float Current_Ki;
    float Speed_Kp;
    float Speed_Ki;
    float Pos_Kp;
    float Pos_Ki;
    float Pos_Kd;
} MT_PID_Param;

typedef struct
{
    float Position_Acceleration;
    float Position_Deceleration;
    float Velocity_Acceleration;
    float Velocity_Deceleration;
} MT_Accel;

typedef struct
{
    int32_t MultiTurn_Encoder;
    int32_t MultiTurn_Encoder_Raw;

    float   MultiTurn_Angle;
    float   SingleTurn_Angle;

    int8_t  Temperature;
    int8_t  MOS_Temperature;
    bool    Brake_Released;
    float   Voltage;
    uint16_t Error_State;

    float   Current;
    float   Speed;
    float   Angle;

    float   Phase_Current_A;
    float   Phase_Current_B;
    float   Phase_Current_C;

    uint16_t SingleTurn_Encoder;
    RMD_ControlMode Run_Mode;

    MT_PID_Param Read_PID_Param;
    MT_Accel     MT_Acceleration;
} MT_FeedBack;

/* ==================== 总线控制器 ====================
 * 每个 Motor_Transport 一个，负责：
 *   - 与传输层解耦（只认 Motor_Transport）
 *   - 同总线上 MT_ID 冲突检测（反馈 ID = ID + RX，必须唯一）
 */
typedef struct
{
    Motor_Transport* transport;
    uint32_t         id_bitmap;    /* bit (id-1) 表示 MT_ID 已占用 */
} MT_BusController;

/* ==================== 句柄 ==================== */
typedef struct MT_t
{
    MT_BusController* bus;
    MT_ID             ID;
    MT_Type           Type;
    const RMD_Limits* limits;
    MT_FeedBack       Feedback;
    bool              IsInit;
} MT_t;

extern const RMD_Limits RMD_limits[MT_Motor_End - MT_Motor_Begin];

/* ==================== 初始化 ==================== */
error_t MT_Bus_Init(MT_BusController* bus, Motor_Transport* transport);
error_t MT_Init(MT_t* motor, MT_BusController* bus, MT_ID id, MT_Type type);

/* ==================== PID / 加减速写入 ==================== */
error_t MT_Write_PID_Param(MT_t* motor, RMD_PIDParamType index, float param, WRITE_PID position);
error_t MT_Write_Accel(MT_t* motor, float accel, RMD_AccelLimitType index);

/* ==================== 编码器/角度读取 ==================== */
error_t MT_Read_MultiTurn_Encoder(MT_t* motor);
error_t MT_Read_MultiTurn_Encoder_Raw(MT_t* motor);
error_t MT_Set_MultiTurn_Zero(MT_t* motor, int32_t encoder_offset);
error_t MT_Set_Current_Encoder_As_Zero(MT_t* motor);
error_t MT_Read_MultiTurn_Angle(MT_t* motor);
error_t MT_Read_SingleTurn_Angle(MT_t* motor);

/* ==================== 状态读取 ==================== */
error_t MT_Read_Status1(MT_t* motor);
error_t MT_Read_Status2(MT_t* motor);
error_t MT_Read_Status3(MT_t* motor);

/* ==================== 启停 ==================== */
error_t MT_Motor_Shutdown(MT_t* motor);
error_t MT_Motor_Stop(MT_t* motor);

/* ==================== 控制 ==================== */
error_t MT_Torque_Control(MT_t* motor, float current);
error_t MT_Velocity_Control(MT_t* motor, float speed, uint8_t max_torque);
error_t MT_Absolute_Position_Control(MT_t* motor, float angle, uint16_t max_speed);
error_t MT_SingleTurn_Position_Control(MT_t* motor, float angle,
                                       RMD__Direction direction, uint16_t max_speed);
error_t MT_Increment_Position_Control(MT_t* motor, float angle, uint16_t max_speed);
error_t MT_Force_Position_Control(MT_t* motor, float angle,
                                  uint16_t max_speed, uint8_t max_torque);

/* ==================== 系统 / 抱闸 / 主动回复 ==================== */
error_t MT_Read_System_Mode(MT_t* motor);
error_t MT_System_Reset(MT_t* motor);
error_t MT_Brake_Release(MT_t* motor);
error_t MT_Brake_Lock(MT_t* motor);

error_t MT_Set_Feedback_Function(MT_t* motor, RMD_Command command,
                                 bool enable, uint32_t interval_ms);
error_t MT_Misc_Function_Control(MT_t* motor, RMD_MiscFuncionIndex index, int32_t value);

#ifdef __cplusplus
}
#endif
#endif // MT_H