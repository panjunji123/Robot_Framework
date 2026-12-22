#ifndef DM_H
#define DM_H

#include <stdint.h>
#include <stdbool.h>

#include "motor_transport.h"
#include "mw_math.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DM_MOTOR_NUM  10
#define MST_ID_MIN    0x40u
#define MST_ID_MAX    0x49u
#define CAN_ID_MIN    0x00u
#define CAN_ID_MAX    0x09u

/* ============ 状态与地址 ============ */

typedef enum
{
    DM_DISABLE      = 0x0,
    DM_ENABLE       = 0x1,
    DM_OCUnexpected = 0x3,
    DM_SensorError  = 0x4,
    DM_EncoderError = 0x5,
    DM_OverVoltage  = 0x8,
    DM_UnderVoltage = 0x9,
    DM_OverCurrent  = 0xA,
    DM_MosOverTemp  = 0xB,
    DM_CoilOverTemp = 0xC,
    DM_Offline      = 0xD,
    DM_OverLoad     = 0xE,
} DM_Status;

typedef enum
{
    Control_MIT       = 0x000,
    Control_Pos       = 0x100,
    Control_Speed     = 0x200,
    Control_FORCE_POS = 0x300,
} Address_Offset;

/* ============ 反馈 ============ */

typedef struct
{
    uint32_t  ID_Low;
    DM_Status Status;
    float     Pos;
    float     Speed;
    float     Torque;
    float     Temperature_MOS;
    float     Temperature_Rotor;
} DM_Feedback;

/* ============ 参数表 ============ */

typedef struct
{
    float    GearBoxRate;
    float    IDLE_GearBoxRPM;
    float    IDLE_GearBoxRad;
    float    Rated_GearBoxRPM;
    float    Rated_GearBoxRad;

   
    float    Torque_MAX;
    float    Torque_Min;

    float    KpMax;
    float    KpMin;
    float    KdMax;
    float    KdMin;

    float    Pos_MAX;
    float    Pos_MIN;
    float    Speed_MAX;
    float    Speed_MIN;
} DM_CharacterParam;

typedef enum
{
    DM_Begin = 0x00,
    DM2325   = 0x00,
    DM3519   = 0x01,
    DM4310   = 0x02,
    DM10010  = 0x03,
    DM_End   = 0x04,
} DM_Type;

extern const DM_CharacterParam DM_Characterparam[DM_End - DM_Begin];


typedef struct
{
    Motor_Transport* transport;
    uint32_t         can_id_bitmap;   
    uint32_t         mst_id_bitmap;   
} DM_BusController;

/* ============ 电机句柄 ============ */

typedef struct DM
{
    DM_BusController*        bus;
    uint32_t                 CAN_ID;
    uint32_t                 MST_ID;
    DM_Type                  Motor_Type;
    const DM_CharacterParam* param;
    DM_Feedback              Msg;
    bool                     IsInit;
} DM_t;

/* ============ API ============ */

error_t DM_Bus_Init(DM_BusController* bus, Motor_Transport* transport);
error_t DM_Init(DM_t* motor, DM_BusController* bus,
                uint32_t mst_id, uint32_t can_id, DM_Type type);

error_t DM_Control_MIT(DM_t* motor, float Pos, float Speed,
                       float Pos_Kp, float Pos_Kd, float Torque);
error_t DM_Control_FORCE_POS(DM_t* motor, float Speed_MAX, float Pos_Expect, float Current_MAX);
error_t DM_Control_Pos(DM_t* motor, float Pos, float Speed);
error_t DM_Control_Speed(DM_t* motor, float Speed);

error_t DM_Disable(DM_t* motor);
error_t DM_Enable(DM_t* motor);

#ifdef __cplusplus
}
#endif
#endif // DM_H