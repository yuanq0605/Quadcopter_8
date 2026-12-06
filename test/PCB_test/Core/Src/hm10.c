#include "hm10.h"
#include "usart.h"

static uint8_t hm10_rx_byte;
static HM10_Status_t hm10_status;

uint8_t HM10_Init(void)
{
  hm10_status.rx_count = 0;
  hm10_status.last_byte = 0;
  hm10_status.ready = 1;

  if (HAL_UART_Receive_IT(&huart1, &hm10_rx_byte, 1) != HAL_OK)
  {
    hm10_status.ready = 0;
    return 0;
  }
  return 1;
}

void HM10_RestartReceive(void)
{
  __HAL_UART_CLEAR_OREFLAG(&huart1);
  if (HAL_UART_GetState(&huart1) != HAL_UART_STATE_BUSY_RX)
  {
    HAL_UART_Receive_IT(&huart1, &hm10_rx_byte, 1);
  }
}

void HM10_RxCpltCallback(void)
{
  hm10_status.rx_count++;
  hm10_status.last_byte = hm10_rx_byte;
  HAL_UART_Transmit(&huart1, &hm10_rx_byte, 1, 10);
  HAL_UART_Receive_IT(&huart1, &hm10_rx_byte, 1);
}

void HM10_Task(void)
{
  static uint32_t next_status_ms;
  static const uint8_t status[] = "PCB_TEST OK\r\n";
  uint32_t now = HAL_GetTick();
  if ((int32_t)(now - next_status_ms) >= 0)
  {
    next_status_ms = now + 1000;
    if (hm10_status.ready)
    {
      HAL_UART_Transmit(&huart1, (uint8_t *)status, sizeof(status) - 1, 20);
    }
  }
}

const HM10_Status_t *HM10_GetStatus(void)
{
  return &hm10_status;
}
