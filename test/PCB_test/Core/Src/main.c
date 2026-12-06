#include "main.h"
#include "gpio.h"

#if PCB_TEST_MODULE == TEST_MODULE_OLED
#include "i2c.h"
#include "oled_ssd1306.h"
#elif PCB_TEST_MODULE == TEST_MODULE_GY86
#include "i2c.h"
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

#if PCB_TEST_MODULE == TEST_MODULE_GY86
volatile GY86_Data_t g_gy86_test_data;
volatile uint8_t g_gy86_test_ok;
#elif PCB_TEST_MODULE == TEST_MODULE_SBUS
volatile uint16_t g_sbus_test_channels[SBUS_CHANNEL_COUNT];
volatile uint8_t g_sbus_test_valid;
volatile uint32_t g_sbus_test_frame_count;
#elif PCB_TEST_MODULE == TEST_MODULE_HM10
volatile HM10_Status_t g_hm10_test_status;
#endif

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();

#if PCB_TEST_MODULE == TEST_MODULE_OLED
  MX_I2C1_Init();
  OLED_Init();
  OLED_UpdateStatus("PCB TEST", "OLED SELECTED", "I2C1 PB6/PB9",
                    "SSD1306 0x3C", "DISPLAY TEST", "1234567890",
                    "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "RUN");
#elif PCB_TEST_MODULE == TEST_MODULE_GY86
  MX_I2C2_Init();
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
#if PCB_TEST_MODULE == TEST_MODULE_OLED
    HAL_Delay(1000);
    OLED_UpdateStatus("PCB TEST", "OLED SELECTED", "I2C1 PB6/PB9",
                      "SSD1306 0x3C", "DISPLAY TEST", "1234567890",
                      "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "RUN");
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
    const SBUS_Status_t *sbus = SBUS_GetStatus();
    g_sbus_test_valid = sbus->valid;
    g_sbus_test_frame_count = sbus->frame_count;
    for (uint8_t i = 0; i < SBUS_CHANNEL_COUNT; i++)
    {
      g_sbus_test_channels[i] = sbus->channels[i];
    }
    HAL_Delay(1);
#elif PCB_TEST_MODULE == TEST_MODULE_ESC
    ESC_Task();
    HAL_Delay(10);
#else
    HAL_Delay(100);
#endif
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
