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
/*
 * HMC读取状态：
 * I2C_OK=0：获得一组新的有效磁场数据
 * I2C_ERROR=1：I2C通信或数据异常
 * HMC_READ_WAIT=2：没有新数据或刚完成LOCK恢复
 */
#define HMC_READ_WAIT    2u

extern volatile uint8_t g_mpu_init_ok;
extern volatile uint8_t g_hmc_init_ok;

// MS5611的I2C地址是0x77 (7位地址)
//#define MS5611_ADDR      0x77 

/*传感器（陀螺仪）校准*/
// 陀螺仪校准状态
extern volatile uint8_t g_gyro_cal_ok;
// 测量陀螺仪零偏
uint8_t GY86_CalGyro(void);

/*传感器读取*/
//当地重力加速度大小
#define LOCAL_GRAVITY_MPS2 9.7922f
//度°转弧度rad
#define DEG_TO_RAD 0.01745329252f

// MPU6050配置为±2000°/s时的标称灵敏度
#define MPU6050_GYRO_COUNTS_PER_DPS 16.4f


// 传感器数据结构体（外部需要定义变量存储数据，必须声明）
// MPU6050数据（加速度、陀螺仪）
typedef struct {
    int16_t ax, ay, az;       // 原始加速度
    int16_t gx, gy, gz;       // 原始陀螺仪
    float ax_mps2, ay_mps2, az_mps2;   // 加速度（m/s2）
    float gx_radps, gy_radps, gz_radps;  // 陀螺仪（rad/s）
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


// -------------------------- 函数声明（外部需要调用，必须声明）--------------------------
// 初始化GY86所有传感器
uint8_t GY86_Init(void);

// 读取MPU6050数据
uint8_t GY86_ReadMPU6050(GY86_MPU6050_Data* data);

// 读取HMC5883L数据
uint8_t GY86_ReadHMC5883L(GY86_HMC5883L_Data* data);

#endif  // __GY86_H
