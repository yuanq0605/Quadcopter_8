#ifndef __SBUS_H
#define __SBUS_H

#include "main.h"
#include <stdint.h>

#define SBUS_CHANNEL_COUNT 16
#define SBUS_FRAME_SIZE 25

typedef struct
{
  uint16_t channels[SBUS_CHANNEL_COUNT];
  uint8_t ch17;
  uint8_t ch18;
  uint8_t frame_lost;
  uint8_t failsafe;
  uint8_t valid;
  uint32_t frame_count;
  uint32_t last_valid_ms;
} SBUS_Status_t;

uint8_t SBUS_Init(void);
void SBUS_Task(void);
void SBUS_RxCpltCallback(void);
void SBUS_RestartReceive(void);
const SBUS_Status_t *SBUS_GetStatus(void);
void SBUS_GetStatusSnapshot(SBUS_Status_t *status);

#endif
