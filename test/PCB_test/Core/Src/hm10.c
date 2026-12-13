#include "hm10.h"
#include "usart.h"

#define HM10_RX_QUEUE_MASK 63U
#define HM10_TX_QUEUE_MASK 127U

static uint8_t hm10_rx_byte;
static HM10_Status_t hm10_status;
static uint8_t hm10_rx_queue[HM10_RX_QUEUE_MASK + 1U];
static volatile uint8_t hm10_rx_head;
static volatile uint8_t hm10_rx_tail;
static uint8_t hm10_tx_queue[HM10_TX_QUEUE_MASK + 1U];
static uint8_t hm10_tx_head;
static volatile uint8_t hm10_tx_tail;
static uint8_t hm10_tx_byte;
static volatile uint8_t hm10_tx_busy;
#if PCB_TEST_MODULE != TEST_MODULE_ALL
static uint32_t next_status_ms;
static const uint8_t hm10_status_text[] = "PCB_TEST OK\r\n";
#endif

static void HM10_QueueReceivedBytes(void)
{
  for (uint8_t count = 0; count < 8U && hm10_rx_tail != hm10_rx_head; count++)
  {
    uint8_t value = hm10_rx_queue[hm10_rx_tail];
    hm10_rx_tail = (uint8_t)((hm10_rx_tail + 1U) & HM10_RX_QUEUE_MASK);

    uint8_t next = (uint8_t)((hm10_tx_head + 1U) & HM10_TX_QUEUE_MASK);
    if (next != hm10_tx_tail)
    {
      hm10_tx_queue[hm10_tx_head] = value;
      hm10_tx_head = next;
    }
    else
    {
      hm10_status.tx_error_count++;
    }
  }
}

#if PCB_TEST_MODULE != TEST_MODULE_ALL
static void HM10_QueueStatusText(void)
{
  uint8_t used = (uint8_t)((hm10_tx_head - hm10_tx_tail) &
                           HM10_TX_QUEUE_MASK);
  uint8_t free = (uint8_t)(HM10_TX_QUEUE_MASK - used);
  uint8_t length = (uint8_t)(sizeof(hm10_status_text) - 1U);

  if (free < length)
  {
    hm10_status.tx_error_count++;
    return;
  }

  for (uint8_t i = 0; i < length; i++)
  {
    hm10_tx_queue[hm10_tx_head] = hm10_status_text[i];
    hm10_tx_head = (uint8_t)((hm10_tx_head + 1U) & HM10_TX_QUEUE_MASK);
  }
}
#endif

static void HM10_StartTransmit(void)
{
  if (hm10_tx_busy || hm10_tx_tail == hm10_tx_head)
  {
    return;
  }

  hm10_tx_byte = hm10_tx_queue[hm10_tx_tail];
  HAL_StatusTypeDef status =
      HAL_UART_Transmit_IT(&huart1, &hm10_tx_byte, 1U);
  if (status == HAL_OK)
  {
    hm10_tx_tail = (uint8_t)((hm10_tx_tail + 1U) & HM10_TX_QUEUE_MASK);
    hm10_tx_busy = 1U;
  }
  else if (status != HAL_BUSY)
  {
    hm10_tx_tail = (uint8_t)((hm10_tx_tail + 1U) & HM10_TX_QUEUE_MASK);
    hm10_status.tx_error_count++;
  }
}

uint8_t HM10_Init(void)
{
  hm10_status.rx_count = 0;
  hm10_status.rx_dropped = 0;
  hm10_status.tx_error_count = 0;
  hm10_status.last_byte = 0;
  hm10_status.ready = 1;
  hm10_rx_head = 0U;
  hm10_rx_tail = 0U;
  hm10_tx_head = 0U;
  hm10_tx_tail = 0U;
  hm10_tx_busy = 0U;
#if PCB_TEST_MODULE != TEST_MODULE_ALL
  next_status_ms = HAL_GetTick();
#endif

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
    if (HAL_UART_Receive_IT(&huart1, &hm10_rx_byte, 1U) != HAL_OK)
    {
      hm10_status.ready = 0U;
    }
  }
}

void HM10_RxCpltCallback(void)
{
  hm10_status.rx_count++;
  hm10_status.last_byte = hm10_rx_byte;

  uint8_t next = (uint8_t)((hm10_rx_head + 1U) & HM10_RX_QUEUE_MASK);
  if (next != hm10_rx_tail)
  {
    hm10_rx_queue[hm10_rx_head] = hm10_rx_byte;
    hm10_rx_head = next;
  }
  else
  {
    hm10_status.rx_dropped++;
  }

  if (HAL_UART_Receive_IT(&huart1, &hm10_rx_byte, 1U) != HAL_OK)
  {
    hm10_status.ready = 0U;
  }
}

void HM10_TxCpltCallback(void)
{
  hm10_tx_busy = 0U;
}

void HM10_Task(void)
{
#if PCB_TEST_MODULE != TEST_MODULE_ALL
  uint32_t now = HAL_GetTick();
  if ((int32_t)(now - next_status_ms) >= 0)
  {
    next_status_ms = now + 1000U;
    if (hm10_status.ready)
    {
      HM10_QueueStatusText();
    }
  }
#endif

  HM10_QueueReceivedBytes();
  HM10_StartTransmit();
}

const HM10_Status_t *HM10_GetStatus(void)
{
  return &hm10_status;
}
