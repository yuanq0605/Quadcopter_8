/**
  ******************************************************************************
  * @file    app_link.c
  * @brief   蓝牙链路：ASCII 命令解析与遥测
  ******************************************************************************
  * 分层：
  *   HM10 驱动负责“字节进环形缓冲、按行取出、按队列发送”；
  *   本文件只做“一行文本 → 一条命令 → 一条应答”，不碰寄存器，也不改状态，
  *   状态迁移一律通过 app_state.c 的命令函数请求。
  *
  * 应答格式（换行由 HM10_SendLine 自动补 CRLF）：
  *   OK,<命令>[,<原因>]     执行成功
  *   ERR,E05,<LEN|CMD|ARG|STATE>  长度 / 命令字 / 参数 / 当前状态不允许
  *   ERR,E08,RANGE          参数越界（报告 E08）
  *
  * 遥测帧：T,<state>,<fault>,<m1>,<m2>,<m3>,<m4>,<flags>,<ch3>
  *   flags 依次为 link / imu / mag / baro / calib / ARMED|RUNNING / TEST / PROTECTED
  */
#include "app_link.h"
#include "app_state.h"
#include "gy86.h"
#include "hm10.h"

/* 行拼接器：避免使用 sprintf，减少栈与库开销 */
typedef struct
{
    char *buf;
    uint8_t cap;
    uint8_t len;
} LineBuilder_t;

static uint32_t s_last_telem_ms;
static uint8_t s_slowdown_skip;

static void Lb_Reset(LineBuilder_t *lb, char *buf, uint8_t cap)
{
    lb->buf = buf;
    lb->cap = cap;
    lb->len = 0U;
    if (cap > 0U)
    {
        buf[0] = '\0';
    }
}

static void Lb_Ch(LineBuilder_t *lb, char ch)
{
    if ((uint8_t)(lb->len + 1U) < lb->cap)
    {
        lb->buf[lb->len] = ch;
        lb->len++;
        lb->buf[lb->len] = '\0';
    }
}

static void Lb_Str(LineBuilder_t *lb, const char *text)
{
    while (*text != '\0')
    {
        Lb_Ch(lb, *text);
        text++;
    }
}

static void Lb_U32(LineBuilder_t *lb, uint32_t value)
{
    char tmp[10];
    uint8_t n = 0U;

    if (value == 0U)
    {
        Lb_Ch(lb, '0');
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
        Lb_Ch(lb, tmp[n]);
    }
}

static void Lb_Hex2(LineBuilder_t *lb, uint8_t value)
{
    static const char hex[] = "0123456789ABCDEF";

    Lb_Ch(lb, hex[(value >> 4) & 0x0FU]);
    Lb_Ch(lb, hex[value & 0x0FU]);
}

static void Lb_Send(LineBuilder_t *lb)
{
    (void)HM10_SendLine(lb->buf);
}

/**
  * @brief  发送一条固定文本
  */
static void SendText(const char *text)
{
    (void)HM10_SendLine(text);
}

/**
  * @brief  字符串比较
  */
static uint8_t StrEq(const char *a, const char *b)
{
    while ((*a != '\0') && (*b != '\0'))
    {
        if (*a != *b)
        {
            return 0U;
        }
        a++;
        b++;
    }
    return (*a == *b) ? 1U : 0U;
}

/**
  * @brief  原地转大写，命令与参数名统一按大写比较
  */
static void ToUpper(char *text)
{
    while (*text != '\0')
    {
        if ((*text >= 'a') && (*text <= 'z'))
        {
            *text = (char)(*text - 'a' + 'A');
        }
        text++;
    }
}

/**
  * @brief  按空格或逗号切分，原地写 '\0'
  * @retval 参数个数（含命令字）
  */
static uint8_t Tokenize(char *line, char *argv[], uint8_t max_args)
{
    uint8_t argc = 0U;
    char *p = line;

    while ((*p != '\0') && (argc < max_args))
    {
        while ((*p == ' ') || (*p == ',') || (*p == '\t'))
        {
            p++;
        }
        if (*p == '\0')
        {
            break;
        }
        argv[argc] = p;
        argc++;
        while ((*p != '\0') && (*p != ' ') && (*p != ',') && (*p != '\t'))
        {
            p++;
        }
        if (*p != '\0')
        {
            *p = '\0';
            p++;
        }
    }
    return argc;
}

/**
  * @brief  纯十进制解析；空串、带符号或超过 6 位一律判非法
  */
static uint8_t ParseU32(const char *text, uint32_t *out)
{
    uint32_t value = 0U;
    uint8_t any = 0U;

    while (*text != '\0')
    {
        if ((*text < '0') || (*text > '9'))
        {
            return 0U;
        }
        if (value > 999999U)
        {
            return 0U;
        }
        value = value * 10U + (uint32_t)(*text - '0');
        any = 1U;
        text++;
    }
    if (any == 0U)
    {
        return 0U;
    }
    *out = value;
    return 1U;
}

/**
  * @brief  发遥测帧
  */
static void SendTelemetry(void)
{
    StatusReport_t st;
    LineBuilder_t lb;
    char buf[BLE_LINE_MAX];
    uint8_t flags = 0U;

    MainCtrl_GetStatus(&st);

    if (st.link_ok != 0U)
    {
        flags |= 0x01U;
    }
    if (st.imu_ok != 0U)
    {
        flags |= 0x02U;
    }
    if (st.mag_ok != 0U)
    {
        flags |= 0x04U;
    }
    if (st.baro_ok != 0U)
    {
        flags |= 0x08U;
    }
    if (st.calib_valid != 0U)
    {
        flags |= 0x10U;
    }
    if ((st.state == DEVICE_ARMED) || (st.state == DEVICE_RUNNING))
    {
        flags |= 0x20U;
    }
    if (st.state == DEVICE_TEST)
    {
        flags |= 0x40U;
    }
    if (st.state == DEVICE_PROTECTED)
    {
        flags |= 0x80U;
    }

    Lb_Reset(&lb, buf, BLE_LINE_MAX);
    Lb_Str(&lb, "T,");
    Lb_Str(&lb, State_Name(st.state));
    Lb_Ch(&lb, ',');
    Lb_Str(&lb, Fault_Name(st.fault));
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.pulse_us[0]);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.pulse_us[1]);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.pulse_us[2]);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.pulse_us[3]);
    Lb_Ch(&lb, ',');
    Lb_Hex2(&lb, flags);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.channels[SBUS_THROTTLE_CHANNEL]);
    Lb_Send(&lb);
}

/**
  * @brief  STATUS：两行，ST 是状态与有效性，OUT 是四路输出与 CH3
  */
static void CmdStatus(void)
{
    StatusReport_t st;
    LineBuilder_t lb;
    char buf[BLE_LINE_MAX];

    MainCtrl_GetStatus(&st);

    Lb_Reset(&lb, buf, BLE_LINE_MAX);
    Lb_Str(&lb, "ST,");
    Lb_Str(&lb, State_Name(st.state));
    Lb_Ch(&lb, ',');
    Lb_Str(&lb, Fault_Name(st.fault));
    Lb_Ch(&lb, ',');
    Lb_Hex2(&lb, st.self_test);
    Lb_Ch(&lb, ',');
    Lb_Hex2(&lb, st.arm_reject);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.calib_valid);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.link_ok);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.imu_ok);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.mag_ok);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.baro_ok);
    Lb_Send(&lb);

    Lb_Reset(&lb, buf, BLE_LINE_MAX);
    Lb_Str(&lb, "OUT,");
    Lb_U32(&lb, st.pulse_us[0]);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.pulse_us[1]);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.pulse_us[2]);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.pulse_us[3]);
    Lb_Ch(&lb, ',');
    Lb_U32(&lb, st.channels[SBUS_THROTTLE_CHANNEL]);
    Lb_Send(&lb);
}

/**
  * @brief  ARM：锁定时请求解锁，拒绝时回报位图
  */
static void CmdArm(void)
{
    uint8_t reject = 0U;
    CmdResult_t result = MainCtrl_CmdArm(&reject);

    if (result == CMD_OK)
    {
        SendText("OK,ARM");
    }
    else if (result == CMD_ERR_STATE)
    {
        SendText("ERR,E05,STATE");
    }
    else
    {
        LineBuilder_t lb;
        char buf[24];

        Lb_Reset(&lb, buf, (uint8_t)sizeof(buf));
        Lb_Str(&lb, "ERR,ARM,REJ=");
        Lb_Hex2(&lb, reject);
        Lb_Send(&lb);
    }
}

/**
  * @brief  DISARM：回最低油门并锁定，回报停机原因
  */
static void CmdDisarm(void)
{
    const char *reason = 0;
    CmdResult_t result = MainCtrl_CmdDisarm(&reason);

    if (result == CMD_OK)
    {
        LineBuilder_t lb;
        char buf[32];

        Lb_Reset(&lb, buf, (uint8_t)sizeof(buf));
        Lb_Str(&lb, "OK,DISARM,");
        Lb_Str(&lb, (reason != 0) ? reason : "DISARM");
        Lb_Send(&lb);
    }
    else
    {
        SendText("ERR,E05,STATE");
    }
}

/**
  * @brief  CAL [GYRO]：启动一次陀螺零偏校准，结果稍后由 EVT 行报告
  */
static void CmdCal(char *argv[], uint8_t argc)
{
    uint8_t device = 0U;
    CmdResult_t result;

    if (argc == 2U)
    {
        if (StrEq(argv[1], "GYRO") != 0U)
        {
            device = GY86_DEV_MPU;
        }
        else
        {
            SendText("ERR,E05,ARG");
            return;
        }
    }

    result = MainCtrl_CmdCal(device);
    if (result == CMD_OK)
    {
        SendText("OK,CAL");
    }
    else if (result == CMD_ERR_STATE)
    {
        SendText("ERR,E05,STATE");
    }
    else
    {
        SendText("ERR,E05,ARG");
    }
}

/**
  * @brief  TEST <ch> <pulse_us> <duration_ms>：单通道限幅限时输出
  */
static void CmdTest(char *argv[], uint8_t argc)
{
    uint32_t channel;
    uint32_t pulse;
    uint32_t duration;
    CmdResult_t result;

    if (argc != 4U)
    {
        SendText("ERR,E05,ARG");
        return;
    }
    if ((ParseU32(argv[1], &channel) == 0U) ||
        (ParseU32(argv[2], &pulse) == 0U) ||
        (ParseU32(argv[3], &duration) == 0U))
    {
        SendText("ERR,E05,ARG");
        return;
    }
    if ((channel > 0xFFU) || (pulse > 0xFFFFU) || (duration > 0xFFFFU))
    {
        SendText("ERR,E08,RANGE");
        return;
    }

    result = MainCtrl_CmdTest((uint8_t)channel, (uint16_t)pulse, (uint16_t)duration);
    if (result == CMD_OK)
    {
        LineBuilder_t lb;
        char buf[40];

        Lb_Reset(&lb, buf, (uint8_t)sizeof(buf));
        Lb_Str(&lb, "OK,TEST,");
        Lb_U32(&lb, channel);
        Lb_Ch(&lb, ',');
        Lb_U32(&lb, pulse);
        Lb_Ch(&lb, ',');
        Lb_U32(&lb, duration);
        Lb_Send(&lb);
    }
    else if (result == CMD_ERR_STATE)
    {
        SendText("ERR,E05,STATE");
    }
    else
    {
        SendText("ERR,E08,RANGE");
    }
}

/**
  * @brief  SET <name> <value>：仅锁定状态允许，越界保留旧值
  */
static void CmdSet(char *argv[], uint8_t argc)
{
    uint32_t value;
    CmdResult_t result;

    if (argc != 3U)
    {
        SendText("ERR,E05,ARG");
        return;
    }
    if (ParseU32(argv[2], &value) == 0U)
    {
        SendText("ERR,E05,ARG");
        return;
    }

    result = MainCtrl_CmdSet(argv[1], (int32_t)value);
    if (result == CMD_OK)
    {
        LineBuilder_t lb;
        char buf[40];

        Lb_Reset(&lb, buf, (uint8_t)sizeof(buf));
        Lb_Str(&lb, "OK,SET,");
        Lb_Str(&lb, argv[1]);
        Lb_Ch(&lb, ',');
        Lb_U32(&lb, value);
        Lb_Send(&lb);
    }
    else if (result == CMD_ERR_STATE)
    {
        SendText("ERR,E05,STATE");
    }
    else if (result == CMD_ERR_RANGE)
    {
        SendText("ERR,E08,RANGE");
    }
    else
    {
        SendText("ERR,E05,ARG");
    }
}

/**
  * @brief  一行文本 → 一条命令（四级过滤的后三级在这里，长度级在 Link_Task）
  */
static void HandleLine(char *line)
{
    char *argv[5];
    uint8_t argc;

    ToUpper(line);
    argc = Tokenize(line, argv, 5U);
    if (argc == 0U)
    {
        return;         /* 空行忽略 */
    }
    if (argc > 4U)
    {
        /* 任何命令最多 1 个命令字 + 3 个参数，第 5 个词就判参数过多 */
        SendText("ERR,E05,ARG");
        return;
    }

    if (StrEq(argv[0], "STATUS") != 0U)
    {
        if (argc != 1U)
        {
            SendText("ERR,E05,ARG");
            return;
        }
        CmdStatus();
    }
    else if (StrEq(argv[0], "ARM") != 0U)
    {
        if (argc != 1U)
        {
            SendText("ERR,E05,ARG");
            return;
        }
        CmdArm();
    }
    else if (StrEq(argv[0], "DISARM") != 0U)
    {
        if (argc != 1U)
        {
            SendText("ERR,E05,ARG");
            return;
        }
        CmdDisarm();
    }
    else if (StrEq(argv[0], "CAL") != 0U)
    {
        if (argc > 2U)
        {
            SendText("ERR,E05,ARG");
            return;
        }
        CmdCal(argv, argc);
    }
    else if (StrEq(argv[0], "TEST") != 0U)
    {
        CmdTest(argv, argc);
    }
    else if (StrEq(argv[0], "SET") != 0U)
    {
        CmdSet(argv, argc);
    }
    else
    {
        SendText("ERR,E05,CMD");
    }
}

void Link_Init(void)
{
    s_last_telem_ms = HAL_GetTick();
    s_slowdown_skip = 0U;
}

/**
  * @brief  每个控制周期调用：先把已到达的命令全部处理完，再按周期发遥测
  */
void Link_Task(uint32_t now_ms)
{
    char line[BLE_LINE_MAX];
    uint8_t result;

    while ((result = HM10_ReadLine(line, (uint8_t)sizeof(line))) != 0U)
    {
        if (result == 2U)
        {
            SendText("ERR,E05,LEN");
            continue;
        }
        HandleLine(line);
    }

    if ((uint32_t)(now_ms - s_last_telem_ms) >= MainCtrl_GetParams()->telem_ms)
    {
        s_last_telem_ms = now_ms;
        if (MainCtrl_SlowdownActive() == 0U)
        {
            SendTelemetry();
        }
        else
        {
            /* E10 降级：隔一帧发一帧 */
            s_slowdown_skip ^= 1U;
            if (s_slowdown_skip != 0U)
            {
                SendTelemetry();
            }
        }
    }
}
