
#ifndef ERRDEF_H
#define ERRDEF_H

typedef enum errcode_enum{
    ERR_NONE=0, //无错误
    ERR_UNKNOWN=1, //未知错误
    ERR_TASKTIMEOUT, //超时
    ERR_FALSE_PARAMETER, //参数错误
    ERR_OVERSIZE, //大小超限
    ERR_DEVICE_BUSY, //设备忙
    ERR_LOW_LAYER, //底层调用出错，请进debug
    ERR_MESSAGE//错误消息
}error_t;


#endif // ERRDEF_H