/**
  ******************************************************************************
  * @file    app_display.c
  * @brief   OLED 人机界面
  ******************************************************************************
  * 屏幕 128x64，使用 6x8 字库：一行 21 个字符，正好 8 页，共 8 行。
  * 每行先拼成一个 21 字符的定宽字符串再整行写入显存，避免逐字段算 X 坐标。
  *
  * 分片推送的理由：软件 I2C 下整屏 1KB 一次送要 30ms 以上，一页 128 列约 4.2ms，
  * 都会挤占 10ms 控制周期；按 32 列切片后单片约 1.1ms，与报告“OLED 分片 ≤1.6ms”
  * 的预算相符。
  */
#include "app_display.h"
#include "app_state.h"
#include "oled.h"

#define TEXT_COLS       21U
#define TEXT_BUF_SIZE   (TEXT_COLS + 1U)

typedef struct
{
    char buf[TEXT_BUF_SIZE];
    uint8_t len;
} TextLine_t;

static uint32_t s_last_draw_ms;
static uint8_t s_page;
static uint8_t s_col;

/**
  * @brief  清空一行：整行先填空格，后续字段按顺序覆盖
  */
static void Tl_Reset(TextLine_t *line)
{
    uint8_t i;

    for (i = 0U; i < TEXT_COLS; i++)
    {
        line->buf[i] = ' ';
    }
    line->buf[TEXT_COLS] = '\0';
    line->len = 0U;
}

static void Tl_Ch(TextLine_t *line, char ch)
{
    if (line->len < TEXT_COLS)
    {
        line->buf[line->len] = ch;
        line->len++;
    }
}

static void Tl_Str(TextLine_t *line, const char *text)
{
    while (*text != '\0')
    {
        Tl_Ch(line, *text);
        text++;
    }
}

static void Tl_U32(TextLine_t *line, uint32_t value)
{
    char tmp[10];
    uint8_t n = 0U;

    if (value == 0U)
    {
        Tl_Ch(line, '0');
        return;
    }
    while ((value > 0U) && (n < 10U))
    {
        tmp[n] = (char)('0' + (uint8_t)(value % 10U));
        n++;
        value /= 10U;
    }
    while (n > 0U)
    {
        n--;
        Tl_Ch(line, tmp[n]);
    }
}

/**
  * @brief  定宽十进制：不足 width 位时左侧补空格（右对齐）
  */
static void Tl_U32Width(TextLine_t *line, uint32_t value, uint8_t width)
{
    char tmp[10];
    uint8_t n = 0U;
    uint32_t v = value;

    do
    {
        tmp[n] = (char)('0' + (uint8_t)(v % 10U));
        n++;
        v /= 10U;
    } while ((v > 0U) && (n < 10U));

    while (n < width)
    {
        Tl_Ch(line, ' ');
        width--;
    }
    while (n > 0U)
    {
        n--;
        Tl_Ch(line, tmp[n]);
    }
}

/**
  * @brief  带符号数：1 个符号位 + digits 位数字，数字左侧补 0
  */
static void Tl_Signed(TextLine_t *line, int32_t value, uint8_t digits)
{
    char tmp[10];
    uint8_t n = 0U;
    uint32_t v;

    Tl_Ch(line, (value < 0) ? '-' : '+');
    v = (value < 0) ? (uint32_t)(-value) : (uint32_t)value;

    do
    {
        tmp[n] = (char)('0' + (uint8_t)(v % 10U));
        n++;
        v /= 10U;
    } while ((v > 0U) && (n < 10U));

    while (n < digits)
    {
        Tl_Ch(line, '0');
        digits--;
    }
    while (n > 0U)
    {
        n--;
        Tl_Ch(line, tmp[n]);
    }
}

static void Tl_Hex2(TextLine_t *line, uint8_t value)
{
    static const char hex[] = "0123456789ABCDEF";

    Tl_Ch(line, hex[(value >> 4) & 0x0FU]);
    Tl_Ch(line, hex[value & 0x0FU]);
}

/**
  * @brief  把一行显存写到屏幕：21 个字符，X=0，Y=页号*8
  */
static void Tl_Show(TextLine_t *line, uint8_t page)
{
    line->buf[TEXT_COLS] = '\0';
    OLED_ShowString(0, (int16_t)(page * 8U), line->buf, OLED_6X8);
}

/**
  * @brief  重画整屏显存（只写内存，不产生 I2C 通信）
  */
static void Redraw(void)
{
    StatusReport_t st;
    TextLine_t line;
    int32_t temp;
    int32_t temp_int;
    uint32_t temp_frac;

    MainCtrl_GetStatus(&st);

    /* 第 0 页：设备状态全名 */
    Tl_Reset(&line);
    Tl_Str(&line, "STATE:");
    Tl_Str(&line, State_Name(st.state));
    Tl_Show(&line, 0U);

    /* 第 1 页：故障码短名 + 最近一次解锁拒绝位图 */
    Tl_Reset(&line);
    Tl_Str(&line, "F:");
    Tl_Str(&line, Fault_ShortName(st.fault));
    Tl_Str(&line, " REJ:");
    Tl_Hex2(&line, st.arm_reject);
    Tl_Show(&line, 1U);

    /* 第 2 页：自检位图、校准有效性、链路有效性 */
    Tl_Reset(&line);
    Tl_Str(&line, "SELF:");
    Tl_Hex2(&line, st.self_test);
    Tl_Str(&line, " CAL:");
    Tl_U32(&line, st.calib_valid);
    Tl_Str(&line, " LNK:");
    Tl_U32(&line, st.link_ok);
    Tl_Show(&line, 2U);

    /* 第 3、4 页：四路输出脉宽 */
    Tl_Reset(&line);
    Tl_Str(&line, "M1 ");
    Tl_U32Width(&line, st.pulse_us[0], 4U);
    Tl_Str(&line, " M2 ");
    Tl_U32Width(&line, st.pulse_us[1], 4U);
    Tl_Show(&line, 3U);

    Tl_Reset(&line);
    Tl_Str(&line, "M3 ");
    Tl_U32Width(&line, st.pulse_us[2], 4U);
    Tl_Str(&line, " M4 ");
    Tl_U32Width(&line, st.pulse_us[3], 4U);
    Tl_Show(&line, 4U);

    /* 第 5 页：CH3 原值 + 三个传感器有效位 */
    Tl_Reset(&line);
    Tl_Str(&line, "CH3:");
    Tl_U32Width(&line, st.channels[SBUS_THROTTLE_CHANNEL], 4U);
    Tl_Str(&line, " I:");
    Tl_U32(&line, st.imu_ok);
    Tl_Str(&line, " M:");
    Tl_U32(&line, st.mag_ok);
    Tl_Str(&line, " B:");
    Tl_U32(&line, st.baro_ok);
    Tl_Show(&line, 5U);

    /* 第 6 页：三轴角速度原始值 */
    Tl_Reset(&line);
    Tl_Str(&line, "GY:");
    Tl_Signed(&line, st.gx, 4U);
    Tl_Ch(&line, ' ');
    Tl_Signed(&line, st.gy, 4U);
    Tl_Ch(&line, ' ');
    Tl_Signed(&line, st.gz, 4U);
    Tl_Show(&line, 6U);

    /* 第 7 页：温度（℃×100 拆成整数与小数两位）与气压（Pa） */
    temp = st.temperature_cx100;
    temp_int = temp / 100;
    temp_frac = (uint32_t)((temp < 0) ? (-(temp % 100)) : (temp % 100));

    Tl_Reset(&line);
    Tl_Str(&line, "T:");
    Tl_Signed(&line, temp_int, 3U);
    Tl_Ch(&line, '.');
    Tl_U32Width(&line, temp_frac, 2U);
    Tl_Str(&line, "C P:");
    Tl_U32Width(&line, (uint32_t)st.pressure_pa, 6U);
    Tl_Show(&line, 7U);
}

void Display_Init(void)
{
    OLED_Init();
    s_last_draw_ms = HAL_GetTick();
    s_page = 0U;
    s_col = 0U;
}

/**
  * @brief  每个控制周期调用：到期重画显存，然后只推送一片 32 列
  */
void Display_Task(uint32_t now_ms)
{
    if ((uint32_t)(now_ms - s_last_draw_ms) >= OLED_UPDATE_MS)
    {
        s_last_draw_ms = now_ms;
        Redraw();
    }

    /* E10 降级时暂停推送，控制周期让给状态机与遥测 */
    if (MainCtrl_SlowdownActive() != 0U)
    {
        return;
    }

    OLED_UpdateArea((int16_t)(s_col * OLED_SLICE_COLS),
                    (int16_t)(s_page * 8U),
                    (uint8_t)OLED_SLICE_COLS,
                    8U);

    s_col++;
    if ((uint16_t)s_col * OLED_SLICE_COLS >= 128U)
    {
        s_col = 0U;
        s_page = (uint8_t)((s_page + 1U) & 0x07U);
    }
}
