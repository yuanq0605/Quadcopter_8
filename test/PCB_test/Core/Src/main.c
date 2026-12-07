#include "main.h"
#include "gpio.h"

#if PCB_TEST_MODULE != TEST_MODULE_NONE
#include "i2c.h"
#include "oled_ssd1306.h"
#include <stdio.h>
#endif

#if PCB_TEST_MODULE == TEST_MODULE_ALL
#include "gy86.h"
#include "hm10.h"
#include "sbus.h"
#include "esc_test.h"
#include "usart.h"
#include "tim.h"
#elif PCB_TEST_MODULE == TEST_MODULE_GY86
#include "gy86.h"
#elif PCB_TEST_MODULE == TEST_MODULE_HM10
#include "usart.h"
#include "hm10.h"
#elif PCB_TEST_MODULE == TEST_MODULE_SBUS
#include "usart.h"
#include "sbus.h"
#elif PCB_TEST_MODULE == TEST_MODULE_ESC
#include "tim.h"
#include "esc_test.h"
#endif

void SystemClock_Config(void);

#if PCB_TEST_MODULE == TEST_MODULE_ALL
volatile GY86_Data_t g_all_gy86_data;
volatile HM10_Status_t g_all_hm10_status;
volatile SBUS_Status_t g_all_sbus_status;
volatile ESC_Status_t g_all_esc_status;
volatile uint8_t g_all_gy86_init_ok;
volatile uint8_t g_all_gy86_read_ok;
volatile uint8_t g_all_hm10_init_ok;
volatile uint8_t g_all_sbus_init_ok;
#elif PCB_TEST_MODULE == TEST_MODULE_GY86
volatile GY86_Data_t g_gy86_test_data;
volatile uint8_t g_gy86_test_ok;
#elif PCB_TEST_MODULE == TEST_MODULE_SBUS
volatile uint16_t g_sbus_test_channels[SBUS_CHANNEL_COUNT];
volatile uint8_t g_sbus_test_valid;
volatile uint32_t g_sbus_test_frame_count;
#elif PCB_TEST_MODULE == TEST_MODULE_HM10
volatile HM10_Status_t g_hm10_test_status;
#endif

#if PCB_TEST_MODULE != TEST_MODULE_NONE
volatile uint8_t g_oled_monitor_ok;
static uint8_t oled_page;
static uint8_t oled_bank;
static uint32_t oled_retry_tick;
static uint32_t oled_refresh_tick;

static void OLED_MonitorFormat(char lines[8][22])
{
  for (uint8_t row = 0; row < 8; row++)
  {
    for (uint8_t column = 0; column < 21; column++)
    {
      lines[row][column] = ' ';
    }
    lines[row][21] = '\0';
  }

#if PCB_TEST_MODULE == TEST_MODULE_OLED
  snprintf(lines[0], 22, "PCB TEST: OLED");
  snprintf(lines[1], 22, "DISPLAY: READY");
  snprintf(lines[2], 22, "I2C2 PB10/PB3");
  snprintf(lines[3], 22, "SSD1306 0x3C");
  snprintf(lines[4], 22, "0123456789");
  snprintf(lines[5], 22, "ABCDEFGHIJKLMNOPQRST");
  snprintf(lines[6], 22, "OLED SELF TEST");
  snprintf(lines[7], 22, "RUNNING");
#elif PCB_TEST_MODULE == TEST_MODULE_GY86
  snprintf(lines[0], 22, "GY86 SENSOR TEST");
  snprintf(lines[1], 22, "INIT:%s",
           g_gy86_test_ok ? "OK" : "ERR");
  snprintf(lines[2], 22, "MPU:%s HMC:%s",
           g_gy86_test_data.mpu_ok ? "OK" : "ERR",
           g_gy86_test_data.hmc_ok ? "OK" : "ERR");
  snprintf(lines[3], 22, "MS5611:%s",
           g_gy86_test_data.ms5611_ok ? "OK" : "ERR");
  snprintf(lines[4], 22, "AX:%6d AY:%6d",
           g_gy86_test_data.ax, g_gy86_test_data.ay);
  snprintf(lines[5], 22, "AZ:%6d GX:%6d",
           g_gy86_test_data.az, g_gy86_test_data.gx);
  snprintf(lines[6], 22, "GY:%6d GZ:%6d",
           g_gy86_test_data.gy, g_gy86_test_data.gz);
  snprintf(lines[7], 22, "P:%4ldhPa T:%2dC",
           (long)g_gy86_test_data.pressure,
           (int)g_gy86_test_data.temperature);
#elif PCB_TEST_MODULE == TEST_MODULE_HM10
  uint8_t last_byte = g_hm10_test_status.last_byte;
  snprintf(lines[0], 22, "HM10 USART1 TEST");
  snprintf(lines[1], 22, "UART:9600 8N1");
  snprintf(lines[2], 22, "RX COUNT:%lu",
           (unsigned long)g_hm10_test_status.rx_count);
  snprintf(lines[3], 22, "LAST BYTE:0x%02X", last_byte);
  if (last_byte >= 32 && last_byte <= 126)
  {
    snprintf(lines[4], 22, "LAST CHAR:%c", last_byte);
  }
  else
  {
    snprintf(lines[4], 22, "LAST CHAR:nonprint");
  }
  snprintf(lines[5], 22, "UART:%s",
           g_hm10_test_status.ready ? "READY" : "ERROR");
  snprintf(lines[6], 22, "PA9 TX / PA10 RX");
  snprintf(lines[7], 22, "SEND TEXT FROM PHONE");
#elif PCB_TEST_MODULE == TEST_MODULE_SBUS
  SBUS_Status_t sbus;
  SBUS_GetStatusSnapshot(&sbus);
  snprintf(lines[0], 22, "SBUS USART6 TEST");
  snprintf(lines[1], 22, "FRAME:%s",
           g_sbus_test_valid ? "OK" : "LOST");
  snprintf(lines[2], 22, "COUNT:%lu",
           (unsigned long)g_sbus_test_frame_count);
  snprintf(lines[3], 22, "CH1:%4u CH2:%4u",
           g_sbus_test_channels[0], g_sbus_test_channels[1]);
  snprintf(lines[4], 22, "CH3:%4u CH4:%4u",
           g_sbus_test_channels[2], g_sbus_test_channels[3]);
  snprintf(lines[5], 22, "CH5:%4u CH6:%4u",
           g_sbus_test_channels[4], g_sbus_test_channels[5]);
  snprintf(lines[6], 22, "CH7:%4u CH8:%4u",
           g_sbus_test_channels[6], g_sbus_test_channels[7]);
  snprintf(lines[7], 22, "FAIL:%u LOST:%u",
           (unsigned)sbus.failsafe, (unsigned)sbus.frame_lost);
#elif PCB_TEST_MODULE == TEST_MODULE_ESC
  const ESC_Status_t *esc = ESC_GetStatus();
  snprintf(lines[0], 22, "ESC PWM TEST");
  snprintf(lines[1], 22, "PERIOD:20ms / 50Hz");
  snprintf(lines[2], 22, "P1:%4lu P2:%4luus",
           (unsigned long)esc->pulse_counts[0] * 10U,
           (unsigned long)esc->pulse_counts[1] * 10U);
  snprintf(lines[3], 22, "P3:%4lu P4:%4luus",
           (unsigned long)esc->pulse_counts[2] * 10U,
           (unsigned long)esc->pulse_counts[3] * 10U);
  snprintf(lines[4], 22, "STATE:%s",
           esc->safe_mode ? "SAFE" : "ACTIVE");
  snprintf(lines[5], 22, "PA6 PA7 PB0 PB1");
  snprintf(lines[6], 22, "REMOVE PROPELLERS");
  snprintf(lines[7], 22, "VERIFY PWM WITH SCOPE");
#elif PCB_TEST_MODULE == TEST_MODULE_ALL
  if (oled_bank == 0U)
  {
    snprintf(lines[0], 22, "ALL MODULE TEST");
    snprintf(lines[1], 22, "GY86:%s HM10:%s",
             g_all_gy86_init_ok && g_all_gy86_read_ok ? "OK" : "ERR",
             !g_all_hm10_init_ok || !g_all_hm10_status.ready ? "ERR" :
             g_all_hm10_status.rx_count > 0U ? "OK" : "WAIT");
    snprintf(lines[2], 22, "SBUS:%s F:%lu",
             g_all_sbus_init_ok && g_all_sbus_status.valid ? "OK" : "LOST",
             (unsigned long)g_all_sbus_status.frame_count);
    snprintf(lines[3], 22, "CH1:%4u CH2:%4u",
             (unsigned)g_all_sbus_status.channels[0],
             (unsigned)g_all_sbus_status.channels[1]);
    snprintf(lines[4], 22, "ESC:%s PWM:%s",
             g_all_esc_status.safe_mode ? "SAFE" : "ACTIVE",
             g_all_esc_status.pwm_ready ? "OK" : "ERR");
    snprintf(lines[5], 22, "P1:%4lu P2:%4luus",
             (unsigned long)g_all_esc_status.pulse_counts[0] * 10U,
             (unsigned long)g_all_esc_status.pulse_counts[1] * 10U);
    snprintf(lines[6], 22, "P3:%4lu P4:%4luus",
             (unsigned long)g_all_esc_status.pulse_counts[2] * 10U,
             (unsigned long)g_all_esc_status.pulse_counts[3] * 10U);
    snprintf(lines[7], 22, g_all_esc_status.safe_mode ?
             "CH3 LOW 0.5s THEN UP" : "4 ESC LOW SPEED");
  }
  else
  {
    snprintf(lines[0], 22, "SENSOR / LINK DATA");
    snprintf(lines[1], 22, "MPU:%s HMC:%s",
             g_all_gy86_data.mpu_ok ? "OK" : "ERR",
             g_all_gy86_data.hmc_ok ? "OK" : "ERR");
    snprintf(lines[2], 22, "MS5611:%s P:%ld",
             g_all_gy86_data.ms5611_ok ? "OK" : "ERR",
             (long)g_all_gy86_data.pressure);
    snprintf(lines[3], 22, "T:%2dC AX:%d AY:%d",
             (int)g_all_gy86_data.temperature,
             (int)g_all_gy86_data.ax, (int)g_all_gy86_data.ay);
    snprintf(lines[4], 22, "RX:%lu DROP:%lu TXE:%lu",
             (unsigned long)g_all_hm10_status.rx_count,
             (unsigned long)g_all_hm10_status.rx_dropped,
             (unsigned long)g_all_hm10_status.tx_error_count);
    snprintf(lines[5], 22, "CH3:%u CH4:%u CH5:%u",
             (unsigned)g_all_sbus_status.channels[2],
             (unsigned)g_all_sbus_status.channels[3],
             (unsigned)g_all_sbus_status.channels[4]);
    snprintf(lines[6], 22, "CH6:%u CH7:%u CH8:%u",
             (unsigned)g_all_sbus_status.channels[5],
             (unsigned)g_all_sbus_status.channels[6],
             (unsigned)g_all_sbus_status.channels[7]);
    snprintf(lines[7], 22, "FAIL:%u LOST:%u",
             (unsigned)g_all_sbus_status.failsafe,
             (unsigned)g_all_sbus_status.frame_lost);
  }
#endif
}

static void OLED_MonitorTask(void)
{
  uint32_t now = HAL_GetTick();
  if (!g_oled_monitor_ok)
  {
    if ((uint32_t)(now - oled_retry_tick) < 500U) return;
    oled_retry_tick = now;
    g_oled_monitor_ok = OLED_Init();
    if (!g_oled_monitor_ok) return;
    oled_page = 0;
    oled_refresh_tick = now - 100U;
  }

  if ((uint32_t)(now - oled_refresh_tick) < 100U) return;

  char lines[8][22];
  OLED_MonitorFormat(lines);
  g_oled_monitor_ok = OLED_Print(oled_page, 0, lines[oled_page]);
  if (!g_oled_monitor_ok)
  {
    oled_retry_tick = now;
    return;
  }

  oled_page = (uint8_t)((oled_page + 1U) & 0x07U);
#if PCB_TEST_MODULE == TEST_MODULE_ALL
  if (oled_page == 0U)
  {
    oled_bank ^= 1U;
  }
#endif
  oled_refresh_tick = now;
}
#endif

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();

#if PCB_TEST_MODULE != TEST_MODULE_NONE && PCB_TEST_MODULE != TEST_MODULE_ALL
  MX_I2C2_Init();
  HAL_Delay(200);
  g_oled_monitor_ok = OLED_Init();
  oled_retry_tick = HAL_GetTick();
  oled_refresh_tick = oled_retry_tick - 100U;
#endif

#if PCB_TEST_MODULE == TEST_MODULE_ALL
  MX_I2C1_Init();
  MX_I2C2_Init();
  MX_USART1_UART_Init();
  MX_USART6_UART_Init();
  MX_TIM3_Init();
  g_all_sbus_init_ok = SBUS_Init();
  g_all_hm10_init_ok = HM10_Init();
  ESC_Init();
  HAL_Delay(20);
  g_all_gy86_init_ok = GY86_Init();
  HAL_Delay(200);
  g_oled_monitor_ok = OLED_Init();
  oled_retry_tick = HAL_GetTick();
  oled_refresh_tick = oled_retry_tick - 100U;
#elif PCB_TEST_MODULE == TEST_MODULE_GY86
  MX_I2C1_Init();
  g_gy86_test_ok = GY86_Init();
#elif PCB_TEST_MODULE == TEST_MODULE_HM10
  MX_USART1_UART_Init();
  HM10_Init();
#elif PCB_TEST_MODULE == TEST_MODULE_SBUS
  MX_USART6_UART_Init();
  SBUS_Init();
#elif PCB_TEST_MODULE == TEST_MODULE_ESC
  MX_TIM3_Init();
  ESC_Init();
#endif

  while (1)
  {
#if PCB_TEST_MODULE == TEST_MODULE_ALL
    static uint32_t gy86_tick;
    GY86_Data_t gy86_data;
    SBUS_Status_t sbus_status;

    SBUS_Task();
    HM10_Task();
    ESC_SBUS_TestTask();
    if ((uint32_t)(HAL_GetTick() - gy86_tick) >= 200U)
    {
      gy86_tick = HAL_GetTick();
      g_all_gy86_read_ok = GY86_Read(&gy86_data);
      g_all_gy86_data = gy86_data;
    }

    SBUS_GetStatusSnapshot(&sbus_status);
    g_all_sbus_status = sbus_status;
    g_all_hm10_status = *HM10_GetStatus();
    g_all_esc_status = *ESC_GetStatus();
#elif PCB_TEST_MODULE == TEST_MODULE_GY86
    static uint32_t gy86_tick;
    GY86_Data_t gy86_data;
    if ((uint32_t)(HAL_GetTick() - gy86_tick) >= 200U)
    {
      gy86_tick = HAL_GetTick();
      g_gy86_test_ok = GY86_Read(&gy86_data);
      g_gy86_test_data = gy86_data;
    }
#elif PCB_TEST_MODULE == TEST_MODULE_HM10
    HM10_Task();
    g_hm10_test_status = *HM10_GetStatus();
#elif PCB_TEST_MODULE == TEST_MODULE_SBUS
    SBUS_Task();
    SBUS_Status_t sbus;
    SBUS_GetStatusSnapshot(&sbus);
    g_sbus_test_valid = sbus.valid;
    g_sbus_test_frame_count = sbus.frame_count;
    for (uint8_t i = 0; i < SBUS_CHANNEL_COUNT; i++)
    {
      g_sbus_test_channels[i] = sbus.channels[i];
    }
    HAL_Delay(1);
#elif PCB_TEST_MODULE == TEST_MODULE_ESC
    ESC_Task();
#endif

#if PCB_TEST_MODULE != TEST_MODULE_NONE
    OLED_MonitorTask();
#endif
    HAL_Delay(1);
  }
}

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE2);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                                RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }
}

void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  (void)file;
  (void)line;
}
#endif
