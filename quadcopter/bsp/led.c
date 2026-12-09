/**
  ******************************************************************************
  * @file    led.c
  * @brief   板载指示灯驱动
  ******************************************************************************
  * 挑战点1 和挑战点9 用汇编直接写 RCC_AHB1ENR、GPIOA_MODER、GPIOA_BSRR 来点灯，
  * 这里改为：引脚模式由 CubeMX 生成的 MX_GPIO_Init() 配置，运行时只用 HAL_GPIO_WritePin()
  * 写 BSRR，效果与汇编版一致。
  */
#include "led.h"

void LED_Init(void)
{
    LED_Off();
}

void LED_On(void)
{
    HAL_GPIO_WritePin(LED_GPIO_PORT, LED_GPIO_PIN, GPIO_PIN_SET);
}

void LED_Off(void)
{
    HAL_GPIO_WritePin(LED_GPIO_PORT, LED_GPIO_PIN, GPIO_PIN_RESET);
}

void LED_Toggle(void)
{
    HAL_GPIO_TogglePin(LED_GPIO_PORT, LED_GPIO_PIN);
}
