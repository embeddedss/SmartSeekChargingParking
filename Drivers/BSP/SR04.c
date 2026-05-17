#include "SR04.h"
#include "./SYSTEM/delay/delay.h"
#include "FreeRTOS.h"
#include "task.h"

TIM_HandleTypeDef htim2;

/* 1. TIM2 初始化 (PA5 -> CH1) */
void MX_TIM2_Init(void)
{
    TIM_IC_InitTypeDef sConfigIC = {0};

    htim2.Instance = TIM2;
    htim2.Init.Prescaler = 84 - 1;       // 84MHz/84 = 1MHz (1us计一次)
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim2.Init.Period = 0xFFFFFFFF;      // 32位定时器最大值
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    HAL_TIM_IC_Init(&htim2);

    /* 配置通道 1 */
    sConfigIC.ICPolarity = TIM_ICPOLARITY_RISING;
    sConfigIC.ICSelection = TIM_ICSELECTION_DIRECTTI;
    sConfigIC.ICPrescaler = TIM_ICPSC_DIV1;
    sConfigIC.ICFilter = 8;              
    HAL_TIM_IC_ConfigChannel(&htim2, &sConfigIC, TIM_CHANNEL_1);

    HAL_TIM_IC_MspInit(&htim2);
}

void HAL_TIM_IC_MspInit(TIM_HandleTypeDef* htim)
{
    if(htim->Instance == TIM2) {
        /* 1. 开启时钟 */
        __HAL_RCC_TIM2_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();

        GPIO_InitTypeDef GPIO_InitStruct = {0};
        
        /* 2. Echo 引脚配置 (PA5 -> TIM2_CH1) */
        GPIO_InitStruct.Pin = GPIO_PIN_5;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF1_TIM2;    // 注意：TIM2 对应 AF1
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct); 

        /* 3. 中断优先级配置 */
        // 在 FreeRTOS 中，优先级 5 通常是安全的
        HAL_NVIC_SetPriority(TIM2_IRQn, 5, 0);
        HAL_NVIC_EnableIRQ(TIM2_IRQn);

        /* 4. Trig 引脚配置 (PA1 保持不变) */
        GPIO_InitStruct.Pin = GPIO_PIN_1;
        GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    }
}

volatile uint32_t t1 = 0;
volatile uint32_t t2 = 0;
volatile uint8_t  capture_flag = 0;
volatile uint32_t high_level_us = 0;

/* 中断回调函数 */
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM2) {
        if (capture_flag == 0) {
            t1 = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_1);
            capture_flag = 1;
            __HAL_TIM_SET_CAPTUREPOLARITY(htim, TIM_CHANNEL_1, TIM_ICPOLARITY_FALLING);
        } else if (capture_flag == 1) {
            t2 = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_1);
            
            /* 32位定时器几乎不会在测量过程中溢出 */
            if (t2 >= t1) {
                high_level_us = t2 - t1;
            } else {
                high_level_us = (0xFFFFFFFF - t1) + t2;
            }
            
            capture_flag = 2;
            __HAL_TIM_SET_CAPTUREPOLARITY(htim, TIM_CHANNEL_1, TIM_ICPOLARITY_RISING);
        }
    }
}

float Get_Distance(void)
{
    float distance = 0;
    capture_flag = 0;
    high_level_us = 0;

    // 1. 发送 10us 触发脉冲
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);
    delay_us(10); 
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);

    // 2. 开启中断捕获
    HAL_TIM_IC_Start_IT(&htim2, TIM_CHANNEL_1);

    // 3. 超时等待
    // 在 FreeRTOS 任务中，如果 capture_flag 还没变，可以稍微让出 CPU
    uint32_t timeout = 200; // 尝试循环 200 次
    while (capture_flag != 2 && timeout > 0) 
    { 
        timeout--; 
        vTaskDelay(1); // 延时 1ms，给中断留出处理时间，同时防止死等卡死任务
    }

    // 4. 停止捕获，计算距离
    HAL_TIM_IC_Stop_IT(&htim2, TIM_CHANNEL_1);

    if (capture_flag == 2) {
        distance = (high_level_us * 0.034f) / 2.0f;
    } else {
        distance = -1.0f; // 超时标志
    }
    
    return distance;
}

#define WINDOW_SIZE 5  // 窗口大小，建议 5-10 之间
float Better_Filter(float new_sample)
{
    static float buffer[WINDOW_SIZE];
    static int idx = 0;
    
    buffer[idx] = new_sample;
    idx = (idx + 1) % WINDOW_SIZE;
    
    // 拷贝一份数据用于排序
    float temp[WINDOW_SIZE];
    for(int i = 0; i<sizeof(buffer); i++)
    {
        temp[i] = buffer[i];
    }
    
    // 排序（简单冒泡）
    for(int i=0; i<WINDOW_SIZE-1; i++){
        for(int j=0; j<WINDOW_SIZE-1-i; j++){
            if(temp[j] > temp[j+1]){
                float t = temp[j]; temp[j] = temp[j+1]; temp[j+1] = t;
            }
        }
    }
    
    // 去掉头尾，取中间部分的平均值
    float final_sum = 0;
    for(int i=1; i<WINDOW_SIZE-1; i++){
        final_sum += temp[i];
    }
    
    return final_sum / (WINDOW_SIZE - 2);
}

//舵机程序
TIM_HandleTypeDef htim1;
void MX_TIM1_PWM_Init(void)
{
    TIM_OC_InitTypeDef sConfigOC = {0};

    htim1.Instance = TIM1;
    /* 修正：TIM1 属于 APB2(168MHz)，所以预分频要设为 168-1 才能得到 1MHz 计数频率 */
    htim1.Init.Prescaler = 168 - 1;          // 168MHz / 168 = 1MHz (1us/tick)
    htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim1.Init.Period = 20000 - 1;         // 20000us = 20ms
    htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim1.Init.RepetitionCounter = 0;      // TIM1 是高级定时器，建议显式清零此项
    HAL_TIM_PWM_Init(&htim1);

    sConfigOC.OCMode = TIM_OCMODE_PWM1;
    sConfigOC.Pulse = 500;                 // 0.5ms -> 0°
    sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
    sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH; // 高级定时器相关配置
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
    sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
    HAL_TIM_PWM_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_1);

    /* 对于 TIM1 高级定时器，Start 内部会自动使能 MOE(主输出使能) */
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1); 
}

void HAL_TIM_PWM_MspInit(TIM_HandleTypeDef *htim)
{
    if(htim->Instance == TIM1)  // 判断是不是 TIM1 在调用我
    {
        /* 1. 开启时钟 */
        __HAL_RCC_TIM1_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();

        /* 2. 配置引脚 */
        GPIO_InitTypeDef GPIO_InitStruct = {0};
        GPIO_InitStruct.Pin = GPIO_PIN_8;             // 比如 PA8
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;       // 复用推挽输出
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF1_TIM1;    // 关联到 TIM1
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    }
}

/**
 * @brief 设置舵机角度
 * @param angle: 0 到 180
 */
void Set_Servo_Angle(float angle)
{
    if (angle > 180) angle = 180;
    if (angle < 0) angle = 0;

    // 映射公式：CCR = 500 + (angle / 180.0) * (2500 - 500)
    uint32_t compare_value = (uint32_t)(500 + (angle * 2000.0f / 180.0f));
    
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, compare_value);
}
