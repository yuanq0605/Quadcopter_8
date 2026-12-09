/**
  ******************************************************************************
  * @file    app_display.h
  * @brief   OLED 人机界面（报告中的 OLED_HMI）
  ******************************************************************************
  * 显示内容与遥测同源（都取 MainCtrl_GetStatus），保证屏上数据与上行数据一致。
  * 刷新分两步：每 OLED_UPDATE_MS 重画一次显存；每个控制周期只把 32 列显存
  * 推送到屏幕（约 1.1ms），整屏 32 片、约 320ms 刷完，不挤占 10ms 控制周期。
  */
#ifndef __APP_DISPLAY_H
#define __APP_DISPLAY_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"

void Display_Init(void);
void Display_Task(uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* __APP_DISPLAY_H */
