#include "DM.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "bsp_assert.h"

/* ============ 使能 / 失能帧 ============ */

static const uint8_t Enable_data[8]  = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFC};
static const uint8_t Disable_data[8] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFD};

/* ============ 参数表 ============ */

const DM_CharacterParam DM_Characterparam[DM_End - DM_Begin] = {
    /* DM2325 */
    {
        .GearBoxRate      = 1.0f / 25.0f,
        .IDLE_GearBoxRPM  = 560.f,
        .IDLE_GearBoxRad  = 560.f * 2.f * PI / 60.f,
        .Rated_GearBoxRPM = 380.f,
        .Rated_GearBoxRad = 380.f * 2.f * PI / 60.f,
        .Torque_MAX = 10.f,   .Torque_Min = -10.f,
        .KpMax = 500.f,       .KpMin = 0.0f,
        .KdMax = 5.0f,        .KdMin = 0.0f,
        .Pos_MAX   = 3.1415926f,  .Pos_MIN   = -3.1415926f,
        .Speed_MAX = 45.0f,       .Speed_MIN = -45.0f,
    },
    /* DM3519 */
    {
        .GearBoxRate      = 3591.f / 187.f,
        .IDLE_GearBoxRPM  = 435.f,
        .IDLE_GearBoxRad  = 435.f * 2.f * PI / 60.f,
        .Rated_GearBoxRPM = 395.f,
        .Rated_GearBoxRad = 395.f * 2.f * PI / 60.f,
        .Torque_MAX = 10.f,   .Torque_Min = -10.f,
        .KpMax = 500.f,       .KpMin = 0.0f,
        .KdMax = 5.0f,        .KdMin = 0.0f,
        .Pos_MAX   = 3.1415926f,  .Pos_MIN   = -3.1415926f,
        .Speed_MAX = 45.0f,       .Speed_MIN = -45.0f,
    },
    /* DM4310 */
    {
        .GearBoxRate      = 10.0f,
        .IDLE_GearBoxRPM  = 200.f,
        .IDLE_GearBoxRad  = 200.f * 2.f * PI / 60.f,
        .Rated_GearBoxRPM = 120.f,
        .Rated_GearBoxRad = 120.f * 2.f * PI / 60.f,
        .Torque_MAX = 10.f,   .Torque_Min = -10.f,
        .KpMax = 500.f,       .KpMin = 0.0f,
        .KdMax = 5.0f,        .KdMin = 0.0f,
        .Pos_MAX   = 3.1415926f,  .Pos_MIN   = -3.1415926f,
        .Speed_MAX = 45.0f,       .Speed_MIN = -45.0f,
    },
    /* DM10010 */
    {
        .GearBoxRate      = 10.0f,
        .IDLE_GearBoxRPM  = 100.f,
        .IDLE_GearBoxRad  = 100.f * 2.f * PI / 60.f,
        .Rated_GearBoxRPM = 70.f,
        .Rated_GearBoxRad = 70.f * 2.f * PI / 60.f,
        .Torque_MAX = 10.f,   .Torque_Min = -10.f,
        .KpMax = 500.f,       .KpMin = 0.0f,
        .KdMax = 5.0f,        .KdMin = 0.0f,
        .Pos_MAX   = 3.1415926f,  .Pos_MIN   = -3.1415926f,
        .Speed_MAX = 45.0f,       .Speed_MIN = -45.0f,
    },
};

/* ============ 内部工具 ============ */

static inline error_t DM_Send(DM_t* m, uint32_t frame_id,
                              const uint8_t* data, uint8_t len)
{
    return m->bus->transport->send(m->bus->transport, frame_id, data, len,false,false);
}

static inline void pack_float_le(uint8_t* dst, float v)
{
    union { float f; uint32_t u; } cvt;
    cvt.f = v;
    dst[0] = (uint8_t)( cvt.u        & 0xFF);
    dst[1] = (uint8_t)((cvt.u >>  8) & 0xFF);
    dst[2] = (uint8_t)((cvt.u >> 16) & 0xFF);
    dst[3] = (uint8_t)((cvt.u >> 24) & 0xFF);
}

/* ============ 接收回调 ============ */

static void DM_RxHandler(uint32_t id, const uint8_t* data,
                         uint8_t len, void* user)
{
    (void)id;
    DM_t* m = (DM_t*)user;
    if (!m || !m->IsInit || !data || len < 8) return;

    const DM_CharacterParam* p = m->param;
    if (!p) return;

    taskENTER_CRITICAL();

    m->Msg.ID_Low = (uint32_t)(data[0] & 0x0F);
    m->Msg.Status = (DM_Status)((data[0] >> 4) & 0x0F);

    m->Msg.Pos = uint_to_float((uint16_t)((data[1] << 8) | data[2]),
                               p->Pos_MIN, p->Pos_MAX, 16);

    m->Msg.Speed = uint_to_float((uint16_t)((data[3] << 4) | (data[4] >> 4)),
                                 p->Speed_MIN, p->Speed_MAX, 12);

    m->Msg.Torque = uint_to_float((uint16_t)(((data[4] & 0x0F) << 8) | data[5]),
                                  p->Torque_Min, p->Torque_MAX, 12);

    m->Msg.Temperature_MOS   = (float)data[6];
    m->Msg.Temperature_Rotor = (float)data[7];

    taskEXIT_CRITICAL();
}

/* ============ 总线初始化 ============ */

error_t DM_Bus_Init(DM_BusController* bus, Motor_Transport* transport)
{
    if (!bus || !transport) return ERR_FALSE_PARAMETER;
    memset(bus, 0, sizeof(*bus));
    bus->transport = transport;
    return ERR_NONE;
}

/* ============ 电机初始化 ============ */

error_t DM_Init(DM_t* motor, DM_BusController* bus,
                uint32_t mst_id, uint32_t can_id, DM_Type type)
{
    BSP_ASSERT(motor != NULL,                                 "motor is NULL");
    BSP_ASSERT(bus != NULL && bus->transport != NULL,         "bus or transport is NULL");
    BSP_ASSERT(mst_id >= MST_ID_MIN && mst_id <= MST_ID_MAX,  "mst_id out of [0x40,0x49]");
    BSP_ASSERT(can_id >= CAN_ID_MIN && can_id <= CAN_ID_MAX,  "can_id out of [0x00,0x09]");
    BSP_ASSERT(type >= DM_Begin && type < DM_End,             "motor type invalid");


    /* 同总线 ID 冲突检测 */
    uint32_t mst_bit = 1u << (mst_id - MST_ID_MIN);
    uint32_t can_bit = 1u << can_id;

    taskENTER_CRITICAL();
    if (bus->can_id_bitmap & can_bit)
    {
        taskEXIT_CRITICAL();
        return ERR_DEVICE_BUSY;
    }
    if (bus->mst_id_bitmap & mst_bit)
    {
        taskEXIT_CRITICAL();
        return ERR_DEVICE_BUSY;
    }
    bus->can_id_bitmap |= can_bit;
    bus->mst_id_bitmap |= mst_bit;
    taskEXIT_CRITICAL();

    memset(motor, 0, sizeof(*motor));
    motor->bus        = bus;
    motor->CAN_ID     = can_id;
    motor->MST_ID     = mst_id;
    motor->Motor_Type = type;
    motor->param      = &DM_Characterparam[type - DM_Begin];

    
    error_t ret = bus->transport->subscribe(bus->transport, mst_id,
                                             DM_RxHandler, motor);
    if (ret != ERR_NONE)
    {
        taskENTER_CRITICAL();
        bus->can_id_bitmap &= ~can_bit;
        bus->mst_id_bitmap &= ~mst_bit;
        taskEXIT_CRITICAL();
        return ret;
    }

    motor->IsInit = true;
    return ERR_NONE;
}

/* ============ MIT 控制 ============ */

error_t DM_Control_MIT(DM_t* motor, float Pos, float Speed,
                       float Pos_Kp, float Pos_Kd, float Torque)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");

    const DM_CharacterParam* p = motor->param;

    Absolute_Limit(&Pos,    p->Pos_MAX,    p->Pos_MIN);
    Absolute_Limit(&Speed,  p->Speed_MAX,  p->Speed_MIN);
    Absolute_Limit(&Pos_Kp, p->KpMax,      p->KpMin);
    Absolute_Limit(&Pos_Kd, p->KdMax,      p->KdMin);
    Absolute_Limit(&Torque, p->Torque_MAX, p->Torque_Min);

    uint16_t Pos_raw    = float_to_uint(Pos,    p->Pos_MIN,   p->Pos_MAX,   16);
    uint16_t Speed_raw  = float_to_uint(Speed,  p->Speed_MIN, p->Speed_MAX, 12);
    uint16_t Kp_raw     = float_to_uint(Pos_Kp, p->KpMin,     p->KpMax,     12);
    uint16_t Kd_raw     = float_to_uint(Pos_Kd, p->KdMin,     p->KdMax,     12);
    uint16_t Torque_raw = float_to_uint(Torque, p->Torque_Min, p->Torque_MAX, 12);

    uint8_t frame[8];
    frame[0] = (uint8_t)((Pos_raw    >> 8) & 0xFF);
    frame[1] = (uint8_t)( Pos_raw          & 0xFF);
    frame[2] = (uint8_t)((Speed_raw  >> 4) & 0xFF);
    frame[3] = (uint8_t)(((Speed_raw & 0x0F) << 4) | ((Kp_raw >> 8) & 0x0F));
    frame[4] = (uint8_t)( Kp_raw          & 0xFF);
    frame[5] = (uint8_t)((Kd_raw     >> 4) & 0xFF);
    frame[6] = (uint8_t)(((Kd_raw & 0x0F) << 4) | ((Torque_raw >> 8) & 0x0F));
    frame[7] = (uint8_t)( Torque_raw       & 0xFF);

    return DM_Send(motor, motor->CAN_ID + Control_MIT, frame, 8);
}

/* ============ 位置控制 ============ */

error_t DM_Control_Pos(DM_t* motor, float Pos, float Speed)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");

    const DM_CharacterParam* p = motor->param;
    Absolute_Limit(&Pos,   p->Pos_MAX,   p->Pos_MIN);
    Absolute_Limit(&Speed, p->Speed_MAX, p->Speed_MIN);

    uint8_t frame[8];
    pack_float_le(&frame[0], Pos);
    pack_float_le(&frame[4], Speed);

    return DM_Send(motor, motor->CAN_ID + Control_Pos, frame, 8);
}

/* ============ 速度控制 ============ */

error_t DM_Control_Speed(DM_t* motor, float Speed)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");

    const DM_CharacterParam* p = motor->param;
    Absolute_Limit(&Speed, p->Speed_MAX, p->Speed_MIN);

    uint8_t frame[8] = {0};
    pack_float_le(&frame[0], Speed);

    return DM_Send(motor, motor->CAN_ID + Control_Speed, frame, 8);
}

/* ============ 力位混合控制（仅 DM10010） ============ */

error_t DM_Control_FORCE_POS(DM_t* motor, float Speed_MAX,
                             float Pos_Expect, float Current_MAX)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    BSP_ASSERT(motor->Motor_Type == DM10010,  "only DM10010 supports FORCE_POS");

    const DM_CharacterParam* p = motor->param;
    Absolute_Limit(&Speed_MAX,   p->Speed_MAX, p->Speed_MIN);
    Absolute_Limit(&Pos_Expect,  p->Pos_MAX,   p->Pos_MIN);
    Absolute_Limit(&Current_MAX, 1.0f,         0.0f);

    uint16_t Speed_raw   = (uint16_t)(Speed_MAX   * 100.0f);
    uint16_t Current_raw = (uint16_t)(Current_MAX * 10000.0f);

    uint8_t frame[8];
    pack_float_le(&frame[0], Pos_Expect);
    frame[4] = (uint8_t)( Speed_raw   & 0xFF);
    frame[5] = (uint8_t)((Speed_raw   >> 8) & 0xFF);
    frame[6] = (uint8_t)( Current_raw & 0xFF);
    frame[7] = (uint8_t)((Current_raw >> 8) & 0xFF);

    return DM_Send(motor, motor->CAN_ID + Control_FORCE_POS, frame, 8);
}

/* ============ 使能 / 失能 ============ */

error_t DM_Enable(DM_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return DM_Send(motor, motor->CAN_ID, Enable_data, 8);
}

error_t DM_Disable(DM_t* motor)
{
    BSP_ASSERT(motor != NULL&&motor->IsInit, "motor is NULL");
    return DM_Send(motor, motor->CAN_ID, Disable_data, 8);
}