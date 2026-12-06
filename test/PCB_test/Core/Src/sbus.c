#include "sbus.h"
#include "usart.h"

static uint8_t sbus_frame[SBUS_FRAME_SIZE];
static SBUS_Status_t sbus_status;

uint8_t SBUS_Init(void)
{
  for (uint8_t i = 0; i < SBUS_CHANNEL_COUNT; i++)
  {
    sbus_status.channels[i] = 992;
  }
  sbus_status.valid = 0;
  sbus_status.last_valid_ms = 0;
  sbus_status.frame_count = 0;
  return HAL_UART_Receive_IT(&huart6, sbus_frame, SBUS_FRAME_SIZE) == HAL_OK;
}

void SBUS_RestartReceive(void)
{
  __HAL_UART_CLEAR_OREFLAG(&huart6);
  __HAL_UART_CLEAR_NEFLAG(&huart6);
  __HAL_UART_CLEAR_FEFLAG(&huart6);
  __HAL_UART_CLEAR_PEFLAG(&huart6);
  if (HAL_UART_GetState(&huart6) != HAL_UART_STATE_BUSY_RX)
  {
    HAL_UART_Receive_IT(&huart6, sbus_frame, SBUS_FRAME_SIZE);
  }
}

void SBUS_RxCpltCallback(void)
{
  if (sbus_frame[0] == 0x0F && sbus_frame[24] == 0x00)
  {
    uint16_t bit_index = 0;

    for (uint8_t channel = 0; channel < SBUS_CHANNEL_COUNT; channel++)
    {
      uint16_t value = 0;
      for (uint8_t bit = 0; bit < 11; bit++)
      {
        uint16_t byte_index = 1 + (bit_index >> 3);
        uint8_t shift = bit_index & 7;
        if (sbus_frame[byte_index] & (1U << shift)) value |= (1U << bit);
        bit_index++;
      }
      sbus_status.channels[channel] = value;
    }

    sbus_status.ch17 = (sbus_frame[23] & 0x80) != 0;
    sbus_status.ch18 = (sbus_frame[23] & 0x40) != 0;
    sbus_status.frame_lost = (sbus_frame[23] & 0x20) != 0;
    sbus_status.failsafe = (sbus_frame[23] & 0x10) != 0;
    sbus_status.valid = (!sbus_status.failsafe && !sbus_status.frame_lost);
    sbus_status.last_valid_ms = HAL_GetTick();
    sbus_status.frame_count++;
  }
  else
  {
    sbus_status.valid = 0;
  }

  HAL_UART_Receive_IT(&huart6, sbus_frame, SBUS_FRAME_SIZE);
}

void SBUS_Task(void)
{
  if ((uint32_t)(HAL_GetTick() - sbus_status.last_valid_ms) > 100)
  {
    sbus_status.valid = 0;
  }
}

const SBUS_Status_t *SBUS_GetStatus(void)
{
  return &sbus_status;
}
