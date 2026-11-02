#ifndef __MOTOR_H
#define __MOTOR_H

#include "stm32f4xx.h"

void Delay_Ms(uint32_t ms);
void Motor_SetPulse(uint16_t pulse);
void TIM3_Config(void);
void Motor_Calibrate(void);

#endif
