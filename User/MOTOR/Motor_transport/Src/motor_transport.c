#include "motor_transport.h"


#include <string.h>

typedef struct
{
    CAN_Device bus;
} can_impl_t;

static error_t can_send(Motor_Transport* self, uint32_t id,
                        const uint8_t* data, uint8_t len,bool IsExtended,bool is_remoted)
{
    can_impl_t* p = (can_impl_t*)self->impl;
    return CAN_Bus_Send(p->bus, id, data, len,IsExtended,is_remoted);
}

static error_t can_subscribe(Motor_Transport* self, uint32_t id,
                             Motor_Transport_RxCB cb, void* user)
{
    can_impl_t* p = (can_impl_t*)self->impl;
    return CAN_Bus_Subscribe(p->bus, id, (CAN_RxCallback)cb, user);
}

static error_t can_unsubscribe(Motor_Transport* self, uint32_t id)
{
    can_impl_t* p = (can_impl_t*)self->impl;
    return CAN_Bus_Unsubscribe(p->bus, id);
}

static can_impl_t s_can_impl[MANNAGE_CAN];

error_t Motor_Transport_Bind_CAN(Motor_Transport* t, uint8_t bus_index)
{
    if (!t || bus_index >= MANNAGE_CAN) return ERR_FALSE_PARAMETER;

    s_can_impl[bus_index].bus = (CAN_Device)bus_index;

    t->send        = can_send;
    t->subscribe   = can_subscribe;
    t->unsubscribe = can_unsubscribe;
    t->impl        = &s_can_impl[bus_index];
    return ERR_NONE;
}