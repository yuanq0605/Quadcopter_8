/**
  ******************************************************************************
  * @file    app_sched.h
  * @brief   初始化与主循环调度入口
  ******************************************************************************
  * main.c 只需要两处调用：
  *   1. 在 USER CODE BEGIN 2 里调用 App_Init()；
  *   2. 在 CubeMX 生成的 while(1) 的 USER CODE BEGIN 3 里反复调用 App_Loop()。
  * App_Loop() 每次执行一个 10ms 控制周期，没有到点就直接返回，所以保留生成的
  * while(1) 即可，CubeMX 重新生成代码不会破坏这部分结构。
  */
#ifndef __APP_SCHED_H
#define __APP_SCHED_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"

void App_Init(void);
void App_Loop(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_SCHED_H */
