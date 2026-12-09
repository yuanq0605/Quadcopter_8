/**
  ******************************************************************************
  * @file    timebase.c
  * @brief   时基驱动
  ******************************************************************************
  * 毫秒计数直接使用 HAL 的 SysTick（HAL_GetTick），这里只补充三件事：
  *   1. 在 SysTick 中断里每 10ms 置一次周期标志，主循环看到标志才执行控制周期；
  *   2. 用 DWT 的周期计数器测量一段代码用了多少个 CPU 周期，用于判断控制周期超时；
  *   3. 提供 GPIO 模拟 I2C 使用的微秒级忙延时。
  */
#include "timebase.h"

static volatile uint8_t flag_10ms;
static uint8_t tick_divider;

void Timebase_Init(void)
{
    /* 使能 DWT 周期计数器：先打开跟踪单元，再清零并启动计数 */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    flag_10ms = 0U;
    tick_divider = 0U;
}

/**
  * @brief  在 SysTick 中断里调用，每 1ms 一次
  */
void Timebase_OnSysTick(void)
{
    tick_divider++;
    if (tick_divider >= PERIOD_CONTROL_MS)
    {
        tick_divider = 0U;
        /* 标志还没被主循环取走就又到了下一个周期，说明主循环已经超时 */
        if (flag_10ms != 0U)
        {
            flag_10ms = 2U;
        }
        else
        {
            flag_10ms = 1U;
        }
    }
}

/**
  * @brief  取走 10ms 周期标志
  * @retval 0：没有新的周期；1：正常到时；2：到时且上一个周期曾被错过
  */
uint8_t Timebase_Consume10ms(void)
{
    uint8_t value = flag_10ms;
    flag_10ms = 0U;
    return value;
}

/**
  * @brief  读取当前 CPU 周期计数
  */
uint32_t Timebase_NowCycles(void)
{
    return DWT->CYCCNT;
}

/**
  * @brief  计算 from start_cycles 到现在经过的 CPU 周期数
  */
uint32_t Timebase_CyclesSince(uint32_t start_cycles)
{
    return DWT->CYCCNT - start_cycles;
}

/**
  * @brief  微秒级忙延时，供 GPIO 模拟 I2C 使用
  */
void Timebase_DelayUs(uint32_t us)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t wait = us * BOARD_CYCLES_PER_US;
    while ((DWT->CYCCNT - start) < wait)
    {
    }
}
