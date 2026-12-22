#ifndef VESC_H
#define VESC_H

#include <stdint.h>
#include <stdbool.h>

#include "motor_transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/* VESC 官方 bldc 固件的 CAN ID 布局：controller_id | (packet << 8)，以扩展帧发送。
 * 如果你的固件把命令放在 bit16，把这里改成 16。 */
#define VESC_ID_SHIFT 8

typedef enum
{
    vesc_begin = 0x00,
    vesc_2006  = 0x00,
    vesc_3508  = 0x01,
    vesc_6020  = 0x02,
    vesc_end   = 0x03,
} vesc_motor_type;

/* 只保留 VESC 侧真正会用到的量：转速与电流的换算由 VESC 自己完成，
 * 编码器线数、转矩常数这类电机本体的参数在这里没有意义。 */
typedef struct VESC_CharacterParam
{
    float GearBoxRate;
    float Rated_RotorRPM;
    float Rated_Current_A;
    float MaxTemperature;
} VESC_CharacterParam;

extern const VESC_CharacterParam VESC_Characterparam[vesc_end - vesc_begin];

/* VESC 电调指令 */
typedef enum
{
    vesc_set_duty                 = 0x00, /* 占空比，-1 到 +1 */
    vesc_set_current              = 0x01, /* 电机电流，安培 */
    vesc_set_current_brake        = 0x02, /* 刹车电流，安培 */
    vesc_set_rpm                  = 0x03, /* 电转速 ERPM */
    vesc_set_pos                  = 0x04, /* 位置，0 到 360 度 */
    vesc_set_current_rel          = 0x0A, /* 相对最大电流的占比，-1 到 +1 */
    vesc_set_current_brake_rel    = 0x0B, /* 相对最大刹车电流的占比，-1 到 +1 */
    vesc_set_current_handbrake    = 0x0C, /* 手刹电流，安培 */
    vesc_set_current_handbrake_rel= 0x0D, /* 相对最大手刹电流的占比，-1 到 +1 */
} vesc_command;

/* 电机返回帧的内容模式 */
typedef enum
{
    vesc_can_status1 = 0x09,
    vesc_can_status2 = 0x0E,
    vesc_can_status3 = 0x0F,
    vesc_can_status4 = 0x10,
    vesc_can_status5 = 0x1B,
    vesc_can_status6 = 0x3A,
} vesc_status_command;

/* 各状态帧解析后的内容，原值都是大端 */
typedef struct { float vesc_erpm; float vesc_current_in; float vesc_encoder; } vesc_feedback1;
typedef struct { float vesc_amp_hours; float vesc_amp_hours_chg; } vesc_feedback2;
typedef struct { float vesc_watt_hours; float vesc_watt_hours_chg; } vesc_feedback3;
typedef struct
{
    float vesc_mos_temperature;
    float vesc_motor_temperature;
    float vesc_current_in;
    float vesc_pid_pos;
} vesc_feedback4;
typedef struct { float vesc_tachometer; float vesc_volts_in; } vesc_feedback5;
typedef struct
{
    float vesc_voltage1;
    float vesc_voltage2;
    float vesc_voltage3;
    float vesc_ppm;
} vesc_feedback6;

/* 每个句柄只会订阅两类状态帧，两块缓冲共用同一片内存即可 */
typedef union
{
    vesc_feedback1 fb1;
    vesc_feedback2 fb2;
    vesc_feedback3 fb3;
    vesc_feedback4 fb4;
    vesc_feedback5 fb5;
    vesc_feedback6 fb6;
} VESC_Feedback_Union;

typedef struct
{
    Motor_Transport* transport;
    uint32_t         id_bitmap[8]; /* bit (id & 0xFF) 表示该控制器 ID 已占用 */
} VESC_BusController;

typedef struct VESC_t
{
    VESC_BusController*        bus;
    uint32_t                   vesc_id;
    uint32_t                   Feedback_ID1;
    uint32_t                   Feedback_ID2;
    vesc_status_command        status1;
    vesc_status_command        status2;
    vesc_motor_type            Motor_Type;
    const VESC_CharacterParam* param;
    VESC_Feedback_Union        Msg1;
    VESC_Feedback_Union        Msg2;
    bool                       IsInit;
} VESC_t;

error_t VESC_Bus_Init(VESC_BusController* bus, Motor_Transport* transport);

error_t VESC_Init(VESC_t* handle, VESC_BusController* bus, uint32_t vesc_id,
                  vesc_status_command status1, vesc_status_command status2,
                  vesc_motor_type motor_type);

error_t VESC_Control(VESC_t* handle, vesc_command command, float data);

#ifdef __cplusplus
}
#endif
#endif // VESC_H
