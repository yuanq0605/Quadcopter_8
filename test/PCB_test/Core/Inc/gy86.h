#ifndef __GY86_H
#define __GY86_H

#include "main.h"
#include <stdint.h>

typedef struct
{
  int16_t ax, ay, az;
  int16_t gx, gy, gz;
  int16_t mx, my, mz;
  float temperature;
  float pressure;
  uint8_t mpu_ok;
  uint8_t hmc_ok;
  uint8_t ms5611_ok;
} GY86_Data_t;

uint8_t GY86_Init(void);
uint8_t GY86_Read(GY86_Data_t *data);

#endif
