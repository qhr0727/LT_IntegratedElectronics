/** @file sbus.c
 *  @brief UART3 的 RX 任务只处理字节流，控制任务判断遥控通道是否可用。
 */
#include "sbus.h"

#include "sbus_internal.h"
#include "uart_channels.h"

#define SBUS_UART_CHANNEL APP_UART_SBUS
#define SBUS_STACK_WORDS   (512U)
#define SBUS_MAX_AGE_MS    (50U)

UART_RX_DEFINE(s_sbusUartRx, 512U, SBUS_STACK_WORDS);

static StaticTask_t s_controlTask;
static StackType_t s_controlStack[SBUS_STACK_WORDS];
static SbusRxContext s_sbusRx;

/** @brief 接收任务独占解码器，停收前后的字节不能拼成同一帧。 */
static void Sbus_RxTask(void *argument)
{
    SbusRxContext *rx = argument;

    for (;;)
    {
        UartRx_Process(SBUS_UART_CHANNEL, Sbus_Parse, rx);
        if (UartRx_GetState(SBUS_UART_CHANNEL) == UART_RX_STOPPED)
        {
            /* 错误停收后不拼接前后两段，等待接收线恢复再重试。 */
            Sbus_ResetParser(rx);
            vTaskDelay(pdMS_TO_TICKS(10U));
            (void)UartRx_Start(SBUS_UART_CHANNEL);
        }
    }
}

/**
 * @brief 超过默认时限后保持 TIMEOUT，避免长时间断流后 tick 回卷使旧通道重新生效。
 * @return 到超时还需等待的 tick 数，无有效定时器时只等待新帧通知。
 * @pre 调用方已进入临界区。
 */
static TickType_t UpdateTimeout(void)
{
    const TickType_t maxAge = pdMS_TO_TICKS(SBUS_MAX_AGE_MS);
    TickType_t age;

    if ((s_sbusRx.status == SBUS_WAITING) || (s_sbusRx.status == SBUS_TIMEOUT))
    {
        return portMAX_DELAY;
    }
    age = xTaskGetTickCount() - s_sbusRx.receivedAt;
    if (age > maxAge)
    {
        s_sbusRx.status = SBUS_TIMEOUT;
        return portMAX_DELAY;
    }
    return maxAge - age + 1U;
}

SbusStatus Sbus_GetSnapshot(SbusFrame *out)
{
    SbusStatus status;

    if (out == NULL)
    {
        return SBUS_WAITING;
    }
    taskENTER_CRITICAL();
    (void)UpdateTimeout();
    *out = s_sbusRx.latest;
    status = s_sbusRx.status;
    taskEXIT_CRITICAL();
    return status;
}

/** @brief 自定义时限独立于默认的 50 ms，允许诊断任务读出过期通道。 */
bool Sbus_Read(SbusFrame *out, TickType_t maxAge)
{
    bool valid;

    if (out == NULL)
    {
        return false;
    }
    taskENTER_CRITICAL();
    *out = s_sbusRx.latest;
    valid = (s_sbusRx.status != SBUS_WAITING) && !out->failsafe && !out->frameLost &&
            ((s_sbusRx.status != SBUS_TIMEOUT) || (maxAge > pdMS_TO_TICKS(SBUS_MAX_AGE_MS))) &&
            (xTaskGetTickCount() - s_sbusRx.receivedAt <= maxAge);
    taskEXIT_CRITICAL();
    return valid;
}

/** @brief 即使没有上层读者，也在最后一帧过期时撤销默认有效状态。 */
static void Sbus_ControlTask(void *argument)
{
    TickType_t wait;

    (void)argument;
    for (;;)
    {
        taskENTER_CRITICAL();
        wait = UpdateTimeout();
        taskEXIT_CRITICAL();
        (void)ulTaskNotifyTake(pdTRUE, wait);
    }
}

BaseType_t Sbus_Init(void)
{
    const UartRx_Config rx = {
        .channel = SBUS_UART_CHANNEL, .taskName = "SbusRx", .priority = 5U,
        .taskEntry = Sbus_RxTask, .taskArgument = &s_sbusRx
    };

    if (!UartRx_Init(&s_sbusUartRx, &rx))
    {
        return pdFAIL;
    }
    s_sbusRx.control = xTaskCreateStatic(Sbus_ControlTask, "SbusCtrl", SBUS_STACK_WORDS,
                                        NULL, 4U, s_controlStack, &s_controlTask);
    if (s_sbusRx.control == NULL)
    {
        return pdFAIL;
    }
    return UartRx_Start(SBUS_UART_CHANNEL) ? pdPASS : pdFAIL;
}
