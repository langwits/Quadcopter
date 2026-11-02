#include "bsp.h"
#include "i2c.h"
#include "bluetooth.h"
#include "motor.h"
#include "remote_control.h"
#include "gy86.h"
#include "ucos_ii.h"

volatile uint8_t g_gy86_init_ok = 0u;

//配置系统时钟 Y
void SystemClock_Config(void) {
	// 1. 配置FLASH等待状态
    FLASH->ACR = FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_2WS;// 原理：因为时钟速度提高，FLASH读取需要等待84MHz(11.9ns)需要2个等待状态，否则CPU读取FLASH(物理特性，读取时间为30ns)会出错
	
    // 2. 打开HSE并等待稳定
    RCC->CR |= RCC_CR_HSEON;
    while(!(RCC->CR & RCC_CR_HSERDY));
    
    // 3. 配置PLL
    RCC->PLLCFGR  = (4 << 0) |   // M=4: 8MHz/4 = 2MHz,在VCO之前分频PLL输入时钟，VCO输入频率=2MHz可限制PPL抖动
					(168 << 6) | // N=168: 2MHz×168 = 336MHz, VCO输出频率 = VCO输入频率 × PLLN
					(1 << 16) |  // P=4: 336MHz/4 = 84MHz,
	RCC_PLLCFGR_PLLSRC_HSE;//[Bit22: 1],选择HSE振荡器时钟作为PLL的输入时钟
    
    // 4. 打开PLL并等待锁定
    RCC->CR |= RCC_CR_PLLON;
    while(!(RCC->CR & RCC_CR_PLLRDY));
    
    // 5. 配置总线分频
	//因为不同外设有最大频率限制，不同外设挂载在不同总线上
    RCC->CFGR |= RCC_CFGR_HPRE_DIV1;   // AHB不分频 = 84MHz
    RCC->CFGR |= RCC_CFGR_PPRE1_DIV2;  // APB1分频2 = 42MHz
    RCC->CFGR |= RCC_CFGR_PPRE2_DIV1;  // APB2不分频 = 84MHz
    
    // 6. 选择PLL作为系统时钟源并等待稳定
    RCC->CFGR |= RCC_CFGR_SW_PLL;
    while((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL);
	
	/* 根据新的PLL和总线配置更新SystemCoreClock */
	SystemCoreClockUpdate();
}
void BSP_NVIC_Prio(void){
	// 1. 设置中断优先级分组：4 位抢占优先级，0 位子优先级 
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);   // 使用标准库函数更清晰

	// 2. 设置SysTick 为最低优先级（相同） 
	NVIC_SetPriority(PendSV_IRQn, 15);  //PendSV的优先级在OSStartHighReady中已经配置为最低。
	NVIC_SetPriority(SysTick_IRQn, 14);

	// 3. 设置其他外设中断优先级（示例）
	NVIC_SetPriority(TIM2_IRQn, 1);    // PPM 捕获，高于 PendSV
    // NVIC_SetPriority(USART1_IRQn, 2);  // 蓝牙接收，USART1 接收中断暂不使能 NVIC（当前工程未实现 USART1_IRQHandler）

	// 4. 使能外设中断
    NVIC_EnableIRQ(TIM2_IRQn);
    //NVIC_EnableIRQ(USART1_IRQn);
	
	//5. 配置 SysTick 产生 1ms 中断
    SysTick->LOAD = SystemCoreClock / OS_TICKS_PER_SEC - 1;
	SysTick->VAL  = 0;
	SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |
					SysTick_CTRL_TICKINT_Msk |
					SysTick_CTRL_ENABLE_Msk;
	//6. 使能 DWT 周期计数器（用于 SystemView 时间戳） 
	//  使能内核调试跟踪单元（解锁 DWT）
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	//  清零计数器
	DWT->CYCCNT = 0;
	//  使能 CYCCNT 开始计数
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}
void BSP_Clock_Init(void)
{
    // 将 SystemClock_Config() 移到这里
    SystemClock_Config();   // 你原来的函数
}

//void BSP_DelayMs(uint32_t ms)
//{
//    // 仅用于 OS 启动前的阻塞延时，使用 SysTick 或简单的循环
//    Delay_Ms(ms);   // 你原来的 Delay_Ms
//}

void BSP_DelayMs(uint32_t ms)
{
    uint32_t start;
    uint32_t cycles_per_ms;

    cycles_per_ms = SystemCoreClock / 1000u;

    while (ms-- != 0u) {
        start = DWT->CYCCNT;

        while ((uint32_t)(DWT->CYCCNT - start) < cycles_per_ms) {
        }
    }
}

void BSP_I2C1_Init(void)
{
    I2C1_Init();
}


//蓝牙初始化
void BSP_Bluetooth_Init(void)
{
    Bluetooth_Init();   
}


void BSP_MotorPWM_Init(void)
{
    TIM3_Config();
    // 注意：电调校准 Motor_Calibrate() 不应在 BSP 中自动执行，
    // 可以在 start_task 中或 main 中手动调用一次
}

void BSP_PPM_Capture_Init(void)
{
    RemoteControl_Init();   // 配置 TIM2 捕获，但中断中不要直接使用 OS 服务
}

//void BSP_GY86_Init(void)
//{
//    // 如果 GY86_Init 内部已经调用了 I2C1_Init，这里只需调用一次
//    GY86_Init();
//}

void BSP_GY86_Init(void)
{
    uint8_t attempt;

    BSP_DelayMs(300);

    for (attempt = 0u; attempt < 3u; attempt++) {
        g_gy86_init_ok = GY86_Init();

        if (g_gy86_init_ok != 0u) {
            return;
        }

        BSP_DelayMs(200);
    }
}

void BSP_Motor_Calibrate(void){
	Motor_Calibrate();
}


void BSP_Init(void)
{
    BSP_Clock_Init();
    BSP_NVIC_Prio();
    BSP_I2C1_Init();
    BSP_Bluetooth_Init();
    BSP_MotorPWM_Init();
    BSP_PPM_Capture_Init();
    BSP_GY86_Init();
}
