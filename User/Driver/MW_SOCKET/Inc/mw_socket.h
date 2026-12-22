#ifndef EZ_ETH_H
#define EZ_ETH_H

#include <stdint.h>
#include <FreeRTOS.h>
#include <queue.h>
#include <fdcan.h>
#include "errdef.h"
#include "lwip/udp.h"
#include "lwip/api.h"
#include "string.h"
#include <stdbool.h>
#include "lwip/sockets.h" 
#include <string.h>
#include <errno.h>
#include <ringbuf.h>
#include <semphr.h>
#include "bsp_assert.h"
#include "lwip/ip4_addr.h"

#define MW_SOCKET_RX_STACK_DEPTH 1024
#define MW_SOCKET_TASK_Priority 24
#define MW_SOCKET_TRANSMIT_MAX 1460 //传输单帧最大长度，避免IP分片，降低丢包率
#define MW_SOCKET_LINK_TIMEOUT_MS 1000
#define MW_SOCKET_RX_RING_SIZE  2048U 
extern struct netif gnetif;

typedef enum
{
    MW_SOCKET_IDLE,
    MW_SOCKET_READY,
    MW_SOCKET_RUNNING,
    MW_SOCKET_STOPPING,
}mw_socket_state;

typedef enum
{
    MW_TCP,
    MW_UDP
}MW_Socket_Type;

typedef struct
{
    uint32_t last_rx_tick;   // 运行时唯一真正使用的字段
    int32_t  errno_last;     // 最近一次失败原因
    uint32_t rx_drop;        // 驱动内丢包
    uint32_t rx_err;         // 收包系统调用失败
    uint32_t tx_err;         // 发包失败
    mw_socket_state state;       //socket节点状态
}mw_socket_status;

typedef enum
{
    MW_FRAME_WAIT_LEN0 = 0,   /* 等长度低字节 */
    MW_FRAME_WAIT_LEN1,       /* 等长度高字节 */
    MW_FRAME_WAIT_PAYLOAD,    /* 收 payload */
} mw_stage_state;

typedef struct 
{
    uint16_t local_port;//本地端口
    ip4_addr_t target_ip;//目的IP
    uint16_t target_port; //目的端口
    uint32_t rx_task_timeout;//心跳检测时间
    MW_Socket_Type type;

    uint16_t stage_len;                        /* 已收 payload 字节数 */
    uint16_t stage_need;                       /* 本帧 payload 总长 */
    mw_stage_state  stage_state;                      /* 见下面的枚举 */

    int fd;//socket整数句柄
    volatile mw_socket_state state;//当前状态

    TaskHandle_t rx_task;
    StaticTask_t _rx_task;
    StackType_t _rx_task_stack[MW_SOCKET_RX_STACK_DEPTH];

    RingBuf_TypeDef rx_rb;
    uint8_t rx_ring[MW_SOCKET_RX_RING_SIZE];
    uint8_t  rx_buf[MW_SOCKET_TRANSMIT_MAX];  
    uint32_t rx_err;                     
    SemaphoreHandle_t rx_sem;
    StaticSemaphore_t _rx_sem_buf;
    mw_socket_status status;
    uint8_t IsInit;
}socket_handle_t;
void MW_SOCKET_Get_Ipv4(ip4_addr_t* myip,uint8_t ip_1,uint8_t ip_2,uint8_t ip_3,uint8_t ip_4);
error_t MW_SOCKET_Init(socket_handle_t* handle,uint16_t local_port,const ip4_addr_t* target_ip,uint16_t target_port,uint32_t rx_task_timeout_ms,MW_Socket_Type type);
error_t MW_SOCKET_Start(socket_handle_t *handle);
error_t MW_SOCKET_Send_Async(socket_handle_t* handle,const uint8_t* buf,uint16_t len);
error_t MW_SOCKET_Send_Sync(socket_handle_t* handle,const uint8_t* buf,uint16_t len,uint32_t timeout);
error_t MW_SOCKET_Read(socket_handle_t* handle, uint8_t* buf, uint16_t cap, uint16_t* out_len, uint32_t timeout_ms);//使用者尤其注意如果这里缓冲区你给小了，是会丢包的
error_t MW_SOCKET_Stop(socket_handle_t* handle);
error_t MW_SOCKET_GetStatus(socket_handle_t* handle,mw_socket_status* status);
bool  MW_SOCKET_IsLinkUp(socket_handle_t* handle);



#endif