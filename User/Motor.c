
#include "stm32f4xx.h"
// PWM核心参数
#define MIN_PULSE_US     1000    // 最小脉冲（停止）
#define MAX_PULSE_US     2000    // 最大脉冲（满油门）

// 毫秒级延时（基于SysTick，适配STM32F401 84MHz系统时钟）
void Delay_Ms(uint32_t ms) {
    SysTick->LOAD = (SystemCoreClock / 1000) - 1;  // 重载值
    SysTick->VAL = 0;                              // 清除当前值
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |   // 使用处理器时钟
                   SysTick_CTRL_ENABLE_Msk;        // 启用定时器（无中断！）
    
    while (ms--) {
        // 等待计数标志位置位
        while (!(SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk));
    }
    // 关闭SysTick定时器
    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;
}


static uint16_t Motor_LimitPulse(int32_t pulse)
{
	if (pulse < MIN_PULSE_US) { pulse = MIN_PULSE_US;} 
	else if (pulse > MAX_PULSE_US) { pulse = MAX_PULSE_US; }

	return (uint16_t)pulse;
}

void Motor_SetFour(uint16_t m1, uint16_t m2, uint16_t m3, uint16_t m4)
{
	TIM3->CCR1 = Motor_LimitPulse(m1);
	TIM3->CCR2 = Motor_LimitPulse(m2);
	TIM3->CCR3 = Motor_LimitPulse(m3);
	TIM3->CCR4 = Motor_LimitPulse(m4);
}

// 设置PWM脉冲宽度（控制电机转速）Y
void Motor_SetPulse(uint16_t pulse) {
    // 限制脉冲范围，防止电调异常
    pulse = Motor_LimitPulse(pulse);
    TIM3->CCR1 = pulse; // 更新比较寄存器，实时调整脉宽
    TIM3->CCR2 = pulse;
    TIM3->CCR3 = pulse;
    TIM3->CCR4 = pulse;
}

//配置定时器TIM3输出PWM
void TIM3_Config()
{
//	// 先停止定时器
    TIM_Cmd(TIM3, DISABLE);
	
    GPIO_InitTypeDef GPIO_InitStructure;
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    TIM_OCInitTypeDef TIM_OCInitStructure;

    /* 第1步：开启时钟 */
    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOC, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);

    /* 第2步：配置GPIO引脚 */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7 | GPIO_Pin_8 | GPIO_Pin_9;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_100MHz;
    GPIO_InitStructure.GPIO_OType = GPIO_OType_PP;
    GPIO_InitStructure.GPIO_PuPd = GPIO_PuPd_UP;
    GPIO_Init(GPIOC, &GPIO_InitStructure);

    /* 第3步：引脚复用映射 */
    GPIO_PinAFConfig(GPIOC, GPIO_PinSource6, GPIO_AF_TIM3);
    GPIO_PinAFConfig(GPIOC, GPIO_PinSource7, GPIO_AF_TIM3);
    GPIO_PinAFConfig(GPIOC, GPIO_PinSource8, GPIO_AF_TIM3);
    GPIO_PinAFConfig(GPIOC, GPIO_PinSource9, GPIO_AF_TIM3);

    /* 第4步：配置定时器时基 - 50Hz PWM */
    TIM_TimeBaseStructure.TIM_Prescaler = 83;          // 1MHz
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStructure.TIM_Period = 19999;          // 20ms周期
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(TIM3, &TIM_TimeBaseStructure);

    /* 第5步：配置PWM输出通道 */
    TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
    TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
    TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
    
    // 所有通道初始化为停止状态 (1000us)
    TIM_OCInitStructure.TIM_Pulse = 1000;
    TIM_OC1Init(TIM3, &TIM_OCInitStructure);  // 通道1 - PC6
    TIM_OC2Init(TIM3, &TIM_OCInitStructure);  // 通道2 - PC7
    TIM_OC3Init(TIM3, &TIM_OCInitStructure);  // 通道3 - PC8
    TIM_OC4Init(TIM3, &TIM_OCInitStructure);  // 通道4 - PC9

    /* 第6步：使能预装载 */
    TIM_OC1PreloadConfig(TIM3, TIM_OCPreload_Enable);
    TIM_OC2PreloadConfig(TIM3, TIM_OCPreload_Enable);
    TIM_OC3PreloadConfig(TIM3, TIM_OCPreload_Enable);
    TIM_OC4PreloadConfig(TIM3, TIM_OCPreload_Enable);
    TIM_ARRPreloadConfig(TIM3, ENABLE);

    /* 第7步：启动定时器 */
    TIM_Cmd(TIM3, ENABLE);
}


// 电调校准函数 Y
void Motor_Calibrate(void) {
    Motor_SetPulse(MAX_PULSE_US); // 发送最大脉冲
    
    Delay_Ms(3000); // 预留3秒时间让用户连接电源
    
    Motor_SetPulse(MIN_PULSE_US); // 发送最小脉冲
    Delay_Ms(5000); // 等待校准完成
}
