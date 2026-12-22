# BSP_Ringbuf 环形缓冲区

一个不定长字节环形缓冲区，专门为 DMA 接收场景优化：可以从 DMA 回调里推动头部指针，空间不足时自动丢弃最旧的数据。不做任何加锁，需要原子性的地方由调用者自己保证。

## 文件

```
Ringbuf/
├── Inc/ringbuf.h
└── Src/ringbuf.c
```

## 数据类型

### RingBuf_TypeDef

| 成员 | 含义 |
| --- | --- |
| `head_ptr` | 写指针 |
| `tail_ptr` | 读指针 |
| `used_size` | 已用字节数 |
| `total_size` | 总容量 |
| `buf` | 外部提供的存储区 |

结构体本身不包含存储，缓冲区由调用者分配后通过 `RingBuf_Init` 传进来。

## 用户接口

### RingBuf_Init

```c
void RingBuf_Init(RingBuf_TypeDef* h, uint8_t* buf, uint16_t total_size);
```

绑定存储区并把各个指针清零。

### RingBuf_Clear

```c
void RingBuf_Clear(RingBuf_TypeDef* h);
```

清空内容，容量与存储区保持不变。

### RingBuf_Push

```c
error_t RingBuf_Push(RingBuf_TypeDef* h, const uint8_t* mem, uint16_t size);
```

写入数据。空间不足时整体失败，不会有部分数据被写入，返回 `ERR_OVERSIZE`。写入 0 字节视为成功。缓冲区指针为空返回 `ERR_FALSE_PARAMETER`。

### RingBuf_Pop

```c
error_t RingBuf_Pop(RingBuf_TypeDef* h, uint8_t* mem, uint16_t size, uint16_t* data_popped);
```

读出数据。可读量不足时只读出剩下的部分，实际读出的字节数通过 `data_popped` 返回，该指针可以为空。返回值恒为 `ERR_NONE`，只有缓冲区指针为空时才返回 `ERR_FALSE_PARAMETER`。

### RingBuf_Head_Inc

```c
error_t RingBuf_Head_Inc(RingBuf_TypeDef* h, uint16_t size);
```

把写指针往前推 `size` 个字节，同时增加已用数量。如果推完之后超出容量，就把读指针也往前挪，也就是丢弃最旧的数据，缓冲区状态变成满。

适用于已知 DMA 往缓冲区里写入了多少字节、但不需要读内容的场合。

### RingBuf_Change_Head

```c
error_t RingBuf_Change_Head(RingBuf_TypeDef* h, uint16_t new_head);
```

按绝对位置更新写指针，用于 DMA 回调里直接给出当前 DMA 写到了哪里。内部会算出增量，同样在溢出时丢弃最旧数据。

如果传进来的位置与当前写指针相同，按整圈处理，也就是认为缓冲区被写满了一圈。

### RingBuf_Used_Size

```c
int RingBuf_Used_Size(RingBuf_TypeDef* h);
```

返回已用字节数。

### RingBuf_Is_Full

```c
int RingBuf_Is_Full(RingBuf_TypeDef* h);
```

满了返回 1，否则返回 0。

### RingBuf_Is_Empty

```c
int RingBuf_Is_Empty(RingBuf_TypeDef* h);
```

空了返回 1，否则返回 0。

### RingBuf_Drop

```c
int RingBuf_Drop(RingBuf_TypeDef* h, uint16_t size);
```

从读端丢弃指定字节数，返回实际丢弃的字节数。请求量超过可读量时只丢到空为止。

## 使用示例

普通收发：

```c
static uint8_t storage[512];
static RingBuf_TypeDef rb;

RingBuf_Init(&rb, storage, sizeof(storage));
RingBuf_Push(&rb, (uint8_t*)"abc", 3);

uint8_t out[8];
uint16_t got = 0;
RingBuf_Pop(&rb, out, sizeof(out), &got);
```

DMA 接收回调里更新头部：

```c
void on_dma_half_or_idle(uint16_t dma_pos)
{
    RingBuf_Change_Head(&rb, dma_pos);   /* 自动丢弃溢出旧数据 */
}
```

## 注意事项

1. 本模块不做线程安全保护。跨任务或跨中断使用时，调用点要放进临界区，工程里的 BSP_UART 与 MW_SOCKET 都是这么做的。
2. `total_size` 最大 65535，因为所有指针都是 16 位。
3. `RingBuf_Head_Inc` 与 `RingBuf_Change_Head` 的语义是“数据已经写进存储区了，只需要移动指针”，它们不会拷贝任何内容。
4. 空间不足时 `Push` 是全有或全无，这一点和 `Pop` 不同，`Pop` 会尽量给满。
