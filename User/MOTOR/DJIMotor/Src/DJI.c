#include "DJI.h"

#include <string.h>
#include "FreeRTOS.h"
#include "task.h"

/* ============ 参数表 ============ */

const struct DJI_CharacterParam DJI_Characterparam[GM_End - GM_Begin] = {
    /* GM_2006 */
    {
        .GearBoxRate = 36.0f, .IDLE_GearBoxRPM = 500.0f,
        .IDLE_GearBoxRad = 500.0f * PI / 30.0f,
        .Rated_GearBoxRPM = 416.0f, .Rated_GearBoxRad = 416.0f * PI / 30.0f,
        .IDLE_RotorRPM = 500.0f * 36.0f,
        .IDLE_RotorCurrent_A = 0.6f, .IDLE_RotorCurrent_mA = 0.6f * 1000.0f,
        .Rated_RotorRPM = 416.0f * 36.0f,
        .Rated_Torque_NM = 1.0f,
        .Rated_Current_A = 3.0f, .Rated_Current_mA = 3.0f * 1000.0f,
        .Rated_Voltage_V = 24.0f,
        .Torque_Constant_NM_A = 0.18f,
        .Speed_Constant_RPM_V = 32.96f,
        .Speed_Torque_Gradient = 110.0f,
        .MaxTemperature = 55.0f,
        .Encoder_Per_Round = 8192,
        .Max_Current = 10000.0f, .Max_Votage = 0.0f,
    },
    /* GM_3508 */
    {
        .GearBoxRate = 3591.0f / 187.0f, .IDLE_GearBoxRPM = 482.0f,
        .IDLE_GearBoxRad = 482.0f * PI / 30.0f,
        .Rated_GearBoxRPM = 469.0f, .Rated_GearBoxRad = 469.0f * PI / 30.0f,
        .IDLE_RotorRPM = 482.0f * 3591.0f / 187.0f,
        .IDLE_RotorCurrent_A = 0.78f, .IDLE_RotorCurrent_mA = 0.78f * 1000.0f,
        .Rated_RotorRPM = 469.0f * 3591.0f / 187.0f,
        .Rated_Torque_NM = 3.0f,
        .Rated_Current_A = 16.0f, .Rated_Current_mA = 16.0f * 1000.0f,
        .Rated_Voltage_V = 24.0f,
        .Torque_Constant_NM_A = 0.3f,
        .Speed_Constant_RPM_V = 24.48f,
        .Speed_Torque_Gradient = 72.0f,
        .MaxTemperature = 90.0f,
        .Encoder_Per_Round = 8192,
        .Max_Current = 20000.0f, .Max_Votage = 0.0f,
    },
    /* GM_6020 */
    {
        .GearBoxRate = 1.0f, .IDLE_GearBoxRPM = 320.0f,
        .IDLE_GearBoxRad = 320.0f * PI / 30.0f,
        .Rated_GearBoxRPM = 132.0f, .Rated_GearBoxRad = 132.0f * PI / 30.0f,
        .IDLE_RotorRPM = 320.0f,
        .IDLE_RotorCurrent_A = 0.00078f, .IDLE_RotorCurrent_mA = 0.78f,
        .Rated_RotorRPM = 320.0f,
        .Rated_Torque_NM = 1.2f,
        .Rated_Current_A = 1.62f, .Rated_Current_mA = 1.62f * 1000.0f,
        .Rated_Voltage_V = 25.0f,
        .Torque_Constant_NM_A = 0.741f,
        .Speed_Constant_RPM_V = 13.33f,
        .Speed_Torque_Gradient = 156.0f,
        .MaxTemperature = 125.0f,
        .Encoder_Per_Round = 8192,
        .Max_Current = 30000.0f, .Max_Votage = 25000.0f,
    },
};

/* ============ 组定义 ============ */

typedef enum
{
    GRP_LOW_3508_2006 = 0,
    GRP_HIGH_3508_2006,
    GRP_LOW_CUR_6020,
    GRP_HIGH_CUR_6020,
    GRP_LOW_VOL_6020,
    GRP_HIGH_VOL_6020,
} DJI_GroupId;

static const uint32_t s_frame_id[DJI_GROUP_COUNT] = {
    0x200, 0x1FF, 0x1FE, 0x2FE, 0x1FF, 0x2FF,
};

/* 段定义 */
typedef enum
{
    SEG_201_204 = 0,
    SEG_205_208 = 1,
    SEG_209_20B = 2,
} DJI_Segment;


static inline uint8_t DJI_Segment_Of(DJI_ID id)
{
    if (id >= DJI_1 && id <= DJI_4) return SEG_201_204;
    if (id >= DJI_5 && id <= DJI_8) return SEG_205_208;
    if (id >= DJI_9 && id <= DJI_11) return SEG_209_20B;
    return 0xFF;
}

static inline uint8_t DJI_Type_Code(GM_Type t)
{
    return (t == GM_6020) ? 1u : 2u;
}

static error_t DJI_Resolve_Group(DJI_t* m, bool is_voltage,
                                 uint8_t* out_grp, uint8_t* out_slot)
{
    DJI_ID id = m->MotorID;
    if (m->Motor_Type == GM_6020)
    {
        if (id >= DJI_5 && id <= DJI_8)
        {
            *out_grp  = is_voltage ? GRP_LOW_VOL_6020 : GRP_LOW_CUR_6020;
            *out_slot = (uint8_t)(id - DJI_5);
            return ERR_NONE;
        }
        if (id >= DJI_9 && id <= DJI_11)
        {
            *out_grp  = is_voltage ? GRP_HIGH_VOL_6020 : GRP_HIGH_CUR_6020;
            *out_slot = (uint8_t)(id - DJI_9);
            return ERR_NONE;
        }
        return ERR_FALSE_PARAMETER;
    }
    /* 3508 / 2006 */
    if (id >= DJI_1 && id <= DJI_4)
    {
        *out_grp  = GRP_LOW_3508_2006;
        *out_slot = (uint8_t)(id - DJI_1);
        return ERR_NONE;
    }
    if (id >= DJI_5 && id <= DJI_8)
    {
        *out_grp  = GRP_HIGH_3508_2006;
        *out_slot = (uint8_t)(id - DJI_5);
        return ERR_NONE;
    }
    return ERR_FALSE_PARAMETER;
}

static error_t DJI_Send_Group(DJI_t* m, uint8_t grp)
{
    int16_t* out = m->ctrl->output[grp];
    uint8_t  frame[8];
    for (int i = 0; i < 4; i++)
    {
        frame[i * 2]     = (uint8_t)(out[i] >> 8);
        frame[i * 2 + 1] = (uint8_t)(out[i] & 0xFF);
    }
    return m->ctrl->transport->send(m->ctrl->transport,
                                    s_frame_id[grp], frame, 8,false,false);
}

static void DJI_RxHandler(uint32_t id, const uint8_t* data,
                          uint8_t len, void* user)
{
    (void)id;
    DJI_t* m = (DJI_t*)user;
    if (!m || !m->IsInit || !data || len < 7) return;

    taskENTER_CRITICAL();
    m->Msg.Encoder = (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
    m->Msg.RPM     = (int16_t)(((uint16_t)data[2] << 8) | data[3]);

    int16_t raw = (int16_t)(((uint16_t)data[4] << 8) | data[5]);
    m->Msg.Current = (int16_t)Int16ToFloat(raw, -16384, 16384,
                                           -m->param->Max_Current,
                                            m->param->Max_Current);

    if (m->Motor_Type == GM_3508 || m->Motor_Type == GM_6020)
        m->Msg.Temperature = (int8_t)data[6];

    m->Msg.Reserved = (len >= 8) ? data[7] : 0;
    taskEXIT_CRITICAL();
}


error_t DJI_Bus_Init(DJI_BusController* ctrl, Motor_Transport* transport)
{
    if (!ctrl || !transport) return ERR_FALSE_PARAMETER;
    memset(ctrl, 0, sizeof(*ctrl));
    ctrl->transport = transport;
    return ERR_NONE;
}


error_t DJI_Init(DJI_t* motor, DJI_BusController* ctrl,
                 DJI_ID id, GM_Type type)
{
    BSP_ASSERT(motor!=NULL&&ctrl!=NULL&&ctrl->transport!=NULL,"传入参数为空");
    BSP_ASSERT(id >= DJI_1 && id <= DJI_11,"传入参数不正确");
    BSP_ASSERT(type >= GM_Begin && type < GM_End,"传入参数不正确");

    uint8_t seg = DJI_Segment_Of(id);
    if (seg == 0xFF) return ERR_FALSE_PARAMETER;

    uint8_t code = DJI_Type_Code(type);
    if (seg == SEG_201_204 && code != 2u) return ERR_FALSE_PARAMETER;   /* 仅 3508/2006 */
    if (seg == SEG_209_20B && code != 1u) return ERR_FALSE_PARAMETER;   /* 仅 6020 */

    taskENTER_CRITICAL();
    if (ctrl->seg_type[seg] != 0u && ctrl->seg_type[seg] != code)
    {
        taskEXIT_CRITICAL();
        return ERR_FALSE_PARAMETER;
    }
    ctrl->seg_type[seg] = code;
    taskEXIT_CRITICAL();

    memset(motor, 0, sizeof(*motor));
    motor->ctrl       = ctrl;
    motor->MotorID    = id;
    motor->Motor_Type = type;
    motor->param      = &DJI_Characterparam[type - GM_Begin];

    error_t ret = ctrl->transport->subscribe(ctrl->transport, (uint32_t)id,
                                             DJI_RxHandler, motor);
    if (ret != ERR_NONE) return ret;

    motor->IsInit = true;
    return ERR_NONE;
}

error_t DJI_Control_Current(DJI_t* m, int16_t current)
{
    if (!m || !m->IsInit) return ERR_FALSE_PARAMETER;

    int32_t max = (int32_t)m->param->Max_Current;
    if (current >  max) current = (int16_t) max;
    if (current < -max) current = (int16_t)-max;

    uint8_t grp, slot;
    if (DJI_Resolve_Group(m, false, &grp, &slot) != ERR_NONE)
        return ERR_FALSE_PARAMETER;

    m->ctrl->output[grp][slot] = current;
    return DJI_Send_Group(m, grp);
}

error_t DJI_Control_Votage(DJI_t* m, int16_t voltage)
{
    if (!m || !m->IsInit)              return ERR_FALSE_PARAMETER;
    if (m->Motor_Type != GM_6020)      return ERR_FALSE_PARAMETER;

    int32_t max = (int32_t)m->param->Max_Votage;
    if (voltage >  max) voltage = (int16_t) max;
    if (voltage < -max) voltage = (int16_t)-max;

    uint8_t grp, slot;
    if (DJI_Resolve_Group(m, true, &grp, &slot) != ERR_NONE)
        return ERR_FALSE_PARAMETER;

    m->ctrl->output[grp][slot] = voltage;
    return DJI_Send_Group(m, grp);
}