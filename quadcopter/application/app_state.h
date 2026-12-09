/**
  ******************************************************************************
  * @file    app_state.h
  * @brief   状态机与主控制（报告中的 StateMachine 与 MainCtrl）
  ******************************************************************************
  * 规则：
  *   1. 设备状态只能在 app_state.c 内迁移，其他模块通过命令函数提出请求；
  *   2. 上电、复位一律进入锁定并输出最低油门（BR01）；
  *   3. 保护状态是吸收态，链路或传感器恢复都不能自动退出（BR03）。
  */
#ifndef __APP_STATE_H
#define __APP_STATE_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"

/* 设备状态（报告 2.8 节的 device_state） */
typedef enum
{
    DEVICE_LOCKED = 0,      /* 锁定：四路最低油门，不允许加速 */
    DEVICE_CALIBRATING,     /* 校准中：仅在锁定且静止时进入 */
    DEVICE_ARMED,           /* 已解锁待命：允许后续控制，输出仍为最低油门 */
    DEVICE_RUNNING,         /* 运行：按遥控器油门输出（姿态闭环属于 P1） */
    DEVICE_TEST,            /* 台架单电机测试：限幅、限时 */
    DEVICE_PROTECTED        /* 保护锁定：锁存故障码，断电重启才退出 */
} DeviceState_t;

/* 故障码（报告 2.8 节的 fault_code） */
typedef enum
{
    FAULT_NONE = 0,
    FAULT_INIT,             /* 上电自检未通过 */
    FAULT_IMU_TIMEOUT,      /* IMU 数据失效超过 50ms（E01） */
    FAULT_LINK_TIMEOUT,     /* 遥控链路失效（E04） */
    FAULT_LOOP_OVERRUN,     /* 控制周期连续超时（E10） */
    FAULT_PARAM_INVALID     /* 预留：参数非法（只用于应答，不触发保护） */
} FaultCode_t;

/* 上电自检位图 */
#define SELFTEST_MPU      0x01U
#define SELFTEST_HMC      0x02U
#define SELFTEST_BARO     0x04U
#define SELFTEST_PWM      0x08U   /* 四路 PWM 已启动 */
#define SELFTEST_BLE      0x10U   /* 蓝牙接收已启动 */
#define SELFTEST_ALL      0x1FU

/* 解锁拒绝位图（报告 3.3.2 节），一条应答可同时报告多个缺失项 */
#define ARM_REJECT_SELFTEST   0x01U   /* bit0 自检未通过 */
#define ARM_REJECT_CALIB      0x02U   /* bit1 校准无效 */
#define ARM_REJECT_LINK       0x04U   /* bit2 控制入口无效 */
#define ARM_REJECT_THROTTLE   0x08U   /* bit3 油门未回最低 */
#define ARM_REJECT_FAULT      0x10U   /* bit4 存在未清除的故障 */

/* 命令执行结果 */
typedef enum
{
    CMD_OK = 0,
    CMD_ERR_FORMAT,     /* 命令格式不对（E05） */
    CMD_ERR_STATE,      /* 当前状态不允许（E05） */
    CMD_ERR_RANGE       /* 参数越界（E08） */
} CmdResult_t;

/* 可通过 SET 命令修改的参数，上电取默认值 */
typedef struct
{
    uint16_t telem_ms;      /* 遥测周期 */
    uint16_t test_max_us;   /* 台架测试脉宽上限 */
    uint16_t low_ch;        /* CH3 不高于此值视为油门最低 */
    uint16_t high_ch;       /* CH3 的最大行程值 */
} ControlParam_t;

/* 状态快照：遥测与 OLED 共用同一份数据（对应报告的 StatusReport） */
typedef struct
{
    DeviceState_t state;
    FaultCode_t fault;
    uint8_t self_test;
    uint8_t arm_reject;     /* 最近一次解锁请求的拒绝位图，0 表示通过 */
    uint8_t calib_valid;
    uint8_t link_ok;
    uint8_t imu_ok;
    uint8_t mag_ok;
    uint8_t baro_ok;
    uint16_t pulse_us[MOTOR_CHANNEL_COUNT];
    uint16_t channels[SBUS_CHANNEL_COUNT];
    int16_t gx, gy, gz;
    int32_t temperature_cx100;
    int32_t pressure_pa;
    uint32_t sbus_frames, sbus_bad, sbus_err;
} StatusReport_t;

void MainCtrl_Init(void);
void MainCtrl_Run10ms(uint32_t now);
void MainCtrl_NoteOverrun(void);
void MainCtrl_CheckLoopTime(uint32_t cycles);
void MainCtrl_GetStatus(StatusReport_t *status);
const ControlParam_t *MainCtrl_GetParams(void);
uint8_t MainCtrl_SlowdownActive(void);

CmdResult_t MainCtrl_CmdArm(uint8_t *reject);
CmdResult_t MainCtrl_CmdDisarm(const char **reason);
CmdResult_t MainCtrl_CmdCal(uint8_t device);
CmdResult_t MainCtrl_CmdTest(uint8_t channel, uint16_t pulse_us, uint16_t duration_ms);
CmdResult_t MainCtrl_CmdSet(const char *name, int32_t value);

const char *State_Name(DeviceState_t state);
const char *State_ShortName(DeviceState_t state);
const char *Fault_Name(FaultCode_t fault);
const char *Fault_ShortName(FaultCode_t fault);

#ifdef __cplusplus
}
#endif

#endif /* __APP_STATE_H */
