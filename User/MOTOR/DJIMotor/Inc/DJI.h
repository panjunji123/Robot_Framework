#ifndef DJI_H
#define DJI_H

#include <stdint.h>
#include <stdbool.h>

#include "motor_transport.h"
#include "mw_math.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    GM_Begin = 0x00,
    GM_2006  = 0x00,
    GM_3508  = 0x01,
    GM_6020  = 0x02,
    GM_End   = 0x03,
} GM_Type;

struct DJI_CharacterParam
{
    float    GearBoxRate;
    float    IDLE_GearBoxRPM;
    float    IDLE_GearBoxRad;
    float    Rated_GearBoxRPM;
    float    Rated_GearBoxRad;
    float    IDLE_RotorRPM;
    float    IDLE_RotorCurrent_A;
    float    IDLE_RotorCurrent_mA;
    float    Rated_RotorRPM;
    float    Rated_Torque_NM;
    float    Rated_Current_A;
    float    Rated_Current_mA;
    float    Rated_Voltage_V;
    float    Torque_Constant_NM_A;
    float    Speed_Constant_RPM_V;
    float    Speed_Torque_Gradient;
    float    MaxTemperature;
    uint16_t Encoder_Per_Round;
    float    Max_Current;
    float    Max_Votage;
};

extern const struct DJI_CharacterParam DJI_Characterparam[GM_End - GM_Begin];



typedef struct
{
    uint16_t Encoder;
    int16_t  RPM;
    int16_t  Current;
    int8_t   Temperature;
    uint8_t  Reserved;
} DJI_FeedBackMsg;


typedef enum
{
    DJI_Begin     = 0x201,
    DJI_1         = 0x201,
    DJI_2         = 0x202,
    DJI_3         = 0x203,
    DJI_4         = 0x204,
    DJI_IDLowMax  = 0x204,

    DJI_IDHighMin = 0x205,
    DJI_5         = 0x205,
    DJI_6         = 0x206,
    DJI_7         = 0x207,
    DJI_8         = 0x208,
    DJI_End       = 0x209,
    DJI_9         = 0x209,
    DJI_10        = 0x20A,
    DJI_11        = 0x20B,
} DJI_ID;


#define DJI_GROUP_COUNT 6
#define DJI_Message_num 4
#define DJI_Type_num 3

typedef struct
{
    Motor_Transport* transport;
    int16_t          output[DJI_GROUP_COUNT][DJI_Message_num];   //6种帧4个槽
    uint8_t          seg_type[DJI_Type_num];                
} DJI_BusController;


typedef struct
{
    DJI_BusController*               ctrl;
    DJI_ID                           MotorID;
    GM_Type                          Motor_Type;
    const struct DJI_CharacterParam* param;
    DJI_FeedBackMsg                  Msg;
    bool                             IsInit;
} DJI_t;

error_t DJI_Bus_Init(DJI_BusController* ctrl, Motor_Transport* transport);
error_t DJI_Init(DJI_t* motor, DJI_BusController* ctrl,
                 DJI_ID id, GM_Type type);

error_t DJI_Control_Current(DJI_t* motor, int16_t current);
error_t DJI_Control_Votage(DJI_t* motor, int16_t voltage);   /* 仅 GM_6020 */

#ifdef __cplusplus
}
#endif
#endif // DJI_H