#ifndef __TEST_CONFIG_H
#define __TEST_CONFIG_H

#define TEST_MODULE_NONE  0
#define TEST_MODULE_OLED  1
#define TEST_MODULE_GY86  2
#define TEST_MODULE_HM10  3
#define TEST_MODULE_SBUS  4
#define TEST_MODULE_ESC   5

/*
 * Change only this macro to select the module tested by the firmware.
 * The default is NONE, which does not initialize any external module.
 */
#ifndef PCB_TEST_MODULE
#define PCB_TEST_MODULE TEST_MODULE_OLED
#endif

#if (PCB_TEST_MODULE < TEST_MODULE_NONE) || (PCB_TEST_MODULE > TEST_MODULE_ESC)
#error "Invalid PCB_TEST_MODULE"
#endif

#endif
