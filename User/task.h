#ifndef __TASK_H
#define __TASK_H

#include "ucos_ii.h"          // µC/OS-II 核心
#include "gy86.h"
// 任务优先级
#define PPM_TASK_PRIO      2
#define MOTOR_TASK_PRIO    3
#define SENSOR_TASK_PRIO   4
#define BT_TASK_PRIO       5
#define START_TASK_PRIO     1


// 任务栈大小
#define PPM_TASK_STK       128
#define MOTOR_TASK_STK     256
#define SENSOR_TASK_STK    256
#define BT_TASK_STK        512
#define START_TASK_STK     256

// 全局内核对象声明
extern OS_EVENT *g_ppmSem;

typedef struct {
    float q0;
    float q1;
    float q2;
    float q3;

    float roll_rad;
    float pitch_rad;
    float yaw_rad;

    uint8_t valid;
} AttitudeData_t;

// 共享数据结构声明
typedef struct {
    GY86_MPU6050_Data  mpu;
    GY86_HMC5883L_Data hmc;
	 AttitudeData_t     attitude;
} SensorData_t;

extern SensorData_t g_sensor;
// task.h 中添加
extern OS_STK StartTaskStk[];

extern volatile uint16_t g_ppm_channels[8];
extern volatile uint8_t  g_ppm_frame_ready;
extern volatile uint32_t g_heartbeatCounter;

// 任务函数声明
void StartTask(void *p_arg);
void Task_PPM_Parse(void *p_arg);
void Task_Motor_Control(void *p_arg);
void Task_Sensor_Read(void *p_arg);
void Task_Bluetooth_TX(void *p_arg);

#endif
