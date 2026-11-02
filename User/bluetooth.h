#ifndef __BLUETOOTH_H
#define __BLUETOOTH_H

#include "stm32f4xx.h"
#include "stm32f4xx_conf.h"
#include "ucos_ii.h"

#include <stdio.h>
#include <string.h>

// 蓝牙缓冲区大小
#define BLUETOOTH_RX_BUFFER_SIZE 128
#define BLUETOOTH_TX_BUFFER_SIZE 256

// 函数声明
void Bluetooth_Init(void);
void Bluetooth_SendByte(uint8_t data);
void Bluetooth_SendString(char *str);
void Bluetooth_SendData(float* accel, float* gyro, float* mag, float* ms);

// 串口1中断处理函数
void USART1_IRQHandler(void);

// 蓝牙接收缓冲区
extern char bluetooth_rx_buffer[BLUETOOTH_RX_BUFFER_SIZE];

#endif
