#ifndef SR04_H
#define SR04_H

#include "./SYSTEM/sys/sys.h"

void MX_TIM2_Init(void);
float Get_Distance(void);
float Better_Filter(float new_sample);
#endif
