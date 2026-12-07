#ifndef __ESC_TEST_H
#define __ESC_TEST_H

#include "main.h"
#include <stdint.h>

typedef struct
{
  uint16_t pulse_counts[4];
  uint8_t safe_mode;
  uint8_t pwm_ready;
} ESC_Status_t;

void ESC_Init(void);
void ESC_Task(void);
void ESC_SBUS_TestTask(void);
const ESC_Status_t *ESC_GetStatus(void);

#endif
