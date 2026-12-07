#ifndef __OLED_SSD1306_H
#define __OLED_SSD1306_H

#include "main.h"
#include <stdint.h>

#define OLED_I2C_ADDRESS (0x3C << 1)

uint8_t OLED_Init(void);
uint8_t OLED_Clear(void);
uint8_t OLED_Print(uint8_t page, uint8_t column, const char *text);
uint8_t OLED_UpdateStatus(const char *line0,
                          const char *line1,
                          const char *line2,
                          const char *line3,
                          const char *line4,
                          const char *line5,
                          const char *line6,
                          const char *line7);

#endif
