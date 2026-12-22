#ifndef CRSF_H
#define CRSF_H

#include <stdint.h>

//CRSF帧格式常量
#define CRSF_ADDR_FLIGHT_CONTROLLER 0xC8u   //作为发送方时使用的同步字节/地址
#define CRSF_MAX_FRAME_LEN          64u     //单帧最大总长度
#define CRSF_FLIGHT_MODE_MAX_LEN    13u     //飞行模式字符串最大长度（不含结尾'\0'）

//CRSF包类型枚举（取值为协议定义的真实类型号）
typedef enum{
    //...
    CRSF_FRAMETYPE_RC_CHANNELS_PACKED = 0x16,  //遥控器通道数据
    CRSF_FRAMETYPE_BATTERY_SENSOR     = 0x08,  //电池相关
    CRSF_FRAMETYPE_FLIGHT_MODE        = 0x21,  //飞行模式，可以用于回传字符串
    //...
}crsf_pkt_type_enum;

//遥控器数据结构体（16通道各11位，小端位序）
typedef struct __attribute__((packed)) 
{
    unsigned ch0 : 11;
    unsigned ch1 : 11;
    unsigned ch2 : 11;
    unsigned ch3 : 11;
    unsigned ch4 : 11;
    unsigned ch5 : 11;
    unsigned ch6 : 11;
    unsigned ch7 : 11;
    unsigned ch8 : 11;
    unsigned ch9 : 11;
    unsigned ch10 : 11;
    unsigned ch11 : 11;
    unsigned ch12 : 11;
    unsigned ch13 : 11;
    unsigned ch14 : 11;
    unsigned ch15 : 11;
    uint8_t armStatus; // optional ExpressLRS 4.0
}crsf_channels_t;

//CRSF数据包通用结构体
//注意：结构体内为本地字节序（小端）的数值，上线字节序由pack/unpack负责转换
typedef struct{
    uint8_t type;
    union{
        //遥控器通道数据（ExpressLRS 4.0时armStatus有效）
        crsf_channels_t rcChannels;
        //电池传感器数据，共8字节
        struct{
            uint16_t voltage;   //电压，单位0.1V
            uint16_t current;   //电流，单位0.1A
            uint32_t capacity;  //已用电量，单位mAh（上线为24位）
            uint8_t remaining;  //剩余电量，单位%
        }battery;
        //飞行模式字符串，线上为以'\0'结尾的字符串
        struct{
            char mode[CRSF_FLIGHT_MODE_MAX_LEN + 1];
        }flightMode;
    }payload;
}crsf_pkt_t;

//打包CRSF数据，返回实际使用长度。缓冲区长度不够时返回0，包类型不支持返回0
//dst为完整帧（sync+len+type+payload+crc8），maxLen为dst缓冲区长度
uint16_t crsf_pack_data(crsf_pkt_t* src,uint8_t* dst,uint16_t maxLen);

//解包CRSF数据，成功返回1，失败返回0，如果包类型不受支持也返回0
//src为完整帧（sync+len+type+payload+crc8），maxLen为src缓冲区长度
int crsf_unpack_data(uint8_t* src,uint16_t maxLen,crsf_pkt_t* dst);

#endif // CRSF_H
