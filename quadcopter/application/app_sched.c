/**
  ******************************************************************************
  * @file    app_sched.c
  * @brief   初始化与主循环调度
  ******************************************************************************
  * 一个控制周期的固定顺序（报告 3.3.2 节时间预算表的落地）：
  *   SBUS_Task        取帧、校验、解包（无帧时立即返回）
  *   GY86_ReadImu     读 MPU6050（每周期）与 HMC5883L（20ms）
  *   GY86_Task        推进 MS5611 的非阻塞状态机（100ms 一步）
  *   MainCtrl_Run10ms 保护判定 + 状态迁移 + 控制量
  *   Motor_Task       爬坡推进，写 TIM3 比较寄存器
  *   Link_Task        处理蓝牙命令，按周期发遥测
  *   Display_Task     重画显存，推送一片 32 列
  * 最后用 DWT 周期数核对本周期是否超过 10ms（E10）。
  *
  * 初始化顺序不能随意调整：Timebase_Init 必须最先，因为 GPIO 模拟 I2C 的
  * 微秒延时依赖 DWT 周期计数器。
  */
#include "app_sched.h"
#include "app_display.h"
#include "app_link.h"
#include "app_state.h"
#include "gy86.h"
#include "hm10.h"
#include "led.h"
#include "motor.h"
#include "sbus.h"
#include "timebase.h"

/**
  * @brief  上电初始化：时基 → 指示灯 → 电机 → 遥控 → 蓝牙 → 传感器 → 显示 → 应用
  */
void App_Init(void)
{
    Timebase_Init();        /* 必须最先：后续的微秒延时与超时判定都依赖它 */
    LED_Init();
    Motor_Init();           /* TIM3 已由 MX_TIM3_Init 配置，这里启动四路并输出最低油门 */
    SBUS_Init();
    HM10_Init();
    GY86_Init();            /* 内部做 I2C 扫描与器件配置，会用到 HAL_Delay */
    Display_Init();
    Link_Init();
    MainCtrl_Init();

    /* 丢掉初始化期间积压的 10ms 标志，避免上电第一周期就被判超时 */
    (void)Timebase_Consume10ms();
}

/**
  * @brief  执行一个控制周期；未到 10ms 时睡眠等待后立即返回
  */
void App_Loop(void)
{
    uint32_t primask;
    uint8_t flag;
    uint32_t start_cycles;
    uint32_t now_ms;

    /* 取周期标志必须关中断，避免“刚读到 0、中断置 1、又被写成 0”而丢周期 */
    primask = __get_PRIMASK();
    __disable_irq();
    flag = Timebase_Consume10ms();
    __set_PRIMASK(primask);

    if (flag == 0U)
    {
        __WFI();            /* 等下一个中断（SysTick 每 1ms 一次），醒来再查 */
        return;
    }

    start_cycles = Timebase_NowCycles();
    now_ms = HAL_GetTick();

    SBUS_Task();
    GY86_ReadImu(GY86_GetData(), now_ms);
    GY86_Task(GY86_GetData(), now_ms);
    MainCtrl_Run10ms(now_ms);
    Motor_Task(now_ms);
    Link_Task(now_ms);
    Display_Task(now_ms);

    MainCtrl_CheckLoopTime(Timebase_CyclesSince(start_cycles));

    if (flag == 2U)
    {
        /* 标志还没被取走就又被置位：上一周期已经被错过（E10）。
           放在 CheckLoopTime 之后累加，否则会被本周期“正常”的判定清零，
           连续错过三个周期也进不了保护。 */
        MainCtrl_NoteOverrun();
    }
}
