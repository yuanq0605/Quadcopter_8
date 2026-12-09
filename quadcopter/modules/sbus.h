/**
  ******************************************************************************
  * @file    sbus.h
  * @brief   SBUS 遥控接收：USART6 + DMA + 空闲中断，单缓冲（挑战点8 的接收方案，C 语言实现）
  ******************************************************************************
  */
#ifndef __SBUS_H
#define __SBUS_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"

typedef struct
{
    uint16_t channels[SBUS_CHANNEL_COUNT];  /* 16 路，每路 0~2047，中位约 1024 */
    uint8_t ch17;
    uint8_t ch18;
    uint8_t frame_lost;                     /* 标志字节 bit2 */
    uint8_t failsafe;                       /* 标志字节 bit3，接收机失控保护 */
    uint8_t link_ok;                        /* 1 = 超时阈值内收到过合法帧 */
    uint32_t frame_count;                   /* 合法帧计数 sbus_ok_cnt */
    uint32_t last_valid_ms;                 /* 最近一帧合法帧的时刻 */
    uint32_t bad_cnt;                       /* 帧头帧尾不符的帧数 */
    uint32_t err_cnt;                       /* 长度不足的帧与串口错误 */
    uint32_t drop_cnt;                      /* 上一帧未取走而丢弃的帧 */
    uint32_t flag_cnt;                      /* 带丢帧或失控标志、因此不作数的帧 */
} SBUS_Status_t;

void SBUS_Init(void);
void SBUS_Task(void);
void SBUS_GetStatusSnapshot(SBUS_Status_t *status);
void SBUS_RxEventCallback(uint16_t size);
void SBUS_ErrorCallback(void);

extern DMA_HandleTypeDef hdma_sbus_rx;      /* 供 stm32f4xx_it.c 的 DMA 中断入口使用 */

#ifdef __cplusplus
}
#endif

#endif /* __SBUS_H */
