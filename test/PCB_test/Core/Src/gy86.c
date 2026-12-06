#include "gy86.h"
#include "i2c.h"

#define MPU6050_ADDRESS (0x68 << 1)
#define HMC5883L_ADDRESS (0x1E << 1)
#define MS5611_ADDRESS (0x77 << 1)

static uint16_t ms5611_cal[7];

static HAL_StatusTypeDef WriteMem(uint16_t address, uint8_t reg, uint8_t value)
{
  return HAL_I2C_Mem_Write(&hi2c2, address, reg, I2C_MEMADD_SIZE_8BIT,
                           &value, 1, 50);
}

static HAL_StatusTypeDef ReadMem(uint16_t address, uint8_t reg, uint8_t *buffer, uint16_t length)
{
  return HAL_I2C_Mem_Read(&hi2c2, address, reg, I2C_MEMADD_SIZE_8BIT,
                          buffer, length, 50);
}

static HAL_StatusTypeDef MS5611_Command(uint8_t command)
{
  return HAL_I2C_Master_Transmit(&hi2c2, MS5611_ADDRESS, &command, 1, 50);
}

static HAL_StatusTypeDef MS5611_ReadTwo(uint8_t command, uint16_t *value)
{
  uint8_t buffer[2];
  if (MS5611_Command(command) != HAL_OK) return HAL_ERROR;
  if (HAL_I2C_Master_Receive(&hi2c2, MS5611_ADDRESS, buffer, 2, 50) != HAL_OK)
  {
    return HAL_ERROR;
  }
  *value = (uint16_t)(((uint16_t)buffer[0] << 8) | buffer[1]);
  return HAL_OK;
}

static uint32_t MS5611_ReadADC(uint8_t conversionCommand)
{
  uint8_t buffer[3];
  if (MS5611_Command(conversionCommand) != HAL_OK) return 0;
  HAL_Delay(10);
  if (MS5611_Command(0x00) != HAL_OK) return 0;
  if (HAL_I2C_Master_Receive(&hi2c2, MS5611_ADDRESS, buffer, 3, 50) != HAL_OK)
  {
    return 0;
  }
  return ((uint32_t)buffer[0] << 16) | ((uint32_t)buffer[1] << 8) | buffer[2];
}

uint8_t GY86_Init(void)
{
  GY86_Data_t dummy;
  uint8_t ok = 1;
  HAL_Delay(20);

  if (HAL_I2C_IsDeviceReady(&hi2c2, MPU6050_ADDRESS, 3, 20) != HAL_OK)
  {
    ok = 0;
  }
  if (HAL_I2C_IsDeviceReady(&hi2c2, HMC5883L_ADDRESS, 3, 20) != HAL_OK)
  {
    ok = 0;
  }
  if (HAL_I2C_IsDeviceReady(&hi2c2, MS5611_ADDRESS, 3, 20) != HAL_OK)
  {
    ok = 0;
  }

  if (WriteMem(MPU6050_ADDRESS, 0x6B, 0x80) != HAL_OK) ok = 0;
  HAL_Delay(100);
  if (WriteMem(MPU6050_ADDRESS, 0x6B, 0x00) != HAL_OK) ok = 0;
  if (WriteMem(MPU6050_ADDRESS, 0x1C, 0x18) != HAL_OK) ok = 0;
  if (WriteMem(MPU6050_ADDRESS, 0x1B, 0x18) != HAL_OK) ok = 0;
  if (WriteMem(MPU6050_ADDRESS, 0x1A, 0x03) != HAL_OK) ok = 0;
  if (WriteMem(MPU6050_ADDRESS, 0x19, 0x09) != HAL_OK) ok = 0;

  if (WriteMem(MPU6050_ADDRESS, 0x6A, 0x00) != HAL_OK) ok = 0;
  if (WriteMem(MPU6050_ADDRESS, 0x37, 0x02) != HAL_OK) ok = 0;
  if (WriteMem(HMC5883L_ADDRESS, 0x00, 0x70) != HAL_OK) ok = 0;
  if (WriteMem(HMC5883L_ADDRESS, 0x01, 0x20) != HAL_OK) ok = 0;
  if (WriteMem(HMC5883L_ADDRESS, 0x02, 0x00) != HAL_OK) ok = 0;

  if (MS5611_Command(0x1E) == HAL_OK)
  {
    HAL_Delay(10);
    for (uint8_t i = 1; i <= 6; i++)
    {
      if (MS5611_ReadTwo((uint8_t)(0xA0 + i * 2), &ms5611_cal[i]) != HAL_OK)
      {
        ok = 0;
      }
    }
  }
  else
  {
    ok = 0;
  }

  (void)dummy;
  return ok;
}

uint8_t GY86_Read(GY86_Data_t *data)
{
  uint8_t buffer[14];
  uint8_t mag[6];
  uint8_t success = 1;

  data->mpu_ok = 0;
  data->hmc_ok = 0;
  data->ms5611_ok = 0;

  if (ReadMem(MPU6050_ADDRESS, 0x3B, buffer, 14) == HAL_OK)
  {
    data->ax = (int16_t)((buffer[0] << 8) | buffer[1]);
    data->ay = (int16_t)((buffer[2] << 8) | buffer[3]);
    data->az = (int16_t)((buffer[4] << 8) | buffer[5]);
    data->gx = (int16_t)((buffer[8] << 8) | buffer[9]);
    data->gy = (int16_t)((buffer[10] << 8) | buffer[11]);
    data->gz = (int16_t)((buffer[12] << 8) | buffer[13]);
    data->mpu_ok = 1;
  }
  else
  {
    success = 0;
  }

  if (ReadMem(HMC5883L_ADDRESS, 0x03, mag, 6) == HAL_OK)
  {
    data->mx = (int16_t)((mag[0] << 8) | mag[1]);
    data->mz = (int16_t)((mag[2] << 8) | mag[3]);
    data->my = (int16_t)((mag[4] << 8) | mag[5]);
    data->hmc_ok = 1;
  }
  else
  {
    success = 0;
  }

  uint32_t d1 = MS5611_ReadADC(0x48);
  uint32_t d2 = MS5611_ReadADC(0x58);
  if (d1 != 0 && d2 != 0 && ms5611_cal[5] != 0)
  {
    int32_t dt = (int32_t)d2 - ((int32_t)ms5611_cal[5] << 8);
    int32_t temp = 2000 + (((int64_t)dt * ms5611_cal[6]) >> 23);
    int64_t off = ((int64_t)ms5611_cal[2] << 16) +
                  (((int64_t)ms5611_cal[4] * dt) >> 7);
    int64_t sens = ((int64_t)ms5611_cal[1] << 15) +
                   (((int64_t)ms5611_cal[3] * dt) >> 8);
    int32_t pressure = (int32_t)((((int64_t)d1 * sens >> 21) - off) >> 15);
    data->temperature = temp / 100.0f;
    data->pressure = pressure / 100.0f;
    data->ms5611_ok = 1;
  }
  else
  {
    success = 0;
  }

  return success;
}
