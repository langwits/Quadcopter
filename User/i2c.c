#include "i2c.h"

#define I2C_TIMEOUT_COUNT 200000u
#define I2C_RECOVERY_DELAY 200u

/**
 * @brief  初始化I2C1（PB8=SCL，PB9=SDA）
 * @param  无
 * @retval 无
 */
void I2C1_Init(void) {
    GPIO_InitTypeDef GPIO_InitStruct;
    I2C_InitTypeDef I2C_InitStruct;
    uint8_t pulse;
    volatile uint32_t delay;

    // 1. 使能GPIO和I2C时钟（I2C1挂载APB1，GPIOB挂载AHB1）
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_I2C1, ENABLE);
    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOB, ENABLE);

    // 2. 关闭并复位I2C1，清除上一次通信留下的状态
    I2C_Cmd(I2C1, DISABLE);
    I2C_DeInit(I2C1);

    RCC_APB1PeriphResetCmd(RCC_APB1Periph_I2C1, ENABLE);
    RCC_APB1PeriphResetCmd(RCC_APB1Periph_I2C1, DISABLE);

    //! 3. 临时配置PB8、PB9为开漏输出，用于恢复I2C总线
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_8 | GPIO_Pin_9;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_OUT;
    GPIO_InitStruct.GPIO_OType = GPIO_OType_OD;
    GPIO_InitStruct.GPIO_PuPd = GPIO_PuPd_UP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStruct);

    // 释放SCL和SDA
    GPIO_SetBits(GPIOB, GPIO_Pin_8 | GPIO_Pin_9);
	for (delay = 0u; delay < I2C_RECOVERY_DELAY; delay++) { __NOP();}

    // 如果SDA被从机拉低，最多发送9个SCL恢复时钟
    for (pulse = 0u; pulse < 9u; pulse++) {
        if (GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_9) != Bit_RESET) {
            break;
        }

        GPIO_ResetBits(GPIOB, GPIO_Pin_8);
		for (delay = 0u; delay < I2C_RECOVERY_DELAY; delay++) { __NOP();}

		GPIO_SetBits(GPIOB, GPIO_Pin_8);
		for (delay = 0u; delay < I2C_RECOVERY_DELAY; delay++) { __NOP();}
	
    }

    // 手动产生一个停止信号：SDA低 -> SCL高 -> SDA高
    GPIO_ResetBits(GPIOB, GPIO_Pin_9);
	for (delay = 0u; delay < I2C_RECOVERY_DELAY; delay++) { __NOP();}
    
	GPIO_SetBits(GPIOB, GPIO_Pin_8);
	for (delay = 0u; delay < I2C_RECOVERY_DELAY; delay++) { __NOP();}

    GPIO_SetBits(GPIOB, GPIO_Pin_9);
    for (delay = 0u; delay < I2C_RECOVERY_DELAY; delay++) { __NOP();}

    // 4. 配置PB8、PB9为I2C复用开漏模式
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_8 | GPIO_Pin_9;
	GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF;        // 复用功能
    GPIO_InitStruct.GPIO_OType = GPIO_OType_OD;      // 开漏输出（支持线与）
    GPIO_InitStruct.GPIO_PuPd = GPIO_PuPd_UP;        // 上拉电阻（避免总线浮空）
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;   // 高速模式
    GPIO_Init(GPIOB, &GPIO_InitStruct);

    // 5. 将PB8、PB9连接到I2C1复用功能（AF4对应I2C1）
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource8, GPIO_AF_I2C1);// PB8 → I2C1_SCL
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource9, GPIO_AF_I2C1);// PB9 → I2C1_SDA


    // 6. 配置I2C1参数（100kHz标准模式）
    I2C_InitStruct.I2C_Mode = I2C_Mode_I2C;                    // I2C模式
    I2C_InitStruct.I2C_DutyCycle = I2C_DutyCycle_2;            // 占空比2（标准模式）
    I2C_InitStruct.I2C_OwnAddress1 = 0x00;                     // 主机无需设置自身地址
    I2C_InitStruct.I2C_Ack = I2C_Ack_Enable;                   // 使能应答（多字节读取必需）
    I2C_InitStruct.I2C_AcknowledgedAddress = I2C_AcknowledgedAddress_7bit;  // 7位地址
    I2C_InitStruct.I2C_ClockSpeed = 100000;                    // 100kHz时钟频率
	I2C_Init(I2C1, &I2C_InitStruct);
	
    //！ 7. 恢复I2C默认接收状态
    I2C_NACKPositionConfig(I2C1, I2C_NACKPosition_Current);
    I2C_AcknowledgeConfig(I2C1, ENABLE);

    //！ 8. 清除可能残留的错误标志
    I2C_ClearFlag(I2C1, I2C_FLAG_AF | I2C_FLAG_BERR | I2C_FLAG_ARLO | I2C_FLAG_OVR);

    // 9. 使能I2C1外设
    I2C_Cmd(I2C1, ENABLE);
}

/**
 * @brief  I2C写一个字节到从机寄存器
 * @param  I2Cx: I2C外设，slaveAddr: 从机地址，regAddr: 寄存器地址，data: 写入数据
 * @retval I2C_OK/I2C_ERROR
 */
uint8_t I2C_WriteByte(I2C_TypeDef *I2Cx, uint8_t slaveAddr, uint8_t regAddr, uint8_t data)
{
    uint32_t timeout;

    // 恢复默认状态并清除错误标志
    I2C_AcknowledgeConfig(I2Cx, ENABLE);
    I2C_NACKPositionConfig(I2Cx, I2C_NACKPosition_Current);
    I2C_ClearFlag(I2Cx, I2C_FLAG_AF | I2C_FLAG_BERR | I2C_FLAG_ARLO | I2C_FLAG_OVR);

    // 1. 等待总线空闲
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_BUSY) != RESET) {
        if (--timeout == 0u) {
            goto write_error;
        }
    }

    // 2. 产生起始信号
    I2C_GenerateSTART(I2Cx, ENABLE);
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_SB) == RESET) {
        if (--timeout == 0u) {
            goto write_error;
        }
    }

    // 3. 发送从机地址+写方向（7位地址左移1位，最低位0表示写）
    I2C_Send7bitAddress(I2Cx, (uint8_t)(slaveAddr << 1), I2C_Direction_Transmitter);
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_ADDR) == RESET) {
        if (--timeout == 0u) {
            goto write_error;
        }
    }

    // ！读取SR1、SR2，清除ADDR
    (void)I2Cx->SR1;
    (void)I2Cx->SR2;

    // 4. 等待发送寄存器空闲
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_TXE) == RESET) {
        if (--timeout == 0u) {
            goto write_error;
        }
    }

    // 5. 发送寄存器地址
    I2C_SendData(I2Cx, regAddr);
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_BTF) == RESET) {
        if (--timeout == 0u) {
            goto write_error;
        }
    }

    // 6. 发送寄存器数据
    I2C_SendData(I2Cx, data);
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_BTF) == RESET) {
        if (--timeout == 0u) {
            goto write_error;
        }
    }

    // 7. 发送停止信号
    I2C_GenerateSTOP(I2Cx, ENABLE);

    return I2C_OK;

write_error:

    // ！发生错误后终止当前事务
    I2C_GenerateSTOP(I2Cx, ENABLE);
    I2C_AcknowledgeConfig(I2Cx, ENABLE);
    I2C_NACKPositionConfig(I2Cx, I2C_NACKPosition_Current);
    I2C_ClearFlag(I2Cx, I2C_FLAG_AF | I2C_FLAG_BERR | I2C_FLAG_ARLO | I2C_FLAG_OVR);

    // ！当前工程只使用I2C1，错误后立即恢复总线
    if (I2Cx == I2C1) {
        I2C1_Init();
    }

    return I2C_ERROR;
}



/**
 * @brief  I2C从从机寄存器连续读多个字节
 * @param  I2Cx: I2C外设，slaveAddr: 从机地址，regAddr: 起始寄存器地址，len: 字节数，buf: 缓冲区
 * @retval I2C_OK/I2C_ERROR
 */
uint8_t I2C_ReadBytes(I2C_TypeDef *I2Cx, uint8_t slaveAddr, uint8_t regAddr, uint8_t len, uint8_t *buf)
{
    uint32_t timeout;
    uint32_t primask;
    uint8_t index;

    if ((len == 0u) || (buf == 0)) {
        return I2C_ERROR;
    }

    index = 0u;

    // 恢复默认状态并清除错误标志
    I2C_AcknowledgeConfig(I2Cx, ENABLE);
    I2C_NACKPositionConfig(I2Cx, I2C_NACKPosition_Current);
    I2C_ClearFlag(I2Cx, I2C_FLAG_AF | I2C_FLAG_BERR | I2C_FLAG_ARLO | I2C_FLAG_OVR);

	// 第一阶段：发送要读取的寄存器地址（写操作）
    // 1. 等待总线空闲
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_BUSY) != RESET) {
        if (--timeout == 0u) {
            goto read_error;
        }
    }

    // 2. 产生起始信号
    I2C_GenerateSTART(I2Cx, ENABLE);
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_SB) == RESET) {
        if (--timeout == 0u) {
            goto read_error;
        }
    }

    // 3. 发送从机地址和写方向
    I2C_Send7bitAddress(I2Cx, (uint8_t)(slaveAddr << 1), I2C_Direction_Transmitter);
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_ADDR) == RESET) {
        if (--timeout == 0u) {
            goto read_error;
        }
    }
    // ！读取SR1、SR2，清除ADDR
    (void)I2Cx->SR1;
    (void)I2Cx->SR2;

    // 4. 等待发送寄存器空闲
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_TXE) == RESET) {
        if (--timeout == 0u) {
            goto read_error;
        }
    }

    // 5. 发送待读取的寄存器地址
    I2C_SendData(I2Cx, regAddr);
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_BTF) == RESET) {
        if (--timeout == 0u) {
            goto read_error;
        }
    }
	// 第二阶段：读取数据（读操作，需发送重复起始信号）
    // 6. 产生重复起始信号
    I2C_GenerateSTART(I2Cx, ENABLE);
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_SB) == RESET) {
        if (--timeout == 0u) {
            goto read_error;
        }
    }

    // 7. 发送从机地址和读方向
    I2C_Send7bitAddress(I2Cx, (uint8_t)(slaveAddr << 1), I2C_Direction_Receiver);
    timeout = I2C_TIMEOUT_COUNT;
    while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_ADDR) == RESET) {
        if (--timeout == 0u) {
            goto read_error;
        }
    }

	//   // 7. 处理单字节读取（避免 len-1 在无符号下下溢）
//    if (len == 1u) {
//        I2C_AcknowledgeConfig(I2Cx, DISABLE);
//        I2C_GenerateSTOP(I2Cx, ENABLE);
//        i2c_timeout = 0xFFFF;
//        while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_BYTE_RECEIVED)) {
//            if (--i2c_timeout == 0) {
//                I2C_AcknowledgeConfig(I2Cx, ENABLE);
//                return I2C_ERROR;
//            }
//        }
//        buf[0] = I2C_ReceiveData(I2Cx);
//        I2C_AcknowledgeConfig(I2Cx, ENABLE);
//        return I2C_OK;
//    }

//   // 8. 连续读取数据（前len-1个字节使能应答，最后1个字节禁止应答）
//    for (i = 0; i < (uint8_t)(len - 1u); i++) {
//        I2C_AcknowledgeConfig(I2Cx, ENABLE);  // 前n-1个字节：发送应答
//        i2c_timeout = 0xFFFF;
//        while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_BYTE_RECEIVED)) {  // 等待接收完成
//            if (--i2c_timeout == 0) {
//                I2C_GenerateSTOP(I2Cx, ENABLE);
//                return I2C_ERROR;
//            }
//        }
//        buf[i] = I2C_ReceiveData(I2Cx);  // 读取当前字节
//    }
//    
//    // 9. 读取最后1个字节（禁止应答+发送停止信号）
//    I2C_AcknowledgeConfig(I2Cx, DISABLE);  // 最后1个字节：不发送应答
//    I2C_GenerateSTOP(I2Cx, ENABLE);        // 提前发送停止信号（避免从机等待）
//    i2c_timeout = 0xFFFF;
//    while (!I2C_CheckEvent(I2Cx, I2C_EVENT_MASTER_BYTE_RECEIVED)) {
//        if (--i2c_timeout == 0) return I2C_ERROR;
//    }
//    buf[len - 1] = I2C_ReceiveData(I2Cx);  // 读取最后1个字节
	
    /*
     * 8. 根据读取长度处理ACK、ADDR和STOP时序
     * STM32F4在读取1字节、2字节和3字节以上数据时，
     * 最后几个字节的处理顺序不同。
     */

//增加了中断，更改了时序
    if (len == 1u) {
        // 单字节：清除ADDR前关闭ACK，然后产生STOP
        primask = __get_PRIMASK();
        __disable_irq();

        I2C_AcknowledgeConfig(I2Cx, DISABLE);

        (void)I2Cx->SR1;
        (void)I2Cx->SR2;

        I2C_GenerateSTOP(I2Cx, ENABLE);

        if (primask == 0u) {
            __enable_irq();
        }

        timeout = I2C_TIMEOUT_COUNT;
        while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_RXNE) == RESET) {
            if (--timeout == 0u) {
                goto read_error;
            }
        }

        buf[0] = I2C_ReceiveData(I2Cx);
    } else if (len == 2u) {
        // 双字节：设置POS，清除ADDR前关闭ACK
        primask = __get_PRIMASK();
        __disable_irq();

        I2C_NACKPositionConfig(I2Cx, I2C_NACKPosition_Next);
        I2C_AcknowledgeConfig(I2Cx, DISABLE);

        (void)I2Cx->SR1;
        (void)I2Cx->SR2;

        if (primask == 0u) {
            __enable_irq();
        }

        timeout = I2C_TIMEOUT_COUNT;

        while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_BTF) == RESET) {
            if (--timeout == 0u) {
                goto read_error;
            }
        }

        primask = __get_PRIMASK();
        __disable_irq();

        I2C_GenerateSTOP(I2Cx, ENABLE);

        buf[0] = I2C_ReceiveData(I2Cx);
        buf[1] = I2C_ReceiveData(I2Cx);

        if (primask == 0u) {
            __enable_irq();
        }
    } else {
        // 三字节及以上：正常清除ADDR并保持ACK
        I2C_AcknowledgeConfig(I2Cx, ENABLE);
        (void)I2Cx->SR1;
        (void)I2Cx->SR2;

        // 先读取前面的普通字节，保留最后3个字节
        while (len > 3u) {
            timeout = I2C_TIMEOUT_COUNT;

            while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_RXNE) == RESET) {
                if (--timeout == 0u) {
                    goto read_error;
                }
            }

            buf[index] = I2C_ReceiveData(I2Cx);
            index++;
            len--;
        }

        // 剩余3字节时等待BTF
        timeout = I2C_TIMEOUT_COUNT;
        while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_BTF) == RESET) {
            if (--timeout == 0u) {
                goto read_error;
            }
        }

        // 关闭ACK并读取倒数第3个字节
        primask = __get_PRIMASK();
        __disable_irq();

        I2C_AcknowledgeConfig(I2Cx, DISABLE);
        buf[index] = I2C_ReceiveData(I2Cx);
        index++;
        len--;

        if (primask == 0u) {
            __enable_irq();
        }

        // 等待最后两个字节到达
        timeout = I2C_TIMEOUT_COUNT;
        while (I2C_GetFlagStatus(I2Cx, I2C_FLAG_BTF) == RESET) {
            if (--timeout == 0u) {
                goto read_error;
            }
        }

        // 产生STOP并读取最后两个字节
        primask = __get_PRIMASK();
        __disable_irq();

        I2C_GenerateSTOP(I2Cx, ENABLE);

        buf[index] = I2C_ReceiveData(I2Cx);
        index++;

        buf[index] = I2C_ReceiveData(I2Cx);

        if (primask == 0u) {
            __enable_irq();
        }
    }

    // 9. 恢复默认ACK和POS设置
    I2C_AcknowledgeConfig(I2Cx, ENABLE);
    I2C_NACKPositionConfig(I2Cx, I2C_NACKPosition_Current);

    return I2C_OK;

read_error:

    // 发生错误后终止当前事务
    I2C_GenerateSTOP(I2Cx, ENABLE);
    I2C_AcknowledgeConfig(I2Cx, ENABLE);
    I2C_NACKPositionConfig(I2Cx, I2C_NACKPosition_Current);
    I2C_ClearFlag(I2Cx, I2C_FLAG_AF | I2C_FLAG_BERR | I2C_FLAG_ARLO | I2C_FLAG_OVR);

    // 当前工程只使用I2C1，错误后立即恢复总线
    if (I2Cx == I2C1) {
        I2C1_Init();
    }

    return I2C_ERROR;
}

/**
 * @brief  I2C从从机寄存器读一个字节（基于ReadBytes封装）
 * @param  I2Cx: I2C外设，slaveAddr: 从机地址，regAddr: 寄存器地址，data: 存储数据的指针
 * @retval I2C_OK/I2C_ERROR
 */
uint8_t I2C_ReadByte(I2C_TypeDef* I2Cx, uint8_t slaveAddr, uint8_t regAddr, uint8_t* data) {
    return I2C_ReadBytes(I2Cx, slaveAddr, regAddr, 1, data);  // 调用多字节读取，长度设为1
}

