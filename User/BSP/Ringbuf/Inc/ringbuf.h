#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdint.h>
#include "errdef.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    uint16_t head_ptr;
    uint16_t tail_ptr;
    uint16_t used_size;
    uint16_t total_size;
    uint8_t* buf;
} RingBuf_TypeDef;

/**
 * @brief 初始化可变环形缓冲区结构体
 * @param h          结构体指针
 * @param buf        缓冲区指针
 * @param total_size 缓冲区大小
 */
void RingBuf_Init(RingBuf_TypeDef* h, uint8_t* buf, uint16_t total_size);

/**
 * @brief 清空环形缓冲区，指针全部归零
 * @param h 结构体指针
 */
void RingBuf_Clear(RingBuf_TypeDef* h);

/**
 * @brief 向缓冲区添加内容
 * @details 当空间不够时，添加失败，此时将无数据被添加
 * @param h    结构体指针
 * @param mem  要添加的数据的缓冲区指针
 * @param size 要添加的数据的大小
 * @return error_t ERR_NONE 为成功，ERR_OVERSIZE 为空间不足
 */
error_t RingBuf_Push(RingBuf_TypeDef* h, const uint8_t* mem, uint16_t size);

/**
 * @brief 从缓冲区取内容
 * @details 当空间不够时，只会取出剩下容量个数据，如果完全没有剩下内容，则无操作
 * @param h           结构体指针
 * @param mem         接收数据的缓冲区指针
 * @param size        要取出的数据的大小
 * @param data_popped 实际被取出的数据的大小
 * @return error_t 恒为 ERR_NONE
 */
error_t RingBuf_Pop(RingBuf_TypeDef* h, uint8_t* mem, uint16_t size, uint16_t* data_popped);

/**
 * @brief 适用于在 DMA 接收中断中，保持缓冲区与 DMA 同步
 * @warning 如果要递增的头部超过尾部，则会头部优先，尾部跟随头部移动
 * @param h    结构体指针
 * @param size 要将头部向前移动的数量
 * @return error_t 恒为 ERR_NONE
 */
error_t RingBuf_Head_Inc(RingBuf_TypeDef* h, uint16_t size);

/**
 * @brief 根据 DMA 中断中的新 DMA 写入指针，更新内部 head 指针（自动丢弃旧数据）
 * @param h        结构体指针
 * @param new_head 新的写入指针位置
 * @return error_t ERR_FALSE_PARAMETER 为参数错误，ERR_NONE 为成功
 */
error_t RingBuf_Change_Head(RingBuf_TypeDef* h, uint16_t new_head);

/**
 * @brief 获取当前缓冲区使用大小
 * @param h 结构体指针
 * @return int 已使用大小
 */
int RingBuf_Used_Size(RingBuf_TypeDef* h);

/**
 * @brief 获取当前缓冲区是否满
 * @param h 结构体指针
 * @return int 0 为未满，1 为已满
 */
int RingBuf_Is_Full(RingBuf_TypeDef* h);

/**
 * @brief 获取当前缓冲区是否为空
 * @param h 结构体指针
 * @return int 0 为有数据，1 为空
 */
int RingBuf_Is_Empty(RingBuf_TypeDef* h);

/**
 * @brief 丢弃缓冲区头部指定字节数的数据
 * @param h    结构体指针
 * @param size 要丢弃的字节数
 * @return int 实际丢弃的字节数
 */
int RingBuf_Drop(RingBuf_TypeDef* h, uint16_t size);

#ifdef __cplusplus
}
#endif

#endif // RINGBUF_H
