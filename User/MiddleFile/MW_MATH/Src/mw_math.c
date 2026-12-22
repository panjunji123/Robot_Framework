#include "mw_math.h"

void Absolute_Limit(float* UserValue,float Limit_Value_MAX,float Limit_Value_Min)
{
    if(*UserValue>Limit_Value_MAX) *UserValue=Limit_Value_MAX;
    if(*UserValue<Limit_Value_Min) *UserValue=Limit_Value_Min;
}

float MW_Abs(float Value)
{
    if(Value<0) return -Value;
    return Value;
}


float RPM2Rad(float rpm) {
    return (float)( rpm * (float)PI / (float)30.0);
}

float Int16ToFloat(int16_t x, int16_t int16Min, int16_t int16Max, float floatMin, float floatMax) 
{
    if (int16Max == int16Min) {
        return floatMin;
    }
    return floatMin + (floatMax - floatMin) * ((float)x - (float)int16Min) / ((float)int16Max - (float)int16Min);
}

int16_t FloatToInt16(float x, float floatMin, float floatMax, int16_t int16Min, int16_t int16Max) {
    if (floatMax == floatMin) {
        return int16Min;
    }

    float result = (float)int16Min + (x - floatMin) * ((float)int16Max - (float)int16Min) / (floatMax - floatMin);

    if (result > (float)int16Max) {
        return int16Max;
    }
    if (result < (float)int16Min) {
        return int16Min;
    }

    return (int16_t)result;
}

uint16_t float_to_uint(float x, float x_min, float x_max, uint8_t bits)
{
    float span = x_max - x_min;
    if (x < x_min) x = x_min;
    else if (x > x_max) x = x_max;
    return (uint16_t)((x - x_min) * ((float)((1 << bits) - 1)) / span);
}

float uint_to_float(int x_int, float x_min, float x_max, int bits)
{
    float span = x_max - x_min;
    return ((float)x_int) * span / ((float)((1 << bits) - 1)) + x_min;
}

