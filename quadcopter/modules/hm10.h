/**
  ******************************************************************************
  * @file    hm10.h
  * @brief   HM-10 蓝牙串口链路（收发部分来自 test/PCB_test/Core/Src/hm10.c）
  ******************************************************************************
  */
#ifndef __HM10_H
#define __HM10_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"

typedef struct
{
    uint32_t rx_count;        /* 收到的字节数 */
    uint32_t rx_dropped;      /* 接收环形缓冲区满而丢弃的字节数 */
    uint32_t tx_error_count;  /* 发送队列满或串口发送失败的次数 */
    uint32_t tx_lines;        /* 已发出的行数 */
    uint8_t ready;            /* 1 = 接收已启动 */
} HM10_Status_t;

void HM10_Init(void);
void HM10_RxCpltCallback(void);
void HM10_TxCpltCallback(void);
void HM10_ErrorCallback(void);

uint8_t HM10_ReadLine(char *line, uint8_t max_len);
uint8_t HM10_SendLine(const char *text);
uint8_t HM10_SendString(const char *text);
uint8_t HM10_TxFree(void);
void HM10_TxTask(void);
const HM10_Status_t *HM10_GetStatus(void);

#ifdef __cplusplus
}
#endif

#endif /* __HM10_H */
