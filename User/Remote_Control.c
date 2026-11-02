#include "remote_control.h"


// 在文件开头声明外部信号量
extern OS_EVENT *g_ppmSem;

volatile uint16_t ppm_channels[8] = {0};
volatile uint8_t ppm_frame_ready = 0;
volatile uint8_t frame_channel_count = 0;
uint8_t throttle_channel = 2; //油门默认通道3

//定时器初始化 - TIM2输入捕获
void RemoteControl_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStruct;
    TIM_ICInitTypeDef TIM_ICInitStruct;
    NVIC_InitTypeDef NVIC_InitStruct;
    
    // 1. 使能时钟 Y
    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOA, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
    
    // 2. 配置GPIO Y
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_0;//选择PA0
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF;//设置为复用功能模式
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_100MHz;
    GPIO_InitStruct.GPIO_OType = GPIO_OType_PP;
	/*
	设置上拉电阻：当遥控器接收机没插上，或者信号线断了的时候，引脚电平会被拉高，保持稳定。
	防止引脚因为悬空而检测到杂乱的干扰信号（浮空），导致电机乱转
	*/
	GPIO_InitStruct.GPIO_PuPd = GPIO_PuPd_UP;
    GPIO_Init(GPIOA, &GPIO_InitStruct);
    
	//GPIO 的AF映射
    GPIO_PinAFConfig(GPIOA, GPIO_PinSource0, GPIO_AF_TIM2);
    
    // 3. 配置定时器时基
	TIM_DeInit(TIM2);
    TIM_TimeBaseStruct.TIM_Prescaler = 84 - 1;      // 1MHz分辨率
    TIM_TimeBaseStruct.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStruct.TIM_Period = 0xFFFF;//注：ARR一般设置为最大65535，防止溢出
    TIM_TimeBaseStruct.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseStruct.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(TIM2, &TIM_TimeBaseStruct);
    
    // 4. 配置PWM输入捕获模式
    TIM_ICInitStruct.TIM_Channel = TIM_Channel_1;
	TIM_ICInitStruct.TIM_ICFilter = 0x0;//1.输入捕获滤波器
    TIM_ICInitStruct.TIM_ICPolarity = TIM_ICPolarity_Rising;//2.边沿检测器
    TIM_ICInitStruct.TIM_ICSelection = TIM_ICSelection_DirectTI;//3.数据选择器
    TIM_ICInitStruct.TIM_ICPrescaler = TIM_ICPSC_DIV1;//4.分频器
    
    TIM_ICInit(TIM2, &TIM_ICInitStruct);
    
    // 7. 使能捕获中断并启动TIM2定时器
    TIM_ITConfig(TIM2, TIM_IT_CC1, ENABLE);
    TIM_Cmd(TIM2, ENABLE);
    
}


// TIM2中断服务函数
void TIM2_IRQHandler(void)
{
    static uint32_t last_capture = 0;//上次捕获值
    static uint8_t channel_index = 0;// 当前解析的通道索引
	uint32_t current_capture;//当前捕获值
	uint32_t pulse_width;//脉冲宽度
	
    
    if(TIM_GetITStatus(TIM2, TIM_IT_CC1) != RESET) {
        OSIntEnter();
        
        current_capture = TIM_GetCapture1(TIM2);
        
		// 计算脉冲宽度（处理计数器溢出）
		if(current_capture >= last_capture) {
			pulse_width = current_capture - last_capture;
		} else {
			pulse_width = (0xFFFF - last_capture) + current_capture;
		}
		
		// 1. 同步脉冲（2200~5000us）
		if (pulse_width >= 2200 && pulse_width <= 5000) {
			// 至少解析到4个通道就认为有效
			if (channel_index >= 4) {
				frame_channel_count = channel_index;
				ppm_frame_ready = 1;  // 标记帧就绪，通知主循环处理
                if (g_ppmSem != (OS_EVENT *)0) {
                    OSSemPost(g_ppmSem);
                }
			}
			channel_index = 0;  // 重置索引，准备解析下一帧
		}
		// 2. 通道脉冲（1000~2000us）
		else if (pulse_width >= 900 && pulse_width <= 2100 && channel_index < 8) {
			ppm_channels[channel_index] = pulse_width;  // 存储当前通道信号值
			channel_index++;
		}
		// 3. 无效脉冲（超出范围）：立即重置，增强抗干扰
		else {
			channel_index = 0;
		}
		last_capture = current_capture;
		TIM_ClearITPendingBit(TIM2, TIM_IT_CC1);//清除中断标志
        OSIntExit();
	}
}
// 混控函数 - 四轴X模式
void Quadcopter_Mix(const uint16_t *channels) {
    // 纯直通：CH1~CH4 直接映射到 4 路电机 PWM（不做姿态混控）
    uint16_t motor[4];

    for (int i = 0; i < 4; i++) {
        uint16_t ch = channels[i];
        if (ch < 1000u) ch = 1000u;
        if (ch > 2000u) ch = 2000u;
        motor[i] = ch;
    }

    TIM3->CCR1 = motor[0];
    TIM3->CCR2 = motor[1];
    TIM3->CCR3 = motor[2];
    TIM3->CCR4 = motor[3];
}
