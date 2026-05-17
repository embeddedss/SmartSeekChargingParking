#ifndef SR04_H
#define SR04_H

#include "./SYSTEM/sys/sys.h"

void MX_TIM2_Init(void);
float Get_Distance(void);
float Better_Filter(float new_sample);

void MX_TIM1_PWM_Init(void);
void Set_Servo_Angle(float angle);

#endif
