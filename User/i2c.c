#include "i2c.h"
// 静态全局变量：超时计数器（防卡死，仅当前文件可见）
static uint32_t i2c_timeout = 0;

/**
 * @brief  初始化I2C1（PB8=SCL，PB9=SDA）
 * @param  无
 * @retval 无
 */
void I2C1_Init(void) {
    GPIO_InitTypeDef GPIO_InitStruct;
    I2C_InitTypeDef I2C_InitStruct;
    
	/* 清除上一次失败事务留下的BUSY、ACK和错误状态 */
    I2C_Cmd(I2C1, DISABLE);
    I2C_DeInit(I2C1);

    RCC_APB1PeriphResetCmd(RCC_APB1Periph_I2C1, ENABLE);
    RCC_APB1PeriphResetCmd(RCC_APB1Periph_I2C1, DISABLE);
	
    // 1. 使能GPIO和I2C时钟（I2C1挂载APB1，GPIOB挂载AHB1）
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_I2C1, ENABLE);
    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOB, ENABLE);
    
    // 2. 配置PB8（SCL）和PB9（SDA）为复用开漏模式（I2C必需）
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_8 | GPIO_Pin_9;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF;        // 复用功能
    GPIO_InitStruct.GPIO_OType = GPIO_OType_OD;      // 开漏输出（支持线与）
    GPIO_InitStruct.GPIO_PuPd = GPIO_PuPd_UP;        // 上拉电阻（避免总线浮空）
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;   // 高速模式
    GPIO_Init(GPIOB, &GPIO_InitStruct);
    
    // 3. 将PB8/PB9复用为I2C1功能（AF4对应I2C1）
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource8, GPIO_AF_I2C1);  // PB8 → I2C1_SCL
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource9, GPIO_AF_I2C1);  // PB9 → I2C1_SDA
    
    // 4. 配置I2C1参数（100kHz标准模式）
    I2C_InitStruct.I2C_Mode = I2C_Mode_I2C;                    // I2C模式
    I2C_InitStruct.I2C_DutyCycle = I2C_DutyCycle_2;            // 占空比2（标准模式）
    I2C_InitStruct.I2C_OwnAddress1 = 0x00;                     // 主机无需设置自身地址
    I2C_InitStruct.I2C_Ack = I2C_Ack_Enable;                   // 使能应答（多字节读取必需）
    I2C_InitStruct.I2C_AcknowledgedAddress = I2C_AcknowledgedAddress_7bit;  // 7位地址
    I2C_InitStruct.I2C_ClockSpeed = 100000;                    // 100kHz时钟频率
    I2C_Init(I2C1, &I2C_InitStruct);
    
    // 5. 使能I2C1外设
    I2C_Cmd(I2C1, ENABLE);
}

/**
 * @brief  I2C写一个字节到从机寄存器
 * @param  I2Cx: I2C外设，slaveAddr: 从机地址，regAddr: 寄存器地址，data: 写入数据
 * @retval I2C_OK/I2C_ERROR
 */
uint8_t I2C_WriteByte(I2C_TypeDef* I2Cx, uint8_t slaveAddr, uint8_t regAddr, uint8_t data) {
    // 1. 等待I2C总线空闲（超时防卡死）
    i2c_timeout = 0xFFFF;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_BUSY)) {
        if (--i2c_timeout == 0) return I2C_ERROR;
    }
    
    // 2. 发送起始信号（START）
    I2C_GenerateSTART(I2Cx, ENABLE);
    i2c_timeout = 0xFFFF;
    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_MODE_SELECT)) {  // 等待起始信号完成
        if (--i2c_timeout == 0) {
            I2C_GenerateSTOP(I2Cx, ENABLE);  // 发送停止信号恢复总线
            return I2C_ERROR;
        }
    }
    
    // 3. 发送从机地址+写方向（7位地址左移1位，最低位0表示写）
    I2C_Send7bitAddress(I2Cx, slaveAddr << 1, I2C_Direction_Transmitter);
    i2c_timeout = 0xFFFF;
    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED)) {  // 等待从机应答
        if (--i2c_timeout == 0) {
            I2C_GenerateSTOP(I2Cx, ENABLE);
            return I2C_ERROR;
        }
    }
    
    // 4. 发送要写入的寄存器地址
    I2C_SendData(I2Cx, regAddr);
    i2c_timeout = 0xFFFF;
    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_BYTE_TRANSMITTED)) {  // 等待数据发送完成
        if (--i2c_timeout == 0) {
            I2C_GenerateSTOP(I2Cx, ENABLE);
            return I2C_ERROR;
        }
    }
    
    // 5. 发送要写入的数据
    I2C_SendData(I2Cx, data);
    i2c_timeout = 0xFFFF;
    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_BYTE_TRANSMITTED)) {  // 等待数据发送完成
        if (--i2c_timeout == 0) {
            I2C_GenerateSTOP(I2Cx, ENABLE);
            return I2C_ERROR;
        }
    }
    
    // 6. 发送停止信号（STOP），结束通信
    I2C_GenerateSTOP(I2Cx, ENABLE);
    return I2C_OK;
}

/**
 * @brief  I2C从从机寄存器连续读多个字节
 * @param  I2Cx: I2C外设，slaveAddr: 从机地址，regAddr: 起始寄存器地址，len: 字节数，buf: 缓冲区
 * @retval I2C_OK/I2C_ERROR
 */
uint8_t I2C_ReadBytes(I2C_TypeDef* I2Cx, uint8_t slaveAddr, uint8_t regAddr, uint8_t len, uint8_t* buf) {
    uint8_t i;

    if ((len == 0u) || (buf == 0)) {
        return I2C_ERROR;
    }
    
    // 第一阶段：发送要读取的寄存器地址（写操作）
    // 1. 等待总线空闲
    i2c_timeout = 0xFFFF;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_BUSY)) {
        if (--i2c_timeout == 0) return I2C_ERROR;
    }
    
    // 2. 发送起始信号
    I2C_GenerateSTART(I2Cx, ENABLE);
    i2c_timeout = 0xFFFF;
    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_MODE_SELECT)) {
        if (--i2c_timeout == 0) {
            I2C_GenerateSTOP(I2Cx, ENABLE);
            return I2C_ERROR;
        }
    }
    
    // 3. 发送从机地址+写方向
    I2C_Send7bitAddress(I2Cx, slaveAddr << 1, I2C_Direction_Transmitter);
    i2c_timeout = 0xFFFF;
    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED)) {
        if (--i2c_timeout == 0) {
            I2C_GenerateSTOP(I2Cx, ENABLE);
            return I2C_ERROR;
        }
    }
    
    // 4. 发送要读取的寄存器地址
    I2C_SendData(I2Cx, regAddr);
    i2c_timeout = 0xFFFF;
    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_BYTE_TRANSMITTED)) {
        if (--i2c_timeout == 0) {
            I2C_GenerateSTOP(I2Cx, ENABLE);
            return I2C_ERROR;
        }
    }
    
    // 第二阶段：读取数据（读操作，需发送重复起始信号）
    // 5. 发送重复起始信号（切换为读模式）
    I2C_GenerateSTART(I2Cx, ENABLE);
    i2c_timeout = 0xFFFF;
    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_MODE_SELECT)) {
        if (--i2c_timeout == 0) {
            I2C_GenerateSTOP(I2Cx, ENABLE);
            return I2C_ERROR;
        }
    }
    
    // 6. 发送从机地址+读方向（最低位1表示读）
    I2C_Send7bitAddress(I2Cx, slaveAddr << 1, I2C_Direction_Receiver);
    i2c_timeout = 0xFFFF;
    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED)) {
        if (--i2c_timeout == 0) {
            I2C_GenerateSTOP(I2Cx, ENABLE);
            return I2C_ERROR;
        }
    }
    
   // 7. 处理单字节读取（避免 len-1 在无符号下下溢）
    if (len == 1u) {
        I2C_AcknowledgeConfig(I2Cx, DISABLE);
        I2C_GenerateSTOP(I2Cx, ENABLE);
        i2c_timeout = 0xFFFF;
        while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_BYTE_RECEIVED)) {
            if (--i2c_timeout == 0) {
                I2C_AcknowledgeConfig(I2Cx, ENABLE);
                return I2C_ERROR;
            }
        }
        buf[0] = I2C_ReceiveData(I2Cx);
        I2C_AcknowledgeConfig(I2Cx, ENABLE);
        return I2C_OK;
    }

   // 8. 连续读取数据（前len-1个字节使能应答，最后1个字节禁止应答）
    for (i = 0; i < (uint8_t)(len - 1u); i++) {
        I2C_AcknowledgeConfig(I2Cx, ENABLE);  // 前n-1个字节：发送应答
        i2c_timeout = 0xFFFF;
        while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_BYTE_RECEIVED)) {  // 等待接收完成
            if (--i2c_timeout == 0) {
                I2C_GenerateSTOP(I2Cx, ENABLE);
                return I2C_ERROR;
            }
        }
        buf[i] = I2C_ReceiveData(I2Cx);  // 读取当前字节
    }
    
    // 9. 读取最后1个字节（禁止应答+发送停止信号）
    I2C_AcknowledgeConfig(I2Cx, DISABLE);  // 最后1个字节：不发送应答
    I2C_GenerateSTOP(I2Cx, ENABLE);        // 提前发送停止信号（避免从机等待）
    i2c_timeout = 0xFFFF;
    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_BYTE_RECEIVED)) {
        if (--i2c_timeout == 0) return I2C_ERROR;
    }
    buf[len - 1] = I2C_ReceiveData(I2Cx);  // 读取最后1个字节
    
    // 10. 恢复应答使能（避免影响后续I2C操作）
    I2C_AcknowledgeConfig(I2Cx, ENABLE);
    return I2C_OK;
}

/**
 * @brief  I2C从从机寄存器读一个字节（基于ReadBytes封装）
 * @param  I2Cx: I2C外设，slaveAddr: 从机地址，regAddr: 寄存器地址，data: 存储数据的指针
 * @retval I2C_OK/I2C_ERROR
 */
uint8_t I2C_ReadByte(I2C_TypeDef* I2Cx, uint8_t slaveAddr, uint8_t regAddr, uint8_t* data) {
    return I2C_ReadBytes(I2Cx, slaveAddr, regAddr, 1, data);  // 调用多字节读取，长度设为1
}
