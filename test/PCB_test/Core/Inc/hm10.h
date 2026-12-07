#ifndef __HM10_H
#define __HM10_H

#include "main.h"
#include <stdint.h>

typedef struct
{
  uint32_t rx_count;
  uint32_t rx_dropped;
  uint32_t tx_error_count;
  uint8_t last_byte;
  uint8_t ready;
} HM10_Status_t;

uint8_t HM10_Init(void);
void HM10_Task(void);
void HM10_RxCpltCallback(void);
void HM10_TxCpltCallback(void);
void HM10_RestartReceive(void);
const HM10_Status_t *HM10_GetStatus(void);

#endif
