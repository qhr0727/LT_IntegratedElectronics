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

#define YAW_DRIFT_DPS (0.72F)  /* JY901S 六轴模式静止实测，单位 °/s。 */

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

/** @brief newlib-nano 用整数输出两位小数，保留 -0.xx 的负号。 */
static void FormatHundredths(char *text, size_t size, float value)
{
    unsigned magnitude = (unsigned)((value < 0.0F ? -value : value) * 100.0F + 0.5F);

    (void)snprintf(text, size, "%s%u.%02u",
                   value < 0.0F && magnitude != 0U ? "-" : "", magnitude / 100U, magnitude % 100U);
}

/** @brief 寄存器读应答和角度时效相互独立。停收或超时后只上报状态与累计帧数。 */
static int FormatJy901s(char *text, size_t size)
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
    Jy901sSnapshot snapshot;
    const Jy901sData *data = &snapshot.data;
    char angle[4][sizeof("-180.00")];
    char gz[sizeof("-2000.00")] = "NA";
    char temp[sizeof("-327.68")] = "NA";
    const char *readState;
    TickType_t now;
    float elapsedSeconds;
    float yawComp;
    bool received;
    uint32_t i;

    Jy901s_GetSnapshot(&snapshot);
    readState = s_readStates[snapshot.readState];
    received = (data->validMask & JY901S_MASK(JY901S_TYPE_ANGLE)) != 0U;
    if (!snapshot.angleValid)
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
    if ((data->validMask & JY901S_MASK(JY901S_TYPE_GYRO)) != 0U)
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
    const int used = FormatSbus(text, size);
    if ((used <= 0) || ((size_t)used >= size))
    {
        return 0U;
    }
    const size_t remaining = size - (size_t)used;
    const int count = FormatJy901s(text + used, remaining);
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

/** @brief 每次提交一组完整快照。发送池占满时跳过本轮，下一周期重新采样。 */
static void ReportTask(void *argument)
{
    char text[UART_TX_BLOCK_CAPACITY];
    TickType_t lastWake = xTaskGetTickCount();

    (void)argument;
    for (;;)
    {
        const size_t length = SensorReport_Format(text, sizeof(text));
        if (0U != length)
        {
            (void)UartTx_Submit(APP_UART_REPORT, (const uint8_t *)text, length, 0U);
        }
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
