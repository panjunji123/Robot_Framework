# MiddleFile 通用中间件

与硬件无关的算法与工具，可以被任意上层复用。

## 目录中的模块

| 目录 | 作用 | 文档 |
| --- | --- | --- |
| `MW_MATH` | 限幅、单位换算、定点与浮点互转 | [README](./MW_MATH/README.md) |
| `PID_Control` | 位置式 PID 与一阶低通滤波 | [README](./PID_Control/README.md) |

## 特点

这两个模块都是纯算法，没有句柄概念，也没有初始化流程，直接包含头文件调用即可。

状态要么没有，要么存在调用者提供的结构体里，例如 `PID_Param`。因此它们可以在中断里调用，也可以被多个控制对象各自持有一份实例。

`PID_Control` 依赖 `MW_MATH` 里的 `Absolute_Limit` 与 `MW_Abs`，其余没有交叉依赖。
