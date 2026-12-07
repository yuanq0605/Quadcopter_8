#ifndef __TEST_CONFIG_H
#define __TEST_CONFIG_H

#define TEST_MODULE_NONE  0
#define TEST_MODULE_OLED  1
#define TEST_MODULE_GY86  2
#define TEST_MODULE_HM10  3
#define TEST_MODULE_SBUS  4
#define TEST_MODULE_ESC   5
#define TEST_MODULE_ALL   6

/* SBUS arrays are zero-based: index 2 is CH3 throttle. */
#define ESC_TEST_THROTTLE_CHANNEL  2U
#define ESC_TEST_THROTTLE_MIN      150U
#define ESC_TEST_THROTTLE_LOW_MAX  300U
#define ESC_TEST_THROTTLE_HIGH_MAX 1811U
#define ESC_TEST_LOW_HOLD_MS       500U
#define ESC_TEST_PULSE_MIN_COUNTS  100U
#define ESC_TEST_PULSE_MAX_COUNTS  120U
#define ESC_TEST_RAMP_STEP_MS      50U

/*
 * Change only this macro to select the test mode.
 * The default mode runs all module tests together.
 */
#ifndef PCB_TEST_MODULE
#define PCB_TEST_MODULE TEST_MODULE_ALL
#endif

#if (PCB_TEST_MODULE < TEST_MODULE_NONE) || (PCB_TEST_MODULE > TEST_MODULE_ALL)
#error "Invalid PCB_TEST_MODULE"
#endif

#endif
