#include "esc_test.h"
#include "sbus.h"
#include "tim.h"

static ESC_Status_t esc_status;
static uint8_t throttle_low_tracking;
static uint8_t throttle_low_seen;
static uint8_t esc_armed;
static uint16_t esc_current_pulse;
static uint32_t esc_ramp_tick;
static uint32_t throttle_low_since;

static uint16_t ESC_MapThrottle(uint16_t channel)
{
  if (channel <= ESC_TEST_THROTTLE_LOW_MAX)
  {
    return ESC_TEST_PULSE_MIN_COUNTS;
  }
  if (channel > ESC_TEST_THROTTLE_HIGH_MAX)
  {
    channel = ESC_TEST_THROTTLE_HIGH_MAX;
  }

  uint32_t input_range =
      ESC_TEST_THROTTLE_HIGH_MAX - ESC_TEST_THROTTLE_LOW_MAX;
  uint32_t output_range =
      ESC_TEST_PULSE_MAX_COUNTS - ESC_TEST_PULSE_MIN_COUNTS;
  return (uint16_t)(ESC_TEST_PULSE_MIN_COUNTS +
      (((uint32_t)(channel - ESC_TEST_THROTTLE_LOW_MAX) * output_range) /
       input_range));
}

static void ESC_ApplyPulse(uint16_t pulse_counts)
{
  for (uint8_t i = 0; i < 4U; i++)
  {
    esc_status.pulse_counts[i] = pulse_counts;
  }

  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, pulse_counts);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, pulse_counts);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, pulse_counts);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, pulse_counts);
}

void ESC_Init(void)
{
  throttle_low_tracking = 0U;
  throttle_low_seen = 0U;
  esc_armed = 0U;
  esc_current_pulse = ESC_TEST_PULSE_MIN_COUNTS;
  esc_ramp_tick = HAL_GetTick();
  throttle_low_since = 0U;
  esc_status.pwm_ready = 1U;
  for (uint8_t i = 0; i < 4; i++)
  {
    esc_status.pulse_counts[i] = ESC_TEST_PULSE_MIN_COUNTS;
  }
  esc_status.safe_mode = 1;

  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, ESC_TEST_PULSE_MIN_COUNTS);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, ESC_TEST_PULSE_MIN_COUNTS);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, ESC_TEST_PULSE_MIN_COUNTS);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, ESC_TEST_PULSE_MIN_COUNTS);

  if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK) esc_status.pwm_ready = 0U;
  if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2) != HAL_OK) esc_status.pwm_ready = 0U;
  if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3) != HAL_OK) esc_status.pwm_ready = 0U;
  if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4) != HAL_OK) esc_status.pwm_ready = 0U;
}

void ESC_Task(void)
{
  throttle_low_tracking = 0U;
  throttle_low_seen = 0U;
  esc_armed = 0U;
  esc_status.safe_mode = 1U;
  esc_current_pulse = ESC_TEST_PULSE_MIN_COUNTS;
  throttle_low_since = 0U;
  ESC_ApplyPulse(ESC_TEST_PULSE_MIN_COUNTS);
}

void ESC_SBUS_TestTask(void)
{
  SBUS_Status_t sbus;
  SBUS_GetStatusSnapshot(&sbus);
  uint32_t now = HAL_GetTick();
  uint16_t throttle = sbus.channels[ESC_TEST_THROTTLE_CHANNEL];

  if (!esc_status.pwm_ready || !sbus.valid || sbus.failsafe ||
      sbus.frame_lost ||
      throttle < ESC_TEST_THROTTLE_MIN ||
      throttle > ESC_TEST_THROTTLE_HIGH_MAX)
  {
    throttle_low_tracking = 0U;
    throttle_low_seen = 0U;
    esc_armed = 0U;
  }
  else if (!esc_armed && throttle <= ESC_TEST_THROTTLE_LOW_MAX)
  {
    if (!throttle_low_tracking)
    {
      throttle_low_tracking = 1U;
      throttle_low_since = now;
    }
    if ((uint32_t)(now - throttle_low_since) >= ESC_TEST_LOW_HOLD_MS)
    {
      throttle_low_seen = 1U;
    }
  }
  else
  {
    if (esc_armed && throttle <= ESC_TEST_THROTTLE_LOW_MAX)
    {
      throttle_low_tracking = 1U;
      throttle_low_seen = 0U;
      throttle_low_since = now;
      esc_armed = 0U;
    }
    else if (!esc_armed && throttle > ESC_TEST_THROTTLE_LOW_MAX)
    {
      if (throttle_low_seen)
      {
        esc_armed = 1U;
        throttle_low_seen = 0U;
        throttle_low_tracking = 0U;
      }
      else
      {
        throttle_low_tracking = 0U;
      }
    }
  }

  if (!esc_armed)
  {
    esc_current_pulse = ESC_TEST_PULSE_MIN_COUNTS;
    esc_ramp_tick = now;
  }
  else if ((uint32_t)(now - esc_ramp_tick) >= ESC_TEST_RAMP_STEP_MS)
  {
    uint16_t target_pulse = ESC_MapThrottle(throttle);
    if (esc_current_pulse < target_pulse)
    {
      esc_current_pulse++;
    }
    else if (esc_current_pulse > target_pulse)
    {
      esc_current_pulse--;
    }
    esc_ramp_tick = now;
  }

  esc_status.safe_mode = (uint8_t)!esc_armed;
  ESC_ApplyPulse(esc_current_pulse);
}

const ESC_Status_t *ESC_GetStatus(void)
{
  return &esc_status;
}
