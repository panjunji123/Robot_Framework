#ifndef MATH_H
#define MATH_H

#include "main.h"
#include "stdint.h"
#include "stdbool.h"

#define PI 3.1415926

void Absolute_Limit(float* UserValue,float Limit_Value_MAX,float Limit_Value_Min);

float MW_Abs(float Value);
float RPM2Rad(float rpm);
float Int16ToFloat(int16_t x, int16_t int16Min, int16_t int16Max, float floatMin, float floatMax);
int16_t FloatToInt16(float x, float floatMin, float floatMax, int16_t int16Min, int16_t int16Max);
bool Check_Param(float Check_Num,float MAX,float MIN);
uint16_t float_to_uint(float x, float x_min, float x_max, uint8_t bits);
float uint_to_float(int x_int, float x_min, float x_max, int bits);
#endif