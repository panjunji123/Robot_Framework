# ErrDef 错误码

全工程统一的错误码定义与错误码转字符串工具。所有 BSP 与驱动模块的函数都用这一套 `error_t` 作为返回值。

## 文件

```
ErrDef/
├── Inc/errdef.h        错误码枚举
├── Inc/err2str.h       错误码转字符串声明
└── Src/err2str_map.c   字符串映射表与实现
```

## 错误码

`error_t` 是一个枚举，定义在 `errdef.h` 里：

| 枚举 | 数值 | 含义 |
| --- | --- | --- |
| `ERR_NONE` | 0 | 无错误 |
| `ERR_UNKNOWN` | 1 | 未知错误，也常用于“句柄未初始化”“状态不对” |
| `ERR_TASKTIMEOUT` | 2 | 超时 |
| `ERR_FALSE_PARAMETER` | 3 | 参数错误 |
| `ERR_OVERSIZE` | 4 | 大小超限或容量不足 |
| `ERR_DEVICE_BUSY` | 5 | 设备忙 |
| `ERR_LOW_LAYER` | 6 | 底层 HAL 调用出错 |
| `ERR_MESSAGE` | 7 | 数据内容错误，例如校验失败 |

## 用户接口

### err2str

```c
const char* err2str(error_t errorcode);
```

把错误码转成可打印的英文串，日志里直接用即可。

已知错误码返回对应字符串，越界或负数返回 `NULL`。

映射表共 6 条，按数值顺序排列：

| 数值 | 表里的字符串 | 实际对应 |
| --- | --- | --- |
| 0 | `NO Error` | `ERR_NONE` |
| 1 | `Unknown Error` | `ERR_UNKNOWN` |
| 2 | `Timeout` | `ERR_TASKTIMEOUT` |
| 3 | `False Parameter` | `ERR_FALSE_PARAMETER` |
| 4 | `Device Busy` | `ERR_OVERSIZE` |
| 5 | `Low Layer API Error` | `ERR_DEVICE_BUSY` |

从 4 开始标签与枚举对不上：`ERR_OVERSIZE` 会被打印成 `Device Busy`，`ERR_DEVICE_BUSY` 会被打印成 `Low Layer API Error`。而 `ERR_LOW_LAYER` 与 `ERR_MESSAGE` 在表里根本没有条目，传入这两个值会得到 `NULL`。

也就是说目前只有 0 到 3 是准确的。看日志时不要直接相信 4 与 5 的文案，调用处必须对返回值判空。

## 使用示例

```c
error_t ret = BSP_UART_Start(&uart2, 115200);
if (ret != ERR_NONE)
{
    const char* s = err2str(ret);
    LOG("uart start failed: %s", s ? s : "unknown");
}
```

## 注意事项

1. 本工程的统一约定是：每个返回 `error_t` 的函数都必须在调用处判断。
2. `error_t` 是枚举，C 语言里枚举的底层类型由实现决定。`err2str` 里用 `errorcode < 0` 判断负数，在 GCC 把枚举按无符号处理时会失效，所以调用方最好保证传进去的是合法枚举值。
3. 映射表是 `const` 的字符串指针数组，不占运行期内存。
