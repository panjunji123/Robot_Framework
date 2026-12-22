#ifndef MOTOR_TRANSPORT_H
#define MOTOR_TRANSPORT_H
#include "can_manager.h"



#include <stdint.h>
#include "errdef.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Motor_Transport Motor_Transport;

typedef void (*Motor_Transport_RxCB)(uint32_t       frame_id,
                                      const uint8_t* data,
                                      uint8_t        len,
                                      void*          user);

struct Motor_Transport
{
    error_t (*send)(Motor_Transport* self,
                    uint32_t         frame_id,
                    const uint8_t*   data,
                    uint8_t          len,
                    bool             isExtended,
                    bool             isremote);

    error_t (*subscribe)(Motor_Transport*     self,
                         uint32_t             frame_id,
                         Motor_Transport_RxCB cb,
                         void*                user);

    error_t (*unsubscribe)(Motor_Transport* self, uint32_t frame_id);

    void* impl; 
};

error_t Motor_Transport_Bind_CAN(Motor_Transport* t, uint8_t bus_index);
error_t Motor_Transport_Bind_Loopback(Motor_Transport* t);

#ifdef __cplusplus
}
#endif
#endif
