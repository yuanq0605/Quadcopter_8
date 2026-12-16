/**
  ******************************************************************************
  * @file    gy86.c
  * @brief   GY-86 传感器驱动
  ******************************************************************************
  * 初始化的寄存器序列、三器件的地址与读法沿用挑战点4 的 gy86.c。为满足报告的实时性
  * 与保护要求，做了三处改动：
  *   1. 每次访问都检查应答：失败时把对应的有效标志清零，连续失败达到阈值就调用
  *      I2C_BusRecovery()（报告 E02），不再返回上一次的旧值；
  *   2. MS5611 的“启动转换 → 等待 10ms → 读结果”拆成状态机，每个慢周期只走一步，
  *      主循环里不再出现 10ms 的阻塞延时；
  *   3. 新增陀螺仪零偏校准：在锁定且静止时连续采样求平均（报告 FR03）。
  */
#include "gy86.h"
#include "soft_i2c.h"

static GY86_Data_t gy86_data;
static GY86_Calib_t gy86_calib;
static uint16_t ms5611_cal[7];          /* MS5611 出厂校准系数 C[1]~C[6] */

/* 气压计分步状态机 */
#define BARO_START_D1   0U    /* 启动气压转换 */
#define BARO_READ_D1    1U    /* 读气压结果，同时启动温度转换 */
#define BARO_READ_D2    2U    /* 读温度结果并换算 */
static uint8_t baro_step;
static uint32_t baro_step_ms;
static uint32_t baro_d1;

/* 校准采样 */
static uint32_t calib_sum[3];
static uint8_t calib_count;
static uint8_t calib_running;

// ================== 内部函数 ==================

/**
  * @brief  记录一次访问的结果，必要时恢复总线
  */
static uint8_t GY86_Check(uint8_t status)
{
    if (status == I2C_OK)
    {
        gy86_data.i2c_err_cnt = 0U;
    }
    else
    {
        if (gy86_data.i2c_err_cnt < GY86_I2C_ERR_MAX)
        {
            gy86_data.i2c_err_cnt++;
        }
        if (gy86_data.i2c_err_cnt >= GY86_I2C_ERR_MAX)
        {
            /* 连续失败：认为总线可能被从机拉死，补 9 个时钟并产生停止条件 */
            I2C_BusRecovery();
            gy86_data.recovery_cnt++;
            gy86_data.i2c_err_cnt = 0U;
        }
    }
    return status;
}

static void MPU6050_Init(void)
{
    I2C_WriteReg(MPU6050_ADDR, 0x6B, 0x80); HAL_Delay(100);
    I2C_WriteReg(MPU6050_ADDR, 0x6B, 0x00); HAL_Delay(50);
    I2C_WriteReg(MPU6050_ADDR, 0x1C, 0x18);
    I2C_WriteReg(MPU6050_ADDR, 0x1B, 0x18);
    I2C_WriteReg(MPU6050_ADDR, 0x1A, 0x03);
    I2C_WriteReg(MPU6050_ADDR, 0x19, 0x09);
	
    // 开启 MPU6050 旁路模式
    I2C_WriteReg(MPU6050_ADDR, 0x6A, 0x00);
    I2C_WriteReg(MPU6050_ADDR, 0x37, 0x02);
    HAL_Delay(10);
}

static void HMC5883L_Init(void)
{
    I2C_WriteReg(HMC5883L_ADDR, 0x00, 0x70);
    I2C_WriteReg(HMC5883L_ADDR, 0x01, 0x20);
    I2C_WriteReg(HMC5883L_ADDR, 0x02, 0x00);
    HAL_Delay(10);
}

/**
  * @brief  读 MS5611 的 ADC 结果：先发读命令 0x00，再连读 3 个字节
  */
static uint32_t MS5611_ReadADC(uint8_t *status)
{
    uint8_t buf[3];

    buf[0] = 0U; buf[1] = 0U; buf[2] = 0U;
    *status = I2C_WriteCmd(MS5611_ADDR, 0x00);
    if (*status == I2C_OK)
    {
        I2C_Start();
        *status = I2C_SendByte(MS5611_ADDR | 1);
        if (*status == I2C_OK)
        {
            for (uint8_t i = 0; i < 3; i++) {
                buf[i] = I2C_ReceiveByte();
                I2C_SendAck(i == 2 ? 1 : 0);
            }
        }
        I2C_Stop();
    }
    return ((uint32_t)buf[0] << 16) | ((uint32_t)buf[1] << 8) | buf[2];
}

/**
  * @brief  读 MS5611 的出厂校准系数
  */
static void MS5611_Init(void)
{
    uint8_t buf[2];

    for (uint8_t i = 1; i <= 6; i++) {
        I2C_WriteCmd(MS5611_ADDR, 0xA0 + i * 2);
        I2C_Start();
        I2C_SendByte(MS5611_ADDR | 1);
        buf[0] = I2C_ReceiveByte();
        I2C_SendAck(0);
        buf[1] = I2C_ReceiveByte();
        I2C_SendAck(1);
        I2C_Stop();
        ms5611_cal[i] = (uint16_t)((buf[0] << 8) | buf[1]);
    }
}

/**
  * @brief  由 D1（气压）、D2（温度）和校准系数算出气压与温度，公式沿用挑战点4
  */
static void MS5611_Compute(uint32_t d1, uint32_t d2)
{
    int32_t dT = d2 - ((uint32_t)ms5611_cal[5] << 8);
    int32_t TEMP = 2000 + ((int64_t)dT * ms5611_cal[6]) / 8388608;
    int64_t OFF  = ((int64_t)ms5611_cal[2] << 16) + ((int64_t)ms5611_cal[4] * dT) / 128;
    int64_t SENS = ((int64_t)ms5611_cal[1] << 15) + ((int64_t)ms5611_cal[3] * dT) / 256;
    int32_t P = (int32_t)(((int64_t)d1 * SENS / 2097152 - OFF) / 32768);

    gy86_data.temperature_cx100 = TEMP;   /* 公式给出的 TEMP 本身就是 ×100 */
    gy86_data.pressure_pa = P;            /* 公式给出的 P 以 Pa 为单位（101325 左右） */
}

// ================== 对外接口 ==================

/**
  * @brief  上电自检与初始化：扫描三器件 → 配置寄存器 → 首次读取，结果存入 self_test
  */
void GY86_Init(void)
{
    uint8_t found = 0U;
    uint8_t status;

    I2C_Init();
    I2C_BusRecovery();

    gy86_data.self_test = 0U;
    gy86_data.i2c_err_cnt = 0U;

    /* I2C 扫描：三个器件都应应答 */
    if (I2C_Probe(MPU6050_ADDR) == I2C_OK) found |= GY86_DEV_MPU;

    if ((found & GY86_DEV_MPU) != 0U)
    {
        MPU6050_Init();
		if (I2C_Probe(HMC5883L_ADDR) == I2C_OK) found |= GY86_DEV_HMC;
        if ((found & GY86_DEV_HMC) != 0U)
        {
            HMC5883L_Init();
        }
    }
	
    if (I2C_Probe(MS5611_ADDR) == I2C_OK) found |= GY86_DEV_BARO;
    if ((found & GY86_DEV_BARO) != 0U)
    {
        status = I2C_WriteCmd(MS5611_ADDR, 0x1E);     /* 复位 */
        HAL_Delay(10);
        if (status == I2C_OK)
        {
            MS5611_Init();
            /* 校准系数全为 0 说明没有真正读到 */
            if (ms5611_cal[1] == 0U && ms5611_cal[6] == 0U)
            {
                found &= (uint8_t)~GY86_DEV_BARO;
            }
        }
        else
        {
            found &= (uint8_t)~GY86_DEV_BARO;
        }
    }

    gy86_data.self_test = found;
    baro_step = BARO_START_D1;
    baro_step_ms = HAL_GetTick();
    calib_running = 0U;
    gy86_calib.valid = 0U;

    /* 首次读取：失败只是把有效标志清零，不影响自检结论 */
    GY86_ReadImu(&gy86_data, HAL_GetTick());
}

/**
  * @brief  每个控制周期调用：读 MPU6050（14 字节突发读），隔一个周期读一次 HMC5883L
  */
void GY86_ReadImu(GY86_Data_t *data, uint32_t now)
{
    uint8_t buf[14];

    if ((data->self_test & GY86_DEV_MPU) != 0U)
    {
        if (GY86_Check(I2C_ReadBytes(MPU6050_ADDR, 0x3B, buf, 14)) == I2C_OK)
        {
            data->ax = (int16_t)((buf[0] << 8) | buf[1]);
            data->ay = (int16_t)((buf[2] << 8) | buf[3]);
            data->az = (int16_t)((buf[4] << 8) | buf[5]);
            data->gx = (int16_t)((buf[8] << 8) | buf[9]);
            data->gy = (int16_t)((buf[10] << 8) | buf[11]);
            data->gz = (int16_t)((buf[12] << 8) | buf[13]);
            data->mpu_ok = 1U;
            data->imu_ms = now;
        }
        else
        {
            data->mpu_ok = 0U;       /* 读失败：数据无效，不沿用旧值 */
        }
    }

    /* 磁力计 10Hz 足够：每两个控制周期读一次，交替分摊总线时间 */
    if (((data->self_test & GY86_DEV_HMC) != 0U) &&
        ((uint32_t)(now - data->mag_ms) >= GY86_MAG_PERIOD_MS))
    {
        if (GY86_Check(I2C_ReadBytes(HMC5883L_ADDR, 0x03, buf, 6)) == I2C_OK)
        {
            data->mx = (int16_t)((buf[0] << 8) | buf[1]);
            data->mz = (int16_t)((buf[2] << 8) | buf[3]); // 注意顺序 X, Z, Y
            data->my = (int16_t)((buf[4] << 8) | buf[5]);
            data->hmc_ok = 1U;
            data->mag_ms = now;
        }
        else
        {
            data->hmc_ok = 0U;
        }
    }
}

/**
  * @brief  每个控制周期调用，内部按慢周期推进气压计状态机
  *
  *         START_D1 --100ms--> READ_D1(读气压, 启动温度转换) --100ms--> READ_D2(读温度并换算)
  *         转换最长需要约 9ms，两步之间有 100ms，所以不需要等待。
  */
void GY86_Task(GY86_Data_t *data, uint32_t now)
{
    uint8_t status = I2C_OK;
    uint32_t value = 0U;

    if ((data->self_test & GY86_DEV_BARO) == 0U)
    {
        return;
    }
    if ((uint32_t)(now - baro_step_ms) < GY86_BARO_PERIOD_MS)
    {
        return;
    }
    baro_step_ms = now;

    switch (baro_step)
    {
    case BARO_START_D1:
        status = I2C_WriteCmd(MS5611_ADDR, 0x48);      /* OSR = 4096，启动气压转换 */
        if (status == I2C_OK)
        {
            baro_step = BARO_READ_D1;
        }
        break;

    case BARO_READ_D1:
        value = MS5611_ReadADC(&status);
        if (status == I2C_OK)
        {
            baro_d1 = value;
            status = I2C_WriteCmd(MS5611_ADDR, 0x58);  /* 启动温度转换 */
            if (status == I2C_OK)
            {
                baro_step = BARO_READ_D2;
            }
        }
        break;

    default:
        value = MS5611_ReadADC(&status);
        if (status == I2C_OK)
        {
            MS5611_Compute(baro_d1, value);
            data->baro_ok = 1U;
            data->baro_ms = now;
            baro_step = BARO_START_D1;
        }
        break;
    }

    if (status != I2C_OK)
    {
        /* 任何一步失败都回到起点，下一轮重新开始 */
        data->baro_ok = 0U;
        baro_step = BARO_START_D1;
    }
    (void)GY86_Check(status);
}

GY86_Data_t *GY86_GetData(void)
{
    return &gy86_data;
}

/**
  * @brief  开始一次陀螺仪零偏校准
  */
void GY86_CalibBegin(void)
{
    calib_sum[0] = 0U;
    calib_sum[1] = 0U;
    calib_sum[2] = 0U;
    calib_count = 0U;
    calib_running = 1U;
}

/**
  * @brief  每个控制周期用最新的 MPU6050 样本喂给校准
  * @retval GY86_CAL_BUSY 采样中；GY86_CAL_DONE 完成且有效；GY86_CAL_MOVED 检测到运动，校准失败
  */
uint8_t GY86_CalibUpdate(const GY86_Data_t *data)
{
    uint32_t magnitude;

    if (calib_running == 0U)
    {
        return GY86_CAL_DONE;
    }
    if (data->mpu_ok == 0U)
    {
        /* 样本无效：重新开始，不把无效数据算进零偏 */
        GY86_CalibBegin();
        return GY86_CAL_BUSY;
    }

    /* 静止判定：角速度接近 0，且加速度模长接近 1g（静止放置或匀速） */
    magnitude = (uint32_t)((data->ax >= 0) ? data->ax : -data->ax) +
                (uint32_t)((data->ay >= 0) ? data->ay : -data->ay) +
                (uint32_t)((data->az >= 0) ? data->az : -data->az);
    if ((uint16_t)(data->gx >= 0 ? data->gx : -data->gx) > GY86_GYRO_STILL_LSB ||
        (uint16_t)(data->gy >= 0 ? data->gy : -data->gy) > GY86_GYRO_STILL_LSB ||
        (uint16_t)(data->gz >= 0 ? data->gz : -data->gz) > GY86_GYRO_STILL_LSB ||
        magnitude < GY86_ACCEL_1G_LSB / 2U ||
        magnitude > GY86_ACCEL_1G_LSB * 2U)
    {
        calib_running = 0U;
        return GY86_CAL_MOVED;
    }

    calib_sum[0] += (int32_t)data->gx;
    calib_sum[1] += (int32_t)data->gy;
    calib_sum[2] += (int32_t)data->gz;
    calib_count++;

    if (calib_count >= GY86_CAL_SAMPLES)
    {
        gy86_calib.gx = (int16_t)(calib_sum[0] / GY86_CAL_SAMPLES);
        gy86_calib.gy = (int16_t)(calib_sum[1] / GY86_CAL_SAMPLES);
        gy86_calib.gz = (int16_t)(calib_sum[2] / GY86_CAL_SAMPLES);
        gy86_calib.valid = 1U;
        calib_running = 0U;
        return GY86_CAL_DONE;
    }
    return GY86_CAL_BUSY;
}

const GY86_Calib_t *GY86_GetCalib(void)
{
    return &gy86_calib;
}
