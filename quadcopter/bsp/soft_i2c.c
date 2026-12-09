/**
  ******************************************************************************
  * @file    soft_i2c.c
  * @brief   GPIO 模拟 I2C（来自挑战点4）
  ******************************************************************************
  * 时序、起始/停止条件、总线恢复（9 个时钟 + STOP）均沿用挑战点4 的实现。
  * 延时函数原为“100 个 NOP”，是按 84MHz 主频调出来的；主工程主频为 16MHz，
  * 这里改用 DWT 周期计数器做精确的微秒延时，延时长度由 board.h 的 I2C_HALF_BIT_US 给出。
  */
#include "soft_i2c.h"
#include "timebase.h"

// 把 SCL、SDA 配置为开漏输出并释放（释放 = 输出高电平，由上拉电阻拉高）
void I2C_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();      // SCL、SDA 都在 GPIOB，见 board.h
    GPIO_InitStruct.Pin = I2C_SCL_PIN | I2C_SDA_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_OD;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(I2C_SCL_PORT, &GPIO_InitStruct);

    I2C_SDA_H();
    I2C_SCL_H();
}

// 半位延时
void I2C_Delay(void)
{
    Timebase_DelayUs(I2C_HALF_BIT_US);
}

void I2C_Start(void)
{
    I2C_SDA_H();
    I2C_SCL_H();
    I2C_Delay();
    I2C_SDA_L();
    I2C_Delay(); // SCL高时，SDA由高变低 = START
    I2C_SCL_L();
    I2C_Delay();
}

void I2C_Stop(void) // 完美修复的 STOP 时序
{
    I2C_SDA_L();
    I2C_SCL_H();
    I2C_Delay();
    I2C_SDA_H();
    I2C_Delay(); // SCL高时，SDA由低变高 = STOP
}

/**
  * @brief  发送一个字节
  * @retval I2C_OK：从机应答；I2C_ERR_NACK：从机无应答
  */
uint8_t I2C_SendByte(uint8_t Byte)
{
    for (uint8_t i = 0; i < 8; i++)
    {
        if (Byte & (0x80 >> i)) I2C_SDA_H();
        else I2C_SDA_L();
        I2C_Delay();
        I2C_SCL_H();
        I2C_Delay();
        I2C_SCL_L();
        I2C_Delay();
    }
    return I2C_ReceiveAck();
}

uint8_t I2C_ReceiveByte(void)
{
    uint8_t Byte = 0x00;
    I2C_SDA_H();
    for (uint8_t i = 0; i < 8; i++)
    {
        I2C_SCL_H();
        I2C_Delay();
        if (I2C_SDA_READ() == GPIO_PIN_SET) Byte |= (0x80 >> i);
        I2C_SCL_L();
        I2C_Delay();
    }
    return Byte;
}

void I2C_SendAck(uint8_t AckBit)
{
    if (AckBit == 0) I2C_SDA_L();
    else I2C_SDA_H(); // 0=ACK, 1=NACK
    I2C_Delay();
    I2C_SCL_H();
    I2C_Delay();
    I2C_SCL_L();
    I2C_Delay();
}

/**
  * @retval I2C_OK：读到应答（SDA 为低）；I2C_ERR_NACK：无应答
  */
uint8_t I2C_ReceiveAck(void)
{
    uint8_t Ack;
    I2C_SDA_H();
    I2C_Delay();
    I2C_SCL_H();
    I2C_Delay();
    Ack = (I2C_SDA_READ() == GPIO_PIN_RESET) ? I2C_OK : I2C_ERR_NACK;
    I2C_SCL_L();
    I2C_Delay();
    return Ack;
}

/**
  * @brief  总线恢复：在 SCL 上补 9 个时钟并产生停止条件，使被拉死的从机释放总线（报告 E02）
  */
void I2C_BusRecovery(void)
{
    I2C_SDA_H();
    for (uint8_t i = 0; i < 9; i++) {
        I2C_SCL_L();
        I2C_Delay();
        I2C_SCL_H();
        I2C_Delay();
    }
    I2C_Start();
    I2C_Stop();
}

/**
  * @brief  只发从机地址，检查器件是否应答（上电自检的 I2C 扫描用）
  */
uint8_t I2C_Probe(uint8_t devAddr)
{
    uint8_t status;
    I2C_Start();
    status = I2C_SendByte(devAddr);
    I2C_Stop();
    return status;
}

/**
  * @brief  写一个寄存器：从机地址 + 寄存器地址 + 数据
  */
uint8_t I2C_WriteReg(uint8_t devAddr, uint8_t regAddr, uint8_t data)
{
    uint8_t status;
    I2C_Start();
    status = I2C_SendByte(devAddr);
    if (status == I2C_OK) status = I2C_SendByte(regAddr);
    if (status == I2C_OK) status = I2C_SendByte(data);
    I2C_Stop();
    return status;
}

/**
  * @brief  只发命令字节（MS5611 的复位、启动转换、读 ADC 都用这种格式）
  */
uint8_t I2C_WriteCmd(uint8_t devAddr, uint8_t cmd)
{
    uint8_t status;
    I2C_Start();
    status = I2C_SendByte(devAddr);
    if (status == I2C_OK) status = I2C_SendByte(cmd);
    I2C_Stop();
    return status;
}

/**
  * @brief  连续读：先写寄存器地址，再重复起始，读 len 个字节（最后一个是 NACK）
  * @note   无论成败都会发出 STOP；失败时 buf 内容不可用，调用方必须检查返回值
  */
uint8_t I2C_ReadBytes(uint8_t devAddr, uint8_t regAddr, uint8_t *buf, uint16_t len)
{
    uint8_t status;
    I2C_Start();
    status = I2C_SendByte(devAddr);
    if (status == I2C_OK) status = I2C_SendByte(regAddr);
    if (status == I2C_OK)
    {
        I2C_Start();
        status = I2C_SendByte(devAddr | 1);
    }
    if (status == I2C_OK)
    {
        for (uint16_t i = 0; i < len; i++) {
            buf[i] = I2C_ReceiveByte();
            if (i == len - 1) I2C_SendAck(1); else I2C_SendAck(0);
        }
    }
    I2C_Stop();
    return status;
}
