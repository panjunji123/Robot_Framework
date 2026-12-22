#include "can_manager.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

/* ============ 外部 HAL 句柄 ============ */
extern FDCAN_HandleTypeDef hfdcan1;
extern FDCAN_HandleTypeDef hfdcan2;
extern FDCAN_HandleTypeDef hfdcan3;

BSP_FDCAN_Handle_TypeDef pfdcan1;
BSP_FDCAN_Handle_TypeDef pfdcan2;
BSP_FDCAN_Handle_TypeDef pfdcan3;


typedef enum
{
    BUS_TYPE_NONE = 0,
    BUS_TYPE_FDCAN,
    BUS_TYPE_SPICAN,
} CAN_BusType;

typedef struct
{
    uint32_t       CanId;
    CAN_RxCallback callback;
    void*          user;
} Subscription;

typedef struct
{
    CAN_BusType               type;
    BSP_FDCAN_Handle_TypeDef* pfdcan;
    QueueHandle_t             rx_queue;

    Subscription              subs[MAX_CAN_SUBSCRIPTIONS];
    uint8_t                   sub_count;

    uint8_t                   is_asked;
    uint8_t                   is_started;

    TaskHandle_t              task;
    StaticTask_t              task_buf;
    StackType_t               stack[USERCAN_STACK_DEPTH];
} CAN_Bus_Context;

static CAN_Bus_Context s_bus[MANNAGE_CAN];

static void UserCAN_RxTask(void* argument);


static inline BSP_FDCAN_Handle_TypeDef* get_fdcan_handle(CAN_Device bus)
{
    switch (bus)
    {
        case CAN_1: return &pfdcan1;
        case CAN_2: return &pfdcan2;
        case CAN_3: return &pfdcan3;
        default:    return NULL;
    }
}

static inline FDCAN_HandleTypeDef* get_fdcan_hw(CAN_Device bus)
{
    switch (bus)
    {
        case CAN_1: return &hfdcan1;
        case CAN_2: return &hfdcan2;
        case CAN_3: return &hfdcan3;
        default:    return NULL;
    }
}



error_t CAN_Bus_Start(CAN_Device bus, BSP_FDCAN_Mode_TypeDef mode,
                      BSP_FDCAN_BaudRate_TypeDef baud)
{
    BSP_ASSERT(bus>=CAN_1&&bus<=CAN_4,"参数不正确");

    CAN_Bus_Context* ctx = &s_bus[bus];
    error_t ret = ERR_NONE;

    if (!ctx->is_asked)
    {
        if (bus == CAN_4)
        {
            ret = SPI_CAN_Init();
            ctx->type = BUS_TYPE_SPICAN;
        }
        else
        {
            ctx->pfdcan = get_fdcan_handle(bus);
            if (!ctx->pfdcan) return ERR_FALSE_PARAMETER;
            ret = BSP_FDCAN_Init(ctx->pfdcan, get_fdcan_hw(bus));
            ctx->type = BUS_TYPE_FDCAN;
        }
        if (ret != ERR_NONE) return ret;
        ctx->is_asked = 1;
    }

    if (!ctx->is_started)
    {
        if (ctx->type == BUS_TYPE_FDCAN)
        {
            ret = BSP_FDCAN_Start(ctx->pfdcan, baud, mode);
            if (ret != ERR_NONE) return ret;
            ctx->rx_queue = ctx->pfdcan->rx_queue;
        }
        else
        {
            ret = SPI_CAN_Start(mode, baud);
            if (ret != ERR_NONE) return ret;
            ctx->rx_queue = pfdcan4.rxQueue; 
        }
        if (!ctx->rx_queue) return ERR_LOW_LAYER;

        ctx->task = xTaskCreateStatic(UserCAN_RxTask,
                                      "USERCAN_TASK",
                                      USERCAN_STACK_DEPTH,
                                      (void*)(uintptr_t)bus,
                                      USERCAN_Priority,
                                      ctx->stack,
                                      &ctx->task_buf);
        if (!ctx->task) return ERR_LOW_LAYER;
        ctx->is_started = 1;
    }
    return ERR_NONE;
}



error_t CAN_Bus_Send(CAN_Device bus, uint32_t id,
                     const uint8_t* data, uint8_t len,bool IsExtended,bool is_remoted)
{
    BSP_ASSERT(bus>=CAN_1&&bus<=CAN_4,"参数不正确");
    BSP_ASSERT(data!=NULL&&len<=8,"参数为空或者长度不正确");

    CAN_Bus_Context* ctx = &s_bus[bus];
    if (!ctx->is_started) return ERR_UNKNOWN;

    BSP_FDCAN_Msg_TypeDef msg;
    msg.id          = id;
    msg.len         = len;
    msg.is_extended = IsExtended;
    msg.is_remote   = is_remoted;
    memset(msg.data, 0, sizeof(msg.data));
    memcpy(msg.data, data, len);

    if (ctx->type == BUS_TYPE_FDCAN)
        return BSP_FDCAN_Transmit_Async(ctx->pfdcan, &msg);
    else
        return SPI_CAN_Transmit_ASNY(&msg);
}

/* ============ 订阅 ============ */

error_t CAN_Bus_Subscribe(CAN_Device bus, uint32_t id,
                          CAN_RxCallback cb, void* user)
{
    BSP_ASSERT(bus>=CAN_1&&bus<=CAN_4,"参数不正确");
    BSP_ASSERT(cb!=NULL,"参数为空");

    CAN_Bus_Context* ctx = &s_bus[bus];

    taskENTER_CRITICAL();

    if (ctx->sub_count >= MAX_CAN_SUBSCRIPTIONS)
    {
        taskEXIT_CRITICAL();
        return ERR_OVERSIZE;
    }

    for (uint8_t i = 0; i < ctx->sub_count; i++)
    {
        if (ctx->subs[i].CanId == id)
        {
            if (ctx->subs[i].callback != cb || ctx->subs[i].user != user)
            {
                taskEXIT_CRITICAL();
                return ERR_FALSE_PARAMETER;
            }
            taskEXIT_CRITICAL();
            return ERR_NONE;
        }
    }

    ctx->subs[ctx->sub_count].CanId    = id;
    ctx->subs[ctx->sub_count].callback = cb;
    ctx->subs[ctx->sub_count].user     = user;
    ctx->sub_count++;

    taskEXIT_CRITICAL();
    return ERR_NONE;
}

error_t CAN_Bus_Unsubscribe(CAN_Device bus, uint32_t id)
{
    BSP_ASSERT(bus>=CAN_1&&bus<=CAN_4,"参数不正确");

    CAN_Bus_Context* ctx = &s_bus[bus];

    taskENTER_CRITICAL();
    for (uint8_t i = 0; i < ctx->sub_count; i++)
    {
        if (ctx->subs[i].CanId == id)
        {
            if (i != (uint8_t)(ctx->sub_count - 1))
                ctx->subs[i] = ctx->subs[ctx->sub_count - 1];
            ctx->subs[ctx->sub_count - 1].CanId    = 0;
            ctx->subs[ctx->sub_count - 1].callback = NULL;
            ctx->subs[ctx->sub_count - 1].user     = NULL;
            ctx->sub_count--;
            taskEXIT_CRITICAL();
            return ERR_NONE;
        }
    }
    taskEXIT_CRITICAL();
    return ERR_UNKNOWN;
}

/* ============ 接收任务 ============ */

static void UserCAN_RxTask(void* argument)
{
    CAN_Device       bus = (CAN_Device)(uintptr_t)argument;
    CAN_Bus_Context* ctx = &s_bus[bus];

    if (!ctx->rx_queue) { vTaskDelete(NULL); return; }

    BSP_FDCAN_Msg_TypeDef msg;

    for (;;)
    {
        if (xQueueReceive(ctx->rx_queue, &msg, portMAX_DELAY) != pdTRUE) continue;

        uint8_t count = ctx->sub_count;
        for (uint8_t i = 0; i < count; i++)
        {
            if (ctx->subs[i].CanId == msg.id && ctx->subs[i].callback)
            {
                ctx->subs[i].callback(msg.id, msg.data, msg.len, ctx->subs[i].user);
                break;
            }
        }
    }
}
