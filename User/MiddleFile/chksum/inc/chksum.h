#ifndef CHKSUM_H
#define CHKSUM_H

#include <stdint.h>

//CRC8参数结构体
typedef struct{
    uint8_t poly;   //生成多项式（原始形式，未按位翻转）
    uint8_t init;   //寄存器初始值
    uint8_t refin;  //输入字节是否按位翻转，1表示翻转
    uint8_t refout; //输出结果是否按位翻转，1表示翻转
    uint8_t xorout; //结果异或值
}crc8_param_t;

//CRC16参数结构体
typedef struct{
    uint16_t poly;  //生成多项式（原始形式，未按位翻转）
    uint16_t init;  //寄存器初始值
    uint8_t refin;  //输入字节是否按位翻转，1表示翻转
    uint8_t refout; //输出结果是否按位翻转，1表示翻转
    uint16_t xorout;//结果异或值
}crc16_param_t;

//逐字节异或校验（累加异或）
uint8_t chksum_xor_u8(uint8_t* data,uint16_t len);

//通用CRC8校验
uint8_t chksum_crc8(const crc8_param_t* param,uint8_t* data,uint16_t len);

//通用CRC16校验
uint16_t chksum_crc16(const crc16_param_t* param,uint8_t* data,uint16_t len);

//预设参数区域
extern const crc16_param_t crc16Param_modbus;   //CRC16/MODBUS：poly=0x8005，init=0xFFFF，输入输出翻转
extern const crc8_param_t crc8Param_crsf;       //CRSF(DVB-S2)：poly=0xD5，init=0x00，不翻转

#endif // CHKSUM_H
