/**
 * @file uart_rx_frontend.c
 * @brief 循环 DMA 和逐字符中断共用接收字节环，采集阶段不执行协议解析。
 */
#include "uart_rx_frontend.h"

/** @brief 满环时保留尚未消费的数据，按字节统计装不下的新数据。 */
static void Push(UartRx_Frontend *front, const uint8_t *data, size_t count)
{
    /* 每次只提交一段 DMA 数据或一个字符，长度不超过 UART_RX_DMA_BUFFER_SIZE。 */
    const uint32_t bytes = (uint32_t)count;
    front->dropped += bytes - ring_buf_put(front->ring, data, bytes);
}

/**
 * @brief 半区、整轮和 IDLE 共用一个写入游标，通知重复到达时不会重复入环。
 * @note 剩余量为 0 和自动重装都对应位置 0。两次采集间必须小于一整圈，
 *       单个位置快照无法区分未移动和已整圈覆盖。
 */
static bool CollectDma(UartRx_Frontend *front)
{
    size_t remaining;
    /* 即使已经收到半区通知，在途写入也可能尚未对 CPU 可见。所有入口统一复核。 */
    const hal_status_t status = hal_dma_get_stable_remaining(front->dma, &remaining);
    if (status == HAL_STATUS_BUSY)
    {
        front->probeTail = true;
        return true;
    }
    if ((status != HAL_STATUS_OK) || (remaining > UART_RX_DMA_BUFFER_SIZE))
    {
        return false;
    }
    const size_t end = (UART_RX_DMA_BUFFER_SIZE - remaining) % UART_RX_DMA_BUFFER_SIZE;
    if (end < front->position)
    {
        Push(front, &front->dmaBuffer[front->position], UART_RX_DMA_BUFFER_SIZE - front->position);
        front->position = 0U;
    }
    if (end > front->position)
    {
        Push(front, &front->dmaBuffer[front->position], end - front->position);
    }
    front->position = end;
    return true;
}

/** @brief 仅在 DMA 未运行时读取接收寄存器。每轮限定读取量，避免持续输入使 ISR 无法退出。 */
static bool DrainUart(UartRx_Frontend *front, bool publish)
{
    for (size_t i = 0; i < UART_RX_DMA_BUFFER_SIZE; ++i)
    {
        uint16_t character;
        const hal_status_t status = hal_uart_read_data(front->hardware->uart, &character);
        if (status != HAL_STATUS_OK)
        {
            return status == HAL_STATUS_WOULD_BLOCK;
        }
        if (publish)
        {
            const uint8_t byte = (uint8_t)character;
            Push(front, &byte, 1U);
        }
    }
    /* 达到上限仍无空闲窗口，无法确认 FIFO 已清空。 */
    return false;
}

/** @brief IDLE 可能早于末字节写入。先取可确认的进度，另留一次任务补查。 */
static bool CollectIdle(UartRx_Frontend *front)
{
    front->probeTail = true;
    return (hal_uart_clear_status_flags(front->hardware->uart, HAL_UART_FLAG_RX_IDLE) == HAL_STATUS_OK) &&
           CollectDma(front);
}

void UartRxFrontend_BlockRequests(UartRx_Frontend *front)
{
    hal_uart_t *uart = front->hardware->uart;
    front->receiveAllowed = false;
    front->probeTail = false;
    /* 每一步独立尝试。任一步仍忙也要继续阻断其余来源，任务稍后重试。 */
    if (front->irqEnabled && (hal_uart_disable_interrupt(uart, front->interrupts) == HAL_STATUS_OK))
    {
        front->irqEnabled = false;
    }
    if (front->requestEnabled && (hal_uart_disable_dma_request(uart, HAL_UART_RX) == HAL_STATUS_OK))
    {
        front->requestEnabled = false;
    }
    if (front->dmaStarted)
    {
        /* 已进入错误终态的通道也由 Stop 统一复核。此处不能释放缓冲区。 */
        (void)hal_dma_block_requests(front->dma);
    }
    if (front->rxEnabled && (hal_uart_disable_rx(uart) == HAL_STATUS_OK))
    {
        front->rxEnabled = false;
    }
}

bool UartRxFrontend_HandleInterrupt(UartRx_Frontend *front, UartRx_Event event, BaseType_t *woken)
{
    if (!front->receiveAllowed)
    {
        return true;
    }

    bool ok;
    switch (event)
    {
        case UART_RX_EVENT_PROGRESS:
            /* 相同位置的迟到 HALF 不能取消 IDLE 已经安排的尾部补查。 */
            ok = CollectDma(front);
            break;
        case UART_RX_EVENT_IDLE:
            ok = CollectIdle(front);
            break;
        case UART_RX_EVENT_READY:
            ok = DrainUart(front, true);
            break;
        case UART_RX_EVENT_ERROR:
        default:
            ok = false;
            break;
    }
    if (!ok)
    {
        UartRxFrontend_BlockRequests(front);
        return false;
    }
    if (!ring_buf_is_empty(front->ring) || front->probeTail)
    {
        (void)xSemaphoreGiveFromISR(front->wake, woken);
    }
    return true;
}

bool UartRxFrontend_CheckTail(UartRx_Frontend *front)
{
    if (!front->receiveAllowed || !front->probeTail)
    {
        return true;
    }
    uint32_t flags;
    if (hal_uart_get_status_flags(front->hardware->uart, &flags) == HAL_STATUS_OK)
    {
        /* 若接收寄存器仍可读，DMA 可能尚未开始本次搬运。禁止 CPU 抢读。 */
        front->probeTail = (flags & HAL_UART_FLAG_RX_READY) != 0U;
        if (((flags & HAL_UART_FLAG_RX_ERROR) == 0U) && CollectDma(front))
        {
            return true;
        }
    }
    UartRxFrontend_BlockRequests(front);
    return false;
}

void UartRxFrontend_Release(UartRx_Frontend *front)
{
    if (front->dma != NULL)
    {
        (void)hal_dma_deinit(front->dma);
        front->dma = NULL;
    }
}

/** @brief 首次配置和故障恢复共用相同端点、搬运宽度和中断优先级。 */
static bool ConfigureDma(UartRx_Frontend *front)
{
    const UartHardware *hw = front->hardware;
    hal_dma_config_t config = {
        .direction = HAL_DMA_PERIPHERAL_TO_MEMORY,
        .mode = HAL_DMA_MODE_CIRCULAR,
        .width = HAL_DMA_WIDTH_8,
        .irq_priority = hw->irqPriority,
        .notify_half = true
    };
    return (hal_uart_get_dma_endpoint(hw->uart, HAL_UART_RX, &config.peripheral) == HAL_STATUS_OK) &&
           (hal_dma_config_channel(front->dma, &config) == HAL_STATUS_OK);
}

bool UartRxFrontend_Init(UartRx_Frontend *front, const UartHardware *hardware,
                         struct ring_buf *ring, uint8_t *buffer, SemaphoreHandle_t wake, void *context)
{
    const bool useDma = hardware->rxDma >= 0;
    *front = (UartRx_Frontend){
        .hardware = hardware,
        .ring = ring,
        .dmaBuffer = buffer,
        .wake = wake,
        .interrupts = HAL_UART_FLAG_RX_ERROR | (useDma ? HAL_UART_FLAG_RX_IDLE : HAL_UART_FLAG_RX_READY)
    };
    const uint32_t clear = front->interrupts & ~(uint32_t)HAL_UART_FLAG_RX_READY;
    if (((hardware->rxIrqMask & front->interrupts) != front->interrupts) ||
        ((hardware->rxClearMask & clear) != clear))
    {
        return false;
    }
    if (!useDma)
    {
        return true;
    }

    const uint16_t channel = (uint16_t)hardware->rxDma;
    hal_dma_capabilities_t caps;
    if (!hardware->manualDma || (hal_dma_get_capabilities(channel, &caps) != HAL_STATUS_OK) ||
        !caps.peripheral_to_memory || !caps.circular || !caps.half_event || !caps.remaining ||
        !caps.width_8 || (caps.max_count < UART_RX_DMA_BUFFER_SIZE) ||
        (hal_dma_init(channel, &front->dma) != HAL_STATUS_OK))
    {
        return false;
    }
    if (!ConfigureDma(front) ||
        (hal_dma_register_callback(front->dma, Uart_OnRxDma, context) != HAL_STATUS_OK))
    {
        UartRxFrontend_Release(front);
        return false;
    }
    return true;
}

/** @brief 使能接收请求和中断，再补读使能窗口内已经出现的边沿。调用方已屏蔽采集中断。 */
static bool Arm(UartRx_Frontend *front)
{
    hal_uart_t *uart = front->hardware->uart;
    front->probeTail = false;
    if (front->dma != NULL)
    {
        const hal_dma_transfer_t transfer = {
            .src = NULL,
            .dst = front->dmaBuffer,
            .count = UART_RX_DMA_BUFFER_SIZE
        };
        front->position = 0U;
        if (hal_dma_start(front->dma, &transfer) != HAL_STATUS_OK)
        {
            return false;
        }
        front->dmaStarted = true;
        if (hal_uart_enable_dma_request(uart, HAL_UART_RX) != HAL_STATUS_OK)
        {
            return false;
        }
        front->requestEnabled = true;
    }
    if (hal_uart_enable_interrupt(uart, front->interrupts) != HAL_STATUS_OK)
    {
        return false;
    }
    front->irqEnabled = true;
    uint32_t flags;
    if ((hal_uart_get_status_flags(uart, &flags) != HAL_STATUS_OK) ||
        ((flags & HAL_UART_FLAG_RX_ERROR) != 0U))
    {
        return false;
    }
    if (front->dma != NULL)
    {
        return ((flags & HAL_UART_FLAG_RX_IDLE) == 0U) || CollectIdle(front);
    }
    return ((flags & HAL_UART_FLAG_RX_READY) == 0U) || DrainUart(front, true);
}

/** @brief 在通道互斥量保护下准备接收器并启动采集。 */
static bool StartReceiver(UartRx_Frontend *front)
{
    hal_uart_t *uart = front->hardware->uart;
    const uint32_t clear = front->interrupts & ~(uint32_t)HAL_UART_FLAG_RX_READY;
    if ((hal_uart_clear_status_flags(uart, clear) != HAL_STATUS_OK) ||
        (hal_uart_enable_rx(uart) != HAL_STATUS_OK))
    {
        return false;
    }
    front->rxEnabled = true;
    /* 前一轮残留的字节不属于当前会话。DMA 尚未启动，允许直接读寄存器。 */
    const bool drained = DrainUart(front, false);
    taskENTER_CRITICAL();
    const bool started = drained && Arm(front);
    if (started)
    {
        front->receiveAllowed = true;
    }
    else
    {
        UartRxFrontend_BlockRequests(front);
    }
    taskEXIT_CRITICAL();
    return started;
}

bool UartRxFrontend_Start(UartRx_Frontend *front)
{
    const SemaphoreHandle_t mutex = front->hardware->mutex;
    if (xSemaphoreTake(mutex, portMAX_DELAY) != pdTRUE)
    {
        return false;
    }
    const bool started = StartReceiver(front);
    (void)xSemaphoreGive(mutex);
    return started;
}

/** @brief DMA 忙时保持所有权，已故障停稳的通道需重新配置才能再次启动。 */
static bool StopDma(UartRx_Frontend *front)
{
    if (hal_dma_stop(front->dma) == HAL_STATUS_OK)
    {
        return true;
    }
    hal_dma_status_t status;
    if (hal_dma_get_status(front->dma, &status) != HAL_STATUS_OK)
    {
        return false;
    }
    if (status.state == HAL_DMA_STATE_ERROR)
    {
        return ConfigureDma(front);
    }
    return status.state == HAL_DMA_STATE_READY;
}

bool UartRxFrontend_Stop(UartRx_Frontend *front)
{
    const SemaphoreHandle_t mutex = front->hardware->mutex;
    if (xSemaphoreTake(mutex, portMAX_DELAY) != pdTRUE)
    {
        return false;
    }
    if (front->irqEnabled || front->requestEnabled || front->rxEnabled)
    {
        taskENTER_CRITICAL();
        UartRxFrontend_BlockRequests(front);
        taskEXIT_CRITICAL();
    }
    if (front->dmaStarted && StopDma(front))
    {
        front->dmaStarted = false;
    }
    (void)xSemaphoreGive(mutex);
    return !front->dmaStarted && !front->irqEnabled && !front->requestEnabled && !front->rxEnabled;
}
