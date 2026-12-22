#include "chksum.h"

//8位按位翻转（bit0<->bit7、bit1<->bit6 ...）
static uint8_t chksum_reverse8(uint8_t val)
{
    val = (uint8_t)(((val & 0x55u) << 1) | ((val & 0xAAu) >> 1));
    val = (uint8_t)(((val & 0x33u) << 2) | ((val & 0xCCu) >> 2));
    val = (uint8_t)((uint8_t)(val << 4) | (uint8_t)(val >> 4));
    return val;
}

//16位按位翻转
static uint16_t chksum_reverse16(uint16_t val)
{
    return (uint16_t)(((uint16_t)chksum_reverse8((uint8_t)(val & 0xFFu)) << 8) |
                      (uint16_t)chksum_reverse8((uint8_t)(val >> 8)));
}

uint8_t chksum_xor_u8(uint8_t* data,uint16_t len)
{
    uint8_t sum = 0u;

    for(uint16_t i = 0u; i < len; i++){
        sum ^= data[i];
    }

    return sum;
}

uint8_t chksum_crc8(const crc8_param_t* param,uint8_t* data,uint16_t len)
{
    uint8_t crc = param->init;

    for(uint16_t i = 0u; i < len; i++){
        uint8_t byte = param->refin ? chksum_reverse8(data[i]) : data[i];

        crc ^= byte;
        for(uint8_t bit = 0u; bit < 8u; bit++){
            if(crc & 0x80u){
                crc = (uint8_t)((uint8_t)(crc << 1) ^ param->poly);
            }else{
                crc = (uint8_t)(crc << 1);
            }
        }
    }

    if(param->refout){
        crc = chksum_reverse8(crc);
    }

    return (uint8_t)(crc ^ param->xorout);
}

uint16_t chksum_crc16(const crc16_param_t* param,uint8_t* data,uint16_t len)
{
    uint16_t crc = param->init;

    for(uint16_t i = 0u; i < len; i++){
        uint8_t byte = param->refin ? chksum_reverse8(data[i]) : data[i];

        crc ^= (uint16_t)((uint16_t)byte << 8);
        for(uint8_t bit = 0u; bit < 8u; bit++){
            if(crc & 0x8000u){
                crc = (uint16_t)((uint16_t)(crc << 1) ^ param->poly);
            }else{
                crc = (uint16_t)(crc << 1);
            }
        }
    }

    if(param->refout){
        crc = chksum_reverse16(crc);
    }

    return (uint16_t)(crc ^ param->xorout);
}

//预设参数区域
const crc16_param_t crc16Param_modbus = {
    .poly = 0x8005u,
    .init = 0xFFFFu,
    .refin = 1u,
    .refout = 1u,
    .xorout = 0x0000u,
};

const crc8_param_t crc8Param_crsf = {
    .poly = 0xD5u,
    .init = 0x00u,
    .refin = 0u,
    .refout = 0u,
    .xorout = 0x00u,
};
