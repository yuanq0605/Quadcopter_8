/**
  ******************************************************************************
  * @file    motor.c
  * @brief   四路电调 PWM 输出驱动
  ******************************************************************************
  * 由 test/PCB_test/Core/Src/esc_test.c 拆出：那里“输出”与“解锁判断”写在一起，
 * 这里只保留输出部分，解锁判断搬到应用层的 app_state.c。
 * 加速时沿用原代码的爬坡规则：每 50ms 最多增加一格（10us），防止油门突变。
 * 与原代码不同的一点：减速时立即下降，不爬坡。这样停机请求
  * 与保护停机都能在一个控制周期内回到最低油门（报告 NFR02 要求 100ms 内）。
  */
#include "motor.h"

static Motor_Status_t motor_status;
static uint32_t motor_ramp_tick;

/**
  * @brief  把脉宽限制在最低油门与台架限值之间
  */
uint16_t Motor_ClampPulse(uint16_t pulse_us)
{
    if (pulse_us < MOTOR_PWM_MIN_US)
    {
        return MOTOR_PWM_MIN_US;
    }
    if (pulse_us > MOTOR_PWM_MAX_US)
    {
        return MOTOR_PWM_MAX_US;
    }
    return pulse_us;
}

/**
  * @brief  把四路比较寄存器写成当前脉宽
  */
static void Motor_ApplyPulse(void)
{
    uint16_t counts[MOTOR_CHANNEL_COUNT];
    uint8_t i;

    for (i = 0U; i < MOTOR_CHANNEL_COUNT; i++)
    {
        counts[i] = MOTOR_PWM_COUNTS(motor_status.pulse_us[i]);
    }
    __HAL_TIM_SET_COMPARE(&MOTOR_TIM_HANDLE, TIM_CHANNEL_1, counts[0]);
    __HAL_TIM_SET_COMPARE(&MOTOR_TIM_HANDLE, TIM_CHANNEL_2, counts[1]);
    __HAL_TIM_SET_COMPARE(&MOTOR_TIM_HANDLE, TIM_CHANNEL_3, counts[2]);
    __HAL_TIM_SET_COMPARE(&MOTOR_TIM_HANDLE, TIM_CHANNEL_4, counts[3]);
}

void Motor_Init(void)
{
    motor_status.pwm_ready = 1U;
    for (uint8_t i = 0U; i < MOTOR_CHANNEL_COUNT; i++)
    {
        /* 上电先输出最低油门，再启动定时器，避免电调看到高于最低油门的信号 */
        motor_status.pulse_us[i] = MOTOR_PWM_MIN_US;
        motor_status.target_us[i] = MOTOR_PWM_MIN_US;
    }
    Motor_ApplyPulse();

    if (HAL_TIM_PWM_Start(&MOTOR_TIM_HANDLE, TIM_CHANNEL_1) != HAL_OK) motor_status.pwm_ready = 0U;
    if (HAL_TIM_PWM_Start(&MOTOR_TIM_HANDLE, TIM_CHANNEL_2) != HAL_OK) motor_status.pwm_ready = 0U;
    if (HAL_TIM_PWM_Start(&MOTOR_TIM_HANDLE, TIM_CHANNEL_3) != HAL_OK) motor_status.pwm_ready = 0U;
    if (HAL_TIM_PWM_Start(&MOTOR_TIM_HANDLE, TIM_CHANNEL_4) != HAL_OK) motor_status.pwm_ready = 0U;
    motor_ramp_tick = HAL_GetTick();
}

/**
  * @brief  四路立即回到最低油门（对应报告的 MOTOR_SetLowAll）
  */
void Motor_SetLowAll(void)
{
    for (uint8_t i = 0U; i < MOTOR_CHANNEL_COUNT; i++)
    {
        motor_status.pulse_us[i] = MOTOR_PWM_MIN_US;
        motor_status.target_us[i] = MOTOR_PWM_MIN_US;
    }
    Motor_ApplyPulse();
}

/**
  * @brief  设置一路的目标脉宽，立即生效（对应报告的 MOTOR_SetChannel）
  */
void Motor_SetChannel(uint8_t channel, uint16_t pulse_us)
{
    if (channel >= MOTOR_CHANNEL_COUNT)
    {
        return;
    }
    motor_status.target_us[channel] = Motor_ClampPulse(pulse_us);
    motor_status.pulse_us[channel] = motor_status.target_us[channel];
    Motor_ApplyPulse();
}

/**
  * @brief  四路设置同一个目标脉宽，立即生效
  */
void Motor_SetAll(uint16_t pulse_us)
{
    uint16_t value = Motor_ClampPulse(pulse_us);
    for (uint8_t i = 0U; i < MOTOR_CHANNEL_COUNT; i++)
    {
        motor_status.target_us[i] = value;
        motor_status.pulse_us[i] = value;
    }
    Motor_ApplyPulse();
}

/**
  * @brief  一路设置目标脉宽，加速时按爬坡规则逐步到达，减速时立即到达
  */
void Motor_SetChannelRamp(uint8_t channel, uint16_t pulse_us)
{
    uint16_t value;

    if (channel >= MOTOR_CHANNEL_COUNT)
    {
        return;
    }
    value = Motor_ClampPulse(pulse_us);
    motor_status.target_us[channel] = value;
    if (value < motor_status.pulse_us[channel])
    {
        motor_status.pulse_us[channel] = value;
        Motor_ApplyPulse();
    }
}

/**
  * @brief  四路设置同一个目标脉宽，加速时按爬坡规则逐步到达，减速时立即到达
  */
void Motor_SetAllRamp(uint16_t pulse_us)
{
    uint16_t value = Motor_ClampPulse(pulse_us);
    uint8_t drop = 0U;

    for (uint8_t i = 0U; i < MOTOR_CHANNEL_COUNT; i++)
    {
        motor_status.target_us[i] = value;
        if (value < motor_status.pulse_us[i])
        {
            motor_status.pulse_us[i] = value;
            drop = 1U;
        }
    }
    if (drop != 0U)
    {
        Motor_ApplyPulse();
    }
}

/**
  * @brief  主循环每个控制周期调用：把当前脉宽向目标脉宽推进
  */
void Motor_Task(uint32_t now)
{
    uint8_t changed = 0U;

    if ((uint32_t)(now - motor_ramp_tick) < MOTOR_RAMP_STEP_MS)
    {
        return;
    }
    motor_ramp_tick = now;

    for (uint8_t i = 0U; i < MOTOR_CHANNEL_COUNT; i++)
    {
        if (motor_status.pulse_us[i] < motor_status.target_us[i])
        {
            motor_status.pulse_us[i] = (uint16_t)(motor_status.pulse_us[i] + MOTOR_RAMP_STEP_US);
            if (motor_status.pulse_us[i] > motor_status.target_us[i])
            {
                motor_status.pulse_us[i] = motor_status.target_us[i];
            }
            changed = 1U;
        }
    }
    if (changed != 0U)
    {
        Motor_ApplyPulse();
    }
}

const Motor_Status_t *Motor_GetStatus(void)
{
    return &motor_status;
}
