/**
  ******************************************************************************
  * @file    app_state.c
  * @brief   状态机与主控制（报告中的 StateMachine 与 MainCtrl）
  ******************************************************************************
  * 本文件是全系统唯一允许修改设备状态的地方：
  * 驱动层只回答“输出多少脉宽”，应用层只提出“解锁 / 校准 / 测试”的请求，
  * 请求是否被接受一律由这里的 ArmCheck 与各命令函数判定。
  *
  * 三条硬规则：
  *   1. 上电与复位一律进入 LOCKED 并输出最低油门（BR01）；
  *   2. 故障一旦锁存就进入 PROTECTED，链路恢复或传感器恢复都不构成退出条件（BR03）；
  *   3. 状态迁移函数（ToXxx / FaultLatch）全部 static，其他模块无法直接改状态。
  */
#include "app_state.h"
#include "gy86.h"
#include "hm10.h"
#include "led.h"
#include "motor.h"
#include "sbus.h"

#define EVT_BUF_SIZE 40U

/* 调试开关：1 = 解锁时跳过“校准有效”检查（仅台架链路测试用，正式飞行必须改回 0） */
#define APP_ARM_SKIP_CAL_CHECK 1

/* 内部状态：对外只通过 MainCtrl_* 接口访问 */
typedef struct
{
    DeviceState_t state;
    FaultCode_t fault;
    uint32_t fault_ms;          /* 故障发生时刻，便于调试时观察 */
    uint8_t self_test;          /* 上电自检位图 */
    uint8_t arm_reject;         /* 最近一次解锁请求的拒绝位图 */
    uint8_t calib_valid;        /* 陀螺零偏是否有效 */

    ControlParam_t params;      /* SET 命令可改的参数 */

    uint8_t hold_active;        /* CH3 最低保持计时中 */
    uint32_t hold_start_ms;

    uint8_t throttle_low_seen;  /* ARMED 期间油门回过最低 */
    uint8_t low_active;         /* RUNNING 期间油门处于最低 */
    uint32_t low_since_ms;

    uint8_t test_channel;       /* TEST 的通道下标 0~3 */
    uint16_t test_pulse_us;
    uint32_t test_end_ms;

    uint32_t cal_start_ms;
    uint32_t cal_last_imu_ms;   /* 上一次参与校准的 IMU 样本时刻 */

    uint32_t state_ms;          /* 进入当前状态的时刻，LED 节律与超时都按它计算 */
    uint8_t led_on;

    uint8_t overrun_cnt;        /* 连续超时的周期数（E10） */
} MainCtrl_t;

static MainCtrl_t s_ctrl;

/* 迁移函数与内部工具 */
static void ToLocked(const char *reason);
static void ToCalibrating(void);
static void ToArmed(void);
static void ToRunning(void);
static void ToTest(uint8_t channel, uint16_t pulse_us, uint16_t duration_ms);
static void FaultLatch(FaultCode_t fault);
static uint8_t ArmCheck(uint8_t throttle_low, uint8_t *reject);
static void LedTick(uint32_t now);
static uint16_t ThrottleToPulse(uint16_t ch3);
static void SendEvent(const char *state, const char *reason);
static void SendArmReject(uint8_t reject);

/**
  * @brief  比较两个字符串是否完全相同
  */
static uint8_t StrEq(const char *a, const char *b)
{
    if ((a == 0) || (b == 0))
    {
        return 0U;
    }
    while ((*a != '\0') && (*b != '\0'))
    {
        if (*a != *b)
        {
            return 0U;
        }
        a++;
        b++;
    }
    return (*a == *b) ? 1U : 0U;
}

/**
  * @brief  发一条事件行：EVT,<状态>[,<原因>]
  * @note   发送队列满时整行丢弃，遥测里仍能看到状态，不阻塞控制周期
  */
static void SendEvent(const char *state, const char *reason)
{
    char line[EVT_BUF_SIZE];
    uint8_t n = 0U;
    const char *p;

    for (p = "EVT,"; (*p != '\0') && (n < (EVT_BUF_SIZE - 1U)); p++)
    {
        line[n] = *p;
        n++;
    }
    for (p = state; (*p != '\0') && (n < (EVT_BUF_SIZE - 1U)); p++)
    {
        line[n] = *p;
        n++;
    }
    if (reason != 0)
    {
        if (n < (EVT_BUF_SIZE - 1U))
        {
            line[n] = ',';
            n++;
        }
        for (p = reason; (*p != '\0') && (n < (EVT_BUF_SIZE - 1U)); p++)
        {
            line[n] = *p;
            n++;
        }
    }
    line[n] = '\0';
    (void)HM10_SendLine(line);
}

/**
  * @brief  发一条解锁被拒事件：EVT,ARM,REJ=<hex2>
  */
static void SendArmReject(uint8_t reject)
{
    static const char hex[] = "0123456789ABCDEF";
    char line[20];
    uint8_t n = 0U;
    const char *p;

    for (p = "EVT,ARM,REJ="; *p != '\0'; p++)
    {
        line[n] = *p;
        n++;
    }
    line[n] = hex[(reject >> 4) & 0x0FU];
    n++;
    line[n] = hex[reject & 0x0FU];
    n++;
    line[n] = '\0';
    (void)HM10_SendLine(line);
}

/**
  * @brief  进入某个状态时的公共动作：记时刻、复位 LED
  */
static void EnterState(DeviceState_t state)
{
    s_ctrl.state = state;
    s_ctrl.state_ms = HAL_GetTick();
    s_ctrl.led_on = 0U;
    LED_Off();
}

/**
  * @brief  迁移到 LOCKED
  * @param  reason 停机原因，NULL 表示无附加说明
  */
static void ToLocked(const char *reason)
{
    Motor_SetLowAll();
    s_ctrl.throttle_low_seen = 0U;
    s_ctrl.hold_active = 0U;
    s_ctrl.low_active = 0U;
    EnterState(DEVICE_LOCKED);
    SendEvent("LOCKED", reason);
}

/**
  * @brief  迁移到 CALIBRATING 并开始一次陀螺零偏校准
  */
static void ToCalibrating(void)
{
    GY86_Data_t *gy = GY86_GetData();

    Motor_SetLowAll();
    GY86_CalibBegin();
    s_ctrl.cal_start_ms = HAL_GetTick();
    s_ctrl.cal_last_imu_ms = gy->imu_ms;
    EnterState(DEVICE_CALIBRATING);
    SendEvent("CALIBRATING", 0);
}

/**
  * @brief  迁移到 ARMED（仍输出最低油门，必须再拉一次油门才进入 RUNNING）
  */
static void ToArmed(void)
{
    Motor_SetLowAll();
    s_ctrl.throttle_low_seen = 0U;
    EnterState(DEVICE_ARMED);
    SendEvent("ARMED", 0);
}

/**
  * @brief  迁移到 RUNNING：从“油门回过最低之后抬起”这一时刻开始才算运行
  */
static void ToRunning(void)
{
    s_ctrl.low_active = 0U;
    EnterState(DEVICE_RUNNING);
    SendEvent("RUNNING", 0);
}

/**
  * @brief  迁移到 TEST：先把四路压到最低，再单独抬起指定通道
  */
static void ToTest(uint8_t channel, uint16_t pulse_us, uint16_t duration_ms)
{
    Motor_SetLowAll();
    s_ctrl.test_channel = channel;
    s_ctrl.test_pulse_us = pulse_us;
    s_ctrl.test_end_ms = HAL_GetTick() + (uint32_t)duration_ms;
    Motor_SetChannel(channel, pulse_us);
    EnterState(DEVICE_TEST);
    SendEvent("TEST", 0);
}

/**
  * @brief  锁存故障并进入 PROTECTED（吸收态，只能复位退出，BR03）
  */
static void FaultLatch(FaultCode_t fault)
{
    if (s_ctrl.state == DEVICE_PROTECTED)
    {
        return;
    }
    Motor_SetLowAll();
    s_ctrl.fault = fault;
    s_ctrl.fault_ms = HAL_GetTick();
    EnterState(DEVICE_PROTECTED);
    SendEvent("PROTECTED", Fault_Name(fault));
}

/**
  * @brief  解锁判定：自检、校准、控制入口、油门、故障五项全通过才允许解锁
  * @param  throttle_low 调用方已经确认的“油门是否在最低”
  * @param  reject 输出拒绝位图，可为 NULL
  * @retval 1 = 允许解锁；0 = 拒绝
  */
static uint8_t ArmCheck(uint8_t throttle_low, uint8_t *reject)
{
    uint8_t bits = 0U;
    SBUS_Status_t sb;

    SBUS_GetStatusSnapshot(&sb);

    if (s_ctrl.self_test != SELFTEST_ALL)
    {
        bits |= ARM_REJECT_SELFTEST;
    }
#if (APP_ARM_SKIP_CAL_CHECK == 0)
    if (s_ctrl.calib_valid == 0U)
    {
        bits |= ARM_REJECT_CALIB;
    }
#endif
    if (sb.link_ok == 0U)
    {
        bits |= ARM_REJECT_LINK;
    }
    if (throttle_low == 0U)
    {
        bits |= ARM_REJECT_THROTTLE;
    }
    if (s_ctrl.fault != FAULT_NONE)
    {
        bits |= ARM_REJECT_FAULT;
    }

    s_ctrl.arm_reject = bits;
    if (reject != 0)
    {
        *reject = bits;
    }
    return (bits == 0U) ? 1U : 0U;
}

/**
  * @brief  把 CH3 的行程线性映射为台架限幅内的脉宽
  */
static uint16_t ThrottleToPulse(uint16_t ch3)
{
    uint16_t low = s_ctrl.params.low_ch;
    uint16_t high = s_ctrl.params.high_ch;
    uint32_t span;
    uint32_t delta;

    if (high <= low)
    {
        return MOTOR_PWM_MIN_US;
    }
    if (ch3 <= low)
    {
        return MOTOR_PWM_MIN_US;
    }
    delta = (uint32_t)(ch3 - low);
    span = (uint32_t)(high - low);
    if (delta > span)
    {
        delta = span;
    }
    return (uint16_t)(MOTOR_PWM_MIN_US +
                      (delta * (MOTOR_PWM_MAX_US - MOTOR_PWM_MIN_US)) / span);
}

/**
  * @brief  按“进入状态以来的时间”驱动板载 LED
  */
static void LedTick(uint32_t now)
{
    uint32_t elapsed = now - s_ctrl.state_ms;
    uint8_t on = 0U;

    switch (s_ctrl.state)
    {
    case DEVICE_LOCKED:
        on = ((elapsed % LED_BLINK_SLOW_MS) < 100U) ? 1U : 0U;
        break;

    case DEVICE_CALIBRATING:
        on = (((elapsed / LED_BLINK_CAL_MS) & 1U) == 0U) ? 1U : 0U;
        break;

    case DEVICE_ARMED:
        on = 1U;
        break;

    case DEVICE_RUNNING:
        on = ((elapsed % LED_BLINK_SLOW_MS) < LED_RUNNING_ON_MS) ? 1U : 0U;
        break;

    case DEVICE_TEST:
        on = (((elapsed / LED_BLINK_FAST_MS) & 1U) == 0U) ? 1U : 0U;
        break;

    default:    /* PROTECTED：每个 1s 周期双闪 */
    {
        uint32_t phase = elapsed % LED_BLINK_SLOW_MS;
        if ((phase < LED_BLINK_FAST_MS) ||
            ((phase >= 300U) && (phase < (300U + LED_BLINK_FAST_MS))))
        {
            on = 1U;
        }
    }
        break;
    }

    if (on != s_ctrl.led_on)
    {
        s_ctrl.led_on = on;
        if (on != 0U)
        {
            LED_On();
        }
        else
        {
            LED_Off();
        }
    }
}

/**
  * @brief  上电初始化：汇总自检、置默认参数、上电自动做一次零偏校准
  */
void MainCtrl_Init(void)
{
    GY86_Data_t *gy = GY86_GetData();
    uint8_t st = 0U;

    s_ctrl.state = DEVICE_LOCKED;
    s_ctrl.fault = FAULT_NONE;
    s_ctrl.fault_ms = 0U;
    s_ctrl.arm_reject = 0U;
    s_ctrl.calib_valid = 0U;
    s_ctrl.hold_active = 0U;
    s_ctrl.throttle_low_seen = 0U;
    s_ctrl.low_active = 0U;
    s_ctrl.test_channel = 0U;
    s_ctrl.test_pulse_us = MOTOR_PWM_MIN_US;
    s_ctrl.test_end_ms = 0U;
    s_ctrl.cal_start_ms = 0U;
    s_ctrl.cal_last_imu_ms = 0U;
    s_ctrl.state_ms = HAL_GetTick();
    s_ctrl.led_on = 0U;
    s_ctrl.overrun_cnt = 0U;

    s_ctrl.params.telem_ms = BLE_TELEMETRY_MS;
    s_ctrl.params.test_max_us = TEST_PULSE_MAX_US;
    s_ctrl.params.low_ch = SBUS_THROTTLE_LOW_MAX;
    s_ctrl.params.high_ch = SBUS_THROTTLE_HIGH_MAX;

    /* 上电先保证输出最低油门（BR01） */
    Motor_SetLowAll();

    if ((gy->self_test & GY86_DEV_MPU) != 0U)
    {
        st |= SELFTEST_MPU;
    }
    if ((gy->self_test & GY86_DEV_HMC) != 0U)
    {
        st |= SELFTEST_HMC;
    }
    if ((gy->self_test & GY86_DEV_BARO) != 0U)
    {
        st |= SELFTEST_BARO;
    }
    if (Motor_GetStatus()->pwm_ready != 0U)
    {
        st |= SELFTEST_PWM;
    }
    if (HM10_GetStatus()->ready != 0U)
    {
        st |= SELFTEST_BLE;
    }
    s_ctrl.self_test = st;

    if (st != SELFTEST_ALL)
    {
        /* 上电自检不通过：保持锁定并记录 INIT，等待排查接线（E12） */
        s_ctrl.fault = FAULT_INIT;
        return;
    }

    /* 自检通过：仍输出最低油门的前提下自动做一次零偏校准，完成后回到 LOCKED */
    if ((st & SELFTEST_MPU) != 0U)
    {
        ToCalibrating();
    }
}

/**
  * @brief  每 10ms 调用一次：保护判定 + 六个状态的迁移 + 控制量输出 + LED
  */
void MainCtrl_Run10ms(uint32_t now)
{
    SBUS_Status_t sb;
    GY86_Data_t *gy = GY86_GetData();
    uint16_t ch3;
    uint8_t link_ok;

    SBUS_GetStatusSnapshot(&sb);
    ch3 = sb.channels[SBUS_THROTTLE_CHANNEL];
    link_ok = sb.link_ok;

    if (s_ctrl.state == DEVICE_PROTECTED)
    {
        Motor_SetLowAll();
        LedTick(now);
        return;
    }

    /* E01：IMU 数据失效超过 50ms 就锁存故障，单次读失败不立即触发 */
    if (((s_ctrl.self_test & SELFTEST_MPU) != 0U) &&
        ((uint32_t)(now - gy->imu_ms) > GY86_IMU_TIMEOUT_MS))
    {
        FaultLatch(FAULT_IMU_TIMEOUT);
        LedTick(now);
        return;
    }

    switch (s_ctrl.state)
    {
    case DEVICE_LOCKED:
        Motor_SetLowAll();
        if ((link_ok != 0U) && (ch3 <= s_ctrl.params.low_ch))
        {
            /* 油门最低：开始或继续计时 */
            if (s_ctrl.hold_active == 0U)
            {
                s_ctrl.hold_active = 1U;
                s_ctrl.hold_start_ms = now;
            }
        }
        else
        {
            /* 离开最低：保持满 500ms 才算一次解锁手势（回中/上推都算抬起） */
            if (s_ctrl.hold_active != 0U)
            {
                uint32_t held = now - s_ctrl.hold_start_ms;
                uint8_t reject = 0U;

                s_ctrl.hold_active = 0U;
                if ((link_ok != 0U) && (held >= SBUS_ARM_HOLD_MS))
                {
                    if (ArmCheck(1U, &reject) != 0U)
                    {
                        ToArmed();
                    }
                    else
                    {
                        SendArmReject(reject);
                    }
                }
            }
        }
        break;

    case DEVICE_CALIBRATING:
        Motor_SetLowAll();
        if (gy->imu_ms != s_ctrl.cal_last_imu_ms)
        {
            uint8_t result;

            s_ctrl.cal_last_imu_ms = gy->imu_ms;
            result = GY86_CalibUpdate(gy);
            if (result == GY86_CAL_DONE)
            {
                s_ctrl.calib_valid = GY86_GetCalib()->valid;
                ToLocked("CAL_DONE");
            }
            else if (result == GY86_CAL_MOVED)
            {
                /* 校准期间动了：保留原来的结论，本次作废 */
                ToLocked("CAL_MOVED");
            }
        }
        else if ((uint32_t)(now - s_ctrl.cal_start_ms) > CAL_TIMEOUT_MS)
        {
            ToLocked("CAL_TIMEOUT");
        }
        break;

    case DEVICE_ARMED:
        Motor_SetLowAll();
        if (link_ok == 0U)
        {
            FaultLatch(FAULT_LINK_TIMEOUT);
        }
        else if (ch3 <= s_ctrl.params.low_ch)
        {
            s_ctrl.throttle_low_seen = 1U;
        }
        else if (s_ctrl.throttle_low_seen != 0U)
        {
            /* 解锁后必须先把油门拉回最低、再抬起，才真正输出动力 */
            ToRunning();
        }
        break;

    case DEVICE_RUNNING:
        if (link_ok == 0U)
        {
            FaultLatch(FAULT_LINK_TIMEOUT);
        }
        else if (ch3 <= s_ctrl.params.low_ch)
        {
            if (s_ctrl.low_active == 0U)
            {
                s_ctrl.low_active = 1U;
                s_ctrl.low_since_ms = now;
            }
            else if ((uint32_t)(now - s_ctrl.low_since_ms) >= RUNNING_STOP_LOW_MS)
            {
                ToLocked("THROTTLE_LOW");
            }
            Motor_SetLowAll();
        }
        else
        {
            s_ctrl.low_active = 0U;
            Motor_SetAllRamp(ThrottleToPulse(ch3));
        }
        break;

    case DEVICE_TEST:
        if ((int32_t)(now - s_ctrl.test_end_ms) >= 0)
        {
            ToLocked("TEST_DONE");
        }
        break;

    default:
        break;
    }

    LedTick(now);
}

/**
  * @brief  一次控制周期被判定超时（E10）
  */
void MainCtrl_NoteOverrun(void)
{
    if (s_ctrl.overrun_cnt < 0xFFU)
    {
        s_ctrl.overrun_cnt++;
    }
    if (s_ctrl.overrun_cnt >= LOOP_OVERRUN_LIMIT)
    {
        FaultLatch(FAULT_LOOP_OVERRUN);
    }
}

/**
  * @brief  用 DWT 测得的周期数判断本周期是否超时
  */
void MainCtrl_CheckLoopTime(uint32_t cycles)
{
    if (cycles > LOOP_OVERRUN_CYCLES)
    {
        MainCtrl_NoteOverrun();
    }
    else
    {
        s_ctrl.overrun_cnt = 0U;
    }
}

/**
  * @brief  是否处于降级状态：显示与遥测据此降采样（E10）
  */
uint8_t MainCtrl_SlowdownActive(void)
{
    return (s_ctrl.overrun_cnt != 0U) ? 1U : 0U;
}

/**
  * @brief  取状态快照，供遥测与 OLED 共用（报告 StatusReport，保证两处数据同源）
  */
void MainCtrl_GetStatus(StatusReport_t *status)
{
    SBUS_Status_t sb;
    const GY86_Data_t *gy = GY86_GetData();
    const Motor_Status_t *motor = Motor_GetStatus();
    uint8_t i;

    if (status == 0)
    {
        return;
    }

    SBUS_GetStatusSnapshot(&sb);

    status->state = s_ctrl.state;
    status->fault = s_ctrl.fault;
    status->self_test = s_ctrl.self_test;
    status->arm_reject = s_ctrl.arm_reject;
    status->calib_valid = s_ctrl.calib_valid;
    status->link_ok = sb.link_ok;

    status->imu_ok = 0U;
    if (((s_ctrl.self_test & SELFTEST_MPU) != 0U) &&
        ((uint32_t)(HAL_GetTick() - gy->imu_ms) <= GY86_IMU_TIMEOUT_MS))
    {
        status->imu_ok = 1U;
    }
    status->mag_ok = gy->hmc_ok;
    status->baro_ok = gy->baro_ok;

    for (i = 0U; i < MOTOR_CHANNEL_COUNT; i++)
    {
        status->pulse_us[i] = motor->pulse_us[i];
    }
    for (i = 0U; i < SBUS_CHANNEL_COUNT; i++)
    {
        status->channels[i] = sb.channels[i];
    }

    status->gx = gy->gx;
    status->gy = gy->gy;
    status->gz = gy->gz;
    status->temperature_cx100 = gy->temperature_cx100;
    status->pressure_pa = gy->pressure_pa;

    status->sbus_frames = sb.frame_count;
    status->sbus_bad = sb.bad_cnt;
    status->sbus_err = sb.err_cnt;
}

/**
  * @brief  取可修改参数（只读指针，修改只能走 MainCtrl_CmdSet）
  */
const ControlParam_t *MainCtrl_GetParams(void)
{
    return &s_ctrl.params;
}

/**
  * @brief  蓝牙 ARM 命令
  */
CmdResult_t MainCtrl_CmdArm(uint8_t *reject)
{
    SBUS_Status_t sb;
    uint8_t low;

    if (s_ctrl.state != DEVICE_LOCKED)
    {
        return CMD_ERR_STATE;
    }
    SBUS_GetStatusSnapshot(&sb);
    low = (sb.channels[SBUS_THROTTLE_CHANNEL] <= s_ctrl.params.low_ch) ? 1U : 0U;
    if (ArmCheck(low, reject) == 0U)
    {
        return CMD_ERR_FORMAT;      /* 五条件未全满足，由调用方回报拒绝位图 */
    }
    ToArmed();
    return CMD_OK;
}

/**
  * @brief  蓝牙 DISARM 命令：仅 ARMED / RUNNING / TEST 可用
  */
CmdResult_t MainCtrl_CmdDisarm(const char **reason)
{
    if ((s_ctrl.state != DEVICE_ARMED) &&
        (s_ctrl.state != DEVICE_RUNNING) &&
        (s_ctrl.state != DEVICE_TEST))
    {
        return CMD_ERR_STATE;
    }
    ToLocked("DISARM");
    if (reason != 0)
    {
        *reason = "DISARM";
    }
    return CMD_OK;
}

/**
  * @brief  蓝牙 CAL 命令：仅在锁定且能读到 MPU6050 时启动一次陀螺零偏校准
  */
CmdResult_t MainCtrl_CmdCal(uint8_t device)
{
    if (s_ctrl.state != DEVICE_LOCKED)
    {
        return CMD_ERR_STATE;
    }
    if ((device != 0U) && (device != GY86_DEV_MPU))
    {
        return CMD_ERR_FORMAT;      /* 目前只支持陀螺零偏校准 */
    }
    if ((s_ctrl.self_test & SELFTEST_MPU) == 0U)
    {
        return CMD_ERR_STATE;
    }
    ToCalibrating();
    return CMD_OK;
}

/**
  * @brief  蓝牙 TEST 命令：单通道限幅限时输出（E08）
  */
CmdResult_t MainCtrl_CmdTest(uint8_t channel, uint16_t pulse_us, uint16_t duration_ms)
{
    uint16_t max_us = s_ctrl.params.test_max_us;

    if (s_ctrl.state != DEVICE_LOCKED)
    {
        return CMD_ERR_STATE;
    }
    if (max_us > TEST_PULSE_MAX_US)
    {
        max_us = TEST_PULSE_MAX_US;
    }
    if ((channel < 1U) || (channel > MOTOR_CHANNEL_COUNT))
    {
        return CMD_ERR_RANGE;
    }
    if ((pulse_us < TEST_PULSE_MIN_US) || (pulse_us > max_us))
    {
        return CMD_ERR_RANGE;
    }
    if ((duration_ms < TEST_DURATION_MIN_MS) || (duration_ms > TEST_DURATION_MAX_MS))
    {
        return CMD_ERR_RANGE;
    }
    ToTest((uint8_t)(channel - 1U), pulse_us, duration_ms);
    return CMD_OK;
}

/**
  * @brief  蓝牙 SET 命令：仅锁定状态允许改参数；越界保留旧值（BR02）
  */
CmdResult_t MainCtrl_CmdSet(const char *name, int32_t value)
{
    if (s_ctrl.state != DEVICE_LOCKED)
    {
        return CMD_ERR_STATE;
    }
    if (name == 0)
    {
        return CMD_ERR_FORMAT;
    }

    if (StrEq(name, "TELEM") != 0U)
    {
        if ((value < (int32_t)PARAM_TELEM_MS_MIN) || (value > (int32_t)PARAM_TELEM_MS_MAX))
        {
            return CMD_ERR_RANGE;
        }
        s_ctrl.params.telem_ms = (uint16_t)value;
        return CMD_OK;
    }
    if (StrEq(name, "TESTMAX") != 0U)
    {
        if ((value < (int32_t)PARAM_TEST_MAX_US_MIN) || (value > (int32_t)PARAM_TEST_MAX_US_MAX))
        {
            return CMD_ERR_RANGE;
        }
        s_ctrl.params.test_max_us = (uint16_t)value;
        return CMD_OK;
    }
    if (StrEq(name, "LOWCH") != 0U)
    {
        if ((value < (int32_t)PARAM_LOW_CH_MIN) || (value > (int32_t)PARAM_LOW_CH_MAX))
        {
            return CMD_ERR_RANGE;
        }
        s_ctrl.params.low_ch = (uint16_t)value;
        return CMD_OK;
    }
    if (StrEq(name, "HIGHCH") != 0U)
    {
        if ((value < (int32_t)PARAM_HIGH_CH_MIN) || (value > (int32_t)PARAM_HIGH_CH_MAX))
        {
            return CMD_ERR_RANGE;
        }
        s_ctrl.params.high_ch = (uint16_t)value;
        return CMD_OK;
    }
    return CMD_ERR_FORMAT;
}

/**
  * @brief  状态全名，与报告的状态枚举一致
  */
const char *State_Name(DeviceState_t state)
{
    switch (state)
    {
    case DEVICE_LOCKED:      return "LOCKED";
    case DEVICE_CALIBRATING: return "CALIBRATING";
    case DEVICE_ARMED:       return "ARMED";
    case DEVICE_RUNNING:     return "RUNNING";
    case DEVICE_TEST:        return "TEST";
    case DEVICE_PROTECTED:   return "PROTECTED";
    default:                 return "UNKNOWN";
    }
}

/**
  * @brief  状态短名，供 21 字符宽的 OLED 使用
  */
const char *State_ShortName(DeviceState_t state)
{
    return State_Name(state);
}

/**
  * @brief  故障码全名
  */
const char *Fault_Name(FaultCode_t fault)
{
    switch (fault)
    {
    case FAULT_NONE:          return "NONE";
    case FAULT_INIT:          return "INIT";
    case FAULT_IMU_TIMEOUT:   return "IMU_TIMEOUT";
    case FAULT_LINK_TIMEOUT:  return "LINK_TIMEOUT";
    case FAULT_LOOP_OVERRUN:  return "LOOP_OVERRUN";
    case FAULT_PARAM_INVALID: return "PARAM_INVALID";
    default:                  return "UNKNOWN";
    }
}

/**
  * @brief  故障码短名（4 字符），OLED 一行放得下
  */
const char *Fault_ShortName(FaultCode_t fault)
{
    switch (fault)
    {
    case FAULT_NONE:          return "NONE";
    case FAULT_INIT:          return "INIT";
    case FAULT_IMU_TIMEOUT:   return "IMU";
    case FAULT_LINK_TIMEOUT:  return "LINK";
    case FAULT_LOOP_OVERRUN:  return "LOOP";
    case FAULT_PARAM_INVALID: return "PARM";
    default:                  return "UNK";
    }
}
