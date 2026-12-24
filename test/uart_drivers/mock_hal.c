/**
 * @file mock_hal.c
 * @brief 单线程模拟 UART 事件、DMA 搬运和外设所有权。硬件时序由测试显式安排。
 * @note 所有 HAL 声明来自正式头文件。这里只实现 UART Drivers 用到的行为。
 */
#include "mock_hal.h"
#include <string.h>

#define BIT(n) (1U << (n))
#define RX_CLEARABLE (HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR)
#define RX_FLAGS (HAL_UART_FLAG_RX_READY | RX_CLEARABLE)

hal_uart_t mock_uart[MOCK_UART_COUNT];
hal_dma_t mock_dma[MOCK_DMA_COUNT];

void mock_hal_reset(void)
{
    memset(mock_uart, 0, sizeof(mock_uart));
    memset(mock_dma, 0, sizeof(mock_dma));
}

hal_status_t hal_uart_get_capabilities(uint16_t instance, hal_uart_capabilities_t *caps)
{
    if (instance >= MOCK_UART_COUNT || !caps)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    memset(caps, 0, sizeof(*caps));
    caps->data_bits_mask = BIT(5) | BIT(6) | BIT(7) | BIT(8) | BIT(9);
    caps->stop_bits_mask = BIT(HAL_UART_STOP_BITS_1) | BIT(HAL_UART_STOP_BITS_2)
                         | BIT(HAL_UART_STOP_BITS_0P5) | BIT(HAL_UART_STOP_BITS_1P5);
    caps->parity_mask = BIT(HAL_UART_PARITY_NONE) | BIT(HAL_UART_PARITY_ODD) | BIT(HAL_UART_PARITY_EVEN);
    caps->flow_control_mask = BIT(HAL_UART_FLOW_NONE) | BIT(HAL_UART_FLOW_RTS)
                            | BIT(HAL_UART_FLOW_CTS) | BIT(HAL_UART_FLOW_RTS_CTS);
    caps->tx_transfer_mask = BIT(HAL_UART_TRANSFER_DMA) | BIT(HAL_UART_TRANSFER_INTERRUPT)
                           | BIT(HAL_UART_TRANSFER_MANUAL);
    caps->rx_transfer_mask = BIT(HAL_UART_TRANSFER_MANUAL);
    caps->features = HAL_UART_CAP_FULL_DUPLEX | HAL_UART_CAP_MANUAL_DMA | HAL_UART_CAP_RX_IDLE;
    caps->interrupt_mask = RX_FLAGS;
    caps->clearable_mask = RX_CLEARABLE;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_init(uint16_t instance, const hal_uart_config_t *config, hal_uart_t **handle)
{
    if (!config || !handle || instance >= MOCK_UART_COUNT)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    hal_uart_t *u = &mock_uart[instance];
    if (u->initialized)
    {
        return HAL_STATUS_BUSY;
    }
    if (config->tx_transfer == HAL_UART_TRANSFER_DMA)
    {
        int channel = config->tx_dma_channel;
        if (channel < 0 || (unsigned)channel >= MOCK_DMA_COUNT)
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        if (mock_dma[channel].initialized)
        {
            return HAL_STATUS_BUSY;
        }
        mock_dma[channel].initialized = true;
        mock_dma[channel].managed = true;
    }
    u->config = *config;
    u->initialized = true;
    *handle = u;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_deinit(hal_uart_t *u)
{
    if (!u || !u->initialized)
    {
        return HAL_STATUS_NOT_READY;
    }
    if (u->tx_busy || u->dma_request || u->interrupts)
    {
        return HAL_STATUS_BUSY;
    }
    if (u->config.tx_transfer == HAL_UART_TRANSFER_DMA)
    {
        memset(&mock_dma[u->config.tx_dma_channel], 0, sizeof(mock_dma[0]));
    }
    memset(u, 0, sizeof(*u));
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_register_callback(hal_uart_t *u, hal_uart_callback_t cb, void *arg)
{
    if (!u || !u->initialized || !cb)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (u->callback || u->tx_busy)
    {
        return HAL_STATUS_BUSY;
    }
    u->callback = cb;
    u->user_data = arg;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_unregister_callback(hal_uart_t *u)
{
    if (u->interrupts || u->tx_busy)
    {
        return HAL_STATUS_BUSY;
    }
    u->callback = NULL;
    u->user_data = NULL;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_enable_rx(hal_uart_t *u)
{
    if (u->config.rx_transfer != HAL_UART_TRANSFER_MANUAL)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    u->rx_enabled = true;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_disable_rx(hal_uart_t *u)
{
    if (u->dma_request || u->interrupts)
    {
        return HAL_STATUS_BUSY;
    }
    u->rx_enabled = false;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_enable_interrupt(hal_uart_t *u, uint32_t mask)
{
    if (!u->callback)
    {
        return HAL_STATUS_NOT_READY;
    }
    if (!mask || (mask & ~(uint32_t)RX_FLAGS))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (u->dma_request && (mask & HAL_UART_FLAG_RX_READY))
    {
        return HAL_STATUS_BUSY;
    }
    u->interrupts |= mask;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_disable_interrupt(hal_uart_t *u, uint32_t mask)
{
    u->interrupts &= ~mask;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_get_status_flags(const hal_uart_t *u, uint32_t *flags)
{
    *flags = u->flags;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_clear_status_flags(hal_uart_t *u, uint32_t mask)
{
    if (mask & ~(uint32_t)RX_CLEARABLE)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    u->flags &= ~mask;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_read_data(hal_uart_t *u, uint16_t *data)
{
    if (u->dma_request)
    {
        return HAL_STATUS_BUSY;
    }
    if (!(u->flags & HAL_UART_FLAG_RX_READY))
    {
        return HAL_STATUS_WOULD_BLOCK;
    }
    *data = u->rx_data;
    u->flags &= ~(uint32_t)HAL_UART_FLAG_RX_READY;
    return HAL_STATUS_OK;
}

void mock_uart_irq(uint16_t instance, uint32_t flags)
{
    hal_uart_t *u = &mock_uart[instance];
    if (!u->rx_enabled)
    {
        return;
    }
    u->flags |= flags;
    hal_uart_event_info_t info = {0};
    info.event = HAL_UART_EVENT_IRQ;
    info.flags = u->flags & u->interrupts;
    if (info.flags & HAL_UART_FLAG_RX_ERROR)
    {
        info.errors = HAL_UART_ERR_OVERRUN;
    }
    if (info.flags && u->callback)
    {
        u->callback(u, &info, u->user_data);
    }
}

void mock_uart_byte(uint16_t instance, uint8_t data)
{
    mock_uart[instance].rx_data = data;
    mock_uart_irq(instance, HAL_UART_FLAG_RX_READY);
}

hal_status_t hal_uart_get_dma_endpoint(const hal_uart_t *u, hal_uart_direction_t dir,
                                       hal_dma_endpoint_t *endpoint)
{
    if (dir != HAL_UART_RX)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    endpoint->address = (uintptr_t)&u->rx_data;
    endpoint->request = (uint32_t)(u - mock_uart) + 1U;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_enable_dma_request(hal_uart_t *u, hal_uart_direction_t dir)
{
    if (dir != HAL_UART_RX)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    if (!u->rx_enabled)
    {
        return HAL_STATUS_NOT_READY;
    }
    if (u->interrupts & HAL_UART_FLAG_RX_READY)
    {
        return HAL_STATUS_BUSY;
    }
    u->dma_request = true;
    if (u->idle_channel != 0U)
    {
        /* 外设已开放请求，IDLE 先于 IRQ 使能，最后一个字节随后落入 DMA 区。 */
        const uint8_t first = 0xEEU;
        mock_uart_irq((uint16_t)(u - mock_uart), HAL_UART_FLAG_RX_IDLE);
        if (mock_dma_write(u->idle_channel, &first, 1U, false) != 1U)
        {
            return HAL_STATUS_ERROR;
        }
        u->idle_channel = 0U;
    }
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_disable_dma_request(hal_uart_t *u, hal_uart_direction_t dir)
{
    if (dir != HAL_UART_RX)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    u->dma_request = false;
    return HAL_STATUS_OK;
}

void mock_uart_tx_event(uint16_t instance, hal_uart_event_t event)
{
    hal_uart_t *u = &mock_uart[instance];
    if (!u->tx_busy || !u->callback)
    {
        return;
    }
    hal_uart_event_info_t info = {0};
    info.event = event;
    if (event == HAL_UART_EVENT_TX_ERROR)
    {
        info.errors = HAL_UART_ERR_TRANSFER;
        u->tx_status.state = HAL_UART_STATE_ERROR;
    }
    else
    {
        info.count = u->tx_size;
        if (event == HAL_UART_EVENT_TX_COMPLETE)
        {
            u->tx_status.state = HAL_UART_STATE_COMPLETE;
        }
        else if (event != HAL_UART_EVENT_TX_EMPTY)
        {
            return;
        }
    }
    u->tx_status.errors = info.errors;
    u->tx_status.count = info.count;
    u->tx_busy = event == HAL_UART_EVENT_TX_EMPTY;
    u->callback(u, &info, u->user_data);
}

hal_status_t hal_uart_send_async(hal_uart_t *u, const void *data, size_t size)
{
    ++u->send_calls;
    if (!data || !size)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (!u->callback)
    {
        return HAL_STATUS_NOT_READY;
    }
    if (u->tx_busy)
    {
        return HAL_STATUS_BUSY;
    }
    if (u->reject_attempts > 0U)
    {
        --u->reject_attempts;
        return u->reject_status;
    }
    ++u->accepted;
    u->tx_data = data;
    u->tx_size = size;
    u->tx_busy = true;
    u->tx_status.state = HAL_UART_STATE_BUSY;
    u->tx_status.count = 0U;
    u->tx_status.errors = 0U;
    if (u->complete_once)
    {
        u->complete_once = false;
        mock_uart_tx_event((uint16_t)(u - mock_uart), HAL_UART_EVENT_TX_COMPLETE);
    }
    return HAL_STATUS_OK;
}

/** @brief 仅在测试注入线路已完成时同步确认，不再另发完成通知。 */
hal_status_t hal_uart_finish_tx(hal_uart_t *u)
{
    ++u->finish_calls;
    if (u->complete_at_check)
    {
        u->complete_at_check = false;
        mock_uart_tx_event((uint16_t)(u - mock_uart), HAL_UART_EVENT_TX_COMPLETE);
    }
    if (!u->tx_busy)
    {
        return HAL_STATUS_NOT_READY;
    }
    if (!u->line_complete)
    {
        return HAL_STATUS_BUSY;
    }
    u->tx_busy = false;
    u->line_complete = false;
    u->tx_status.state = HAL_UART_STATE_COMPLETE;
    u->tx_status.count = u->tx_size;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_abort_tx(hal_uart_t *u, size_t *sent)
{
    ++u->abort_calls;
    if (!u->tx_busy)
    {
        return HAL_STATUS_NOT_READY;
    }
    if (u->abort_busy != 0U)
    {
        --u->abort_busy;
        return HAL_STATUS_BUSY;
    }
    u->tx_busy = false;
    u->tx_status.state = HAL_UART_STATE_ABORTED;
    if (sent)
    {
        *sent = u->tx_status.count;
    }
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_get_tx_status(const hal_uart_t *u, hal_uart_status_t *status)
{
    *status = u->tx_status;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_get_capabilities(uint16_t channel, hal_dma_capabilities_t *caps)
{
    if (channel >= MOCK_DMA_COUNT || !caps)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    memset(caps, 0, sizeof(*caps));
    caps->peripheral_to_memory = true;
    caps->memory_to_peripheral = true;
    caps->circular = true;
    caps->half_event = true;
    caps->remaining = true;
    caps->width_8 = true;
    caps->max_count = UINT16_MAX;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_init(uint16_t channel, hal_dma_t **handle)
{
    if (channel >= MOCK_DMA_COUNT || !handle)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    hal_dma_t *d = &mock_dma[channel];
    if (d->initialized)
    {
        return HAL_STATUS_BUSY;
    }
    d->initialized = true;
    d->status.state = HAL_DMA_STATE_IDLE;
    *handle = d;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_deinit(hal_dma_t *d)
{
    if (!d || !d->initialized)
    {
        return HAL_STATUS_NOT_READY;
    }
    if (d->managed || d->status.state == HAL_DMA_STATE_RUNNING)
    {
        return HAL_STATUS_BUSY;
    }
    memset(d, 0, sizeof(*d));
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_config_channel(hal_dma_t *d, const hal_dma_config_t *config)
{
    if (d->managed || d->status.state == HAL_DMA_STATE_RUNNING)
    {
        return HAL_STATUS_BUSY;
    }
    if (config->direction != HAL_DMA_PERIPHERAL_TO_MEMORY || config->width != HAL_DMA_WIDTH_8)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    if (!config->peripheral.request || config->peripheral.request > MOCK_UART_COUNT)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    d->config = *config;
    d->status.errors = 0U;
    d->status.state = HAL_DMA_STATE_READY;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_register_callback(hal_dma_t *d, hal_dma_callback_t cb, void *arg)
{
    if (d->managed || d->status.state == HAL_DMA_STATE_RUNNING)
    {
        return HAL_STATUS_BUSY;
    }
    d->callback = cb;
    d->user_data = arg;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_unregister_callback(hal_dma_t *d)
{
    return hal_dma_register_callback(d, NULL, NULL);
}

hal_status_t hal_dma_start(hal_dma_t *d, const hal_dma_transfer_t *transfer)
{
    if (d->managed || d->status.state == HAL_DMA_STATE_RUNNING)
    {
        return HAL_STATUS_BUSY;
    }
    if (d->status.state != HAL_DMA_STATE_READY && d->status.state != HAL_DMA_STATE_COMPLETE)
    {
        return HAL_STATUS_NOT_READY;
    }
    if (!transfer->dst || transfer->src || !transfer->count || transfer->count > UINT16_MAX ||
        (d->config.notify_half && transfer->count % 2U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    d->requests_blocked = false;
    d->transfer = *transfer;
    d->remaining = transfer->count;
    d->status.state = HAL_DMA_STATE_RUNNING;
    return HAL_STATUS_OK;
}

/** @brief 关请求只拦截下一次搬运，已发出的访问仍需在任务里确认停止。 */
hal_status_t hal_dma_block_requests(hal_dma_t *d)
{
    if (d->status.state != HAL_DMA_STATE_RUNNING)
    {
        return HAL_STATUS_NOT_READY;
    }
    d->requests_blocked = true;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_stop(hal_dma_t *d)
{
    ++d->stop_calls;
    if (d->status.state != HAL_DMA_STATE_RUNNING)
    {
        return HAL_STATUS_NOT_READY;
    }
    d->requests_blocked = true;
    if (d->stop_busy != 0U)
    {
        --d->stop_busy;
        return HAL_STATUS_BUSY;
    }
    d->status.errors = 0U;
    d->status.state = HAL_DMA_STATE_READY;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_get_status(const hal_dma_t *d, hal_dma_status_t *status)
{
    *status = d->status;
    return HAL_STATUS_OK;
}

hal_status_t hal_dma_get_remaining(const hal_dma_t *d, size_t *remaining)
{
    if (d->status.state != HAL_DMA_STATE_RUNNING && d->status.state != HAL_DMA_STATE_COMPLETE)
    {
        return HAL_STATUS_NOT_READY;
    }
    *remaining = d->remaining;
    return HAL_STATUS_OK;
}

/** @brief 模拟连续多个不稳定快照。BUSY 时不向调用方返回剩余量。 */
hal_status_t hal_dma_get_stable_remaining(const hal_dma_t *d, size_t *remaining)
{
    hal_dma_t *state = &mock_dma[d - mock_dma];
    ++state->stable_calls;
    if (d->status.errors != 0U)
    {
        return HAL_STATUS_ERROR;
    }
    if (d->stable_busy != 0U)
    {
        --state->stable_busy;
        return HAL_STATUS_BUSY;
    }
    return hal_dma_get_remaining(d, remaining);
}

void mock_dma_event(uint16_t channel, hal_dma_event_t event)
{
    hal_dma_t *d = &mock_dma[channel];
    if (d->status.state != HAL_DMA_STATE_RUNNING)
    {
        return;
    }
    if ((event == HAL_DMA_EVENT_ERROR) || (event == HAL_DMA_EVENT_ERROR_PENDING))
    {
        d->requests_blocked = true;
        if (event == HAL_DMA_EVENT_ERROR)
        {
            d->status.state = HAL_DMA_STATE_ERROR;
        }
        d->status.errors = HAL_DMA_ERR_TRANSFER;
    }
    if (d->callback)
    {
        d->callback(d, event, d->status.errors, d->user_data);
    }
}

size_t mock_dma_write(uint16_t channel, const uint8_t *data, size_t count, bool notify)
{
    hal_dma_t *d = &mock_dma[channel];
    if (d->status.state != HAL_DMA_STATE_RUNNING)
    {
        return 0U;
    }
    hal_uart_t *u = &mock_uart[d->config.peripheral.request - 1U];
    uint8_t *dst = d->transfer.dst;
    size_t n = 0U;
    while ((n < count) && u->rx_enabled && u->dma_request && !d->requests_blocked &&
           (d->status.state == HAL_DMA_STATE_RUNNING))
    {
        dst[d->transfer.count - d->remaining] = data[n++];
        --d->remaining;
        if (!d->remaining)
        {
            if (d->config.mode == HAL_DMA_MODE_CIRCULAR)
            {
                d->remaining = d->transfer.count;
            }
            else
            {
                d->status.state = HAL_DMA_STATE_COMPLETE;
            }
            if (notify && d->callback)
            {
                d->callback(d, HAL_DMA_EVENT_COMPLETE, 0U, d->user_data);
            }
        }
        else if (notify && d->config.notify_half && d->remaining == d->transfer.count / 2U)
        {
            mock_dma_event(channel, HAL_DMA_EVENT_HALF);
        }
    }
    return n;
}
