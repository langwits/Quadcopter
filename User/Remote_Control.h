// remote_control.h
#ifndef __REMOTE_CONTROL_H
#define __REMOTE_CONTROL_H

#include "stm32f4xx.h"
#include "stm32f4xx_conf.h"
#include "ucos_ii.h"

extern volatile uint16_t ppm_channels[8];
extern volatile uint8_t ppm_frame_ready;
extern volatile uint8_t frame_channel_count;
extern uint8_t throttle_channel; // 默认通道3
void RemoteControl_Init(void);
void Quadcopter_Mix(const uint16_t *channels);

#endif
