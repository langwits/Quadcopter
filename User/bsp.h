#ifndef __BSP_H
#define __BSP_H

#include "stm32f4xx.h"

extern volatile uint8_t g_gy86_init_ok;

void BSP_Init(void);        // 总初始化
void BSP_DelayMs(uint32_t ms);  // 阻塞延时（仅用于启动前）
void BSP_Motor_Calibrate(void);

// 以下为各模块的独立初始化，供 BSP_Init 内部调用
void BSP_Clock_Init(void);
void BSP_I2C1_Init(void);
void BSP_Bluetooth_Init(void);
void BSP_MotorPWM_Init(void);
void BSP_PPM_Capture_Init(void);
void BSP_GY86_Init(void);
void BSP_NVIC_Prio(void);
#endif

