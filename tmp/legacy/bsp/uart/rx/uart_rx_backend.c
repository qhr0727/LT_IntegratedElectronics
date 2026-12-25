/**
 * @file uart_rx_backend.c
 * @brief 在接收任务中处理启停请求并调用解析器。
 * @details 后端维护每路接收状态和环形缓冲区的读端，仅在启停时调用前端接口。
 *          数据到达和启停请求共用一个二值信号量。
 */
#include "uart_rx_backend.h"

#include <stddef.h>

#include "task.h"

#include "ring_buffer.h"
#include "uart_rx_frontend.h"

/**
 * @brief 在同一临界区内检查接收状态并选定本次解析的数据段。
 * @param[in,out] self 本路接收后端。
 * @param[out] data 连续数据段的首地址，仅在 size 大于 0 时有效。
 * @param[out] size 本次可读的连续字节数。没有可解析的数据时为 0。
 * @return 选取数据段时的接收状态。
 * @note 与停止请求共用临界区。停止请求一旦受理，就不再选取新的数据段。
 */
static UartRx_State UartRxBackend_SelectWork(UartRxBackend *self,
                                            uint8_t **data, uint32_t *size)
{
    UartRx_State state;

    *data = NULL;
    *size = 0U;
    taskENTER_CRITICAL();
    state = self->state;
    if (UART_RX_RUNNING == state)
    {
        *size = ring_buf_get_ptr(self->ring, data, 0U);
    }
    taskEXIT_CRITICAL();
    return state;
}

/**
 * @brief 在临界区外启动接收，随后根据启动结果更新状态。
 * @note 启动期间可能发生接收错误。只有状态仍为 STARTING 时才能写入启动结果，
 *       避免覆盖中断已设置的 STOPPING 状态。
 */
static void UartRxBackend_CompleteStart(UartRxBackend *self,
                                       UartRxFrontend *frontend)
{
    bool started;

    started = UartRxFrontend_Start(frontend);
    taskENTER_CRITICAL();
    if (!started)
    {
        UartRxFrontend_BlockRequests(frontend);
    }
    if (UART_RX_STARTING == self->state)
    {
        self->state = started ? UART_RX_RUNNING : UART_RX_STOPPING;
    }
    taskEXIT_CRITICAL();
}

/**
 * @brief 确认硬件已停止接收后清空环形缓冲区，再将状态更新为 STOPPED。
 * @note 此时前端已停止写入，当前解析回调也已返回，可以安全地重置读写位置。
 *       保留唤醒信号量，避免丢失新请求。多余的通知只会让任务重新检查一次状态。
 */
static void UartRxBackend_CompleteStop(UartRxBackend *self,
                                      UartRxFrontend *frontend)
{
    bool stopped;

    stopped = UartRxFrontend_Stop(frontend);
    if (stopped)
    {
        ring_buf_reset(self->ring);
        taskENTER_CRITICAL();
        self->state = UART_RX_STOPPED;
        taskEXIT_CRITICAL();
    }
    else
    {
        /* 硬件尚未停止时保持 STOPPING，延迟一个节拍再试，避免任务忙等。 */
        vTaskDelay(1U);
    }
}

/** @brief 保存本路环形缓冲区和唤醒信号量，初始状态为 STOPPED。 */
void UartRxBackend_Init(UartRxBackend *self, struct ring_buf *ring, SemaphoreHandle_t wake)
{
    self->ring = ring;
    self->wake = wake;
    self->state = UART_RX_STOPPED;
}

/** @brief 在临界区内受理启动请求，退出临界区后唤醒接收任务。 */
bool UartRxBackend_RequestStart(UartRxBackend *self)
{
    bool accepted = false;

    taskENTER_CRITICAL();
    if (UART_RX_STOPPED == self->state)
    {
        self->state = UART_RX_STARTING;
        accepted = true;
    }
    taskEXIT_CRITICAL();
    if (accepted)
    {
        (void)xSemaphoreGive(self->wake);
    }
    return accepted;
}

/** @brief 在临界区内受理停止请求并阻断接收，退出临界区后唤醒接收任务。 */
bool UartRxBackend_RequestStop(UartRxBackend *self, UartRxFrontend *frontend)
{
    bool accepted = false;

    /* 在同一临界区内更新状态并撤销接收许可，防止 IDLE 中断在两步之间重启接收。 */
    taskENTER_CRITICAL();
    if (UART_RX_RUNNING == self->state)
    {
        self->state = UART_RX_STOPPING;
        UartRxFrontend_BlockRequests(frontend);
        accepted = true;
    }
    taskEXIT_CRITICAL();
    if (accepted)
    {
        (void)xSemaphoreGive(self->wake);
    }
    return accepted;
}

/**
 * @brief 记录异常停收，沿用任务中的停止流程。
 * @note 单核下接收中断同优先级，任务在临界区内访问状态。重复通知不改变停止进度。
 */
void UartRxBackend_RequestStopFromISR(UartRxBackend *self)
{
    if ((UART_RX_STARTING == self->state) || (UART_RX_RUNNING == self->state))
    {
        self->state = UART_RX_STOPPING;
    }
}

/** @brief 在短临界区内读取状态，保证与启停请求互斥。 */
UartRx_State UartRxBackend_GetState(const UartRxBackend *self)
{
    UartRx_State state;

    taskENTER_CRITICAL();
    state = self->state;
    taskEXIT_CRITICAL();
    return state;
}

/** @brief 优先处理启停请求，其次解析一个连续数据段，无待处理工作时等待信号量。 */
void UartRxBackend_Process(UartRxBackend *self, UartRxFrontend *frontend,
                           UartRx_ParseFn parse, void *parserContext)
{
    UartRx_State state;
    uint8_t *data;
    uint32_t size;

    for (;;)
    {
        state = UartRxBackend_SelectWork(self, &data, &size);
        if (UART_RX_STARTING == state)
        {
            UartRxBackend_CompleteStart(self, frontend);
            return;
        }
        if (UART_RX_STOPPING == state)
        {
            UartRxBackend_CompleteStop(self, frontend);
            return;
        }
        if (size > 0U)
        {
            /* 在临界区外调用解析器，返回前保留本段空间，防止中断写入时覆盖数据。 */
            parse(parserContext, data, size);
            ring_buf_consume(self->ring, size);
            state = UartRxBackend_GetState(self);
            if (UART_RX_STOPPING == state)
            {
                /* 若解析期间收到停止请求，释放当前数据段后立即尝试停收。 */
                UartRxBackend_CompleteStop(self, frontend);
            }
            return;
        }

        /* 检查后、阻塞前到达的通知会保留在信号量中。多次通知可能合并，
         * 唤醒后须重新检查接收状态和可读字节数。 */
        (void)xSemaphoreTake(self->wake, portMAX_DELAY);
    }
}
