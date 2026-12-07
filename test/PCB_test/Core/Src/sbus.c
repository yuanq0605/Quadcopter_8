#include "sbus.h"
#include "usart.h"
#include <string.h>

static uint8_t sbus_rx_byte;
static uint8_t sbus_frame[SBUS_FRAME_SIZE];
static uint8_t sbus_frame_length;
static SBUS_Status_t sbus_status;

static void SBUS_ParseFrame(void)
{
  uint16_t bit_index = 0;

  for (uint8_t channel = 0; channel < SBUS_CHANNEL_COUNT; channel++)
  {
    uint16_t value = 0;
    for (uint8_t bit = 0; bit < 11; bit++)
    {
      uint16_t byte_index = 1U + (bit_index >> 3);
      uint8_t shift = (uint8_t)(bit_index & 7U);
      if ((sbus_frame[byte_index] & (uint8_t)(1U << shift)) != 0U)
      {
        value |= (uint16_t)(1U << bit);
      }
      bit_index++;
    }
    sbus_status.channels[channel] = value;
  }

  sbus_status.ch17 = (sbus_frame[23] & 0x01U) != 0U;
  sbus_status.ch18 = (sbus_frame[23] & 0x02U) != 0U;
  sbus_status.frame_lost = (sbus_frame[23] & 0x04U) != 0U;
  sbus_status.failsafe = (sbus_frame[23] & 0x08U) != 0U;
  sbus_status.valid = (uint8_t)(!sbus_status.failsafe &&
                                !sbus_status.frame_lost);
  sbus_status.last_valid_ms = HAL_GetTick();
  sbus_status.frame_count++;
}

static void SBUS_ResyncFrame(void)
{
  uint8_t next_header = 1U;
  while (next_header < SBUS_FRAME_SIZE &&
         sbus_frame[next_header] != 0x0FU)
  {
    next_header++;
  }

  if (next_header < SBUS_FRAME_SIZE)
  {
    sbus_frame_length = (uint8_t)(SBUS_FRAME_SIZE - next_header);
    memmove(sbus_frame, &sbus_frame[next_header], sbus_frame_length);
  }
  else
  {
    sbus_frame_length = 0U;
  }
}

uint8_t SBUS_Init(void)
{
  sbus_frame_length = 0U;
  for (uint8_t i = 0; i < SBUS_CHANNEL_COUNT; i++)
  {
    sbus_status.channels[i] = 992;
  }
  sbus_status.ch17 = 0U;
  sbus_status.ch18 = 0U;
  sbus_status.frame_lost = 0U;
  sbus_status.failsafe = 0U;
  sbus_status.valid = 0;
  sbus_status.last_valid_ms = HAL_GetTick();
  sbus_status.frame_count = 0;
  return HAL_UART_Receive_IT(&huart6, &sbus_rx_byte, 1U) == HAL_OK;
}

void SBUS_RestartReceive(void)
{
  __HAL_UART_CLEAR_OREFLAG(&huart6);
  __HAL_UART_CLEAR_NEFLAG(&huart6);
  __HAL_UART_CLEAR_FEFLAG(&huart6);
  __HAL_UART_CLEAR_PEFLAG(&huart6);
  if (HAL_UART_GetState(&huart6) != HAL_UART_STATE_BUSY_RX)
  {
    if (HAL_UART_Receive_IT(&huart6, &sbus_rx_byte, 1U) != HAL_OK)
    {
      sbus_status.valid = 0U;
    }
  }
}

void SBUS_RxCpltCallback(void)
{
  if (sbus_frame_length == 0U)
  {
    if (sbus_rx_byte == 0x0FU)
    {
      sbus_frame[0] = sbus_rx_byte;
      sbus_frame_length = 1U;
    }
  }
  else
  {
    sbus_frame[sbus_frame_length++] = sbus_rx_byte;
    if (sbus_frame_length == SBUS_FRAME_SIZE)
    {
      if (sbus_frame[24] == 0x00U)
      {
        SBUS_ParseFrame();
        sbus_frame_length = 0U;
      }
      else
      {
        sbus_status.valid = 0U;
        SBUS_ResyncFrame();
      }
    }
  }

  if (HAL_UART_Receive_IT(&huart6, &sbus_rx_byte, 1U) != HAL_OK)
  {
    sbus_status.valid = 0U;
  }
}

void SBUS_Task(void)
{
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  if ((uint32_t)(HAL_GetTick() - sbus_status.last_valid_ms) > 100U)
  {
    sbus_status.valid = 0;
  }
  if (primask == 0U)
  {
    __enable_irq();
  }
}

const SBUS_Status_t *SBUS_GetStatus(void)
{
  return &sbus_status;
}

void SBUS_GetStatusSnapshot(SBUS_Status_t *status)
{
  if (status == NULL)
  {
    return;
  }

  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  *status = sbus_status;
  if (primask == 0U)
  {
    __enable_irq();
  }
}
