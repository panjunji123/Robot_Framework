# MCP2518 SPI 转 CAN 控制器

MCP2518 是 Microchip 的 CAN FD 控制器，通过 SPI 与主控通信。本模块只实现芯片的寄存器访问与 SPI 命令帧封装，CAN 报文收发逻辑在 `User/Driver/SPI_CAN` 里。

## 文件

```
MCP2518/
├── Inc/mcp2518.h      对外接口
├── Inc/Register.h     寄存器地址与命令码
├── Src/mcp2518.c      实现
└── image.png          数据手册截图
```

## 依赖

全部接口都以 `BSP_SPI_Handle_TypeDef*` 作为第一个参数，所以调用前必须先完成 `BSP_SPI_Init` 与 `BSP_SPI_Start_Software` 或 `BSP_SPI_Start_Hardware`。底层走的是 `BSP_SPI_Transmit` 与 `BSP_SPI_Transmit_Receive` 两个同步接口，需要把 `HAL_SPI_*CpltCallback` 接到 `BSP_SPI_*_Callback` 上才会返回。

## 内部缓冲限制

模块内部有两块 96 字节的静态缓冲，声明在 `.spi_dma` 段里并对齐 32 字节，由链接脚本映射到 RAM_D2，保证 DMA 可以访问。

这两块缓冲是模块级共享的，所以本模块的接口不可重入，多个任务同时访问同一颗 MCP2518 时要在外部串行化。

## 用户接口

### MCP_Reset

```c
error_t MCP_Reset(BSP_SPI_Handle_TypeDef* handle);
```

发送复位命令，芯片回到配置模式。命令帧长度为 2 字节。

### MCP_Read

```c
error_t MCP_Read(BSP_SPI_Handle_TypeDef* handle, uint32_t addr, uint8_t* rxbuf, uint16_t datasize);
```

从寄存器或报文 RAM 读取数据。

`addr` 是 12 位地址，高 4 位进命令字节，低 8 位单独发送。`datasize` 必须大于 0，且 `datasize + 2` 不能超过 96。超出时触发断言。

返回 `ERR_LOW_LAYER` 表示 SPI 传输失败。

### MCP_Write

```c
error_t MCP_Write(BSP_SPI_Handle_TypeDef* handle, uint32_t addr, uint8_t* txbuf, uint16_t datasize);
```

向寄存器或报文 RAM 写数据。长度约束与 `MCP_Read` 相同。

没有 CRC 校验，适合对可靠性要求不高的场景。报文 RAM 写入建议用 `MCP_Write_CRC`。

### MCP_READ_CRC

```c
error_t MCP_READ_CRC(BSP_SPI_Handle_TypeDef* handle, uint32_t addr, uint8_t* rxbuf, uint16_t datasize);
```

带 CRC 校验的读，只能用于报文 RAM，地址范围 0x400 到 0xBFF。

`datasize` 不能超过 255，且 `datasize + 5` 不能超过 96，因此实际上限是 91 字节。

接收到的数据会按 USB CRC16 算法校验，不匹配时返回 `ERR_MESSAGE`，此时 `rxbuf` 的内容不可信。

注意芯片协议里 CRC 字节数的单位与地址相关：报文 RAM 按字计算，SFR 按字节计算，模块内部已经按地址自动换算。

### MCP_Write_CRC

```c
error_t MCP_Write_CRC(BSP_SPI_Handle_TypeDef* handle, uint32_t addr, uint8_t* txbuf, uint16_t datasize);
```

带 CRC 的写，同样只能用于报文 RAM。长度约束与 `MCP_READ_CRC` 相同。

### MCP_Write_SAFE

```c
error_t MCP_Write_SAFE(BSP_SPI_Handle_TypeDef* handle, uint32_t addr, uint8_t* txbuf, MEMOTY_ADDRESS memory_address);
```

带 CRC 的安全写入，寄存器与报文 RAM 都可以用。

它不需要传长度，长度由 `memory_address` 决定：写报文 RAM 固定 4 字节，写寄存器固定 1 字节。因此 `txbuf` 至少要能提供对应字节数。

### MEMOTY_ADDRESS

地址类型枚举，两个取值：

| 取值 | 含义 |
| --- | --- |
| `MCP_RAM` | 报文 RAM，地址 0x400 到 0xBFF |
| `MCP_SFR` | 特殊功能寄存器 |

枚举名 `MEMOTY_ADDRESS` 是原代码的拼写，引用时照抄即可。

## 使用示例

```c
static BSP_SPI_Handle_TypeDef spi3;
static BSP_GPIO_Handle_TypeDef cs;

BSP_SPI_Init(&spi3, &hspi3, &cs, GPIOA, GPIO_PIN_15);
BSP_SPI_Start_Software(&spi3, BSP_SPI_MODE_2LINES, BSP_SPI_DATASIZE_8BIT, 17000000);

MCP_Reset(&spi3);

uint8_t osc[4];
MCP_Read(&spi3, OSC_1, osc, sizeof(osc));

uint8_t mode = 0x04;
MCP_Write_SAFE(&spi3, CICON_1, &mode, MCP_SFR);
```

## 注意事项

1. 必须先初始化并启动 SPI，本模块不做任何初始化检查之外的准备工作。
2. 接口不可重入，内部缓冲只有一份。
3. `MCP_Read` 与 `MCP_Write` 的长度上限是 94 字节，带 CRC 的接口上限是 91 字节，都受内部 96 字节缓冲约束。
4. 所有接口的传输超时都写死为 `portMAX_DELAY`，底层卡住时会一直等下去。
5. 每个返回 `error_t` 的函数都应当检查返回值。
