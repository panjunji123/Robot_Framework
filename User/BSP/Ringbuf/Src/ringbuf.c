/**
 * @file    ringbuf.c
 * @brief   可变环形缓冲区实现，适用于嵌入式环境（如 STM32 + DMA）
 * @note    非线程安全，调用者需保证原子性或互斥
 */

#include "ringbuf.h"

#include <string.h>

void RingBuf_Init(RingBuf_TypeDef* h, uint8_t* buf, uint16_t total_size)
{
    h->head_ptr   = 0;
    h->tail_ptr   = 0;
    h->used_size  = 0;
    h->total_size = total_size;
    h->buf        = buf;
}

void RingBuf_Clear(RingBuf_TypeDef* h)
{
    h->head_ptr  = 0;
    h->tail_ptr  = 0;
    h->used_size = 0;
}

error_t RingBuf_Push(RingBuf_TypeDef* h, const uint8_t* mem, uint16_t size)
{
    uint16_t free_space;
    uint16_t part1;

    if (!h->buf) return ERR_FALSE_PARAMETER;

    if (size == 0)
    {
        return ERR_NONE; /* 0字节写入视为成功 */
    }

    free_space = h->total_size - h->used_size;
    if (size > free_space)
    {
        return ERR_OVERSIZE; /* 空间不足，写入失败 */
    }

    /* 第一部分：从 head_ptr 到缓冲区末尾 */
    part1 = h->total_size - h->head_ptr;
    if (part1 > size)
    {
        part1 = size;
    }

    /* 拷贝第一部分 */
    memcpy(&h->buf[h->head_ptr], mem, part1);

    /* 如果还有剩余，拷贝到缓冲区开头（环绕） */
    if (size > part1)
    {
        memcpy(h->buf, &mem[part1], size - part1);
    }

    h->head_ptr   = (h->head_ptr + size) % h->total_size;
    h->used_size += size;

    return ERR_NONE;
}

error_t RingBuf_Pop(RingBuf_TypeDef* h, uint8_t* mem, uint16_t size, uint16_t* data_popped)
{
    uint16_t available;
    uint16_t pop_size;
    uint16_t part1;

    if (!h->buf) return ERR_FALSE_PARAMETER;

    available = h->used_size;
    if (size > available)
    {
        pop_size = available; /* 只取出剩余的全部数据 */
    }
    else
    {
        pop_size = size;
    }

    if (data_popped) *data_popped = pop_size;

    if (pop_size == 0)
    {
        return ERR_NONE; /* 无数据可取，仍为成功 */
    }

    /* 第一部分：从 tail_ptr 到缓冲区末尾 */
    part1 = h->total_size - h->tail_ptr;
    if (part1 > pop_size)
    {
        part1 = pop_size;
    }

    /* 拷贝第一部分 */
    memcpy(mem, &h->buf[h->tail_ptr], part1);

    /* 如果还有剩余，从缓冲区开头拷贝（环绕） */
    if (pop_size > part1)
    {
        memcpy(&mem[part1], h->buf, pop_size - part1);
    }

    h->tail_ptr   = (h->tail_ptr + pop_size) % h->total_size;
    h->used_size -= pop_size;

    return ERR_NONE;
}

error_t RingBuf_Head_Inc(RingBuf_TypeDef* h, uint16_t size)
{
    uint16_t new_used;

    if (size == 0)
    {
        return ERR_NONE;
    }

    new_used = h->used_size + size;

    if (new_used > h->total_size)
    {
        /* 溢出：丢弃最旧的 (new_used - total_size) 字节 */
        uint16_t overflow = new_used - h->total_size;
        h->tail_ptr       = (h->tail_ptr + overflow) % h->total_size;
        h->used_size      = h->total_size; /* 缓冲区满 */
    }
    else
    {
        h->used_size = new_used;
    }

    h->head_ptr = (h->head_ptr + size) % h->total_size;

    return ERR_NONE;
}

error_t RingBuf_Change_Head(RingBuf_TypeDef* h, uint16_t new_head)
{
    if (!h) return ERR_FALSE_PARAMETER;
    /* 头部增量 */
    uint16_t inc_size;
    /* 剩下空间大小 */
    uint16_t avail_size = h->total_size - h->used_size;
    /* 计算出头部的增量 */
    inc_size = (new_head - h->head_ptr + h->total_size) % h->total_size;
    if (inc_size == 0) inc_size = h->total_size;
    if (inc_size > avail_size)
    {
        h->tail_ptr  = (h->tail_ptr + inc_size - avail_size) % h->total_size;
        h->used_size = h->total_size;
    }
    else
    {
        h->used_size += inc_size;
    }
    /* 移动头指针 */
    h->head_ptr = (h->head_ptr + inc_size) % h->total_size;
    return ERR_NONE;
}

int RingBuf_Used_Size(RingBuf_TypeDef* h)
{
    return (int)h->used_size;
}

int RingBuf_Is_Full(RingBuf_TypeDef* h)
{
    return (h->used_size == h->total_size) ? 1 : 0;
}

int RingBuf_Is_Empty(RingBuf_TypeDef* h)
{
    return (h->used_size == 0) ? 1 : 0;
}

int RingBuf_Drop(RingBuf_TypeDef* h, uint16_t size)
{
    if (!h || !h->buf) return 0;
    if (size > h->used_size) size = h->used_size;
    h->tail_ptr   = (h->tail_ptr + size) % h->total_size;
    h->used_size -= size;
    return size;
}
