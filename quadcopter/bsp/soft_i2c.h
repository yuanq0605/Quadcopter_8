/**
  ******************************************************************************
  * @file    soft_i2c.h
  * @brief   GPIO 模拟 I2C（来自挑战点4 的 test/F401_GY86/Hardware/soft_i2c）
  ******************************************************************************
  * 相对挑战点4 版本的改动：
  *   1. 引脚由 board.h 给出（PB6 / PB9，对应转接板上 GY-86 的位置）；
  *   2. 新增 I2C_Init()，自己把两个引脚配置成开漏输出并释放；
  *   3. 发送与读取函数返回应答状态，调用方据此判断器件是否在线（报告 E02）；
  *   4. 新增 I2C_WriteCmd() 与 I2C_Probe()。
  */
#ifndef __SOFT_I2C_H
#define __SOFT_I2C_H

#ifdef __cplusplus
extern "C" {
#endif

#include "board.h"

/* 函数返回值 */
#define I2C_OK        0U    /* 从机应答 */
#define I2C_ERR_NACK  1U    /* 从机无应答，或总线被拉死 */

// 读写宏（利用HAL库）
#define I2C_SCL_H()  HAL_GPIO_WritePin(I2C_SCL_PORT, I2C_SCL_PIN, GPIO_PIN_SET)
#define I2C_SCL_L()  HAL_GPIO_WritePin(I2C_SCL_PORT, I2C_SCL_PIN, GPIO_PIN_RESET)
#define I2C_SDA_H()  HAL_GPIO_WritePin(I2C_SDA_PORT, I2C_SDA_PIN, GPIO_PIN_SET)
#define I2C_SDA_L()  HAL_GPIO_WritePin(I2C_SDA_PORT, I2C_SDA_PIN, GPIO_PIN_RESET)
#define I2C_SDA_READ() HAL_GPIO_ReadPin(I2C_SDA_PORT, I2C_SDA_PIN)

void I2C_Init(void);
void I2C_Delay(void);
void I2C_Start(void);
void I2C_Stop(void);
uint8_t I2C_SendByte(uint8_t Byte);
uint8_t I2C_ReceiveByte(void);
void I2C_SendAck(uint8_t AckBit);
uint8_t I2C_ReceiveAck(void);
void I2C_BusRecovery(void);

uint8_t I2C_Probe(uint8_t devAddr);
uint8_t I2C_WriteReg(uint8_t devAddr, uint8_t regAddr, uint8_t data);
uint8_t I2C_WriteCmd(uint8_t devAddr, uint8_t cmd);
uint8_t I2C_ReadBytes(uint8_t devAddr, uint8_t regAddr, uint8_t *buf, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif
