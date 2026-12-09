/**
  ******************************************************************************
  * @file    sbus.c
  * @brief   SBUS 遥控接收驱动
  ******************************************************************************
  * 接收方案沿用挑战点8：DMA 普通模式一次接收 25 字节，帧结束时由 USART6 空闲中断通知，
  * 中断里只置标志，主循环调用 SBUS_Task() 取帧、校验、解包。
  * 帧的判据与解包算法沿用 test/PCB_test/Core/Src/sbus.c（帧头 0x0F、帧尾 0x00、11 位通道）。
  *
  * 四条约定（报告 3.3.2 节，集成时不得破坏）：
  *   1. DMA 每次只接收 25 字节，收到 25 字节是“满帧”的唯一判据；
  *   2. frame_ready 由中断置位、由主循环清除，清除在关中断的临界区内完成；
  *   3. SBUS_Task 无新帧时立即返回，不等待；
  *   4. 读取通道数组前关中断取快照，读完立即开中断。
  */
#include "sbus.h"
#include "usart.h"
#include <string.h>

#define SBUS_HEADER 0x0FU
#define SBUS_ENDFLAG 0x00U
#define SBUS_FLAG_FRAME_LOST 0x04U
#define SBUS_FLAG_FAILSAFE 0x08U

static uint8_t sbus_dma_buffer[SBUS_FRAME_SIZE];  /* DMA 目的缓冲 */
static uint8_t sbus_frame[SBUS_FRAME_SIZE];       /* 交给主循环的帧 */
static volatile uint8_t sbus_frame_ready;
static volatile uint8_t sbus_rx_stalled;          /* 中断里重装失败，留给主循环处理 */
static SBUS_Status_t sbus_status;

DMA_HandleTypeDef hdma_sbus_rx;

/**
  * @brief  配置 USART6_RX 的 DMA 通道与中断
  */
static void SBUS_DmaInit(void)
{
    __HAL_RCC_DMA2_CLK_ENABLE();

    hdma_sbus_rx.Instance = SBUS_DMA_STREAM;
    hdma_sbus_rx.Init.Channel = SBUS_DMA_CHANNEL;
    hdma_sbus_rx.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hdma_sbus_rx.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_sbus_rx.Init.MemInc = DMA_MINC_ENABLE;
    hdma_sbus_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_sbus_rx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
    hdma_sbus_rx.Init.Mode = DMA_NORMAL;
    hdma_sbus_rx.Init.Priority = DMA_PRIORITY_LOW;
    hdma_sbus_rx.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
    (void)HAL_DMA_Init(&hdma_sbus_rx);
    __HAL_LINKDMA(&SBUS_UART_HANDLE, hdmarx, hdma_sbus_rx);

    HAL_NVIC_SetPriority(SBUS_DMA_IRQn, SBUS_IRQ_PRIORITY, 0U);
    HAL_NVIC_EnableIRQ(SBUS_DMA_IRQn);
    HAL_NVIC_SetPriority(USART6_IRQn, SBUS_IRQ_PRIORITY, 0U);
    HAL_NVIC_EnableIRQ(USART6_IRQn);
}

/**
  * @brief  重装 DMA 与空闲中断（对应挑战点8 的 DMA_Rearm / 报告的 SBUS_Rearm）
  */
static void SBUS_Rearm(void)
{
    __HAL_UART_CLEAR_OREFLAG(&SBUS_UART_HANDLE);
    __HAL_UART_CLEAR_NEFLAG(&SBUS_UART_HANDLE);
    __HAL_UART_CLEAR_FEFLAG(&SBUS_UART_HANDLE);
    __HAL_UART_CLEAR_PEFLAG(&SBUS_UART_HANDLE);

    sbus_rx_stalled = 0U;
    if (HAL_UARTEx_ReceiveToIdle_DMA(&SBUS_UART_HANDLE, sbus_dma_buffer,
                                     SBUS_FRAME_SIZE) != HAL_OK)
    {
        /* 串口状态不是 READY 时无法重装，交给主循环先中止再重试 */
        sbus_rx_stalled = 1U;
    }
}

void SBUS_Init(void)
{
    sbus_frame_ready = 0U;
    sbus_rx_stalled = 0U;
    memset(&sbus_status, 0, sizeof(sbus_status));
    for (uint8_t i = 0; i < SBUS_CHANNEL_COUNT; i++)
    {
        /* 上电默认值沿用 PCB_test：992 高于“油门最低”阈值，收到真实帧之前不可能满足解锁条件 */
        sbus_status.channels[i] = 992U;
    }
    sbus_status.last_valid_ms = HAL_GetTick();

    SBUS_DmaInit();
    SBUS_Rearm();
}

/**
  * @brief  一帧接收结束（收满 25 字节或线路空闲）时由 HAL 回调，运行在中断里
  * @param  size 本次收到的字节数
  */
void SBUS_RxEventCallback(uint16_t size)
{
    if (size == SBUS_FRAME_SIZE)
    {
        if (sbus_frame_ready != 0U)
        {
            /* 上一帧还没被主循环取走：按单缓冲约定丢弃本帧，不覆盖旧帧 */
            sbus_status.drop_cnt++;
        }
        else
        {
            memcpy(sbus_frame, sbus_dma_buffer, SBUS_FRAME_SIZE);
            sbus_frame_ready = 1U;
        }
    }
    else
    {
        /* 长度不足 25 字节说明帧被噪声打断或波特率不对 */
        sbus_status.err_cnt++;
    }
    SBUS_Rearm();
}

/**
  * @brief  串口错误（溢出、帧错误、奇偶错）回调，HAL 已结束本次接收
  */
void SBUS_ErrorCallback(void)
{
    sbus_status.err_cnt++;
    if (HAL_UART_GetState(&SBUS_UART_HANDLE) != HAL_UART_STATE_READY)
    {
        (void)HAL_UART_AbortReceive(&SBUS_UART_HANDLE);
    }
    SBUS_Rearm();
}

/**
  * @brief  解包：22 字节通道数据按 11 位从低位到高位拼接成 16 个通道
  */
static void SBUS_Unpack(const uint8_t *frame)
{
    uint16_t bit_index = 0U;

    for (uint8_t channel = 0U; channel < SBUS_CHANNEL_COUNT; channel++)
    {
        uint16_t value = 0U;
        for (uint8_t bit = 0U; bit < 11U; bit++)
        {
            uint16_t byte_index = 1U + (bit_index >> 3);
            uint8_t shift = (uint8_t)(bit_index & 7U);
            if ((frame[byte_index] & (uint8_t)(1U << shift)) != 0U)
            {
                value |= (uint16_t)(1U << bit);
            }
            bit_index++;
        }
        sbus_status.channels[channel] = value;
    }

    sbus_status.ch17 = (frame[23] & 0x01U) != 0U;
    sbus_status.ch18 = (frame[23] & 0x02U) != 0U;
}

/**
  * @brief  主循环每个控制周期调用一次；无新帧时只做一次标志判断就返回
  */
void SBUS_Task(void)
{
    uint8_t work[SBUS_FRAME_SIZE];
    uint32_t primask;

    if (sbus_rx_stalled != 0U)
    {
        /* 中断里重装失败：在主循环里中止残留的接收后重新重装 */
        if (HAL_UART_GetState(&SBUS_UART_HANDLE) != HAL_UART_STATE_READY)
        {
            (void)HAL_UART_AbortReceive(&SBUS_UART_HANDLE);
        }
        SBUS_Rearm();
    }

    if (sbus_frame_ready != 0U)
    {
        /* 临界区：取走帧并清标志，防止中断在“已清标志未拷贝完”的窗口里写入新帧 */
        primask = __get_PRIMASK();
        __disable_irq();
        memcpy(work, sbus_frame, SBUS_FRAME_SIZE);
        sbus_frame_ready = 0U;
        if (primask == 0U)
        {
            __enable_irq();
        }

        if ((work[0] == SBUS_HEADER) && (work[SBUS_FRAME_SIZE - 1U] == SBUS_ENDFLAG))
        {
            /* 标志字节总是如实记录，便于调试时观察接收机状态 */
            sbus_status.frame_lost = (work[23] & SBUS_FLAG_FRAME_LOST) != 0U;
            sbus_status.failsafe = (work[23] & SBUS_FLAG_FAILSAFE) != 0U;

            if ((work[23] & (SBUS_FLAG_FRAME_LOST | SBUS_FLAG_FAILSAFE)) == 0U)
            {
                SBUS_Unpack(work);
                sbus_status.frame_count++;
                sbus_status.last_valid_ms = HAL_GetTick();
            }
            else
            {
                /* 带丢帧或失控标志的帧：不更新通道值，也不刷新链路有效时间 */
                sbus_status.flag_cnt++;
            }
        }
        else
        {
            sbus_status.bad_cnt++;
        }
    }

    /* 连续超过阈值没有合法帧，判定链路失效 */
    if ((uint32_t)(HAL_GetTick() - sbus_status.last_valid_ms) > SBUS_LINK_TIMEOUT_MS)
    {
        sbus_status.link_ok = 0U;
    }
    else
    {
        sbus_status.link_ok = 1U;
    }
}

/**
  * @brief  取状态快照，关中断拷贝，避免读到一半被中断改写
  */
void SBUS_GetStatusSnapshot(SBUS_Status_t *status)
{
    uint32_t primask;

    if (status == NULL)
    {
        return;
    }
    primask = __get_PRIMASK();
    __disable_irq();
    *status = sbus_status;
    if (primask == 0U)
    {
        __enable_irq();
    }
}
