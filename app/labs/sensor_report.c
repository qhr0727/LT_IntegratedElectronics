/**
 * @file sensor_report.c
 * @brief 从两个接收应用读取快照，沿用原台架的状态、单位和航向补偿。
 */
#include "sensor_report.h"

#include <math.h>
#include <stdio.h>
#include "jy901s.h"
#include "sbus.h"
#include "task.h"
#include "uart_channels.h"
#if defined(CONFIG_SENSOR_REPORT_ENABLE) && (CONFIG_SENSOR_REPORT_ENABLE == 1)
#include "button/button.h"
#endif

#define YAW_DRIFT_DPS (0.72F)  /* JY901S 六轴模式静止实测，单位 °/s。 */
/* 兼容 32 位无符号幅值的全部十进制位、负号、小数点和结尾。 */
enum { DECIMAL_BYTES = sizeof("-42949672.95") };

#if defined(CPU_S32K396)
/** @brief 一次读取同一帧的通道和状态，超时后仅报告状态。 */
static int FormatSbus(char *text, size_t size)
{
    SbusFrame frame;
    SbusStatus status = Sbus_GetSnapshot(&frame);
    const uint16_t *ch = frame.channels;

    if ((status == SBUS_WAITING) || (status == SBUS_TIMEOUT))
    {
        return snprintf(text, size, "SBUS %s\r\n", status == SBUS_WAITING ? "WAITING" : "TIMEOUT");
    }

    if (status != SBUS_READY)
    {
        return snprintf(text, size, "SBUS %s lost=%u failsafe=%u\r\n",
                        frame.failsafe ? "FAILSAFE" : "FRAME_LOST",
                        (unsigned)frame.frameLost, (unsigned)frame.failsafe);
    }

    return snprintf(text, size,
                    "SBUS READY CH1-16=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d CH17=%d CH18=%d\r\n",
                    ch[0], ch[1], ch[2], ch[3], ch[4], ch[5], ch[6], ch[7],
                    ch[8], ch[9], ch[10], ch[11], ch[12], ch[13], ch[14], ch[15],
                    frame.ch17, frame.ch18);
}
#endif

/** @brief newlib-nano 用整数输出两位小数，保留 -0.xx 的负号。 */
static void FormatHundredths(char *text, size_t size, float value)
{
    unsigned magnitude = (unsigned)((value < 0.0F ? -value : value) * 100.0F + 0.5F);

    (void)snprintf(text, size, "%s%u.%02u",
                   value < 0.0F && magnitude != 0U ? "-" : "", magnitude / 100U, magnitude % 100U);
}

/** @brief 寄存器读应答和角度时效相互独立。停收或超时后只上报状态与累计帧数。 */
static int FormatJy901s(char *text, size_t size, const Jy901sSnapshot *snapshot)
{
    static const char *const s_readStates[] =
    {
        [JY901S_READ_IDLE] = "IDLE",
        [JY901S_READ_SUBMITTING] = "SUBMITTING",
        [JY901S_READ_WAITING] = "WAITING",
        [JY901S_READ_RECEIVED] = "RECEIVED",
        [JY901S_READ_TIMEOUT] = "TIMEOUT",
        [JY901S_READ_REJECTED] = "REJECTED"
    };
    static TickType_t s_yawStart;
    static bool s_yawStarted;
    const Jy901sData *data = &snapshot->data;
    char angle[4][DECIMAL_BYTES];
    char gz[DECIMAL_BYTES] = "NA";
    char temp[DECIMAL_BYTES] = "NA";
    const char *readState;
    TickType_t now;
    float elapsedSeconds;
    float yawComp;
    bool received;
    uint32_t i;

    readState = s_readStates[snapshot->readState];
    received = (data->validMask & JY901S_MASK(JY901S_TYPE_ANGLE)) != 0U;
    if (!snapshot->angleValid)
    {
        s_yawStarted = false;
        return snprintf(text, size, "JY901S angle=%s frames=%lu read=%s\r\n",
                        received ? "TIMEOUT" : "WAITING", (unsigned long)data->frames, readState);
    }

    /* 从首次有效上报开始扣除漂移，保留起始航向，补偿结果折回 ±180°。 */
    now = xTaskGetTickCount();
    if (!s_yawStarted)
    {
        s_yawStart = now;
        s_yawStarted = true;
    }
    elapsedSeconds = (float)(now - s_yawStart) / (float)pdMS_TO_TICKS(1000U);
    yawComp = remainderf(data->angleDeg[2] - YAW_DRIFT_DPS * elapsedSeconds, 360.0F);

    for (i = 0U; i < 3U; ++i)
    {
        FormatHundredths(angle[i], sizeof(angle[i]), data->angleDeg[i]);
    }
    FormatHundredths(angle[3], sizeof(angle[3]), yawComp);

    /* gz 单位 °/s，temp 单位 °C。未收到对应帧时保留 NA。 */
    if (snapshot->gyroValid)
    {
        FormatHundredths(gz, sizeof(gz), data->gyroDps[2]);
    }
    if ((data->validMask & (JY901S_MASK(JY901S_TYPE_ACCEL) | JY901S_MASK(JY901S_TYPE_MAGNETIC))) != 0U)
    {
        FormatHundredths(temp, sizeof(temp), data->temperatureC);
    }

    return snprintf(text, size, "JY901S angle=VALID roll=%s pitch=%s yaw=%s yaw_comp=%s deg "
                    "gz=%s temp=%s frames=%lu read=%s\r\n",
                    angle[0], angle[1], angle[2], angle[3], gz, temp, (unsigned long)data->frames, readState);
}

size_t SensorReport_Format(char *text, size_t size)
{
    if ((NULL == text) || (0U == size))
    {
        return 0U;
    }
#if defined(CPU_S32K396)
    const int used = FormatSbus(text, size);
    if ((used <= 0) || ((size_t)used >= size))
    {
        return 0U;
    }
#else
    const int used = 0;
#endif
    const size_t remaining = size - (size_t)used;
    Jy901sSnapshot snapshot;
    Jy901s_GetSnapshot(&snapshot);
    const int count = FormatJy901s(text + used, remaining, &snapshot);
    if ((count <= 0) || ((size_t)count >= remaining))
    {
        return 0U;
    }
    return (size_t)used + (size_t)count;
}

#if (CONFIG_CYBERGEAR_ENABLE == 1)
#define REPORT_PERIOD_MS   200U
#define REPORT_STACK_WORDS 640U

UART_TX_DEFINE(s_reportTx, 2U, REPORT_STACK_WORDS);
static StaticTask_t s_reportTask;
static StackType_t s_reportStack[REPORT_STACK_WORDS];

#if defined(CONFIG_SENSOR_REPORT_ENABLE) && (CONFIG_SENSOR_REPORT_ENABLE == 1)
/* 角度和角速度来自同一份快照。仅输出 0x52 帧时也能看到三轴角速度。 */
static int FormatGyro(char *text, size_t size, const Jy901sSnapshot *snapshot)
{
    if (!snapshot->gyroValid)
    {
        const bool seen = (snapshot->data.validMask & JY901S_MASK(JY901S_TYPE_GYRO)) != 0U;
        return snprintf(text, size, "GYRO %s\r\n", seen ? "TIMEOUT" : "WAITING");
    }
    char axis[3][DECIMAL_BYTES];
    for (unsigned i = 0U; i < 3U; ++i)
    {
        FormatHundredths(axis[i], sizeof(axis[i]), snapshot->data.gyroDps[i]);
    }
    return snprintf(text, size, "GYRO gx=%s gy=%s gz=%s dps\r\n", axis[0], axis[1], axis[2]);
}

/* SBUS 全通道单独占一块。提交时驱动已复制内容，可以立即复用栈缓冲。 */
static void SendReport(char *text, size_t size)
{
#if defined(CPU_S32K396)
    const int sbus = FormatSbus(text, size);
    if ((sbus <= 0) || ((size_t)sbus >= size) ||
        !UartTx_Submit(APP_UART_REPORT, (const uint8_t *)text, (size_t)sbus, 0U))
    {
        return;
    }
#endif

    Jy901sSnapshot snapshot;
    Jy901s_GetSnapshot(&snapshot);
    const int imu = FormatJy901s(text, size, &snapshot);
    if ((imu <= 0) || ((size_t)imu >= size)) { return; }
    size_t used = (size_t)imu;
    const int gyro = FormatGyro(text + used, size - used, &snapshot);
    if ((gyro <= 0) || ((size_t)gyro >= size - used)) { return; }
    used += (size_t)gyro;
#if defined(CPU_S32K396)
    const int button = snprintf(text + used, size - used, "BUTTON SW1 count=%lu\r\n",
                                (unsigned long)Button_GetPressCount());
    if ((button <= 0) || ((size_t)button >= size - used)) { return; }
    used += (size_t)button;
#endif
    (void)UartTx_Submit(APP_UART_REPORT, (const uint8_t *)text, used, 0U);
}
#endif

/** @brief 逻辑 UART3 周期上报，HOST 保留给主机控制。 */
static void ReportTask(void *argument)
{
    char text[UART_TX_BLOCK_CAPACITY];
    TickType_t lastWake = xTaskGetTickCount();

    (void)argument;
    for (;;)
    {
#if defined(CONFIG_SENSOR_REPORT_ENABLE) && (CONFIG_SENSOR_REPORT_ENABLE == 1)
        SendReport(text, sizeof(text));
#else
        const size_t length = SensorReport_Format(text, sizeof(text));
        if (0U != length)
        {
            (void)UartTx_Submit(APP_UART_REPORT, (const uint8_t *)text, length, 0U);
        }
#endif
        (void)xTaskDelayUntil(&lastWake, pdMS_TO_TICKS(REPORT_PERIOD_MS));
    }
}

BaseType_t SensorReport_Init(void)
{
    const UartTx_Config tx = {
        .channel = APP_UART_REPORT, .taskName = "TX2", .priority = 3U
    };
    if (!UartTx_Init(&s_reportTx, &tx))
    {
        return pdFAIL;
    }
    return (NULL != xTaskCreateStatic(ReportTask, "SensorReport", REPORT_STACK_WORDS,
                                      NULL, 3U, s_reportStack, &s_reportTask)) ? pdPASS : pdFAIL;
}
#endif /* CONFIG_CYBERGEAR_ENABLE */
