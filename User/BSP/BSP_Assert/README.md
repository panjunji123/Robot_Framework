# BSP_Assert 断言

一个在 FreeRTOS 环境下可裁剪的断言组件。整个工程里所有 BSP 与驱动模块的参数检查都走这一套宏，失败后按统一策略停机、断点或复位。

## 文件

```
BSP_Assert/
├── Inc/bsp_assert.h   宏定义与失败处理函数声明
└── Src/bsp_assert.c   失败处理实现
```

## 编译开关

| 宏 | 默认值 | 作用 |
| --- | --- | --- |
| `BSP_ASSERT_ENABLE` | 1 | 为 1 时断言真正生效。为 0 时只做 `sizeof` 类型检查，不求值表达式，也不求值消息串 |
| `BSP_ASSERT_ACTION` | 未定义 | 选择失败后的动作，见下表 |

`BSP_ASSERT_ACTION` 的取值与效果：

| 取值 | 效果 |
| --- | --- |
| `BSP_ASSERT_ACTION_HALT` | 关闭中断后死循环 `__NOP` |
| `BSP_ASSERT_ACTION_BREAK` | 先 `__BKPT(0)` 再死循环，接调试器可直接停在现场 |
| `BSP_ASSERT_ACTION_RESET` | 调用 `NVIC_SystemReset` 复位，随后死循环兜底 |
| 其他任意值 | 只恢复中断并返回，等于忽略 |

注意：这三个常量目前没有在头文件里定义成具体数值，工程里也没有任何地方给 `BSP_ASSERT_ACTION` 赋值。预处理阶段未定义的标识符按 0 参与比较，所以三条分支会同时成立，最终走的是第一条 `HALT`。也就是说当前默认行为是关闭中断停机。要换成断点或复位，必须在编译选项里显式加 `-DBSP_ASSERT_ACTION=...` 并同时给出对应的数值宏，否则不要在工程里依赖“未定义时的默认语义”。

## 用户接口

### BSP_ASSERT

```c
void BSP_ASSERT(expr);
void BSP_ASSERT(expr, "消息");
```

这是宏而不是函数，展开后判断 `expr` 为假就调用 `BSP_Assert_Failed`，同时把 `__FILE__`、`__LINE__`、表达式原文和消息串一起带过去。

两种写法：

- 只写条件，消息为空串。
- 条件加消息，消息必须是字符串字面量。多个字面量可以并列写，预处理阶段会自动拼接。

消息不能传 `NULL`，也不能传变量。如果确实没有消息，省略即可，宏会自动补一个空串。

### BSP_Assert_Failed

```c
void BSP_Assert_Failed(const char* file, int line, const char* expr, const char* msg);
```

一般不需要直接调用，宏会转发到这里。函数内部会先关闭中断，再按 `BSP_ASSERT_ACTION` 处理。函数开头留了一行被注释掉的 `printf`，需要把断言信息打到串口或 RTT 时，在那行附近补上自己的输出实现即可。

## 使用建议

在模块里用它替代手动 `if` 判断空指针，例如：

```c
error_t BSP_GPIO_Init(BSP_GPIO_Handle_TypeDef* gpio, GPIO_TypeDef* port, uint16_t pin)
{
    BSP_ASSERT(gpio != NULL && port != NULL, "传入参数为空指针");
    ...
}
```

中断上下文里不要用断言，因为失败后关闭中断会让系统彻底停住。工程里现有的 HAL 回调处理函数都是防御式返回，不做断言。

## 注意事项

1. 断言只负责暴露错误，不负责让程序继续运行。生产固件建议通过 `BSP_ASSERT_ENABLE=0` 关掉断言，同时在关键路径保留返回值检查。
2. `BSP_ASSERT_ENABLE=0` 时消息串仍然会被 `sizeof` 检查，所以依旧只能写字面量。
3. 头文件没有加 `extern "C"` 与 include guard 保护宏命名，被 C++ 文件包含时需要外部自己加 `extern "C"`。
