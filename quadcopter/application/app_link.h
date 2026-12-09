/**
  ******************************************************************************
  * @file    app_link.h
  * @brief   蓝牙链路：ASCII 命令解析与遥测（报告中的 BLE_Link）
  ******************************************************************************
  * 协议：一行一条命令，换行结束，长度不超过 64 字节（含结束符）。
  *       命令字 STATUS / ARM / DISARM / CAL / TEST / SET，大小写不敏感。
  *       解析按“长度 → 命令字 → 参数个数 → 参数范围”四级过滤，任一级失败
  *       立即返回 ERR，且不改变状态与参数（报告 E05 / E08）。
  */
#ifndef __APP_LINK_H
#define __APP_LINK_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"

void Link_Init(void);
void Link_Task(uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* __APP_LINK_H */
