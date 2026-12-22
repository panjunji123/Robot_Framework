#include "mw_socket.h"

static error_t mw_socket_errno_to_error(int err);//错误码转换成统一错误码error_t
static void rx_task(void* argument);//MW_SOCKET底层读取任务函数
static error_t mw_socket_release(socket_handle_t* handle);//释放句柄函数
static error_t mw_socket_check_tx(socket_handle_t* handle,const uint8_t* buf,uint16_t len);//检查用户填入发送函数的参数函数
static void mw_socket_rx_enqueue(socket_handle_t* h,  uint8_t* data, uint16_t len);//UDP填充环形缓冲区函数
static bool mw_frame_feed(socket_handle_t* handle, uint8_t data);//拼帧函数
static bool mw_socket_enqueue(socket_handle_t* handle, const uint8_t* data, uint16_t len);//TCP填充缓冲区函数

static bool mw_frame_emit(socket_handle_t* handle)
{
    if (!mw_socket_enqueue(handle, handle->rx_buf, handle->stage_len))//缓冲区已满，入队失败
    {
        return false;
    }
    handle->stage_state = MW_FRAME_WAIT_LEN0;//清0状态机
    handle->stage_len   = 0U;//清0长度
    return true;
}

static bool mw_frame_feed(socket_handle_t* handle, uint8_t data)
{
    switch (handle->stage_state)
    {
    case MW_FRAME_WAIT_LEN0://第一字节作为该帧的长度低八位
        handle->stage_need = data;//存储该帧低8位
        handle->stage_state = MW_FRAME_WAIT_LEN1;//设置状态机为MW_FRAME_WAIT_LEN1
        return true;

    case MW_FRAME_WAIT_LEN1:
        handle->stage_need |= (uint16_t)data << 8;//拼出该帧长度
        if ((handle->stage_need == 0U) || (handle->stage_need > MW_SOCKET_TRANSMIT_MAX))//如果长度为0，那么该帧就是空包或者错误包，如果长度过长，为避免IP分片，也认为错误
        {
            /* 长度非法：流已经不可信，交给上层重连 */
            handle->stage_state = MW_FRAME_WAIT_LEN0;//回滚错误
            handle->stage_len   = 0U;//清0状态机
            handle->status.rx_err++;//错误上报上层
            return false;          
        }
        handle->stage_len   = 0U;//清0长度缓冲区，从而作为该帧的索引
        handle->stage_state = MW_FRAME_WAIT_PAYLOAD;//切换状态机
        return true;

    case MW_FRAME_WAIT_PAYLOAD:
        handle->rx_buf[handle->stage_len++] = data;//填入数据开始拼凑帧
        if (handle->stage_len == handle->stage_need)//长度正确，将帧填入环形缓冲区
        {
            return mw_frame_emit(handle);
        }
        return true;

    default:
        handle->stage_state = MW_FRAME_WAIT_LEN0;//其他不知道什么情况，直接清0
        handle->stage_len   = 0U;
        return true;
    }
}

static bool mw_socket_enqueue(socket_handle_t* handle, const uint8_t* data, uint16_t len)
{
    uint8_t  hdr[2];//UDP长度缓冲区
    uint16_t need = (uint16_t)(len + 2U);//UDP该帧需要原始数据长度加上UDP长度缓冲区长度
    bool    result   = false;//初始化结果

    if (len == 0U || len > MW_SOCKET_TRANSMIT_MAX) return false;//长度不对，返回结果

    hdr[0] = (uint8_t)(len & 0xFFU);//拼凑长度
    hdr[1] = (uint8_t)(len >> 8);

    taskENTER_CRITICAL();//保证原子性
    if (need <= (uint16_t)(handle->rx_rb.total_size - handle->rx_rb.used_size))//如果当前帧能塞入环形缓冲区，直接连同长度一起塞入
    {
        result = (RingBuf_Push(&handle->rx_rb, hdr, 2) == ERR_NONE) &&
             (RingBuf_Push(&handle->rx_rb, (uint8_t*)data, len) == ERR_NONE);
    }
    taskEXIT_CRITICAL();

    if (result && handle->rx_sem) (void)xSemaphoreGive(handle->rx_sem);//释放信号量唤醒用户接收函数
    return result;
}

static error_t mw_socket_errno_to_error(int err)
{
    if ((err == EWOULDBLOCK) || (err == EAGAIN))
    {
        return ERR_DEVICE_BUSY;          //没数据或者暂时发不出去
    }
    if ((err == ENOMEM) || (err == ENOBUFS))
    {
        return ERR_DEVICE_BUSY;          //内存池耗尽
    }
    if ((err == EHOSTUNREACH) || (err == ENETUNREACH))
    {
        return ERR_LOW_LAYER;            //网线没连
    }
    if ((err == EINVAL) || (err == ENOPROTOOPT))
    {
        return ERR_FALSE_PARAMETER;      //配置问题
    }
    return ERR_LOW_LAYER;
}

static error_t mw_socket_release(socket_handle_t* handle)
{
    if(!handle)return ERR_FALSE_PARAMETER;
    if(!handle->IsInit)return ERR_UNKNOWN;
    if(handle->fd>=0)//如果有句柄就释放
    {
        (void)lwip_close(handle->fd);
        handle->fd=-1;
    }
    handle->rx_task=NULL;//因为任务是静态创建，直接清空句柄即可
    handle->state=MW_SOCKET_IDLE;//设置SOCKET节点状态机为空闲状态
    return ERR_NONE;
}

static error_t mw_socket_check_tx(socket_handle_t* handle,const uint8_t* buf,uint16_t len)
{
    BSP_ASSERT(handle!=NULL&&handle->IsInit&&buf!=NULL,"参数为空或者未初始化");
    BSP_ASSERT(len<=MW_SOCKET_TRANSMIT_MAX,"长度过长");
    BSP_ASSERT(handle->state==MW_SOCKET_RUNNING||handle->fd>=0,"未知错误");
    return ERR_NONE;
}
void MW_SOCKET_Get_Ipv4(ip4_addr_t* myip,uint8_t ip_1,uint8_t ip_2,uint8_t ip_3,uint8_t ip_4)
{
    IP4_ADDR(myip,ip_1,ip_2,ip_3,ip_4);
}

error_t MW_SOCKET_Init(socket_handle_t* handle,uint16_t local_port,const ip4_addr_t* target_ip,uint16_t target_port,uint32_t rx_task_timeout_ms,MW_Socket_Type type)
{
    BSP_ASSERT(handle!=NULL&&target_ip!=NULL&&target_port&&rx_task_timeout_ms&&local_port,"参数有误");//0是临时端口，这里不允许临时端口
    memset(handle, 0, sizeof(socket_handle_t));
    handle->type=type;//绑定节点类型
    handle->local_port=local_port;//绑定端口
    handle->target_ip=*target_ip;//绑定目的IP
    handle->target_port=target_port;//绑定目的端口
    handle->rx_task_timeout=rx_task_timeout_ms;//绑定接收LWIP_recv超时时间
    handle->fd=-1;//设置句柄为-1
    handle->state=MW_SOCKET_IDLE;//初始化节点状态机
    handle->IsInit=1;//初始化成功
    return ERR_NONE;
}

error_t MW_SOCKET_Start(socket_handle_t *handle)
{
    BSP_ASSERT(handle!=NULL&&handle->IsInit,"句柄为空或者句柄未初始化");
    if(handle->state!=MW_SOCKET_IDLE) return ERR_DEVICE_BUSY;//如果当前不是空闲状态不允许重复开始
    struct sockaddr_in addr;
    struct timeval tv;
    int err=0;
    if(handle->type==MW_TCP)handle->fd=lwip_socket(AF_INET, SOCK_STREAM, 0);  //创建tcp的节点
    else handle->fd=lwip_socket(AF_INET, SOCK_DGRAM, 0);//创建UDP节点
    if(handle->fd<0)//节点创建失败上报错误
    {
        handle->status.errno_last=errno;
        return mw_socket_errno_to_error(errno);
    }
    memset(&addr, 0, sizeof(struct sockaddr_in));
    addr.sin_family=AF_INET;//IPV4
    addr.sin_port=htons(handle->local_port);//H7内部16位短整型数据是小端序，转换成网络通用大端序
    addr.sin_addr.s_addr=htonl(INADDR_ANY);//H7内部32位长整型转化大端序，所有IP都收
    //bind本地端口，绑定本地端口
    if(lwip_bind(handle->fd, (struct sockaddr*)&addr, sizeof(addr))<0)
    {
        err=errno;
        goto fail;
    }
    TickType_t t0 = xTaskGetTickCount();//获取当前时间点
    while (!netif_is_link_up(&gnetif))//死等网线正常
    {
        if ((xTaskGetTickCount() - t0) > pdMS_TO_TICKS(5000)) goto fail; //5s超时
        osDelay(10);
    }
    //connet固定IP，不需要每次都sendto填一大堆参数，
    memset(&addr,0,sizeof(struct sockaddr_in));
    addr.sin_family=AF_INET;//IPV4
    addr.sin_port=htons(handle->target_port);
    addr.sin_addr.s_addr=handle->target_ip.addr;


    int flags = lwip_fcntl(handle->fd, F_GETFL, 0);//先把参数读出来
    if (flags < 0) { err = errno; goto fail; }//失败直接返回错误
    if (lwip_fcntl(handle->fd, F_SETFL, flags | O_NONBLOCK) < 0)//设置LWIP_Connet为非阻塞
    { err = errno; goto fail; }//失败直接返回错误

    int rc = lwip_connect(handle->fd, (struct sockaddr *)&addr, sizeof(addr));//lwip_connet直接将连接任务 SYN 包丢给底层网卡，然后立刻返回。此时返回 -1，并且把 errno 设置为 EINPROGRESS

    if (rc < 0 && errno != EINPROGRESS)   //如果当前不是正在进行，说明connet失败
    { err = errno; goto fail; }//这里返回错误

    if (rc < 0)                        
    {
        fd_set wfds;//创建集合
        FD_ZERO(&wfds);//清空集合
        FD_SET(handle->fd, &wfds);//将句柄假如集合

        struct timeval seltv;
        seltv.tv_sec  = 2; //设置超时时间2秒               
        seltv.tv_usec = 0;//不管微秒部分

        rc = lwip_select(handle->fd + 1, NULL, &wfds, NULL, &seltv);//开始监听
        if (rc == 0)  { err = ETIMEDOUT; goto fail; }   //超时直接放弃
        if (rc < 0)   { err = errno;     goto fail; }   

        int soerr = 0;
        socklen_t optlen = sizeof(soerr);
        if (lwip_getsockopt(handle->fd, SOL_SOCKET, SO_ERROR, &soerr, &optlen) < 0)//查找socket底层错误码
        { err = errno; goto fail; }//查找失败直接错误
        if (soerr != 0) { err = soerr; goto fail; } //如果有错误，那说明connet失败
    }

    /* 恢复阻塞模式，后面的 send/recv 代码不用动 */
    (void)lwip_fcntl(handle->fd, F_SETFL, flags & ~O_NONBLOCK);


    tv.tv_sec=(long)(handle->rx_task_timeout/1000U);//秒
    tv.tv_usec=(long)((handle->rx_task_timeout%1000U)*1000U);//微秒
    if(lwip_setsockopt(handle->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv))<0)//设置接收超时时间
    {
        err=errno;
        goto fail;
    }
    handle->status.errno_last=0;
    handle->status.last_rx_tick=xTaskGetTickCount()-(handle->rx_task_timeout+1U);//回拉上次通信时间，避免上电就被判定通路
    if(handle->type==MW_TCP)
    {
        int keepalive = 1;      // 开启 Keepalive
        int keepidle  = 5;      // 空闲 5 秒后开始探测
        int keepintvl = 2;      // 探测间隔 2 秒
        int keepcnt   = 3;      // 连续 3 次无响应则判定断开

        lwip_setsockopt(handle->fd, SOL_SOCKET,  SO_KEEPALIVE, &keepalive, sizeof(keepalive));//开启TCP心跳机制
        lwip_setsockopt(handle->fd, IPPROTO_TCP, TCP_KEEPIDLE,  &keepidle,  sizeof(keepidle));
        lwip_setsockopt(handle->fd, IPPROTO_TCP, TCP_KEEPINTVL, &keepintvl, sizeof(keepintvl));
        lwip_setsockopt(handle->fd, IPPROTO_TCP, TCP_KEEPCNT,   &keepcnt,   sizeof(keepcnt));
    }
    RingBuf_Init(&handle->rx_rb, handle->rx_ring, sizeof(handle->rx_ring));//初始化环形缓冲区
    handle->rx_sem = xSemaphoreCreateBinaryStatic(&handle->_rx_sem_buf);//创建信号量
    if (handle->rx_sem == NULL) { err = 0; goto fail; }//创建失败回滚
    handle->state=MW_SOCKET_RUNNING;    //切换状态机避免任务一创建就被抢占
    handle->rx_task=xTaskCreateStatic(rx_task, 
                                      "UDP_TASK",
                                      MW_SOCKET_RX_STACK_DEPTH, 
                                      handle, 
                                      MW_SOCKET_TASK_Priority, 
                                      handle->_rx_task_stack, 
                                      &handle->_rx_task);
    if(!handle->rx_task)
    {
        err=0;
        goto fail;
    }

    return ERR_NONE;
    fail:
        mw_socket_release(handle);//释放句柄
        handle->status.errno_last=err;//上报上层
        return mw_socket_errno_to_error(err);
}

error_t MW_SOCKET_Send_Async(socket_handle_t* handle,const uint8_t* buf,uint16_t len)
{
    error_t ret=ERR_NONE;
    ret=mw_socket_check_tx(handle, buf, len);//检查参数

    if(ret!=ERR_NONE) return ret;
    int result =lwip_send(handle->fd,buf,len,MSG_DONTWAIT);//发送该帧，立马获取结果，类似UART的DMA
    if(result<0)
    {
        int err=errno;//获取错误码
        return mw_socket_errno_to_error(err);
    }

    if(result!=(int)len)
    {
        taskENTER_CRITICAL();
        handle->status.tx_err++;
        taskEXIT_CRITICAL();
        if(handle->type==MW_UDP)return ERR_LOW_LAYER;
        return ERR_DEVICE_BUSY;
    }
    return ERR_NONE;
}

error_t MW_SOCKET_Send_Sync(socket_handle_t *handle, const uint8_t *buf, uint16_t len, uint32_t timeout)
{
    error_t ret=mw_socket_check_tx(handle, buf, len);
    if(ret!=ERR_NONE)return ret;

    uint16_t length=len;
    TickType_t start =xTaskGetTickCount();
    TickType_t timeout_tick=pdMS_TO_TICKS(timeout);

    for(;;)
    {
        int result=lwip_send(handle->fd, buf, length, MSG_DONTWAIT);
        if(result>=0)
        {
            if(result!=length)
            {
                if(handle->type==MW_UDP)
                {
                    taskENTER_CRITICAL();
                    handle->status.tx_err++;
                    taskEXIT_CRITICAL();
                    return ERR_LOW_LAYER;
                }
                length-=result;
                buf += result; 
                continue;
            }
            else 
            {
                return ERR_NONE;
            }
        }
        int err=errno;
        handle->status.errno_last=errno;
        if(!(err == EWOULDBLOCK || err == EAGAIN||err == ENOMEM || err == ENOBUFS))
        {
            taskENTER_CRITICAL();
            handle->status.tx_err++;
            taskEXIT_CRITICAL();
            return mw_socket_errno_to_error(err);
        }
        if(xTaskGetTickCount()-start>timeout_tick)
        {
            taskENTER_CRITICAL();
            handle->status.tx_err++;
            taskEXIT_CRITICAL();
            return (timeout==0)?ERR_DEVICE_BUSY:ERR_TASKTIMEOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

error_t MW_SOCKET_Stop(socket_handle_t* handle)
{
    if(handle->state==MW_SOCKET_IDLE)return ERR_NONE;
    BSP_ASSERT(handle!=NULL&&handle->IsInit,"参数未初始化，或者参数为空");
    handle->state=MW_SOCKET_STOPPING;
    
    if(handle->rx_task!=NULL)
    {
        (void)xTaskNotifyGive(handle->rx_task);
        TickType_t start=xTaskGetTickCount();
        TickType_t wait=pdMS_TO_TICKS(handle->rx_task_timeout)*2U+pdMS_TO_TICKS(100);
        while(handle->rx_task!=NULL)
        {
            if((xTaskGetTickCount()-start)>=wait)
            {
                return ERR_DEVICE_BUSY;
            }
            vTaskDelay(pdMS_TO_TICKS(1));
        }
    }
    if(handle->fd>=0)
    {
        lwip_close(handle->fd);
        handle->fd=-1;
    }
    handle->status.last_rx_tick=xTaskGetTickCount()-(MW_SOCKET_LINK_TIMEOUT_MS+1U);
    handle->rx_sem=NULL;
    handle->state=MW_SOCKET_IDLE;
    return ERR_NONE;
}

error_t MW_SOCKET_GetStatus(socket_handle_t* handle, mw_socket_status* status)
{
    BSP_ASSERT(handle!=NULL&&status!=NULL,"参数为空");
    /* 先取一次时间再进临界区：进临界区后 tick 不再推进，age 依然单调 */

    taskENTER_CRITICAL();
    status->state      = handle->state;
    status->errno_last = handle->status.errno_last;
    status->tx_err     = handle->status.tx_err;
    status->rx_drop    = handle->status.rx_drop;
    taskEXIT_CRITICAL();

    return ERR_NONE;
}

bool MW_SOCKET_IsLinkUp(socket_handle_t* handle)
{
    BSP_ASSERT(handle!=NULL&&handle->state == MW_SOCKET_RUNNING && handle->fd >= 0,"参数不正确");
    if(handle->type==MW_UDP)return (xTaskGetTickCount() - handle->status.last_rx_tick) <= MW_SOCKET_LINK_TIMEOUT_MS;
    int sock_err = 0;
    socklen_t optlen = sizeof(sock_err);
    if (lwip_getsockopt(handle->fd, SOL_SOCKET, SO_ERROR, &sock_err, &optlen) == 0) 
    {
        if (sock_err != 0) { // 有错误累积，连接可能已断开
            return false;
        }
        else 
        {
            return true; 
        }
    }
    else 
    {
       return false;
    }
}

static void mw_socket_rx_enqueue(socket_handle_t* handle,  uint8_t* data, uint16_t len)
{
    uint8_t head[2];
    uint16_t payload=len+2U;

    taskENTER_CRITICAL();
    if(payload>(handle->rx_rb.total_size-handle->rx_rb.used_size))
    {
        handle->status.rx_drop++;
        taskEXIT_CRITICAL();
        return ;
    }
    head[0]=(uint8_t)(len&0xFF);
    head[1]=(uint8_t)((len>>8)&0xFF);
    RingBuf_Push(&handle->rx_rb, head, 2);
    RingBuf_Push(&handle->rx_rb,data,len);
    taskEXIT_CRITICAL();
    if(handle->rx_sem) (void)xSemaphoreGive(handle->rx_sem);
}

static void rx_task(void* argument)
{
    socket_handle_t* handle=(socket_handle_t*)argument;
    for(;;)
    {
        if(handle->state==MW_SOCKET_STOPPING)
        {
            break;
        }
        int rc=0;
        if(handle->type==MW_UDP)
        {
            rc=lwip_recv(handle->fd, handle->rx_buf, sizeof(handle->rx_buf), 0);//无限等待
        }
        if (handle->type == MW_TCP)
        {
            int rc = lwip_recv(handle->fd, handle->rx_buf, sizeof(handle->rx_buf), 0);

            if (rc > 0)
            {
                    handle->status.last_rx_tick = xTaskGetTickCount();

                    for (uint16_t i = 0; i < (uint16_t)rc; i++)
                    {
                        if (!mw_frame_feed(handle, handle->rx_buf[i]))
                        {
                            if(!mw_frame_emit(handle))
                            {
                                handle->rx_err++;
                            }

                        }
                    }
                    continue;
                }

                if (rc == 0)//断联的情况
                {
                    handle->stage_state = MW_FRAME_WAIT_LEN0;
                    handle->stage_len   = 0U;
                    break;                
                }

                /* rc < 0 才读 errno */
                {
                    int err = errno;
                    if (err != EWOULDBLOCK && err != EAGAIN)
                    {
                        handle->status.errno_last = err;
                        handle->status.rx_err++;
                        vTaskDelay(10);
                    }
                }
                continue;
                }
                if(rc>0)
                {
                    handle->status.last_rx_tick=xTaskGetTickCount();
                    mw_socket_rx_enqueue(handle, handle->rx_buf, (uint16_t)rc);
                    continue;
                }
                if(rc<=0)
                {
                    int err=errno;
                    if(err != EWOULDBLOCK && err != EAGAIN)
                    {
                        handle->rx_err++;
                        handle->status.errno_last=err;
                        vTaskDelay(10);
                    }
                }
        }
        handle->rx_task=NULL;
        vTaskDelete(NULL);
    }

error_t MW_SOCKET_Read(socket_handle_t* handle, uint8_t* buf, uint16_t cap, uint16_t* out_len, uint32_t timeout_ms)
{
        BSP_ASSERT(handle!=NULL&&handle->IsInit&&out_len,"参数不正确");
        if(handle->state!=MW_SOCKET_RUNNING)return ERR_UNKNOWN;

        TickType_t start=xTaskGetTickCount();
        TickType_t timout=(timeout_ms == 0xFFFFFFFFU)?portMAX_DELAY:pdMS_TO_TICKS(timeout_ms);
        uint16_t popped;
        for(;;)
        {
            uint16_t len   = 0;
            uint16_t tail  = 0;
            bool     got   = false;

            taskENTER_CRITICAL();
            if(handle->rx_rb.used_size>=2U)
            {
                tail = handle->rx_rb.tail_ptr;
                len  = (uint16_t)(handle->rx_rb.buf[tail]
                    | ((uint16_t)handle->rx_rb.buf[(uint16_t)((tail + 1U) % handle->rx_rb.total_size)] << 8));
                if(handle->rx_rb.used_size>=len+2)
                {
                    uint8_t hdr[2];
                    (void)RingBuf_Pop(&handle->rx_rb, hdr, 2, &popped);
                    if(len<=cap)
                    {
                        (void)RingBuf_Pop(&handle->rx_rb,buf,len,out_len);
                        got=true;
                    }
                    else
                    {
                        /* 调用者缓冲不够：整条丢掉，保持环的帧边界不错位 */
                        uint8_t trash[32];
                        uint16_t left = len;
                        while (left > 0)
                        {
                            uint16_t chunk = (left > sizeof(trash)) ? (uint16_t)sizeof(trash) : left;
                            (void)RingBuf_Pop(&handle->rx_rb, trash, chunk, &popped);
                            left -= chunk;
                        }
                        taskEXIT_CRITICAL();
                        return ERR_OVERSIZE;
                    }
            }
        }
                taskEXIT_CRITICAL();

        if (got)
        {
            return ERR_NONE;
        }
        if (timeout_ms == 0U)
        {
            return ERR_DEVICE_BUSY;      /* 非阻塞且没数据 */
        }

        TickType_t wait;
        if (timout == portMAX_DELAY)
        {
            wait = portMAX_DELAY;
        }
        else
        {
            TickType_t elapsed = xTaskGetTickCount() - start;
            if (elapsed >= timout)
            {
                return ERR_TASKTIMEOUT;
            }
            wait = timout - elapsed;
        }
        (void)xSemaphoreTake(handle->rx_sem, wait);

    }
}