#include "task.h"
#include "bsp.h"          // 板级硬件初始化（如果有）
#include "gy86.h"
#include "bluetooth.h"
#include "motor.h"
#include "remote_control.h"
#include "attitude.h"
#include "stm32f4xx.h"
#include <os_trace.h>
#include <math.h>

// 定义任务栈（静态，仅本文件可见）
static OS_STK PPMTaskStk[PPM_TASK_STK];
static OS_STK MotorTaskStk[MOTOR_TASK_STK];
static OS_STK SensorTaskStk[SENSOR_TASK_STK];
static OS_STK BTTaskStk[BT_TASK_STK];
OS_STK StartTaskStk[START_TASK_STK];
// 定义全局变量
OS_EVENT *g_ppmSem;
SensorData_t g_sensor;
OS_EVENT *g_motorRunSem;  // 电机信号量
volatile uint16_t g_ppm_channels[8];
volatile uint8_t  g_ppm_frame_ready;
volatile uint32_t g_heartbeatCounter;

volatile uint8_t g_mpu_read_status = I2C_ERROR;
volatile uint8_t g_hmc_read_status = I2C_ERROR;

//所有任务
void StartTask(void *p_arg);
void Task_PPM_Parse(void *p_arg);
void Task_Motor_Control(void *p_arg);
void Task_Sensor_Read(void *p_arg);
void Task_Bluetooth_TX(void *p_arg);

// StartTask 实现
void StartTask(void *p_arg)
{
    (void)p_arg;
    INT8U err;
	//BSP初始
    BSP_Init();
    //进行陀螺仪零偏校准
	if (g_mpu_init_ok != 0u) {
		GY86_CalGyro();
	}

	//初始化SystemView
	OS_TRACE_INIT();
    g_ppmSem = OSSemCreate(0);
	g_motorRunSem = OSSemCreate(0);
#if OS_EVENT_NAME_EN > 0u
    if (g_ppmSem != (OS_EVENT *)0) {
        OSEventNameSet(g_ppmSem, (INT8U *)(void *)"PPM_Sem", &err);
    }
#endif
  
    OSTaskCreate(Task_PPM_Parse, (void *)0,
                 &PPMTaskStk[PPM_TASK_STK-1], PPM_TASK_PRIO);
    OSTaskCreate(Task_Motor_Control, (void *)0,
                 &MotorTaskStk[MOTOR_TASK_STK-1], MOTOR_TASK_PRIO);
    OSTaskCreate(Task_Sensor_Read, (void *)0,
                 &SensorTaskStk[SENSOR_TASK_STK-1], SENSOR_TASK_PRIO);
    OSTaskCreate(Task_Bluetooth_TX, (void *)0,
                 &BTTaskStk[BT_TASK_STK-1], BT_TASK_PRIO);

#if OS_TASK_NAME_EN > 0u
    OSTaskNameSet(START_TASK_PRIO,  (INT8U *)(void *)"Task_Start",  &err);
    OSTaskNameSet(PPM_TASK_PRIO,    (INT8U *)(void *)"Task_PPM",    &err);
    OSTaskNameSet(MOTOR_TASK_PRIO,  (INT8U *)(void *)"Task_Motor",  &err);
    OSTaskNameSet(SENSOR_TASK_PRIO, (INT8U *)(void *)"Task_Sensor", &err);
    OSTaskNameSet(BT_TASK_PRIO,     (INT8U *)(void *)"Task_BT",     &err);
#endif

    (void)OSTaskDel(OS_PRIO_SELF);
    while (1) {
    }
}


// 以下实现四个任务函数

void Task_PPM_Parse(void *p_arg)
{
    (void)p_arg;
    uint8_t err;
	#if OS_CRITICAL_METHOD == 3
    OS_CPU_SR cpu_sr = 0;  
	#endif
    while (1) {
        // 等待 PPM 帧就绪信号量（由中断发送）
        OSSemPend(g_ppmSem, 0, &err);

        // 注意：这里假设中断已经将解析好的通道值放在了 ppm_channels 数组中
        // 如果中断只捕获原始边沿，这里需要做解析。
        // 目前你的中断已经解析好了，所以只需复制到共享变量。
        OS_ENTER_CRITICAL();
        for (int i = 0; i < 8; i++) {
            g_ppm_channels[i] = ppm_channels[i];   // 假设中断中的数组名为 ppm_channels
        }
        g_ppm_frame_ready = 1;
        ppm_frame_ready = 0;
        OS_EXIT_CRITICAL();

        // 可选：立即触发控制任务（可以用信号量或事件标志），这里让控制任务自己周期性读取
		OSSemPost(g_motorRunSem);
	}
}

void Task_Sensor_Read(void *p_arg)
{
    (void)p_arg;
	float dt;
	float roll;float pitch;float yaw;

	uint32_t now_cycle;
	uint32_t last_cycle = DWT->CYCCNT;

	uint8_t attitude_valid = 0u;
	
    GY86_MPU6050_Data  mpu = {0};
    GY86_HMC5883L_Data hmc = {0};
    uint8_t mpu_ok,hmc_ok;

	#if OS_CRITICAL_METHOD == 3
		OS_CPU_SR cpu_sr = 0;
	#endif

    while (1) {
        //1.分别读取两个传感器，并保存返回状态
		mpu_ok = GY86_ReadMPU6050(&mpu);
		hmc_ok = GY86_ReadHMC5883L(&hmc);
		

		g_mpu_read_status = mpu_ok;
		g_hmc_read_status = hmc_ok;
		
		attitude_valid = 0u;
		if ((mpu_ok == I2C_OK) && (g_gyro_cal_ok != 0u)) {
			now_cycle = DWT->CYCCNT;
	
			dt = (float)((uint32_t)(now_cycle - last_cycle)) / (float)SystemCoreClock;

			last_cycle = now_cycle;

			/* I2C超时或第一次运行时避免异常dt */
			if ((dt < 0.002f) || (dt > 0.05f)) {
				dt = 0.01f;
			}

			if (hmc_ok == I2C_OK) {
				// 磁力计正常，使用九轴Madgwick
				MadgwickAHRSupdate(mpu.gx_radps,mpu.gy_radps,mpu.gz_radps,mpu.ax_mps2,mpu.ay_mps2,mpu.az_mps2,hmc.hx_g,hmc.hy_g,hmc.hz_g,dt);
			} else {
				// 磁力计异常，使用六轴Madgwick
				MadgwickAHRSupdateIMU(mpu.gx_radps,mpu.gy_radps,mpu.gz_radps,mpu.ax_mps2,mpu.ay_mps2,mpu.az_mps2,dt);
			}
			
			AttitudeGetEuler(&roll, &pitch, &yaw);
			if (isfinite(q0) && isfinite(q1) && isfinite(q2) && isfinite(q3) && isfinite(roll) && isfinite(pitch) && isfinite(yaw)) {
				attitude_valid = 1u;
			} else {
				q0 = 1.0f;
				q1 = 0.0f;
				q2 = 0.0f;
				q3 = 0.0f;
				attitude_valid = 0u;
			}
		}
        OS_ENTER_CRITICAL();

		//2.根据读取状态改变全局传感器变量
        /* MPU读取成功，才更新MPU数据 */
        if (mpu_ok == I2C_OK) {
            g_sensor.mpu = mpu;
        }
        /* HMC读取成功，才更新磁力计数据 */
        if (hmc_ok == I2C_OK) {
            g_sensor.hmc = hmc;
        }
		/*姿态解算成功，更新姿态解算结果*/
		g_sensor.attitude.valid = attitude_valid;
		if (attitude_valid != 0u) {
			g_sensor.attitude.q0 = q0;
			g_sensor.attitude.q1 = q1;
			g_sensor.attitude.q2 = q2;
			g_sensor.attitude.q3 = q3;
			g_sensor.attitude.roll_rad  = roll;
			g_sensor.attitude.pitch_rad = pitch;
			g_sensor.attitude.yaw_rad   = yaw;
		}
        OS_EXIT_CRITICAL();
        OSTimeDlyHMSM(0, 0, 0, 10);//10ms周期，提高响应速度
    }

}

void Task_Motor_Control(void *p_arg)
{
    (void)p_arg;
	uint8_t err;
    uint16_t channels[8];
    uint8_t frame_ready;
	#if OS_CRITICAL_METHOD == 3
    OS_CPU_SR cpu_sr = 0;   // 添加这一行
	#endif
	
    while (1) {
		//等待 PPM 通知才运行
		OSSemPend(g_motorRunSem, OS_TICKS_PER_SEC / 10u, &err);

		/* 100ms没有收到新的PPM帧，立即停止全部电机 */
		if (err != OS_ERR_NONE) {
			Motor_SetPulse(1000u);

			OS_ENTER_CRITICAL();
			g_ppm_frame_ready = 0u;
			OS_EXIT_CRITICAL();

			continue;
		}
        // 读取最新的 PPM 通道值和传感器数据
        OS_ENTER_CRITICAL();
        for (int i = 0; i < 8; i++) {
			channels[i] = g_ppm_channels[i];
		}
        frame_ready = g_ppm_frame_ready;
		g_ppm_frame_ready = 0u;
        OS_EXIT_CRITICAL();

        if (frame_ready!=0u) {
            Quadcopter_Mix(channels);
        } else {
            // 无信号，停止电机
            Motor_SetPulse(1000);
        }
    }
}

#define RAD_TO_DEG 57.2957795f
void Task_Bluetooth_TX(void *p_arg)
{
    (void)p_arg;

    float accel[3];
    float gyro[3];
    int16_t mag[3];

    uint8_t mpu_valid,mag_valid;
	float roll_deg,pitch_deg,yaw_deg;
	uint8_t attitude_valid;

#if OS_CRITICAL_METHOD == 3
    OS_CPU_SR cpu_sr = 0;
#endif

    while (1) {
        // 50ms发送一次，即20Hz
        OSTimeDlyHMSM(0, 0, 0, 50);

        OS_ENTER_CRITICAL();

        // 加速度，单位m/s²
        accel[0] = g_sensor.mpu.ax_mps2;accel[1] = g_sensor.mpu.ay_mps2;accel[2] = g_sensor.mpu.az_mps2;
			// 加速度计校准期间发送原始计数
//		accel[0] = (float)g_sensor.mpu.ax / 100.0f;accel[1] = (float)g_sensor.mpu.ay / 100.0f;accel[2] = (float)g_sensor.mpu.az / 100.0f;
        // 角速度，单位rad/s
        gyro[0] = g_sensor.mpu.gx_radps;gyro[1] = g_sensor.mpu.gy_radps;gyro[2] = g_sensor.mpu.gz_radps;

//        // 匿名上位机使用HMC5883L原始计数
//        mag[0] = g_sensor.hmc.hx;
//        mag[1] = g_sensor.hmc.hy;
//        mag[2] = g_sensor.hmc.hz;
		// 发送校准后的等效原始计数
		mag[0] = (int16_t)(g_sensor.hmc.hx_g * 1090.0f);
		mag[1] = (int16_t)(g_sensor.hmc.hy_g * 1090.0f);
		mag[2] = (int16_t)(g_sensor.hmc.hz_g * 1090.0f);
        // 保存本次传感器读取状态
        mpu_valid =(g_mpu_read_status == I2C_OK) ? 1u : 0u;
        mag_valid =(g_hmc_read_status == I2C_OK) ? 1u : 0u;
		
		//保存换算后的欧拉角
		roll_deg  = g_sensor.attitude.roll_rad  * RAD_TO_DEG;
		pitch_deg = g_sensor.attitude.pitch_rad * RAD_TO_DEG;
		yaw_deg   = g_sensor.attitude.yaw_rad   * RAD_TO_DEG;

		attitude_valid = g_sensor.attitude.valid;
        OS_EXIT_CRITICAL();

        Bluetooth_SendData(accel,gyro,mag,mpu_valid,mag_valid);
		Bluetooth_SendAttitude(roll_deg,pitch_deg,yaw_deg,attitude_valid);
    }
}

//对应HC蓝牙助手
//void Task_Bluetooth_TX(void *p_arg)
//{
//    (void)p_arg;
//    float accel[3], gyro[3], mag[3], ms[3];
//	#if OS_CRITICAL_METHOD == 3
//    OS_CPU_SR cpu_sr = 0;   // 添加这一行
//	#endif
//	
//    while (1) {
//        OSTimeDlyHMSM(0, 0, 0, 50);   // 50ms 发送一次

//        OS_ENTER_CRITICAL();
//        accel[0] = g_sensor.mpu.ax_mps2; accel[1] = g_sensor.mpu.ay_mps2; accel[2] = g_sensor.mpu.az_mps2;
//        gyro[0]  = g_sensor.mpu.gx_radps; gyro[1] = g_sensor.mpu.gy_radps; gyro[2] = g_sensor.mpu.gz_radps;
//        mag[0]   = g_sensor.hmc.hx_g; mag[1] = g_sensor.hmc.hy_g; mag[2] = g_sensor.hmc.hz_g;
//        OS_EXIT_CRITICAL();

//        Bluetooth_SendData(accel, gyro, mag);
//    }
//}
