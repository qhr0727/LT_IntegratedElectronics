/** @file jy901s.c
 *  @brief UART0 独立收发任务和控制任务。收到角度后读一次寄存器，不改写传感器参数。
 */
#include "jy901s.h"

#include "jy901s_internal.h"
#include "uart_channels.h"

#define JY901S_UART_CHANNEL APP_UART_JY901S
#define JY901S_STACK_WORDS   (512U)
#define JY901S_TX_BLOCKS     (4U)
#define JY901S_SAMPLE_AGE_MS  (300U)
#define JY901S_REPLY_MS      (200U)

/** @brief 一次只允许一笔读请求，记录发起时的应答计数以排除上次结果。 */
typedef struct
{
    Jy901sReadState state;
    TickType_t submittedAt;
    uint32_t previousReplies;
} Jy901sRequest;

UART_RX_DEFINE(s_jy901sUartRx, 1024U, JY901S_STACK_WORDS);
UART_TX_DEFINE(s_jy901sUartTx, JY901S_TX_BLOCKS, JY901S_STACK_WORDS);

static StaticTask_t s_controlTask;
static StackType_t s_controlStack[JY901S_STACK_WORDS];
static Jy901sRxContext s_jy901sRx;
static Jy901sRequest s_request;

/** @brief 接收任务独占解码器，停稳后撤销旧帧再重新接收。 */
static void Jy901s_RxTask(void *argument)
{
    Jy901sRxContext *rx = argument;

    for (;;)
    {
        UartRx_Process(JY901S_UART_CHANNEL, Jy901s_Parse, rx);
        if (UartRx_GetState(JY901S_UART_CHANNEL) == UART_RX_STOPPED)
        {
            Jy901s_ResetParser(rx);
            vTaskDelay(pdMS_TO_TICKS(10U));
            (void)UartRx_Start(JY901S_UART_CHANNEL);
        }
    }
}

/** @brief 读取请求发出后，接收任务是否发布过新的有效寄存器帧。须在临界区内调用。 */
static bool HasNewReply(void)
{
    return (s_jy901sRx.latest.registerFrames != s_request.previousReplies) &&
           ((s_jy901sRx.latest.validMask & JY901S_MASK(JY901S_TYPE_REGISTERS)) != 0U);
}

/** @brief 0x5F 不回显地址。读请求只能有一笔在途，申请 TX 块时不持有临界区。 */
static bool SubmitRead(uint8_t firstReg, TickType_t timeout, bool automatic)
{
    uint8_t command[JY901S_COMMAND_SIZE];
    bool accepted;

    taskENTER_CRITICAL();
    if ((s_jy901sRx.control == NULL) ||
        (UartRx_GetState(JY901S_UART_CHANNEL) != UART_RX_RUNNING) ||
        (s_request.state == JY901S_READ_SUBMITTING) ||
        (s_request.state == JY901S_READ_WAITING) ||
        (automatic && (s_request.state != JY901S_READ_IDLE)))
    {
        taskEXIT_CRITICAL();
        return false;
    }
    s_request.state = JY901S_READ_SUBMITTING;
    s_request.previousReplies = s_jy901sRx.latest.registerFrames;
    taskEXIT_CRITICAL();

    Jy901s_Encode(command, JY901S_REG_READ, firstReg);
    accepted = UartTx_Submit(JY901S_UART_CHANNEL, command, sizeof(command), timeout);
    taskENTER_CRITICAL();
    if (!accepted)
    {
        s_request.state = JY901S_READ_REJECTED;
    }
    else if (HasNewReply())
    {
        /* 低优先级调用者可能在入队后被抢占，恢复执行时 RX 已经解析了响应。 */
        s_request.state = JY901S_READ_RECEIVED;
    }
    else
    {
        s_request.submittedAt = xTaskGetTickCount();
        s_request.state = JY901S_READ_WAITING;
    }
    taskEXIT_CRITICAL();
    (void)xTaskNotifyGive(s_jy901sRx.control);
    return accepted;
}

/* 各帧独立计时。超时状态锁存至下一帧，避免 tick 回绕后旧数据重新生效。 */
static bool Fresh(Jy901sType type, TickType_t at, bool expired, TickType_t now)
{
    return !expired && ((s_jy901sRx.latest.validMask & JY901S_MASK(type)) != 0U) &&
           ((now - at) <= pdMS_TO_TICKS(JY901S_SAMPLE_AGE_MS));
}

/** @brief 在角度、角速度或寄存器应答最早到期时唤醒。 */
static TickType_t UpdateStatus(bool *startRead)
{
    const TickType_t replyLimit = pdMS_TO_TICKS(JY901S_REPLY_MS);
    TickType_t wait = portMAX_DELAY;
    TickType_t now;

    taskENTER_CRITICAL();
    now = xTaskGetTickCount();
    s_jy901sRx.angleExpired = !Fresh(JY901S_TYPE_ANGLE, s_jy901sRx.angleAt, s_jy901sRx.angleExpired, now);
    s_jy901sRx.gyroExpired = !Fresh(JY901S_TYPE_GYRO, s_jy901sRx.gyroAt, s_jy901sRx.gyroExpired, now);
    *startRead = (s_request.state == JY901S_READ_IDLE) && !s_jy901sRx.angleExpired;
    if (!s_jy901sRx.angleExpired)
    {
        wait = pdMS_TO_TICKS(JY901S_SAMPLE_AGE_MS) - (now - s_jy901sRx.angleAt) + 1U;
    }
    if (!s_jy901sRx.gyroExpired)
    {
        const TickType_t left = pdMS_TO_TICKS(JY901S_SAMPLE_AGE_MS) - (now - s_jy901sRx.gyroAt) + 1U;
        if (left < wait) { wait = left; }
    }
    if (s_request.state == JY901S_READ_WAITING)
    {
        TickType_t elapsed = now - s_request.submittedAt;

        if (HasNewReply() && (s_jy901sRx.replyAt - s_request.submittedAt <= replyLimit))
        {
            s_request.state = JY901S_READ_RECEIVED;
        }
        else if (elapsed >= replyLimit)
        {
            s_request.state = JY901S_READ_TIMEOUT;
        }
        else if (wait > replyLimit - elapsed)
        {
            wait = replyLimit - elapsed;
        }
    }
    taskEXIT_CRITICAL();
    return wait;
}

/** @brief 首次收到新鲜角度帧后，读取一次 Roll、Pitch、Yaw 和温度寄存器。 */
static void Jy901s_ControlTask(void *argument)
{
    bool startRead;

    (void)argument;
    for (;;)
    {
        TickType_t wait = UpdateStatus(&startRead);

        if (startRead)
        {
            (void)SubmitRead(JY901S_REG_ROLL, 0U, true);
        }
        (void)ulTaskNotifyTake(pdTRUE, wait);
    }
}

BaseType_t Jy901s_Init(void)
{
    const UartRx_Config rx = {
        .channel = JY901S_UART_CHANNEL, .taskName = "JY901Rx", .priority = 5U,
        .taskEntry = Jy901s_RxTask, .taskArgument = &s_jy901sRx
    };
    const UartTx_Config tx = {
        .channel = JY901S_UART_CHANNEL, .taskName = "JY901Tx", .priority = 3U
    };

    if (!UartRx_Init(&s_jy901sUartRx, &rx) || !UartTx_Init(&s_jy901sUartTx, &tx))
    {
        return pdFAIL;
    }
    s_jy901sRx.control = xTaskCreateStatic(Jy901s_ControlTask, "JY901Ctrl", JY901S_STACK_WORDS,
                                           NULL, 4U, s_controlStack, &s_controlTask);
    if (s_jy901sRx.control == NULL)
    {
        return pdFAIL;
    }
    return UartRx_Start(JY901S_UART_CHANNEL) ? pdPASS : pdFAIL;
}

void Jy901s_GetSnapshot(Jy901sSnapshot *out)
{
    if (out != NULL)
    {
        taskENTER_CRITICAL();
        out->data = s_jy901sRx.latest;
        out->readState = s_request.state;
        const TickType_t now = xTaskGetTickCount();
        out->angleValid = Fresh(JY901S_TYPE_ANGLE, s_jy901sRx.angleAt, s_jy901sRx.angleExpired, now);
        out->gyroValid = Fresh(JY901S_TYPE_GYRO, s_jy901sRx.gyroAt, s_jy901sRx.gyroExpired, now);
        taskEXIT_CRITICAL();
    }
}

bool Jy901s_Read(Jy901sData *out)
{
    if (out == NULL)
    {
        return false;
    }
    taskENTER_CRITICAL();
    *out = s_jy901sRx.latest;
    taskEXIT_CRITICAL();
    return out->validMask != 0U;
}

bool Jy901s_SendCommand(uint8_t reg, uint16_t value, TickType_t timeout)
{
    uint8_t command[JY901S_COMMAND_SIZE];

    if (reg == JY901S_REG_READ)
    {
        return (value <= UINT8_MAX) && Jy901s_ReadRegisters((uint8_t)value, timeout);
    }
    Jy901s_Encode(command, reg, value);
    return UartTx_Submit(JY901S_UART_CHANNEL, command, sizeof(command), timeout);
}

bool Jy901s_ReadRegisters(uint8_t firstReg, TickType_t timeout)
{
    return SubmitRead(firstReg, timeout, false);
}
