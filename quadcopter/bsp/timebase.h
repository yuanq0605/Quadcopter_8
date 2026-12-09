/**
  ******************************************************************************
  * @file    timebase.h
  * @brief   时基：毫秒计数、10ms 周期标志与周期测量
  ******************************************************************************
  */
#ifndef __TIMEBASE_H
#define __TIMEBASE_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"

void Timebase_Init(void);
void Timebase_OnSysTick(void);
uint8_t Timebase_Consume10ms(void);
uint32_t Timebase_NowCycles(void);
uint32_t Timebase_CyclesSince(uint32_t start_cycles);
void Timebase_DelayUs(uint32_t us);

#ifdef __cplusplus
}
#endif

#endif /* __TIMEBASE_H */
