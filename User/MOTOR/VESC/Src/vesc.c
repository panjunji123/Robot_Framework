#include "vesc.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "bsp_assert.h"

/* ============ 参数表 ============ */

const VESC_CharacterParam VESC_Characterparam[vesc_end - vesc_begin] = {
    /* GM_2006 */
    {
        .GearBoxRate      = 36.0f,
        .Rated_RotorRPM   = 416.0f * 36.0f,
        .Rated_Current_A  = 3.0f,
        .MaxTemperature   = 55.0f,
    },
    /* GM_3508 */
    {
        .GearBoxRate      = 3591.0f / 187.0f,
        .Rated_RotorRPM   = 469.0f * 3591.0f / 187.0f,
        .Rated_Current_A  = 16.0f,
        .MaxTemperature   = 90.0f,
    },
    /* GM_6020 */
    {
        .GearBoxRate      = 1.0f,
        .Rated_RotorRPM   = 320.0f,
        .Rated_Current_A  = 1.62f,
        .MaxTemperature   = 125.0f,
    },
};

/* ============ 内部工具 ============ */

static inline uint32_t VESC_Make_Id(uint32_t packet, uint32_t id)
{
    return ((packet & 0xFFu) << VESC_ID_SHIFT) | (id & 0xFFu);
}

static inline int32_t VESC_Get_i32_be(const uint8_t* d)
{
    return (int32_t)(((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) |
                     ((uint32_t)d[2] << 8)  |  (uint32_t)d[3]);
}

static inline int16_t VESC_Get_i16_be(const uint8_t* d)
{
    return (int16_t)(((uint16_t)d[0] << 8) | (uint16_t)d[1]);
}
static inline uint16_t VESC_Get_u16_be(const uint8_t* d)
{
    return (uint16_t)(((uint16_t)d[0] << 8) | (uint16_t)d[1]);
}

static inline void VESC_Put_i32_be(uint8_t* d, int32_t v)
{
    uint32_t u = (uint32_t)v;
    d[0] = (uint8_t)(u >> 24);
    d[1] = (uint8_t)(u >> 16);
    d[2] = (uint8_t)(u >> 8);
    d[3] = (uint8_t)u;
}

static bool VESC_Status_Valid(vesc_status_command s)
{
    switch (s)
    {
    case vesc_can_status1:
    case vesc_can_status2:
    case vesc_can_status3:
    case vesc_can_status4:
    case vesc_can_status5:
    case vesc_can_status6:
        return true;
    default:
        return false;
    }
}

static bool VESC_Id_Taken(const VESC_BusController* bus, uint32_t id)
{
    uint32_t idx = (id & 0xFFu) >> 5;
    return (bus->id_bitmap[idx] & (1u << (id & 31u))) != 0u;
}

static void VESC_Id_Set(VESC_BusController* bus, uint32_t id)
{
    bus->id_bitmap[(id & 0xFFu) >> 5] |= (1u << (id & 31u));
}

/* ============ 反馈解析 ============ */

static void VESC_ParseMsg(VESC_Feedback_Union* msg, vesc_status_command status,
                          const uint8_t* data, uint8_t len)
{
    switch (status)
    {
    case vesc_can_status1: /* ERPM、输入电流、占空比 */
        if (len < 8) return;
        msg->fb1.vesc_erpm       = (float)VESC_Get_i32_be(&data[0]);
        msg->fb1.vesc_current_in = (float)VESC_Get_i16_be(&data[4]) / 10.0f;
        msg->fb1.vesc_encoder       = (float)VESC_Get_u16_be(&data[6]) *360.f/65535.0f;
        break;

    case vesc_can_status2: /* 累计放电、累计充电，单位 Ah */
        if (len < 8) return;
        msg->fb2.vesc_amp_hours     = (float)VESC_Get_i32_be(&data[0]) / 10000.0f;
        msg->fb2.vesc_amp_hours_chg = (float)VESC_Get_i32_be(&data[4]) / 10000.0f;
        break;

    case vesc_can_status3: /* 累计放电、累计充电，单位 Wh */
        if (len < 8) return;
        msg->fb3.vesc_watt_hours     = (float)VESC_Get_i32_be(&data[0]) / 10000.0f;
        msg->fb3.vesc_watt_hours_chg = (float)VESC_Get_i32_be(&data[4]) / 10000.0f;
        break;

    case vesc_can_status4: /* MOS 温度、电机温度、输入电流、PID 位置 */
        if (len < 8) return;
        msg->fb4.vesc_mos_temperature   = (float)VESC_Get_i16_be(&data[0]) / 10.0f;
        msg->fb4.vesc_motor_temperature = (float)VESC_Get_i16_be(&data[2]) / 10.0f;
        msg->fb4.vesc_current_in        = (float)VESC_Get_i16_be(&data[4]) / 10.0f;
        msg->fb4.vesc_pid_pos           = (float)VESC_Get_i16_be(&data[6]) / 50.0f;
        break;

    case vesc_can_status5: /* 只有 6 个有效字节：tachometer 与输入电压 */
        if (len < 6) return;
        msg->fb5.vesc_tachometer = (float)VESC_Get_i32_be(&data[0]) / 6.0f;
        msg->fb5.vesc_volts_in   = (float)VESC_Get_i16_be(&data[4]) / 10.0f;
        break;

    case vesc_can_status6: /* 三路输出电压与 PPM 输入 */
        if (len < 8) return;
        msg->fb6.vesc_voltage1 = (float)VESC_Get_i16_be(&data[0]) / 1000.0f;
        msg->fb6.vesc_voltage2 = (float)VESC_Get_i16_be(&data[2]) / 1000.0f;
        msg->fb6.vesc_voltage3 = (float)VESC_Get_i16_be(&data[4]) / 1000.0f;
        msg->fb6.vesc_ppm      = (float)VESC_Get_i16_be(&data[6]) / 1000.0f;
        break;

    default:
        break;
    }
}

/* ============ 接收回调 ============ */

static void VESC_Callback(uint32_t id, const uint8_t* data, uint8_t len, void* user)
{
    VESC_t* m = (VESC_t*)user;
    if (!m || !m->IsInit || !data) return;

    taskENTER_CRITICAL();
    if (id == m->Feedback_ID1)
    {
        VESC_ParseMsg(&m->Msg1, m->status1, data, len);
    }
    else if (id == m->Feedback_ID2)
    {
        VESC_ParseMsg(&m->Msg2, m->status2, data, len);
    }
    taskEXIT_CRITICAL();
}

/* ============ 总线与初始化 ============ */

error_t VESC_Bus_Init(VESC_BusController* bus, Motor_Transport* transport)
{
    BSP_ASSERT(bus!=NULL&&transport!=NULL,"传入值为空");
    memset(bus, 0, sizeof(*bus));
    bus->transport = transport;
    return ERR_NONE;
}

error_t VESC_Init(VESC_t* handle, VESC_BusController* bus, uint32_t vesc_id,
                  vesc_status_command status1, vesc_status_command status2,
                  vesc_motor_type motor_type)
{
    BSP_ASSERT(handle != NULL && bus != NULL && bus->transport != NULL, "传入参数为空");
    BSP_ASSERT(vesc_id <= 0xFFu,                            "控制器 ID 超出 0~255");
    BSP_ASSERT(motor_type < vesc_end, "电机型号不合理");
    BSP_ASSERT(VESC_Status_Valid(status1),                  "status1 不是合法的状态命令");
    if(status2)BSP_ASSERT(VESC_Status_Valid(status2),                  "status2 不是合法的状态命令");

    uint32_t id = vesc_id & 0xFFu;
    if (VESC_Id_Taken(bus, id)) return ERR_DEVICE_BUSY;

    memset(handle, 0, sizeof(*handle));
    handle->bus        = bus;
    handle->vesc_id    = id;
    handle->Motor_Type = motor_type;
    handle->status1    = status1;
    handle->status2    = status2;
    handle->param      = &VESC_Characterparam[motor_type - vesc_begin];

    handle->Feedback_ID1 = VESC_Make_Id((uint32_t)status1, id);
    handle->Feedback_ID2 = VESC_Make_Id((uint32_t)status2, id);

    error_t ret = bus->transport->subscribe(bus->transport, handle->Feedback_ID1,
                                            VESC_Callback, handle);
    if (ret != ERR_NONE) return ret;

    /* 两路状态相同表示只订阅一路，Msg2 保持为零 */
    if (status2 != status1)
    {
        ret = bus->transport->subscribe(bus->transport, handle->Feedback_ID2,
                                        VESC_Callback, handle);
        if (ret != ERR_NONE)
        {
            (void)bus->transport->unsubscribe(bus->transport, handle->Feedback_ID1);
            return ret;
        }
    }

    VESC_Id_Set(bus, id);
    handle->IsInit = true;
    return ERR_NONE;
}

/* ============ 控制 ============ */

typedef struct
{
    float scale; /* 物理量到整数编码的比例 */
    float min;
    float max;
} vesc_cmd_spec;

static bool VESC_Cmd_Spec(const VESC_t* m, vesc_command cmd, vesc_cmd_spec* spec)
{
    const float cur = m->param->Rated_Current_A;
    const float rpm = m->param->Rated_RotorRPM;

    switch (cmd)
    {
    case vesc_set_duty:                  *spec = (vesc_cmd_spec){100000.0f, -1.0f, 1.0f}; break;
    case vesc_set_current:               *spec = (vesc_cmd_spec){1000.0f, -cur, cur};     break;
    case vesc_set_current_brake:         *spec = (vesc_cmd_spec){1000.0f, -cur, cur};     break;
    case vesc_set_current_handbrake:     *spec = (vesc_cmd_spec){1000.0f, -cur, cur};     break;
    case vesc_set_rpm:                   *spec = (vesc_cmd_spec){1.0f, -rpm, rpm};        break;
    case vesc_set_pos:                   *spec = (vesc_cmd_spec){1000000.0f, 0.0f, 360.0f}; break;
    case vesc_set_current_rel:
    case vesc_set_current_brake_rel:
    case vesc_set_current_handbrake_rel: *spec = (vesc_cmd_spec){100000.0f, -1.0f, 1.0f}; break;
    default:
        return false;
    }
    return true;
}

error_t VESC_Control(VESC_t* handle, vesc_command command, float data)
{
    BSP_ASSERT(handle != NULL && handle->IsInit, "句柄未初始化");

    vesc_cmd_spec spec;
    if (!VESC_Cmd_Spec(handle, command, &spec)) return ERR_FALSE_PARAMETER;

    if (data < spec.min) data = spec.min;
    if (data > spec.max) data = spec.max;

    uint8_t tx_data[4];
    VESC_Put_i32_be(tx_data, (int32_t)(data * spec.scale));

    return handle->bus->transport->send(handle->bus->transport,
                                        VESC_Make_Id((uint32_t)command, handle->vesc_id),
                                        tx_data, 4, true, false);
}
