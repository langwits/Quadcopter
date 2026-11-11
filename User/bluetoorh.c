#include "bluetooth.h"

// 蓝牙接收缓冲区
char bluetooth_rx_buffer[BLUETOOTH_RX_BUFFER_SIZE];
// 发送环形缓冲区
static uint8_t bluetooth_tx_buffer[BLUETOOTH_TX_BUFFER_SIZE];
static volatile uint16_t tx_head = 0;
static volatile uint16_t tx_tail = 0;

void USART1_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
    NVIC_InitTypeDef NVIC_InitStructure;
    
    // 1. 使能GPIOB和USART1时钟
    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOB, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);
    
    // 2. 配置PB6(USART_TX)和PB7(USART_RX)
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_OType = GPIO_OType_PP;
    GPIO_InitStructure.GPIO_PuPd = GPIO_PuPd_UP;
    GPIO_Init(GPIOB, &GPIO_InitStructure);
    
    // 3. 引脚复用配置
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource6, GPIO_AF_USART1);
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource7, GPIO_AF_USART1);
    
	USART_Cmd(USART1, DISABLE);
    // 4. USART配置
    USART_InitStructure.USART_BaudRate = 115200;
    USART_InitStructure.USART_WordLength = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits = USART_StopBits_1;
    USART_InitStructure.USART_Parity = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART1, &USART_InitStructure);
    
    // 5. 使能接收中断 
    USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);
    
    // 6. 使能发送完成中断
    USART_ITConfig(USART1, USART_IT_TXE, ENABLE);

    // 7. 配置NVIC
    NVIC_InitStructure.NVIC_IRQChannel = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 6;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    // 8. 使能USART
    USART_Cmd(USART1, ENABLE);
}

// 检查发送缓冲区是否为空
static uint8_t is_tx_buffer_empty(void) {
    return tx_head == tx_tail;
}

// 检查发送缓冲区是否已满
static uint8_t is_tx_buffer_full(void) {
    return ((tx_head + 1) % BLUETOOTH_TX_BUFFER_SIZE) == tx_tail;
}
                                                            
// 非阻塞发送单个字节
void Bluetooth_SendByte(uint8_t data) {
    // 等待缓冲区有空间
    while (is_tx_buffer_full());
    
    // 禁用中断
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    
    // 写入缓冲区
    bluetooth_tx_buffer[tx_head] = data;
    tx_head = (tx_head + 1) % BLUETOOTH_TX_BUFFER_SIZE;
    
    // 重新使能中断
    __set_PRIMASK(primask);
    
    // 使能发送中断
    USART_ITConfig(USART1, USART_IT_TXE, ENABLE);
}

// 非阻塞发送字符串
void Bluetooth_SendString(char* str)
{
    while(*str) {
        Bluetooth_SendByte(*str++);
    }
}

//// 极快整数转字符串（替代 snprintf）
//static void Int2Str(int32_t num, char *str, uint8_t *len)
//{
//    char buf[12];
//    uint8_t i = 0, j;
//    uint8_t neg = 0;

//    if (num < 0) { neg = 1; num = -num; }
//    if (num == 0) buf[i++] = '0';
//    while (num) { buf[i++] = (num % 10) + '0'; num /= 10; }
//    if (neg) buf[i++] = '-';

//    for (j = 0; j < i; j++) str[j] = buf[i - j - 1];
//    str[i] = 0;
//    *len = i;
//}
//// 非阻塞发送传感器数据
//void Bluetooth_SendData(float* accel, float* gyro, float* mag) {
////    char buffer[512];
////    
////    snprintf(buffer, sizeof(buffer),
////        "ACC: X=%7.3f Y=%7.3f Z=%7.3f m/s2\r\n"
////        "GYR: X=%7.2f Y=%7.2f Z=%7.2f rad/s\r\n"
////        "MAG: X=%7.3f Y=%7.3f Z=%7.3f G\r\n"
////        "BAR: P=%7.2f hPa, H=%7.2f m, T=%5.2f 0c\r\n"
////        "----------------------------------------\r\n",
////        accel[0], accel[1], accel[2],
////        gyro[0], gyro[1], gyro[2],
////        mag[0], mag[1], mag[2],
////        ms[0], ms[1], ms[2]);
////    
////    Bluetooth_SendString(buffer);
//	    char buf[64];
//    uint8_t len;

//    // 加速度
//    Int2Str((int32_t)(accel[0] * 100), buf, &len);
//    Bluetooth_SendString("AX:"); Bluetooth_SendString(buf); Bluetooth_SendString(" ");
//    Int2Str((int32_t)(accel[1] * 100), buf, &len);
//    Bluetooth_SendString("AY:"); Bluetooth_SendString(buf); Bluetooth_SendString(" ");
//    Int2Str((int32_t)(accel[2] * 100), buf, &len);
//    Bluetooth_SendString("AZ:"); Bluetooth_SendString(buf); Bluetooth_SendString("  ");

//    // 陀螺仪
//    Int2Str((int32_t)(gyro[0] * 100), buf, &len);
//    Bluetooth_SendString("GX:"); Bluetooth_SendString(buf); Bluetooth_SendString(" ");
//    Int2Str((int32_t)(gyro[1] * 100), buf, &len);
//    Bluetooth_SendString("GY:"); Bluetooth_SendString(buf); Bluetooth_SendString(" ");
//    Int2Str((int32_t)(gyro[2] * 100), buf, &len);
//    Bluetooth_SendString("GZ:"); Bluetooth_SendString(buf); Bluetooth_SendString("  ");

//    // 磁力计
//    Int2Str((int32_t)(mag[0] * 100), buf, &len);
//    Bluetooth_SendString("MX:"); Bluetooth_SendString(buf); Bluetooth_SendString(" ");
//    Int2Str((int32_t)(mag[1] * 100), buf, &len);
//    Bluetooth_SendString("MY:"); Bluetooth_SendString(buf); Bluetooth_SendString(" ");
//    Int2Str((int32_t)(mag[2] * 100), buf, &len);
//    Bluetooth_SendString("MZ:"); Bluetooth_SendString(buf); Bluetooth_SendString("  ");

//    Bluetooth_SendString("\r\n");
//	
//}

/*
 * 匿名上位机V7协议发送
 *
 * 0x01帧：加速度、角速度
 * 0x02帧：磁力计、气压计占位数据
 */
void Bluetooth_SendData(float *accel,float *gyro,int16_t *mag,uint8_t mpu_valid,uint8_t mag_valid)
{
    uint8_t frame01[19] = {0};
    uint8_t frame02[20] = {0};

    int16_t sensor_data[6];

    uint8_t i;
    uint8_t sc;
    uint8_t ac;

    /*
     * 发送0x01帧
     *
     * accel单位：m/s²
     * gyro单位：rad/s
     */
    if (mpu_valid != 0u) {
        /*
         * 匿名上位机显示约定：
         * 加速度 = m/s² × 100
         * 角速度 = °/s × 10
         *
         * rad/s × 180/π × 10
         * = rad/s × 572.957795
         */
        sensor_data[0] = (int16_t)(accel[0] * 100.0f);
        sensor_data[1] = (int16_t)(accel[1] * 100.0f);
        sensor_data[2] = (int16_t)(accel[2] * 100.0f);

        sensor_data[3] = (int16_t)(gyro[0] * 572.957795f);
        sensor_data[4] = (int16_t)(gyro[1] * 572.957795f);
        sensor_data[5] = (int16_t)(gyro[2] * 572.957795f);

        // 匿名协议帧头
        frame01[0] = 0xAA;
        frame01[1] = 0xFF;

        // 帧ID
        frame01[2] = 0x01;

        // 有效数据长度：6个S16 + 1个状态字节
        frame01[3] = 13;

        // 与参考工程一致：6个S16均按小端序（低字节在前）写入
        for (i = 0; i < 6; i++)
		{	
			frame01[4 + i * 2] = (uint8_t)((uint16_t)sensor_data[i] & 0xFFu);
			frame01[5 + i * 2] = (uint8_t)(((uint16_t)sensor_data[i] >> 8) & 0xFFu);
        }

        // SHOCK_STA，暂时未实现震动检测
        frame01[16] = 0;

        // 计算SC、AC校验
        sc = 0;
        ac = 0;

        for (i = 0; i < 17; i++) {
            sc = (uint8_t)(sc + frame01[i]);
            ac = (uint8_t)(ac + sc);
        }

        frame01[17] = sc;
        frame01[18] = ac;

        // 发送整个0x01帧
        for (i = 0; i < 19; i++) {
            Bluetooth_SendByte(frame01[i]);
        }
    }

    /*
     * 发送0x02帧
     *
     * 当前只使用磁力计。
     * 气压高度、温度和气压计状态保持为0。
     */
    sensor_data[0] = mag[0];
    sensor_data[1] = mag[1];
    sensor_data[2] = mag[2];

    frame02[0] = 0xAA;
	frame02[1] = 0xFF;

    // 帧ID
    frame02[2] = 0x02;

    // 数据长度
    frame02[3] = 14;

    // MAG_X、MAG_Y、MAG_Z
    for (i = 0; i < 3; i++) {
        frame02[4 + i * 2] =(uint8_t)((uint16_t)sensor_data[i] & 0x00FFu);
        frame02[5 + i * 2] =(uint8_t)(((uint16_t)sensor_data[i] >> 8) & 0x00FFu);
    }

    /*
     * frame02[10]～frame02[13]：ALT_BAR，保持0
     * frame02[14]～frame02[15]：温度，保持0
     * frame02[16]：气压计状态，保持0
     */

    // 磁力计读取成功为1，读取失败为0
    frame02[17] = (mag_valid != 0u) ? 1u : 0u;

    // 计算SC、AC校验
    sc = 0;
    ac = 0;

    for (i = 0; i < 18; i++) {
        sc = (uint8_t)(sc + frame02[i]);
        ac = (uint8_t)(ac + sc);
    }

    frame02[18] = sc;
    frame02[19] = ac;

    // 发送整个0x02帧
    for (i = 0; i < 20; i++) {
        Bluetooth_SendByte(frame02[i]);
    }
}

// 蓝牙模块初始化
void Bluetooth_Init(void)
{
    // 配置USART1
    USART1_Init();
    
}

// 串口1中断处理函数
void USART1_IRQHandler(void)
{
	//进入中断
	OSIntEnter();
    // 接收中断
    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET) {
        static uint16_t rx_index = 0;
        uint8_t data = USART_ReceiveData(USART1);
        
        // 存储到接收缓冲区
        if (rx_index < BLUETOOTH_RX_BUFFER_SIZE - 1) {
            bluetooth_rx_buffer[rx_index++] = data;
            bluetooth_rx_buffer[rx_index] = '\0';
        }
        
        USART_ClearITPendingBit(USART1, USART_IT_RXNE);
    }
    
    // 发送中断
    if (USART_GetITStatus(USART1, USART_IT_TXE) != RESET) {
        if (!is_tx_buffer_empty()) {
            // 发送下一个字节
            USART_SendData(USART1, bluetooth_tx_buffer[tx_tail]);
            tx_tail = (tx_tail + 1) % BLUETOOTH_TX_BUFFER_SIZE;
        } else {
            // 缓冲区为空，禁用发送中断
            USART_ITConfig(USART1, USART_IT_TXE, DISABLE);
        }
        
        USART_ClearITPendingBit(USART1, USART_IT_TXE);
    }
	// 告诉uC/OS-II：退出中断，执行任务调度
    OSIntExit();
}

void Bluetooth_SendAttitude(float roll_deg,float pitch_deg,float yaw_deg,uint8_t fusion_valid)
{
    uint8_t frame03[13] = {0};
    int16_t angle[3];
    uint16_t raw;
    uint8_t i;
    uint8_t sc = 0u;
    uint8_t ac = 0u;

    angle[0] = (int16_t)(roll_deg  * 100.0f);
    angle[1] = (int16_t)(pitch_deg * 100.0f);
    angle[2] = (int16_t)(yaw_deg   * 100.0f);

    frame03[0] = 0xAA;
    frame03[1] = 0xFF;
    frame03[2] = 0x03;
    /* 与参考工程一致：3个S16欧拉角 + 1个融合状态，共7字节 */
    frame03[3] = 7u;

    /* Roll、Pitch、Yaw，小端序（低字节在前） */
    for (i = 0u; i < 3u; i++) {
        raw = (uint16_t)angle[i];
		frame03[4u + i * 2u] = (uint8_t)(raw & 0xFFu);
		frame03[5u + i * 2u] = (uint8_t)(raw >> 8);
    }

    frame03[10] = (fusion_valid != 0u) ? 1u : 0u;

    for (i = 0u; i < 11u; i++) {
        sc = (uint8_t)(sc + frame03[i]);
        ac = (uint8_t)(ac + sc);
    }

    frame03[11] = sc;
    frame03[12] = ac;

    for (i = 0u; i < sizeof(frame03); i++) {
        Bluetooth_SendByte(frame03[i]);
    }
}
