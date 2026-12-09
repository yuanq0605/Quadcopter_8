/**
  ******************************************************************************
  * @file    gy86.h
  * @brief   GY-86 传感器驱动：MPU6050 + HMC5883L + MS5611，软件 I2C
  ******************************************************************************
  * 寄存器配置序列来自挑战点4 的 test/F401_GY86/Hardware/gy86.c，
  * 数据结构与“各器件有效标志”的做法来自 test/PCB_test/Core/Src/gy86.c。
  */
#ifndef __GY86_H
#define __GY86_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"

// 8 位写地址（7 位地址左移一位）：MPU6050 = 0x68，HMC5883L = 0x1E，MS5611 = 0x77
#define MPU6050_ADDR    0xD0
#define HMC5883L_ADDR   0x3C
#define MS5611_ADDR     0xEE

// 自检位图
#define GY86_DEV_MPU    0x01U
#define GY86_DEV_HMC    0x02U
#define GY86_DEV_BARO   0x04U
#define GY86_DEV_ALL    0x07U

typedef struct
{
    int16_t ax, ay, az;       /* 加速度原始值，±16g 量程，1g = 2048 */
    int16_t gx, gy, gz;       /* 角速度原始值，±2000°/s 量程，未减零偏 */
    int16_t mx, my, mz;       /* 磁场原始值 */
    int32_t temperature_cx100;/* 温度 ×100，单位 ℃ */
    int32_t pressure_pa;      /* 气压，单位 Pa */
    uint32_t imu_ms;          /* 最近一次成功读取 MPU6050 的时刻 */
    uint32_t mag_ms;          /* 最近一次成功读取 HMC5883L 的时刻 */
    uint32_t baro_ms;         /* 最近一次成功读取 MS5611 的时刻 */
    uint8_t mpu_ok;           /* 最近一次读取 MPU6050 是否成功 */
    uint8_t hmc_ok;           /* 最近一次读取 HMC5883L 是否成功 */
    uint8_t baro_ok;          /* 最近一次读取 MS5611 是否成功 */
    uint8_t self_test;        /* 上电自检位图，bit0 MPU6050，bit1 HMC5883L，bit2 MS5611 */
    uint16_t i2c_err_cnt;     /* 连续访问失败次数 */
    uint32_t recovery_cnt;    /* 总线恢复次数 */
} GY86_Data_t;

typedef struct
{
    int16_t gx, gy, gz;       /* 陀螺仪零偏 */
    uint8_t valid;            /* 1 = 校准有效 */
} GY86_Calib_t;

// 校准结果
#define GY86_CAL_BUSY      0U
#define GY86_CAL_DONE      1U
#define GY86_CAL_MOVED     2U

void GY86_Init(void);
void GY86_ReadImu(GY86_Data_t *data, uint32_t now);
void GY86_Task(GY86_Data_t *data, uint32_t now);
GY86_Data_t *GY86_GetData(void);

void GY86_CalibBegin(void);
uint8_t GY86_CalibUpdate(const GY86_Data_t *data);
const GY86_Calib_t *GY86_GetCalib(void);

#ifdef __cplusplus
}
#endif

#endif
