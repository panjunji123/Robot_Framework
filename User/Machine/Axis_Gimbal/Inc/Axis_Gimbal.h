#ifndef AXIS_GIMBAL_H
#define AXIS_GIMBAL_H
#include "DJI.h"
#include"PID_Control.h"
#include"logger.h"
#include"mw_math.h"

error_t Axis_Gimbal_Start();
error_t Axis_Gimbal_Rotate_Yaw(float expect);
void  Axis_Gimbal_Calibrate();
#endif