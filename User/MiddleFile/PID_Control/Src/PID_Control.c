#include "PID_Control.h"

/**
 * @brief 初始化PID参数结构体
 * 该函数将传入的PID参数写入结构体，并将结构体内其余成员清零
 * @param pid_param PID参数结构体指针
 * @param _kp 比例系数
 * @param _ki 积分系数
 * @param _kd 微分系数
 * @param _Dt 采样时间
 * @param _OutputLimit 输出限制
 * @param _I_limit 积分限制
 * @param _I_Separate_Threshold 积分分离误差阈值
 * @param _I_VarSpeed_A 积分定速误差区间下限
 * @param _I_VarSpeed_B 积分变速误差区间上限
 * @return 错误码 ERR_NONE:成功 ERR_FALSE_PARAMETER:参数为空
 */
error_t PID_Param_Init(PID_Param* pid_param,float _kp,float _ki,float _kd,float _Dt,float _DeadZone,float _OutputLimit,float _I_limit,float _I_Separate_Threshold,float _I_VarSpeed_A,float _I_VarSpeed_B)
{
    BSP_ASSERT(pid_param!=NULL,"传入参数为空指针");   /* 参数空指针检查 */
    memset(pid_param,0,sizeof(PID_Param));       /* 清零结构体所有成员 */
    pid_param->Kp=_kp;                           /* 比例系数 */
    pid_param->Ki=_ki;                           /* 积分系数 */
    pid_param->Kd=_kd;                           /* 微分系数 */
    pid_param->Dt=_Dt;                           /* 采样时间 */
    pid_param->DeadZone=_DeadZone;               /* 死区 */
    pid_param->OutputLimit=_OutputLimit;         /* 输出限制 */
    pid_param->I_Limit=_I_limit;                 /* 积分限制 */
    pid_param->I_Separate_Threshold=_I_Separate_Threshold; /* 积分分离误差阈值 */
    pid_param->I_VarSpeed_A=_I_VarSpeed_A;       /* 积分定速误差区间下限 */
    pid_param->I_VarSpeed_B=_I_VarSpeed_B;       /* 积分变速误差区间上限 */
    return ERR_NONE;
}

/**
 * @brief 执行PID计算主流程
 * 依次完成数据刷新、前馈、比例、积分、微分、总输出计算
 * @param pid_controler PID控制器指针
 * @param Expect 当前期望值
 * @param Feedback 当前反馈值
 * @return PID输出值
 */
float PID_Calculate(PID_Param* pid_param, float Expect, float Feedback)
{
    /* ==============================刷新历史数据，并计算当前误差与绝对值 ====================================*/
    BSP_ASSERT(pid_param!=NULL,"传入参数为空指针");
    pid_param->Expext[2]=pid_param->Expext[1];
    pid_param->Expext[1]=pid_param->Expext[0];
    pid_param->Expext[0]=Expect;
    /* 刷新反馈值历史数据 */
    pid_param->FeedBack[2]=pid_param->FeedBack[1];
    pid_param->FeedBack[1]=pid_param->FeedBack[0];
    pid_param->FeedBack[0]=Feedback;
    /* 刷新误差历史数据并计算当前误差 */
    pid_param->Error[2]=pid_param->Error[1];
    pid_param->Error[1]=pid_param->Error[0];
    pid_param->Error[0]=Expect-Feedback;
    /* 计算当前误差的绝对值 */
    pid_param->Abs_Error=MW_Abs(pid_param->Error[0]);
    /* ---------- 死区处理 ---------- */
    if(pid_param->Abs_Error<=pid_param->DeadZone)   
    {
        pid_param->Error[0]=0.0f;
        pid_param->Abs_Error=0.0f;
    }
    /*===================================计算比例项===========================================================*/
    pid_param->P_Out=pid_param->Kp*pid_param->Error[0];
    /* ==================================计算积分项===========================================================*/                 
    if(pid_param->Ki==0||pid_param->Dt==0)/* 积分系数或采样时间为0时无积分作用 */
    {
        pid_param->I_Out=0.0f;
        pid_param->Integral_Err=0.0f;
    }
    if(pid_param->I_VarSpeed_A>0&&pid_param->I_VarSpeed_B>0&&pid_param->I_VarSpeed_A<pid_param->I_VarSpeed_B)/* 变速区间参数有效 */
    {
        if(pid_param->Abs_Error<pid_param->I_VarSpeed_A) /* 误差小于区间下限：全速积分 */
        {
            pid_param->Speed_ratio=1.0f;
        }
        else if(pid_param->Abs_Error>pid_param->I_VarSpeed_B) /* 误差大于区间上限：停止积分 */
        {
            pid_param->Speed_ratio=0.0f;
        }
        else /* 误差位于区间内：线性插值变速 */
        {
            pid_param->Speed_ratio=(pid_param->I_VarSpeed_B-pid_param->Abs_Error)/(pid_param->I_VarSpeed_B-pid_param->I_VarSpeed_A);
        }
    }
    else/* 变速区间参数无效：默认全速积分 */
    {
        pid_param->Speed_ratio=1.0f;
    }
    Absolute_Limit(&pid_param->Speed_ratio, 1.0f, 0.0f);/* 限制变速系数在[0,1]范围内 */
    /* ---------- 积分累加并计算积分输出 ---------- */
    pid_param->Integral_Err+=pid_param->Dt*pid_param->Error[0]*pid_param->Speed_ratio;
    Absolute_Limit(&pid_param->Integral_Err, pid_param->I_Limit/pid_param->Ki, -pid_param->I_Limit/pid_param->Ki);
    pid_param->I_Out=pid_param->Integral_Err*pid_param->Ki;
    /* ---------- 积分限幅处理 ---------- */
    /* 同时限制积分累加值与积分输出值，防止积分饱和 */
    Absolute_Limit(&pid_param->I_Out, pid_param->I_Limit, -pid_param->I_Limit);
    /* ---------- 积分分离处理 ---------- */
    if(pid_param->I_Separate_Threshold!=0)
    {
        if(pid_param->Abs_Error>pid_param->I_Separate_Threshold) /* 误差超过分离阈值：取消积分作用 */
        {
            pid_param->Integral_Err=0.0f;
            pid_param->I_Out=0.0f;
        }
    }
    /*===========================================计算微分项===========================================*/
    if(pid_param->Dt==0||pid_param->Kd==0)/* 采样时间或微分系数为0时无微分作用 */
    {
        pid_param->D_Out=0.0f;
    }
    pid_param->D_Out=pid_param->Kd*(pid_param->FeedBack[0]-pid_param->FeedBack[1])/pid_param->Dt;
    /* ===================================计算总输出并限幅 ===========================================*/
    /* 保存历史输出值，便于后续分析或微分计算 */
    pid_param->Output[2]=pid_param->Output[1];
    pid_param->Output[1]=pid_param->Output[0];
    /* 各项输出求和 */
    pid_param->Output[0]=pid_param->P_Out+pid_param->I_Out+pid_param->D_Out;
    /* 输出限幅处理 */
    Absolute_Limit(&pid_param->Output[0], pid_param->OutputLimit, -pid_param->OutputLimit);

    return pid_param->Output[0];
}


float low_pass_filtering(float NOW_Data,float Current_Data,float K)
{
    return NOW_Data*K+(1-K)*Current_Data;
}