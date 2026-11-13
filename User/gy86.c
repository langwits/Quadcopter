#include "gy86.h"

#define GYRO_CAL_NUM 200u
#define GYRO_CAL_RETRY 500u

volatile uint8_t g_mpu_init_ok = 0u;
volatile uint8_t g_hmc_init_ok = 0u;

//// 加速度计零偏，单位为原始计数
//static const float s_acc_bias[3] = {
//    0.0f,
//    0.0f,
//    0.0f
//};

//// 加速度计每g对应的原始计数
//static const float s_acc_scale[3] = {
//    4096.0f,
//    4096.0f,
//    4096.0f
//};

//// 加速度计零偏，单位为原始计数
//static const float s_acc_bias[3] = {
//    -13.045f,
//    12.756f,
//    14.060f
//};

//// 加速度计每g对应的原始计数
//static const float s_acc_scale[3] = {
//    4084.751f,
//    4053.564f,
//    4091.171f
//};

// 加速度计零偏，单位为原始计数
static const float s_acc_bias[3] = {
    3.646875f,
    0.575000f,
    40.912500f
};

// 加速度计每g对应的原始计数
static const float s_acc_scale[3] = {
    4090.071875f,
    4066.618750f,
    4092.087500f
};

//// 磁力计硬铁零偏，单位为原始计数
//static const float s_mag_bias[3] = {
//    0.0f,
//    0.0f,
//    0.0f
//};

//// 磁力计软铁校准矩阵
//static const float s_mag_mat[3][3] = {
//    {1.0f, 0.0f, 0.0f},
//    {0.0f, 1.0f, 0.0f},
//    {0.0f, 0.0f, 1.0f}
//};
// 磁力计椭球校准参数（由工具自动生成）
//// 应用方式: calibrated = s_mag_mat * (raw - s_mag_bias)
//static const float s_mag_bias[3] = {
//    -118.6541250f,
//    -45.2862966f,
//    -10.4721009f
//};

//static const float s_mag_mat[3][3] = {
//    {0.9512561f, -0.0026886f, 0.0062426f},
//    {-0.0026886f, 0.9598820f, 0.0039115f},
//    {0.0062426f, 0.0039115f, 1.0952438f}
//};
// 磁力计椭球校准参数（由工具自动生成）
// 应用方式: calibrated = s_mag_mat * (raw - s_mag_bias)
static const float s_mag_bias[3] = {
    -260.1195183f,
    -33.3416185f,
    132.7649294f
};

static const float s_mag_mat[3][3] = {
    {0.9537764f, -0.0027716f, -0.0010858f},
    {-0.0027716f, 0.9625955f, -0.0012430f},
    {-0.0010858f, -0.0012430f, 1.0892169f}
};

static float s_gyro_bias[3] = {0.0f,0.0f,0.0f};
volatile uint8_t g_gyro_cal_ok = 0u;

/**
  * @brief  毫秒级延迟函数（不使用中断）
  */
void Delay_ms(uint32_t ms)
{
    // 使用循环等待的方式，避免使用中断
    for(uint32_t i = 0; i < ms; i++)
    {
        // 大约1ms的循环
        for(volatile uint32_t j = 0; j < (84000000 / 1000 / 10); j++)
        {
            __NOP();
        }
    }
}
/*------------------------------------------------------------------------------------*/
//
//  MPU6050初始化
//  X轴陀螺仪时钟源,  加速度计量程±8g  ,陀螺仪量程±2000°/s,  低通滤波器（42Hz）
//
uint8_t MPU6050_Init(void){
	 uint8_t id;
    // 读取WHO_AM_I寄存器验证通信
    if (I2C_ReadByte(I2C1, MPU6050_ADDR, 0x75, &id) != I2C_OK) {return 0u;}
    if (id != 0x68) return 0;  // 通信失败
    
    // 唤醒MPU6050（关闭休眠），时钟源选择X轴陀螺仪
    if(I2C_WriteByte(I2C1, MPU6050_ADDR, 0x6B, 0x01) !=I2C_OK) return 0;
    // 配置加速度计量程±8g
    if(I2C_WriteByte(I2C1, MPU6050_ADDR, 0x1C, 0x10) !=I2C_OK) return 0;
    // 配置陀螺仪量程±2000°/s
    if(I2C_WriteByte(I2C1, MPU6050_ADDR, 0x1B, 0x18) !=I2C_OK) return 0;
    // 配置低通滤波器（42Hz）
    if(I2C_WriteByte(I2C1, MPU6050_ADDR, 0x1A, 0x03) !=I2C_OK) return 0;
	// 采样率分频：1kHz / (1 + 7) = 125Hz
    if (I2C_WriteByte(I2C1, MPU6050_ADDR, 0x19, 0x07) != I2C_OK) return 0; // 8分频
	// 关键：设置BYPASS模式，让外部设备可以直接访问
    if (I2C_WriteByte(I2C1, 0x68, 0x37, 0x02) != I2C_OK) return 0;
    // 禁用I2C主模式
    if (I2C_WriteByte(I2C1, 0x68, 0x6A, 0x00) != I2C_OK) return 0;
    
    return 1;  // 初始化成功
}

//
//   HMC5883L初始化
//   寄存器A：8次采样，15Hz输出速率,    寄存器B：±1.3G量程 ,   工作模式：连续测量
//
uint8_t HMC5883L_Init(void){
	uint8_t id[3];
	/* 验证HMC5883L身份：H、4、3 */
    if (I2C_ReadBytes(I2C1, HMC5883L_ADDR,0x0A, 3, id) != I2C_OK) {return 0u;}
    if ((id[0] != 0x48u) || (id[1] != 0x34u) || (id[2] != 0x33u)) {return 0u;}
	
    // 配置寄存器A：平均值4，75Hz输出速率 
    if (I2C_WriteByte(I2C1, HMC5883L_ADDR, 0x00, 0x58) != I2C_OK) return 0;
    
    // 配置寄存器B：改为±1.3G量程 
    if (I2C_WriteByte(I2C1, HMC5883L_ADDR, 0x01, 0x20) != I2C_OK) return 0;
    
    // 配置工作模式：连续测量 (0x00)
    if (I2C_WriteByte(I2C1, HMC5883L_ADDR, 0x02, 0x00) != I2C_OK) return 0;
    
    Delay_ms(10);  // 等待配置生效
    
    return 1;  // 初始化成功
}

//
//GY-86初始化
//
uint8_t GY86_Init(void){
	I2C1_Init();
	g_mpu_init_ok = MPU6050_Init();
    g_hmc_init_ok = HMC5883L_Init();

    return ((g_mpu_init_ok != 0u) && (g_hmc_init_ok != 0u)) ? 1u : 0u;
}


/**
 * @brief  读取MPU6050数据（含量程转换：转换为加速度m/s²和角速度rad/s
 * @param  data: 存储MPU6050数据的结构体指针
 * @retval I2C_OK/I2C_ERROR
 */
uint8_t GY86_ReadMPU6050(GY86_MPU6050_Data* data) {
    uint8_t buf[14];  // MPU6050数据寄存器共14字节（加速度6字节+温度2字节+陀螺仪6字节）
    
    // 1. 读原始数据：从0x3B寄存器开始读14字节
    if (I2C_ReadBytes(I2C1, MPU6050_ADDR, 0x3B, 14, buf) != I2C_OK) {
        return I2C_ERROR;
    }
    
    // 2. 拼接原始数据（高8位<<8 | 低8位，16位有符号整数）
	data->ax = (int16_t)(((uint16_t)buf[0]  << 8) | buf[1]);
	data->ay = (int16_t)(((uint16_t)buf[2]  << 8) | buf[3]);
	data->az = (int16_t)(((uint16_t)buf[4]  << 8) | buf[5]);

	data->gx = (int16_t)(((uint16_t)buf[8]  << 8) | buf[9]);
	data->gy = (int16_t)(((uint16_t)buf[10] << 8) | buf[11]);
	data->gz = (int16_t)(((uint16_t)buf[12] << 8) | buf[13]);
    // 3. 量程转换：将原始值转为物理量
    // 加速度计量程：±8g，量化系数=4096.0f（默认）<校准会替换成具体测量到比例因子> * LOCAL_GRAVITY_MPS2
    data->ax_mps2 = ((float)data->ax - s_acc_bias[0]) * LOCAL_GRAVITY_MPS2 / s_acc_scale[0];
	data->ay_mps2 = ((float)data->ay - s_acc_bias[1]) * LOCAL_GRAVITY_MPS2 / s_acc_scale[1];
	data->az_mps2 = ((float)data->az - s_acc_bias[2]) * LOCAL_GRAVITY_MPS2 / s_acc_scale[2];
		
    // 陀螺仪量程：±2000°/s，量化系数=16.4（默认） * DEG_TO_RAD
    // 校准完成后减去开机零偏
	if (g_gyro_cal_ok == 1u) {
		data->gx_radps = ((float)data->gx - s_gyro_bias[0]) / MPU6050_GYRO_COUNTS_PER_DPS * DEG_TO_RAD;
		data->gy_radps = ((float)data->gy - s_gyro_bias[1]) / MPU6050_GYRO_COUNTS_PER_DPS * DEG_TO_RAD;
		data->gz_radps = ((float)data->gz - s_gyro_bias[2]) / MPU6050_GYRO_COUNTS_PER_DPS * DEG_TO_RAD;
	} else {
		data->gx_radps = (float)data->gx / MPU6050_GYRO_COUNTS_PER_DPS * DEG_TO_RAD;
		data->gy_radps = (float)data->gy / MPU6050_GYRO_COUNTS_PER_DPS * DEG_TO_RAD;
		data->gz_radps = (float)data->gz / MPU6050_GYRO_COUNTS_PER_DPS * DEG_TO_RAD;
	}
    
    return I2C_OK;
}

/**
 * @brief  读取HMC5883L数据（含量程转换：磁场→高斯G）
 * @param  data: 存储HMC5883L数据的结构体指针
 * @retval I2C_OK/I2C_ERROR
 */

uint8_t GY86_ReadHMC5883L(GY86_HMC5883L_Data *data)
{
    uint8_t buf[6];
    GY86_HMC5883L_Data sample;
	float mag_raw[3],mag_cal[3];
	uint8_t i, j;
	
    if (data == 0) {
		return I2C_ERROR;
	}
	 // 1. 读原始数据：从0x03寄存器开始读6字节
    if (I2C_ReadBytes(I2C1, HMC5883L_ADDR,0x03, 6, buf) != I2C_OK) {
        return I2C_ERROR;
    }

    // 2. 拼接原始数据（注意顺序：X, Z, Y）
    sample.hx = (int16_t)(((uint16_t)buf[0] << 8) | buf[1]);
    sample.hz = (int16_t)(((uint16_t)buf[2] << 8) | buf[3]);
    sample.hy = (int16_t)(((uint16_t)buf[4] << 8) | buf[5]);

	//3.溢出检查
    //4096表示ADC溢出
    if ((sample.hx == -4096) ||
        (sample.hy == -4096) ||
        (sample.hz == -4096)) {
        return I2C_ERROR;
    }
	// 检查数据是否在合理范围内
    if ((sample.hx < -2048) || (sample.hx > 2047) ||
        (sample.hy < -2048) || (sample.hy > 2047) ||
        (sample.hz < -2048) || (sample.hz > 2047)) {
        return I2C_ERROR;
    }

    //4.磁力计校准
    // 减去磁力计硬铁零偏
	mag_raw[0] = (float)sample.hx - s_mag_bias[0];
	mag_raw[1] = (float)sample.hy - s_mag_bias[1];
	mag_raw[2] = (float)sample.hz - s_mag_bias[2];

	// 应用磁力计软铁校准矩阵
	for (i = 0u; i < 3u; i++) {
		mag_cal[i] = 0.0f;
		for (j = 0u; j < 3u; j++) {
			mag_cal[i] += s_mag_mat[i][j] * mag_raw[j];
		}
	}

	// 5. 转换为高斯
	sample.hx_g = mag_cal[0] / 1090.0f;
	sample.hy_g = mag_cal[1] / 1090.0f;
	sample.hz_g = mag_cal[2] / 1090.0f;

    *data = sample;

    return I2C_OK;
}

/**
 * @brief  陀螺仪校准，测量零偏
 * @param  void
 * @retval 0/1 陀螺仪校准状态
 */
uint8_t GY86_CalGyro(void)
{
    GY86_MPU6050_Data data;
    int64_t sum[3] = {0, 0, 0};
    uint16_t num = 0u;
    uint16_t retry = 0u;

    g_gyro_cal_ok = 0u;

    s_gyro_bias[0] = 0.0f;
	s_gyro_bias[1] = 0.0f;
    s_gyro_bias[2] = 0.0f;

    // 等待MPU6050启动和温度初步稳定
    Delay_ms(500);

    // 开发板必须保持静止
    while ((num < GYRO_CAL_NUM) && (retry < GYRO_CAL_RETRY)) {
        if (GY86_ReadMPU6050(&data) == I2C_OK) {
            sum[0] += data.gx;
            sum[1] += data.gy;
            sum[2] += data.gz;
            num++;
        }

        retry++;
		
        // MPU6050当前输出速率为125Hz
        Delay_ms(10);
    }

    if (num < GYRO_CAL_NUM) {
        return 0u;
    }

    // 求三个轴的平均零偏
    s_gyro_bias[0] = (float)sum[0] / (float)num;
    s_gyro_bias[1] = (float)sum[1] / (float)num;
    s_gyro_bias[2] = (float)sum[2] / (float)num;

    g_gyro_cal_ok = 1u;

    return 1u;
}
