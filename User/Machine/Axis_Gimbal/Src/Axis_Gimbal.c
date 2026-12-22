#include "Axis_Gimbal.h"
#define speed_Calibrate 30
static DJI_t DJI2006_Left,DJI2006_Right;
static PID_Param Axis_Location_Param,Axis_Speed_Param;
static int32_t Left_Continued_Encoder=0,Left_Encoder=0,left_total_round=0,Left_Continued_Encoder_Max,Left_Continued_Encoder_Min;
static int32_t Right_Continued_Encoder=0,Right_Encoder=0,Right_total_round=0,Right_Continued_Encoder_MAX,Right_Continued_Encoder_Min;
static float data[10];
static void Calculate()
{
    if(DJI2006_Left.Msg.Encoder-Left_Encoder>DJI_Characterparam[0].Encoder_Per_Round/2)
    {
        left_total_round--;
    }
    else if(DJI2006_Left.Msg.Encoder-Left_Encoder<-DJI_Characterparam[0].Encoder_Per_Round/2)
    {
        left_total_round++;
    }
    Left_Encoder=DJI2006_Left.Msg.Encoder;
    Left_Continued_Encoder=left_total_round*DJI_Characterparam[0].Encoder_Per_Round+Left_Encoder;
    if(DJI2006_Right.Msg.Encoder-Right_Encoder>DJI_Characterparam[0].Encoder_Per_Round/2)
    {
        Right_total_round--;
    }
    else if(DJI2006_Right.Msg.Encoder-Right_Encoder<-DJI_Characterparam[0].Encoder_Per_Round/2)
    {
        Right_total_round++;
    }
    Right_Encoder=DJI2006_Right.Msg.Encoder;
    Right_Continued_Encoder=Right_total_round*DJI_Characterparam[0].Encoder_Per_Round+Right_Encoder;
}
error_t Axis_Gimbal_Start()
{
    error_t ret=ERR_NONE;
    // ret=DJI_Init(&DJI2006_Left,DJI_2,CAN_4,GM_2006);
    // if(ret!=ERR_NONE)return ret;
    // ret=DJI_Init(&DJI2006_Right,DJI_3,CAN_4,GM_2006);
    if(ret!=ERR_NONE)return ret;
    ret=PID_Param_Init(&Axis_Location_Param, 200, 0, 0, 0.002, 0, 50, 50, 0, 0, 0);
    if(ret!=ERR_NONE)return ret;
    ret=PID_Param_Init(&Axis_Speed_Param, 35, 27, 0, 0.002, 0, 10000, 10000, 0, 0, 0);
    if(ret!=ERR_NONE)return ret;
    return ERR_NONE;
}

error_t Axis_Gimbal_Rotate_Yaw(float expect)
{
    Calculate();
    float Speed_Result=0;
    float Location_Result=PID_Calculate(&Axis_Location_Param, 0, (float)Left_Continued_Encoder/(2*PI*DJI_Characterparam[0].Encoder_Per_Round));
    Speed_Result=PID_Calculate(&Axis_Speed_Param, Location_Result, RPM2Rad(DJI2006_Left.Msg.RPM)/DJI_Characterparam[0].GearBoxRate);
    DJI_Control_Current(&DJI2006_Left, Speed_Result);
    Location_Result=PID_Calculate(&Axis_Location_Param, 0, (float)Right_Continued_Encoder/(2*PI*DJI_Characterparam[0].Encoder_Per_Round));
    Speed_Result=PID_Calculate(&Axis_Speed_Param, Location_Result  , RPM2Rad(DJI2006_Right.Msg.RPM)/DJI_Characterparam[0].GearBoxRate);
    DJI_Control_Current(&DJI2006_Right, Speed_Result);
    return ERR_NONE;
}

void  Axis_Gimbal_Calibrate()
{
    float speed_result;
    static uint8_t flag=0;
    uint16_t time=0;
    int32_t temp_left=0,temp_right=0;
    uint8_t index=0;
    for(;;)
    {
        Calculate();
        speed_result=PID_Calculate(&Axis_Speed_Param, speed_Calibrate, RPM2Rad(DJI2006_Left.Msg.RPM)/DJI_Characterparam[0].GearBoxRate);
        DJI_Control_Current(&DJI2006_Left, speed_result);
        speed_result=PID_Calculate(&Axis_Speed_Param, -speed_Calibrate  , RPM2Rad(DJI2006_Right.Msg.RPM)/DJI_Characterparam[0].GearBoxRate);
        DJI_Control_Current(&DJI2006_Right, speed_result);
        if(MW_Abs(RPM2Rad(DJI2006_Left.Msg.RPM)/DJI_Characterparam[0].GearBoxRate)>5)flag=1;
        time++;
        if((flag&&MW_Abs(RPM2Rad(DJI2006_Left.Msg.RPM)/DJI_Characterparam[0].GearBoxRate)<2)||time>=300)
        {
            flag=1;
            temp_left+=Left_Continued_Encoder;
            temp_right+=Right_Continued_Encoder;
            index++;
            if(index==3)
            {
                Left_Continued_Encoder_Max=temp_left/index;
                Right_Continued_Encoder_MAX=temp_right/index;
                break;
            }
        }
        vTaskDelay(2);
    }
    temp_left=0;
    temp_right=0;
    index=0;
    time=0;
    for(;;)
    {
        Calculate();
        speed_result=PID_Calculate(&Axis_Speed_Param, -speed_Calibrate, RPM2Rad(DJI2006_Left.Msg.RPM)/DJI_Characterparam[0].GearBoxRate);
        DJI_Control_Current(&DJI2006_Left, speed_result);
        speed_result=PID_Calculate(&Axis_Speed_Param, speed_Calibrate, RPM2Rad(DJI2006_Right.Msg.RPM)/DJI_Characterparam[0].GearBoxRate);
        DJI_Control_Current(&DJI2006_Right, speed_result);
        if(MW_Abs(RPM2Rad(DJI2006_Left.Msg.RPM)/DJI_Characterparam[0].GearBoxRate)>2)flag=0;
        time++;

        if((!flag&&MW_Abs(RPM2Rad(DJI2006_Left.Msg.RPM)/DJI_Characterparam[0].GearBoxRate)<2)||time>=300)
        {
            flag=1;
            temp_left+=Left_Continued_Encoder;
            temp_right+=Right_Continued_Encoder;
            index++;
            if(index==3)
            {
                Left_Continued_Encoder_Min=temp_left/index;
                Right_Continued_Encoder_Min=temp_right/index;
                break;
            }
        }
        vTaskDelay(2);
    }
    data[0]=Left_Continued_Encoder_Max;
    data[1]=Left_Continued_Encoder_Min;
    data[2]=Right_Continued_Encoder_MAX;
    data[3]=Right_Continued_Encoder_Min;
    Logger_JustFloat(data, 4);
}