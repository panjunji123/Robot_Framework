# MW_MATH 常用数学工具

一组给控制与电机代码用的标量与线性映射函数，规模小，不依赖任何外设。

## 文件

```
MW_MATH/
├── Inc/mw_math.h
└── Src/mw_math.c
```

## 宏

| 宏 | 值 | 含义 |
| --- | --- | --- |
| `PI` | 3.1415926 | 圆周率，单精度够用的近似值 |

## 用户接口

### Absolute_Limit

```c
void Absolute_Limit(float* UserValue, float Limit_Value_MAX, float Limit_Value_Min);
```

把指针指向的值限制在上下限之间，原地修改。超出上限写上限，低于下限写下限，范围内不动。

注意参数的顺序是先上限后下限，与很多库相反。

上下限写反时不会报错，结果是值被压到下限。

### MW_Abs

```c
float MW_Abs(float Value);
```

取绝对值。比引入 `math.h` 的 `fabsf` 更轻，适合在中断里用。

### RPM2Rad

```c
float RPM2Rad(float rpm);
```

转速单位换算，每分钟转数转成每秒弧度。

### Int16ToFloat

```c
float Int16ToFloat(int16_t x, int16_t int16Min, int16_t int16Max, float floatMin, float floatMax);
```

把整数区间线性映射到浮点区间。常用于把编码器原始值或电流原始值转成物理量。

整数区间长度为 0 时直接返回 `floatMin`，不会除零。

### FloatToInt16

```c
int16_t FloatToInt16(float x, float floatMin, float floatMax, int16_t int16Min, int16_t int16Max);
```

上一个函数的反方向，浮点区间映射到整数区间。

结果会被夹在整数区间的上下限内，不会溢出。浮点区间长度为 0 时返回 `int16Min`。

### float_to_uint

```c
uint16_t float_to_uint(float x, float x_min, float x_max, uint8_t bits);
```

把浮点值按位宽编码成无符号整数，输入先被夹到区间内。`bits` 通常是 12 或 16。

用于大疆与达妙电机的 MIT 协议打包。

### uint_to_float

```c
float uint_to_float(int x_int, float x_min, float x_max, int bits);
```

上一个函数的解码方向，把位宽内的整数还原成浮点值。

### Check_Param

```c
bool Check_Param(float Check_Num, float MAX, float MIN);
```

头文件里声明了“判断一个数值是否落在区间内”的接口，但源文件里没有对应的定义。全工程也没有任何调用点，所以目前既不能调用也不会链接失败，只是代码与头文件不一致。需要这个功能时得自己补实现，或者改用 `Absolute_Limit` 加比较。

## 使用示例

```c
float duty = 0.9f;
Absolute_Limit(&duty, 1.0f, -1.0f);      /* 结果 0.9 */

float omg = RPM2Rad(3000.0f);            /* 约 314.16 */

uint16_t raw = float_to_uint(1.5f, -3.14f, 3.14f, 16);
float back   = uint_to_float(raw, -3.14f, 3.14f, 16);
```

## 注意事项

1. 映射函数不做区间合法性校验，`x_min` 与 `x_max` 写反会得到反向结果。
2. `float_to_uint` 的 `bits` 传 32 时 `1 << bits` 会溢出，只用于 12 与 16 这类位宽。
3. `PI` 是单精度近似值，长时间累积的角度计算会有误差，需要高精度时用 `double` 自己算。
4. 本模块无状态，所有函数都可以在中断里调用。
