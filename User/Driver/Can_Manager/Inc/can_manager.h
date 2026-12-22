#ifndef CAN_MANAGER_H
#define CAN_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

#include "spi_can.h"
#include "bsp_timer.h"
#include "bsp_fdcan.h"
#include "errdef.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_CAN_SUBSCRIPTIONS 12
#define MANNAGE_CAN           4
#define USERCAN_STACK_DEPTH   512
#define USERCAN_Priority      25

typedef enum
{
    CAN_1 = 0x00,
    CAN_2 = 0x01,
    CAN_3 = 0x02,
    CAN_4 = 0x03,
} CAN_Device;

typedef void (*CAN_RxCallback)(uint32_t       id,
                               const uint8_t* data,
                               uint8_t        len,
                               void*          user);

error_t CAN_Bus_Start(CAN_Device bus, BSP_FDCAN_Mode_TypeDef mode,
                      BSP_FDCAN_BaudRate_TypeDef baud);
error_t CAN_Bus_Send(CAN_Device bus, uint32_t id,
                     const uint8_t* data, uint8_t len,bool IsExtended,bool is_remoted);
error_t CAN_Bus_Subscribe(CAN_Device bus, uint32_t id,
                          CAN_RxCallback cb, void* user);
error_t CAN_Bus_Unsubscribe(CAN_Device bus, uint32_t id);


#ifdef __cplusplus
}
#endif
#endif // CAN_MANAGER_H