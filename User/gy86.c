#include "gy86.h"

///* 全局变量 */
//MS5611_CalibData ms5611_calib;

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
//  X轴陀螺仪时钟源,  加速度计量程±2g  ,陀螺仪量程±250°/s,  低通滤波器（260Hz）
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
	// 采样率分频：1kHz采样率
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
    if (I2C_ReadBytes(I2C1, HMC5883L_ADDR,0x0A, 3, id) != I2C_OK) {
        return 0u;
    }

    if ((id[0] != 0x48u) || (id[1] != 0x34u) || (id[2] != 0x33u)) {
        return 0u;
    }
	
    // 配置寄存器A：平均值4，15Hz输出速率 
    if (I2C_WriteByte(I2C1, HMC5883L_ADDR, 0x00, 0x50) != I2C_OK) return 0;
    
    // 配置寄存器B：改为±1.3G量程 
    if (I2C_WriteByte(I2C1, HMC5883L_ADDR, 0x01, 0x20) != I2C_OK) return 0;
    
    // 配置工作模式：连续测量 (0x00)
    if (I2C_WriteByte(I2C1, HMC5883L_ADDR, 0x02, 0x00) != I2C_OK) return 0;
    
    Delay_ms(10);  // 等待配置生效
    
    return 1;  // 初始化成功
}


//// MS5611专用写命令函数
//uint8_t MS5611_WriteCommand(uint8_t command) {
//    uint32_t timeout;
//    
//    I2C_GenerateSTART(I2C1, ENABLE);
//    timeout = 100000;
//    while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_MODE_SELECT) != SUCCESS) {
//        if(timeout-- == 0) return 0;
//    }
//    
//    I2C_Send7bitAddress(I2C1, MS5611_ADDR << 1, I2C_Direction_Transmitter);
//    timeout = 100000;
//    while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED) != SUCCESS) {
//        if(timeout-- == 0) return 0;
//    }
//    
//    I2C_SendData(I2C1, command);
//    timeout = 100000;
//    while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_TRANSMITTED) != SUCCESS) {
//        if(timeout-- == 0) return 0;
//    }
//    
//    I2C_GenerateSTOP(I2C1, ENABLE);
//    return 1;
//}


//// MS5611专用读取2字节数据函数（用于PROM读取）
//uint8_t MS5611_ReadWord(uint16_t* value) {
//    uint8_t buf[2];
//    uint32_t timeout;
//    
//    // 发送读取命令后立即读取数据（不需要发送0x00）
//    I2C_GenerateSTART(I2C1, ENABLE);
//    timeout = 100000;
//    while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_MODE_SELECT) != SUCCESS) {
//        if(timeout-- == 0) return 0;
//    }
//    
//    I2C_Send7bitAddress(I2C1, MS5611_ADDR << 1, I2C_Direction_Receiver);
//    timeout = 100000;
//    while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED) != SUCCESS) {
//        if(timeout-- == 0) return 0;
//    }
//    
//    // 读取2个字节数据
//    for(uint8_t i = 0; i < 2; i++) {
//        timeout = 100000;
//        while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_RECEIVED) != SUCCESS) {
//            if(timeout-- == 0) return 0;
//        }
//        buf[i] = I2C_ReceiveData(I2C1);
//    }
//    
//    I2C_GenerateSTOP(I2C1, ENABLE);
//    
//    // 组合16位数据
//    *value = ((uint16_t)buf[0] << 8) | (uint16_t)buf[1];
//    return 1;
//}

//// 读取PROM中的校准系数（C1~C6）
//uint8_t MS5611_ReadPROM(void) {
//    uint16_t prom_value;
//    
//    // 1. 复位MS5611
//    if (!MS5611_WriteCommand(0x1E))  return 0;

//    Delay_ms(10);
//    
//    
//    // 2. 读取PROM校准数据
//    // 读取C1 - 命令0xA2
//    if (!MS5611_WriteCommand(0xA2)) return 0;
//    Delay_ms(1);
//    if (!MS5611_ReadWord(&prom_value)) return 0;
//    ms5611_calib.C1 = prom_value;
//    
//    // 读取C2 - 命令0xA4
//    if (!MS5611_WriteCommand(0xA4)) return 0;
//    Delay_ms(1);
//    if (!MS5611_ReadWord(&prom_value)) return 0;
//    ms5611_calib.C2 = prom_value;
//    
//    // 读取C3 - 命令0xA6
//    if (!MS5611_WriteCommand(0xA6)) return 0;

//    Delay_ms(1);
//    if (!MS5611_ReadWord(&prom_value))  return 0;
//    ms5611_calib.C3 = prom_value;
//    
//    // 读取C4 - 命令0xA8
//    if (!MS5611_WriteCommand(0xA8))  return 0;
//    Delay_ms(1);
//    if (!MS5611_ReadWord(&prom_value)) return 0;

//    ms5611_calib.C4 = prom_value;
//    
//    // 读取C5 - 命令0xAA
//    if (!MS5611_WriteCommand(0xAA)) return 0;

//    Delay_ms(1);
//    if (!MS5611_ReadWord(&prom_value))  return 0;
//    ms5611_calib.C5 = prom_value;
//    
//    // 读取C6 - 命令0xAC
//    if (!MS5611_WriteCommand(0xAC)) return 0;

//    Delay_ms(1);
//    if (!MS5611_ReadWord(&prom_value))  return 0;

//    ms5611_calib.C6 = prom_value;
//    
//   
//    return 1;
//}

//
//GY-86初始化
//
uint8_t GY86_Init(void){
	I2C1_Init();
	if(MPU6050_Init() == 0) return 0;
	if(HMC5883L_Init() == 0) return 0;
	//if(MS5611_ReadPROM() == 0) return 0;
	return 1;
}


/**
 * @brief  读取MPU6050数据（含量程转换：加速度→g，陀螺仪→°/s）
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
    // 加速度计量程：±8g，量化系数=4096.0f * 9.80665f
    data->ax_g = data->ax / 4096.0f * 9.80665f;
    data->ay_g = data->ay / 4096.0f * 9.80665f;
    data->az_g = data->az / 4096.0f * 9.80665f;
    
    // 陀螺仪量程：±2000°/s，量化系数=16.4f * 0.0174533f
    data->gx_dps = data->gx / 16.4f * 0.0174533f;
    data->gy_dps = data->gy / 16.4f * 0.0174533f;
    data->gz_dps = data->gz / 16.4f * 0.0174533f;
    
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

    if (data == 0) {
        return I2C_ERROR;
    }
	 // 1. 读原始数据：从0x03寄存器开始读6字节
    if (I2C_ReadBytes(I2C1, HMC5883L_ADDR,
                      0x03, 6, buf) != I2C_OK) {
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

    // 4. 转换为高斯
    sample.hx_g = sample.hx / 1090.0f;
    sample.hy_g = sample.hy / 1090.0f;
    sample.hz_g = sample.hz / 1090.0f;

    *data = sample;

    return I2C_OK;
}

/**
 * @brief  读取MS5561数据（含补偿计算：原始值→温度℃、气压hPa、海拔m）
 * @param  data: 存储MS5561数据的结构体指针
 * @retval I2C_OK/I2C_ERROR
 */

// MS5611专用读取ADC结果函数
//uint8_t MS5611_ReadADC(uint32_t* value) {
//    uint8_t buf[3];
//    uint32_t timeout;
//    
//    // 发送读取命令（0x00）
//    I2C_GenerateSTART(I2C1, ENABLE);
//    timeout = 100000;
//    while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_MODE_SELECT) != SUCCESS) {
//        if(timeout-- == 0) return 0;
//    }
//    
//    I2C_Send7bitAddress(I2C1, MS5611_ADDR << 1, I2C_Direction_Transmitter);
//    timeout = 100000;
//    while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED) != SUCCESS) {
//        if(timeout-- == 0) return 0;
//    }
//    
//    I2C_SendData(I2C1, 0x00);  // 读取ADC结果的命令
//    timeout = 100000;
//    while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_TRANSMITTED) != SUCCESS) {
//        if(timeout-- == 0) return 0;
//    }
//    
//    // 重新启动I2C进行读取
//    I2C_GenerateSTART(I2C1, ENABLE);
//    timeout = 100000;
//    while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_MODE_SELECT) != SUCCESS) {
//        if(timeout-- == 0) return 0;
//    }
//    
//    I2C_Send7bitAddress(I2C1, MS5611_ADDR << 1, I2C_Direction_Receiver);
//    timeout = 100000;
//    while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED) != SUCCESS) {
//        if(timeout-- == 0) return 0;
//    }
//    
//    // 读取3个字节数据
//    for(uint8_t i = 0; i < 3; i++) {
//        timeout = 100000;
//        while(I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_RECEIVED) != SUCCESS) {
//            if(timeout-- == 0) return 0;
//        }
//        buf[i] = I2C_ReceiveData(I2C1);
//    }
//    
//    I2C_GenerateSTOP(I2C1, ENABLE);
//    
//    // 组合24位数据
//    *value = ((uint32_t)buf[0] << 16) | ((uint32_t)buf[1] << 8) | (uint32_t)buf[2];
//    return 1;
//}


//uint8_t GY86_ReadMS5611(GY86_MS5611_Data* data) {
//    uint32_t D1 = 0;  // 气压原始值
//    uint32_t D2 = 0;  // 温度原始值
//    int32_t dT, TEMP; // 温度差、实际温度（0.01℃单位）
//    int64_t OFF, SENS;// 偏移量、灵敏度
//    int32_t P;        // 实际气压（0.01hPa单位）
//    
//	
//     // 1. 启动压力转换（高精度模式）
//    if (!MS5611_WriteCommand(0x48))  return I2C_ERROR;
//     Delay_ms(10);  // 等待转换完成
//    
//    // 2. 读取压力原始值
//    if (!MS5611_ReadADC(&D1)) return I2C_ERROR;
//    
//    // 3. 启动温度转换（高精度模式）
//    if (!MS5611_WriteCommand(0x58)) return I2C_ERROR;
//    Delay_ms(10);  // 等待转换完成
//    
//    // 4. 读取温度原始值
//    if (!MS5611_ReadADC(&D2)) return I2C_ERROR;

//    
//    // 5. 补偿计算（保持您原有的计算逻辑）
//    dT = D2 - ((uint32_t)ms5611_calib.C5 << 8);
//    TEMP = 2000 + ((int64_t)dT * ms5611_calib.C6) / 8388608LL;

//    OFF = ((int64_t)ms5611_calib.C2 << 16) + ((int64_t)ms5611_calib.C4 * dT) / 128;
//    SENS = ((int64_t)ms5611_calib.C1 << 15) + ((int64_t)ms5611_calib.C3 * dT) / 256;

//    // 第二阶温度补偿
//    int32_t T2 = 0;
//    int64_t OFF2 = 0, SENS2 = 0;
//    
//    if (TEMP < 2000) {
//        T2 = ((int64_t)dT * dT) >> 31;
//        OFF2 = (5 * ((int64_t)(TEMP - 2000) * (TEMP - 2000))) / 2;
//        SENS2 = OFF2 / 2;
//        
//        if (TEMP < -1500) {
//            int32_t temp_offset = TEMP + 1500;
//            OFF2 += 7 * temp_offset * temp_offset;
//            SENS2 += (11 * temp_offset * temp_offset) / 2;
//        }
//    }
//    
//    TEMP -= T2;
//    OFF -= OFF2;
//    SENS -= SENS2;

//    // 计算最终气压
//    P = ((D1 * SENS) / 2097152LL - OFF) / 32768;

//    // 单位转换
//    data->temp = TEMP / 100.0f;
//    data->press = P / 100.0f;
//	data->alt = 42.330f;
//    //data->alt = 44330.0f * (1.0f - powf(data->press / 1013.25f, 1.0f / 5.255f));


//    return I2C_OK;
//}
