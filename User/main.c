#include "stm32f4xx.h"
#include "ucos_ii.h"
#include "bsp.h"
#include "task.h"

extern void StartTask(void *p_arg);
extern OS_STK StartTaskStk[];

int main(void)
{

//    // 1. 硬件 BSP 初始化（所有外设）
//    BSP_Init();

//    // 3. 电调校准（阻塞延时，在 OS 启动前执行）
//    BSP_Motor_Calibrate();

    // 4. µC/OS-II 初始化
    OSInit();

    // 5. 创建 start_task
    OSTaskCreate(StartTask, (void *)0,
                 &StartTaskStk[START_TASK_STK-1], START_TASK_PRIO);

    // 6. 启动系统
    OSStart();
    return 0;
}
