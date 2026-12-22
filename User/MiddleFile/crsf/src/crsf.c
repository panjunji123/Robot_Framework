#include <string.h>
#include "crsf.h"
#include "chksum.h"

#define CRSF_PAYLOAD_MAX        (CRSF_MAX_FRAME_LEN - 4u)   //payload最大长度
#define CRSF_BATTERY_PAYLOAD_LEN 8u                         //电池包payload固定长度
#define CRSF_LEN_MIN            3u                          //len最小值：type+crc

//写入大端uint16
static void crsf_put_u16(uint8_t* dst,uint16_t val)
{
    dst[0] = (uint8_t)(val >> 8);
    dst[1] = (uint8_t)(val & 0xFFu);
}

//读取大端uint16
static uint16_t crsf_get_u16(const uint8_t* src)
{
    return (uint16_t)(((uint16_t)src[0] << 8) | (uint16_t)src[1]);
}

uint16_t crsf_pack_data(crsf_pkt_t* src,uint8_t* dst,uint16_t maxLen)
{
    uint16_t payloadLen = 0u;
    uint16_t frameLen   = 0u;

    //先确定payload长度
    switch(src->type){
    case CRSF_FRAMETYPE_RC_CHANNELS_PACKED:
        payloadLen = (uint16_t)sizeof(crsf_channels_t);
        break;
    case CRSF_FRAMETYPE_BATTERY_SENSOR:
        payloadLen = CRSF_BATTERY_PAYLOAD_LEN;
        break;
    case CRSF_FRAMETYPE_FLIGHT_MODE:{
        uint16_t n = 0u;

        //按字符串实际长度打包（含结尾'\0'），不超出最大长度
        while((n < CRSF_FLIGHT_MODE_MAX_LEN) && (src->payload.flightMode.mode[n] != '\0')){
            n++;
        }
        payloadLen = (uint16_t)(n + 1u);
        break;
    }
    default:
        return 0u;
    }

    if(payloadLen > CRSF_PAYLOAD_MAX){
        return 0u;
    }

    //总长度=payload+sync+len+type+crc
    frameLen = (uint16_t)(payloadLen + 4u);
    if(frameLen > maxLen){
        return 0u;
    }

    dst[0] = CRSF_ADDR_FLIGHT_CONTROLLER;           //sync/地址
    dst[1] = (uint8_t)(payloadLen + 2u);            //len：type+payload+crc
    dst[2] = src->type;

    //填充payload，字节序统一为大端
    switch(src->type){
    case CRSF_FRAMETYPE_RC_CHANNELS_PACKED:
        memcpy(&dst[3],&src->payload.rcChannels,sizeof(crsf_channels_t));
        break;
    case CRSF_FRAMETYPE_BATTERY_SENSOR:
        crsf_put_u16(&dst[3],src->payload.battery.voltage);
        crsf_put_u16(&dst[5],src->payload.battery.current);
        dst[7] = (uint8_t)((src->payload.battery.capacity >> 16) & 0xFFu);
        dst[8] = (uint8_t)((src->payload.battery.capacity >> 8) & 0xFFu);
        dst[9] = (uint8_t)(src->payload.battery.capacity & 0xFFu);
        dst[10] = src->payload.battery.remaining;
        break;
    default: //CRSF_FRAMETYPE_FLIGHT_MODE
        memcpy(&dst[3],src->payload.flightMode.mode,payloadLen);
        break;
    }

    //CRC8覆盖type到payload末尾
    dst[3u + payloadLen] = chksum_crc8(&crc8Param_crsf,&dst[2],(uint16_t)(payloadLen + 1u));

    return frameLen;
}

int crsf_unpack_data(uint8_t* src,uint16_t maxLen,crsf_pkt_t* dst)
{
    uint8_t  len        = 0u;
    uint16_t totalLen   = 0u;
    uint16_t payloadLen = 0u;

    if(maxLen < 4u){
        return 0;
    }

    len = src[1];
    if(len < CRSF_LEN_MIN){
        return 0;
    }

    //整帧长度=len+2（sync+len）
    totalLen = (uint16_t)((uint16_t)len + 2u);
    if((totalLen > maxLen) || (totalLen > CRSF_MAX_FRAME_LEN)){
        return 0;
    }

    payloadLen = (uint16_t)((uint16_t)len - 2u);

    //校验CRC8（覆盖type到payload末尾，位于帧尾）
    if(chksum_crc8(&crc8Param_crsf,&src[2],(uint16_t)(payloadLen + 1u)) != src[1u + len]){
        return 0;
    }

    dst->type = src[2];

    switch(dst->type){
    case CRSF_FRAMETYPE_RC_CHANNELS_PACKED:
        //22字节为不带头部状态字节的标准包，23字节为ExpressLRS 4.0
        if((payloadLen != 22u) && (payloadLen != 23u)){
            return 0;
        }
        memset(&dst->payload.rcChannels,0,sizeof(crsf_channels_t));
        memcpy(&dst->payload.rcChannels,&src[3],payloadLen);
        break;
    case CRSF_FRAMETYPE_BATTERY_SENSOR:
        if(payloadLen != CRSF_BATTERY_PAYLOAD_LEN){
            return 0;
        }
        dst->payload.battery.voltage   = crsf_get_u16(&src[3]);
        dst->payload.battery.current   = crsf_get_u16(&src[5]);
        dst->payload.battery.capacity  = ((uint32_t)src[7] << 16) | ((uint32_t)src[8] << 8) | (uint32_t)src[9];
        dst->payload.battery.remaining = src[10];
        break;
    case CRSF_FRAMETYPE_FLIGHT_MODE:
        if((payloadLen < 1u) || (payloadLen > (CRSF_FLIGHT_MODE_MAX_LEN + 1u))){
            return 0;
        }
        memset(&dst->payload.flightMode,0,sizeof(dst->payload.flightMode));
        memcpy(&dst->payload.flightMode,&src[3],payloadLen);
        break;
    default:
        return 0;
    }

    return 1;
}
