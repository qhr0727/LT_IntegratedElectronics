/**
 * @file uart_rx_backend.c
 * @brief 接收任务处理硬件启停和字节环消费，不在临界区内等待硬件或执行解析器。
 */
#include "uart_rx_backend.h"
#include "uart_rx_frontend.h"

void UartRxBackend_Init(UartRx_Backend *back, struct ring_buf *ring, SemaphoreHandle_t wake)
{
    *back = (UartRx_Backend){ .ring = ring, .wake = wake, .state = UART_RX_STOPPED };
}

bool UartRxBackend_RequestStart(UartRx_Backend *back)
{
    taskENTER_CRITICAL();
    const bool accepted = back->state == UART_RX_STOPPED;
    if (accepted)
    {
        back->state = UART_RX_STARTING;
    }
    taskEXIT_CRITICAL();
    if (accepted)
    {
        (void)xSemaphoreGive(back->wake);
    }
    return accepted;
}

bool UartRxBackend_RequestStop(UartRx_Backend *back, UartRx_Frontend *front)
{
    taskENTER_CRITICAL();
    const bool accepted = back->state == UART_RX_RUNNING;
    if (accepted)
    {
        back->state = UART_RX_STOPPING;
        UartRxFrontend_BlockRequests(front);
    }
    taskEXIT_CRITICAL();
    if (accepted)
    {
        (void)xSemaphoreGive(back->wake);
    }
    return accepted;
}

/** @brief 由同优先级 ISR 或任务临界区调用，同一次故障只记一次。 */
static void Fail(UartRx_Backend *back)
{
    if ((back->state == UART_RX_RUNNING) || (back->state == UART_RX_STARTING))
    {
        ++back->errors;
        back->state = UART_RX_STOPPING;
    }
}

void UartRxBackend_RequestStopFromISR(UartRx_Backend *back, BaseType_t *woken)
{
    Fail(back);
    (void)xSemaphoreGiveFromISR(back->wake, woken);
}

UartRx_State UartRxBackend_GetState(const UartRx_Backend *back)
{
    taskENTER_CRITICAL();
    const UartRx_State state = back->state;
    taskEXIT_CRITICAL();
    return state;
}

/** @brief 使能中断后可能立刻出错，不能用启动成功覆盖已经发布的 STOPPING。 */
static void Start(UartRx_Backend *back, UartRx_Frontend *front)
{
    const bool started = UartRxFrontend_Start(front);
    taskENTER_CRITICAL();
    if (!started)
    {
        Fail(back);
    }
    else if (back->state == UART_RX_STARTING)
    {
        back->state = UART_RX_RUNNING;
    }
    taskEXIT_CRITICAL();
}

/** @brief 确认在途访问全部结束后才复位读写游标。忙时让出一个节拍再试。 */
static void Stop(UartRx_Backend *back, UartRx_Frontend *front)
{
    const bool stopped = UartRxFrontend_Stop(front);
    if (!stopped)
    {
        vTaskDelay(1U);
        return;
    }
    taskENTER_CRITICAL();
    ring_buf_reset(back->ring);
    back->state = UART_RX_STOPPED;
    taskEXIT_CRITICAL();
}

void UartRxBackend_Process(UartRx_Backend *back, UartRx_Frontend *front,
                           UartRx_ParseFn parse, void *context)
{
    for (;;)
    {
        uint8_t *data = NULL;
        /* 选段和停收互斥。已选定的段在解析返回前保持有效。 */
        taskENTER_CRITICAL();
        const UartRx_State state = back->state;
        const bool probe = (state == UART_RX_RUNNING) && front->probeTail;
        const size_t count = (state == UART_RX_RUNNING) ? ring_buf_get_ptr(back->ring, &data, 0U) : 0U;
        taskEXIT_CRITICAL();

        if (state == UART_RX_STARTING)
        {
            Start(back, front);
            return;
        }
        if (state == UART_RX_STOPPING)
        {
            Stop(back, front);
            return;
        }
        if (count != 0U)
        {
            parse(context, data, count);
            ring_buf_consume(back->ring, count);
            if (UartRxBackend_GetState(back) == UART_RX_STOPPING)
            {
                Stop(back, front);
            }
            return;
        }

        /* 唤醒后重读真实状态。仅有未确认的尾部时才按节拍补查。 */
        if ((xSemaphoreTake(back->wake, probe ? 1U : portMAX_DELAY) != pdTRUE) && probe)
        {
            taskENTER_CRITICAL();
            if (!UartRxFrontend_CheckTail(front))
            {
                Fail(back);
            }
            taskEXIT_CRITICAL();
        }
    }
}
