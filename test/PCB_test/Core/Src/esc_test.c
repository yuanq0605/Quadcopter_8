#include "esc_test.h"
#include "tim.h"
#include "sbus.h"

static ESC_Status_t esc_status;

static uint16_t Clamp(uint16_t value)
{
  if (value < 100) return 100;
  if (value > 120) return 120;
  return value;
}

static uint16_t MapChannel(uint16_t channel)
{
  if (channel < 172) channel = 172;
  if (channel > 1811) channel = 1811;
  return 100 + (uint16_t)(((uint32_t)(channel - 172) * 20U) / 1639U);
}

void ESC_Init(void)
{
  for (uint8_t i = 0; i < 4; i++)
  {
    esc_status.pulse_counts[i] = 100;
  }
  esc_status.safe_mode = 1;

  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 100);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 100);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 100);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, 100);

  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2);
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3);
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4);
}

void ESC_Task(void)
{
  const SBUS_Status_t *sbus = SBUS_GetStatus();
  for (uint8_t i = 0; i < 4; i++)
  {
    esc_status.pulse_counts[i] = sbus->valid ? Clamp(MapChannel(sbus->channels[i])) : 100;
  }
  esc_status.safe_mode = !sbus->valid;

  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, esc_status.pulse_counts[0]);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, esc_status.pulse_counts[1]);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, esc_status.pulse_counts[2]);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, esc_status.pulse_counts[3]);
}

const ESC_Status_t *ESC_GetStatus(void)
{
  return &esc_status;
}
