#ifndef __GY86_H
#define __GY86_H

#include "stm32f4xx.h"  // 依赖STM32核心库
#include "stm32f4xx_conf.h"
#include "i2c.h"
//#include <math.h>  // 包含pow函数的声明,gy86.c也注释掉了这个，之后使用时再考虑导入
// -------------------------- 宏定义（外部需要使用，必须声明）--------------------------
// 设备I2C地址
#define MPU6050_ADDR     0x68
#define HMC5883L_ADDR    0x1E
// MS5611的I2C地址是0x77 (7位地址)
//#define MS5611_ADDR      0x77 

// 传感器数据结构体（外部需要定义变量存储数据，必须声明）
// MPU6050数据（加速度、陀螺仪）
typedef struct {
    int16_t ax, ay, az;       // 原始加速度
    int16_t gx, gy, gz;       // 原始陀螺仪
    float ax_g, ay_g, az_g;   // 加速度（g）
    float gx_dps, gy_dps, gz_dps;  // 陀螺仪（°/s）
} GY86_MPU6050_Data;

// HMC5883L数据（磁场）
typedef struct {
    int16_t hx, hy, hz;       // 原始磁场
    float hx_g, hy_g, hz_g;   // 磁场（高斯G）
} GY86_HMC5883L_Data;

// MS5561数据（温度、气压、海拔）
typedef struct {
    float temp;               // 温度（℃）
    float press;              // 气压（hPa）
    float alt;                // 海拔（m）
} GY86_MS5611_Data;

///* 自定义结构体*/
////MS5561
//// 存储校准系数（PROM中的C1~C6）
//typedef struct {
//    uint16_t C1;  // 压力灵敏度
//    uint16_t C2;  // 压力偏移量
//    uint16_t C3;  // 灵敏度温度系数
//    uint16_t C4;  // 偏移量温度系数
//    uint16_t C5;  // 参考温度
//    uint16_t C6;  // 温度系数
//} MS5611_CalibData;

// -------------------------- 函数声明（外部需要调用，必须声明）--------------------------
// 初始化GY86所有传感器
uint8_t GY86_Init(void);

// 读取MPU6050数据
uint8_t GY86_ReadMPU6050(GY86_MPU6050_Data* data);

// 读取HMC5883L数据
uint8_t GY86_ReadHMC5883L(GY86_HMC5883L_Data* data);

//// 读取MS5561数据
//uint8_t GY86_ReadMS5611(GY86_MS5611_Data* data);


#endif  // __GY86_H
