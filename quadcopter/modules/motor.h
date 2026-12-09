/**
  ******************************************************************************
  * @file    motor.h
  * @brief   四路电调 PWM 输出（来自 test/PCB_test/Core/Src/esc_test.c，其解锁逻辑回到挑战点6）
  ******************************************************************************
  * 驱动只负责“输出多少脉宽”，不做任何状态判断；状态判断在应用层。
  */
#ifndef __MOTOR_H
#define __MOTOR_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"
#include "tim.h"

typedef struct
{
    uint16_t pulse_us[MOTOR_CHANNEL_COUNT];  /* 四路当前脉宽，单位 us */
    uint16_t target_us[MOTOR_CHANNEL_COUNT]; /* 四路目标脉宽，单位 us */
    uint8_t pwm_ready;                       /* 1 = 四路 PWM 已启动 */
} Motor_Status_t;

void Motor_Init(void);
void Motor_SetLowAll(void);
void Motor_SetChannel(uint8_t channel, uint16_t pulse_us);
void Motor_SetAll(uint16_t pulse_us);
void Motor_SetChannelRamp(uint8_t channel, uint16_t pulse_us);
void Motor_SetAllRamp(uint16_t pulse_us);
void Motor_Task(uint32_t now);
uint16_t Motor_ClampPulse(uint16_t pulse_us);
const Motor_Status_t *Motor_GetStatus(void);

#ifdef __cplusplus
}
#endif

#endif /* __MOTOR_H */
