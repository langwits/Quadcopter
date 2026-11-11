#ifndef __I2C_H
#define __I2C_H

#include "stm32f4xx.h"  // 依赖STM32核心库（提供I2C/GPIO寄存器定义）
#include "stm32f4xx_conf.h"
//#include "systick.h"    // 依赖延时库（等待时防卡死）

// 错误码定义：外部调用时可判断操作结果
#define I2C_OK     0  // 操作成功
#define I2C_ERROR  1  // 操作失败（超时或无应答）

/**
 * @brief  初始化I2C1（用于GY-86，PB8=SCL，PB9=SDA）
 * @param  无
 * @retval 无
 */
void I2C1_Init(void);

/**
 * @brief  I2C写一个字节到从机寄存器
 * @param  I2Cx: I2C外设（如I2C1）
 * @param  slaveAddr: 从机地址（7位，如MPU6050的0x68）
 * @param  regAddr: 从机寄存器地址（如MPU6050的0x6B）
 * @param  data: 要写入的数据
 * @retval I2C_OK/I2C_ERROR
 */
uint8_t I2C_WriteByte(I2C_TypeDef* I2Cx, uint8_t slaveAddr, uint8_t regAddr, uint8_t data);

/**
 * @brief  I2C从从机寄存器读一个字节
 * @param  I2Cx: I2C外设（如I2C1）
 * @param  slaveAddr: 从机地址（7位）
 * @param  regAddr: 从机寄存器地址
 * @param  data: 存储读取数据的指针（外部需提前定义变量）
 * @retval I2C_OK/I2C_ERROR
 */
uint8_t I2C_ReadByte(I2C_TypeDef* I2Cx, uint8_t slaveAddr, uint8_t regAddr, uint8_t* data);

/**
 * @brief  I2C从从机寄存器连续读多个字节
 * @param  I2Cx: I2C外设（如I2C1）
 * @param  slaveAddr: 从机地址（7位）
 * @param  regAddr: 从机寄存器地址（读取起始地址）
 * @param  len: 要读取的字节数
 * @param  buf: 存储读取数据的缓冲区（外部需提前定义数组）
 * @retval I2C_OK/I2C_ERROR
 */
uint8_t I2C_ReadBytes(I2C_TypeDef* I2Cx, uint8_t slaveAddr, uint8_t regAddr, uint8_t len, uint8_t* buf);

#endif  // __I2C_H
