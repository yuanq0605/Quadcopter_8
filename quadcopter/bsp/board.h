/**
  ******************************************************************************
  * @file    board.h
  * @brief   板级配置头：引脚、器件地址、阈值与限值全部集中在这里
  ******************************************************************************
  * 修改本文件中的任何一项，都要在 Git 提交说明中写明影响范围（报告 3.3.4 节）。
  * 各层只允许 #include 本文件，不得在别处再写引脚号和阈值。
  ******************************************************************************
  */
#ifndef __BOARD_H
#define __BOARD_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"

/*==================== 系统时钟 ====================*/
/* 主工程使用 HSI 16MHz，未开 PLL（见 main.c 的 SystemClock_Config） */
#define BOARD_SYSCLK_HZ              16000000U
#define BOARD_CYCLES_PER_US          (BOARD_SYSCLK_HZ / 1000000U)

/*==================== 状态指示灯（挑战点1 的板载 LD2） ====================*/
#define LED_GPIO_PORT                GPIOA
#define LED_GPIO_PIN                 GPIO_PIN_5

/*==================== 四路电调 PWM：TIM3 CH1~CH4，PA6 / PA7 / PB0 / PB1 ====================*/
#define MOTOR_TIM_HANDLE             htim3
#define MOTOR_TIM_PSC                159U    /* 16MHz / (159 + 1) = 100kHz，1 格 = 10us */
#define MOTOR_TIM_ARR                1999U   /* 2000 格 = 20ms，即 50Hz */
#define MOTOR_PWM_MIN_US             1000U   /* 最低油门，电调认可的怠速脉宽 */
#define MOTOR_PWM_MAX_US             1300U   /* 台架限值；飞行全范围待四路实测确认（报告 Q01） */
#define MOTOR_PWM_COUNTS(us)         ((uint16_t)((us) / 10U))   /* 脉宽(us) 换算为比较值(格) */
#define MOTOR_RAMP_STEP_US           10U     /* 每次爬坡一格 = 10us */
#define MOTOR_RAMP_STEP_MS           50U     /* 每 50ms 爬一格，沿用挑战点6 的爬坡节奏 */
#define MOTOR_CHANNEL_COUNT          4U

/*==================== SBUS 遥控接收：USART6 PA12，100000 bit/s，8E2 ====================*/
#define SBUS_UART_HANDLE             huart6
#define SBUS_FRAME_SIZE              25U     /* 帧头 1 + 通道数据 22 + 标志 1 + 帧尾 1 */
#define SBUS_CHANNEL_COUNT           16U
#define SBUS_DMA_STREAM              DMA2_Stream1
#define SBUS_DMA_CHANNEL             DMA_CHANNEL_5
#define SBUS_DMA_IRQn                DMA2_Stream1_IRQn
#define SBUS_IRQ_PRIORITY            5U
#define SBUS_LINK_TIMEOUT_MS         100U    /* 连续无合法帧判定链路失效，须不超过 500ms（报告 E04） */
#define SBUS_THROTTLE_CHANNEL        2U      /* 通道数组下标 2 即 CH3，油门与解锁都以 CH3 为准 */
#define SBUS_THROTTLE_MIN            150U
#define SBUS_THROTTLE_LOW_MAX        300U    /* CH3 不高于此值视为“油门最低” */
#define SBUS_THROTTLE_HIGH_MAX       1811U
#define SBUS_ARM_HOLD_MS             500U    /* CH3 最低保持时间，保持满后抬起即发出解锁请求 */

/*==================== 蓝牙 HM-10：USART1 PA9/PA10，9600 bit/s，8N1，ASCII 行文本 ====================*/
#define BLE_UART_HANDLE              huart1
#define BLE_IRQ_PRIORITY             5U
#define BLE_LINE_MAX                 64U     /* 单行命令或应答的最大字节数（含结束符） */
#define BLE_TELEMETRY_MS             200U    /* 遥测周期 200ms，即 5Hz；9600bit/s 下 45 字节帧约占 47ms */
#define BLE_TX_QUEUE_SIZE            128U    /* 必须是 2 的整数次幂 */

/*==================== GY-86：软件 I2C，PB6 = SCL，PB9 = SDA ====================*/
#define I2C_SCL_PIN                  GPIO_PIN_6
#define I2C_SCL_PORT                 GPIOB
#define I2C_SDA_PIN                  GPIO_PIN_9
#define I2C_SDA_PORT                 GPIOB
#define I2C_HALF_BIT_US              3U      /* 半位时间 3us，约 150kHz；三器件均支持 100k/400k 模式 */
#define GY86_IMU_PERIOD_MS           10U     /* MPU6050 每个控制周期读一次 */
#define GY86_MAG_PERIOD_MS           20U     /* HMC5883L 隔一个周期读一次 */
#define GY86_BARO_PERIOD_MS          100U    /* MS5611 不高于 10Hz，转换期间不阻塞 */
#define GY86_IMU_TIMEOUT_MS          50U     /* IMU 数据失效阈值（报告 E01） */
#define GY86_I2C_ERR_MAX             3U      /* 连续失败次数达到后调用 I2C_BusRecovery（报告 E02） */
#define GY86_CAL_SAMPLES             32U     /* 校准采样的样本数，每个控制周期取一个，约 0.32s */
#define GY86_GYRO_STILL_LSB          50U     /* ±2000dps 量程下 50 LSB 约为 3°/s，小于此值视为静止 */
#define GY86_ACCEL_1G_LSB            2048U   /* ±16g 量程下 1g 对应的计数 */

/*==================== OLED SSD1306：软件 I2C，PB10 = SCL，PB3 = SDA ====================*/
#define OLED_SCL_PIN                 GPIO_PIN_10
#define OLED_SCL_PORT                GPIOB
#define OLED_SDA_PIN                 GPIO_PIN_3
#define OLED_SDA_PORT                GPIOB
#define OLED_I2C_ADDRESS             0x78U   /* 7 位地址 0x3C 左移一位后的写地址 */
#define OLED_WRITE_DELAY_US          1U      /* 每次写引脚后的延时，位周期约 3us，不超过 400kHz */
#define OLED_UPDATE_MS               200U    /* 每 200ms 重画一次显存（屏幕刷新不高于 5Hz） */
#define OLED_SLICE_COLS              32U     /* 每次只推送 32 列，约 1.1ms，整屏分 32 片、约 320ms 刷完 */

/*==================== 调度周期与保护阈值 ====================*/
#define PERIOD_CONTROL_MS            10U     /* 控制周期 10ms，即 100Hz（报告 NFR01） */
#define LOOP_OVERRUN_LIMIT           3U      /* 连续超时次数，达到后进入保护（报告 E10） */
#define LOOP_OVERRUN_CYCLES          (BOARD_CYCLES_PER_US * 10000U)
#define RUNNING_STOP_LOW_MS          300U    /* 运行中油门回最低并保持此时长即自动锁定 */
#define CAL_TIMEOUT_MS               2000U   /* 校准最长时间，超时按失败处理 */

/*==================== 指示灯节律（按进入状态以来的时间计算） ====================*/
#define LED_BLINK_SLOW_MS            1000U   /* LOCKED / RUNNING / PROTECTED 的基准周期 */
#define LED_BLINK_FAST_MS            100U    /* TEST：每 100ms 翻转一次 */
#define LED_BLINK_CAL_MS             250U    /* CALIBRATING：每 250ms 翻转一次 */
#define LED_RUNNING_ON_MS            500U    /* RUNNING：每个周期亮 500ms */

/*==================== 台架单电机测试限值（报告 E08） ====================*/
#define TEST_PULSE_MIN_US            1000U
#define TEST_PULSE_MAX_US            MOTOR_PWM_MAX_US
#define TEST_DURATION_MIN_MS         100U
#define TEST_DURATION_MAX_MS         10000U

/*==================== 可通过 SET 命令修改的参数范围 ====================*/
#define PARAM_TELEM_MS_MIN           50U
#define PARAM_TELEM_MS_MAX           1000U
#define PARAM_TEST_MAX_US_MIN        1000U
#define PARAM_TEST_MAX_US_MAX        MOTOR_PWM_MAX_US
#define PARAM_LOW_CH_MIN             100U
#define PARAM_LOW_CH_MAX             500U
#define PARAM_HIGH_CH_MIN            1500U
#define PARAM_HIGH_CH_MAX            2047U

#ifdef __cplusplus
}
#endif

#endif /* __BOARD_H */
