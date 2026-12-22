#ifndef PID_CONTROL_H
#define PID_CONTROL_H

#include "main.h"
#include "errdef.h"
#include "string.h"
#include "mw_math.h"
#include "bsp_assert.h"

typedef struct
{
        /* PID参数 */
    float Kp;                        /* 比例系数 */
    float Ki;                        /* 积分系数 */
    float Kd;                        /* 微分系数 */
    float Dt;                        /* 采样时间 */
    float Integral_Err;              /* 积分项中间变量 */
    float P_Out;                     /* 比例项输出 */
    float I_Out;                     /* 积分项输出 */
    float D_Out;                     /* 微分项输出 */
    float Expext[3];                 /* 期望值 0:当前期望 1:上一次期望 2:上上次期望 */
    float FeedBack[3];               /* 反馈值 0:当前反馈 1:上一次反馈 2:上上次反馈 */
    float Output[3];                 /* 输出值 0:当前输出 1:上一次输出 2:上上次输出 */
    float Error[3];                  /* 误差值 0:当前误差 1:上一次误差 2:上上次误差 */
    float DeadZone;                  /* 死区 */
    float OutputLimit;               /* 输出限制 */
    float I_Limit;                   /* 积分限制 */
    float I_Separate_Threshold;      /* 积分分离误差阈值 */
    float I_VarSpeed_A;              /* 积分定速误差区间 */
    float I_VarSpeed_B;              /* 积分变速误差区间 */
    float Speed_ratio;               /* 积分变速系数 */
    float Abs_Error;                 /* 绝对误差 */
} PID_Param;


/**
 * @brief 初始化PID参数结构体
 * @param pid_param PID参数结构体指针
 * @param _kp 比例系数
 * @param _ki 积分系数
 * @param _kd 微分系数
 * @param _kf 前馈系数
 * @param _Dt 采样时间
 * @param _DeadZone 死区
 * @param _OutputLimit 输出限制
 * @param _I_limit 积分限制
 * @param _I_Separate_Threshold 积分分离误差阈值
 * @param _I_VarSpeed_A 积分定速误差区间
 * @param _I_VarSpeed_B 积分变速误差区间
 * @return 错误码
 */
error_t PID_Param_Init(PID_Param* pid_param,float _kp,float _ki,float _kd,float _Dt,float _DeadZone,float _OutputLimit,float _I_limit,float _I_Separate_Threshold,float _I_VarSpeed_A,float _I_VarSpeed_B);
/**
* @brief PID计算器
* @param pid_param PID结构体指针
* @param Feedback 反馈值
* @param K 低通滤波系数
* @return 结果
 */
float PID_Calculate(PID_Param* pid_param, float Expect, float Feedback);
/**
* @brief 一阶低通滤波
* @param NOW_Data 当前值
* @param Current_Data 之前的值
* @param K 低通滤波系数
* @return 结果
 */
float low_pass_filtering(float NOW_Data,float Current_Data,float K);


#endif