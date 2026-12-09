/**
  ******************************************************************************
  * @file    hm10.c
  * @brief   HM-10 蓝牙串口链路驱动
  ******************************************************************************
  * 收发结构沿用 test/PCB_test/Core/Src/hm10.c：
  *   接收：逐字节中断，收到就放进环形缓冲区；
  *   发送：先把文本放进发送队列，再由中断一个字节一个字节发出去，主循环不等待。
  * 相对原文件的改动：
  *   1. 去掉“每秒发送 PCB_TEST OK”和“收到什么就回显什么”；
  *   2. 新增 HM10_ReadLine()：把字节按行拼起来，供应用层解析 ASCII 命令；
  *      行的边界由换行符决定，超过 64 字节的行整行丢弃（报告 E05）；
  *   3. 发送完成后在中断里直接续发下一个字节，行与行之间不留空隙。
  */
#include "hm10.h"
#include "usart.h"

#define HM10_RX_QUEUE_MASK 63U
#define HM10_TX_QUEUE_MASK 127U

/* 拼行状态机的状态 */
#define LINE_IDLE     0U    /* 还没有收到本行的内容 */
#define LINE_BODY     1U    /* 正在接收一行 */
#define LINE_OVERFLOW 2U    /* 本行已超过最大长度，后面的内容只丢弃不保存 */

static uint8_t hm10_rx_byte;
static HM10_Status_t hm10_status;
static uint8_t hm10_rx_queue[HM10_RX_QUEUE_MASK + 1U];
static volatile uint8_t hm10_rx_head;
static uint8_t hm10_rx_tail;
static uint8_t hm10_tx_queue[HM10_TX_QUEUE_MASK + 1U];
static uint8_t hm10_tx_head;
static volatile uint8_t hm10_tx_tail;
static uint8_t hm10_tx_byte;
static volatile uint8_t hm10_tx_busy;

static char hm10_line[BLE_LINE_MAX];
static uint8_t hm10_line_length;
static uint8_t hm10_line_state;

/**
  * @brief  启动下一字节的发送；没有数据或正在发送时直接返回
  */
void HM10_TxTask(void)
{
    HAL_StatusTypeDef status;

    if (hm10_tx_busy != 0U || hm10_tx_tail == hm10_tx_head)
    {
        return;
    }

    hm10_tx_byte = hm10_tx_queue[hm10_tx_tail];
    status = HAL_UART_Transmit_IT(&BLE_UART_HANDLE, &hm10_tx_byte, 1U);
    if (status == HAL_OK)
    {
        hm10_tx_tail = (uint8_t)((hm10_tx_tail + 1U) & HM10_TX_QUEUE_MASK);
        hm10_tx_busy = 1U;
    }
    else if (status != HAL_BUSY)
    {
        hm10_tx_tail = (uint8_t)((hm10_tx_tail + 1U) & HM10_TX_QUEUE_MASK);
        hm10_status.tx_error_count++;
    }
}

/**
  * @brief  把一段文本放进发送队列（不加换行）
  * @retval 1 = 全部放入；0 = 队列空间不足，整段放弃
  */
uint8_t HM10_SendString(const char *text)
{
    uint8_t used = (uint8_t)((hm10_tx_head - hm10_tx_tail) & HM10_TX_QUEUE_MASK);
    uint8_t free_bytes = (uint8_t)(HM10_TX_QUEUE_MASK - used);
    uint8_t length = 0U;

    while (text[length] != '\0')
    {
        length++;
    }
    if (length > free_bytes)
    {
        hm10_status.tx_error_count++;
        return 0U;
    }

    for (uint8_t i = 0U; i < length; i++)
    {
        hm10_tx_queue[hm10_tx_head] = (uint8_t)text[i];
        hm10_tx_head = (uint8_t)((hm10_tx_head + 1U) & HM10_TX_QUEUE_MASK);
    }
    return 1U;
}

/**
  * @brief  发送一行文本：内容 + 回车换行，然后启动发送
  * @retval 1 = 已放入队列；0 = 队列放不下“内容 + 换行”，整行放弃
  */
uint8_t HM10_SendLine(const char *text)
{
    uint8_t length = 0U;

    while (text[length] != '\0')
    {
        length++;
    }
    if (HM10_TxFree() < (uint8_t)(length + 2U))
    {
        hm10_status.tx_error_count++;
        return 0U;
    }

    (void)HM10_SendString(text);
    (void)HM10_SendString("\r\n");
    hm10_status.tx_lines++;
    HM10_TxTask();
    return 1U;
}

/**
  * @brief  发送队列剩余字节数
  */
uint8_t HM10_TxFree(void)
{
    uint8_t used = (uint8_t)((hm10_tx_head - hm10_tx_tail) & HM10_TX_QUEUE_MASK);
    return (uint8_t)(HM10_TX_QUEUE_MASK - used);
}

/**
  * @brief  取出一条完整的命令行
  * @param  line    输出缓冲，得到以 '\0' 结尾的一行（不含换行符）
  * @retval 1 = 取到一行；2 = 取到一行但超长已丢弃（line 为空串）；0 = 暂无完整的行
  */
uint8_t HM10_ReadLine(char *line, uint8_t max_len)
{
    uint8_t head = hm10_rx_head;    /* 先取快照，中断随时可能继续写入 */
    uint8_t result = 0U;

    line[0] = '\0';

    while (hm10_rx_tail != head)
    {
        uint8_t value = hm10_rx_queue[hm10_rx_tail];
        hm10_rx_tail = (uint8_t)((hm10_rx_tail + 1U) & HM10_RX_QUEUE_MASK);

        if (value == (uint8_t)'\n')
        {
            if (hm10_line_state == LINE_OVERFLOW)
            {
                /* 超长的行整行丢弃，只通知应用层“有一条非法命令” */
                result = 2U;
            }
            else if (hm10_line_state == LINE_BODY)
            {
                hm10_line[hm10_line_length] = '\0';
                for (uint8_t i = 0U; i <= hm10_line_length && i < max_len; i++)
                {
                    line[i] = hm10_line[i];
                }
                result = 1U;
            }
            hm10_line_state = LINE_IDLE;
            hm10_line_length = 0U;
            if (result != 0U)
            {
                break;      /* 一次只交出一行，剩下的留给下次调用 */
            }
        }
        else if (value == (uint8_t)'\r' || value == 0U)
        {
            /* 回车与空字节忽略 */
        }
        else
        {
            hm10_line_state = LINE_BODY;
            if (hm10_line_length < (BLE_LINE_MAX - 1U))
            {
                hm10_line[hm10_line_length] = (char)value;
                hm10_line_length++;
            }
            else
            {
                hm10_line_state = LINE_OVERFLOW;
            }
        }
    }
    return result;
}

void HM10_Init(void)
{
    hm10_status.rx_count = 0U;
    hm10_status.rx_dropped = 0U;
    hm10_status.tx_error_count = 0U;
    hm10_status.tx_lines = 0U;
    hm10_status.ready = 1U;
    hm10_rx_head = 0U;
    hm10_rx_tail = 0U;
    hm10_tx_head = 0U;
    hm10_tx_tail = 0U;
    hm10_tx_busy = 0U;
    hm10_line_length = 0U;
    hm10_line_state = LINE_IDLE;

    HAL_NVIC_SetPriority(USART1_IRQn, BLE_IRQ_PRIORITY, 0U);
    HAL_NVIC_EnableIRQ(USART1_IRQn);

    if (HAL_UART_Receive_IT(&BLE_UART_HANDLE, &hm10_rx_byte, 1U) != HAL_OK)
    {
        hm10_status.ready = 0U;
    }
}

void HM10_RxCpltCallback(void)
{
    uint8_t next;

    hm10_status.rx_count++;

    next = (uint8_t)((hm10_rx_head + 1U) & HM10_RX_QUEUE_MASK);
    if (next != hm10_rx_tail)
    {
        hm10_rx_queue[hm10_rx_head] = hm10_rx_byte;
        hm10_rx_head = next;
    }
    else
    {
        hm10_status.rx_dropped++;
    }

    if (HAL_UART_Receive_IT(&BLE_UART_HANDLE, &hm10_rx_byte, 1U) != HAL_OK)
    {
        hm10_status.ready = 0U;
    }
}

void HM10_TxCpltCallback(void)
{
    hm10_tx_busy = 0U;
    HM10_TxTask();       /* 在中断里直接续发下一个字节 */
}

void HM10_ErrorCallback(void)
{
    __HAL_UART_CLEAR_OREFLAG(&BLE_UART_HANDLE);

    if (HAL_UART_GetState(&BLE_UART_HANDLE) != HAL_UART_STATE_BUSY_RX)
    {
        /* 溢出等错误会结束本次接收：先中止再重新启动（报告 E06） */
        (void)HAL_UART_AbortReceive(&BLE_UART_HANDLE);
        hm10_status.ready = 1U;
        if (HAL_UART_Receive_IT(&BLE_UART_HANDLE, &hm10_rx_byte, 1U) != HAL_OK)
        {
            hm10_status.ready = 0U;
        }
    }
}

const HM10_Status_t *HM10_GetStatus(void)
{
    return &hm10_status;
}
