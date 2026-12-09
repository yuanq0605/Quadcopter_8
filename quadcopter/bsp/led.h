/**
  ******************************************************************************
  * @file    led.h
  * @brief   板载指示灯（挑战点1 的 PA5 / LD2），C 语言版本
  ******************************************************************************
  */
#ifndef __LED_H
#define __LED_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"

void LED_Init(void);
void LED_On(void);
void LED_Off(void);
void LED_Toggle(void);

#ifdef __cplusplus
}
#endif

#endif /* __LED_H */
