#include "sr5e1_uart.h"
#include "sr5e1_internal.h"

static bool Is9Bit(const hal_uart_t *uart)
{ return uart->config.data_bits == HAL_UART_DATA_BITS_9; }

static bool ValidTransferBuffer(const hal_uart_t *uart, const void *buffer, size_t size)
{
    if (buffer == NULL || size == 0U) return false;
    if (Is9Bit(uart) && (((uintptr_t)buffer & (_Alignof(uint16_t) - 1U)) != 0U)) return false;
    if (size > UINT32_MAX) return false;
    return true;
}

static uint16_t ReadCharacter(const hal_uart_t *uart, const void *buffer, size_t index)
{
    return Is9Bit(uart) ? ((const uint16_t *)buffer)[index] : ((const uint8_t *)buffer)[index];
}

static void WriteCharacter(const hal_uart_t *uart, void *buffer, size_t index, uint16_t value)
{
    if (Is9Bit(uart)) ((uint16_t *)buffer)[index] = value;
    else ((uint8_t *)buffer)[index] = (uint8_t)value;
}

static size_t DmaProgress(hal_uart_t *uart, bool tx)
{
    sr5e1_uart_transfer_t *transfer = tx ? &uart->tx : &uart->rx;
    hal_dma_t *dma = tx ? uart->tx_dma : uart->rx_dma;
    size_t remaining = 0U;
    if (hal_dma_get_remaining(dma, &remaining) == HAL_STATUS_OK && remaining <= transfer->size)
        return transfer->size - remaining;
    hal_dma_status_t status;
    if (hal_dma_get_status(dma, &status) == HAL_STATUS_OK && status.state == HAL_DMA_STATE_COMPLETE)
        return transfer->size;
    return transfer->count;
}

void SR5E1_UartRaise(hal_uart_t *uart, hal_uart_event_t event, size_t count,
                     uint32_t errors, uint32_t flags)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_callback_t callback = uart->callback;
    void *context = uart->callback_context;
    if (callback != NULL) uart->in_callback = true;
    SR5E1_Unlock(key);
    if (callback != NULL)
    {
        hal_uart_event_info_t info = { .event = event, .count = count, .errors = errors, .flags = flags };
        callback(uart, &info, context);
        key = SR5E1_Lock();
        uart->in_callback = false;
        SR5E1_Unlock(key);
    }
}

static hal_status_t StartDma(hal_uart_t *uart, hal_uart_direction_t direction)
{
    bool tx = direction == HAL_UART_TX;
    sr5e1_uart_transfer_t *transfer = tx ? &uart->tx : &uart->rx;
    hal_dma_t *dma = tx ? uart->tx_dma : uart->rx_dma;
    if (dma == NULL) return HAL_STATUS_NOT_READY;
    hal_dma_transfer_t desc = {
        .src = tx ? transfer->buffer : NULL,
        .dst = tx ? NULL : transfer->buffer,
        .count = transfer->size
    };
    if (tx) uart->regs->CR1 |= UART_CR1_TE;
    else uart->regs->CR1 |= UART_CR1_RE;
    hal_status_t result = hal_dma_start(dma, &desc);
    if (result != HAL_STATUS_OK) return result;
    SR5E1_Barrier();
    if (tx) uart->regs->CR3 |= UART_CR3_DMAT;
    else uart->regs->CR3 |= UART_CR3_DMAR;
    return HAL_STATUS_OK;
}

void SR5E1_UartLoadTx(hal_uart_t *uart)
{
    uart->tx.active = true;
    uart->tx.wait_tc = false;
    uart->tx.errors = 0U;
    uart->tx.state = HAL_UART_STATE_BUSY;
    uart->regs->ICR = UART_ICR_TCCF;
    uart->regs->CR1 |= UART_CR1_TE;
    if (uart->config.tx_transfer == HAL_UART_TRANSFER_DMA)
    {
        if (StartDma(uart, HAL_UART_TX) != HAL_STATUS_OK)
        {
            uart->tx.active = false;
            uart->tx.state = HAL_UART_STATE_ERROR;
            uart->tx.errors = HAL_UART_ERR_TRANSFER;
        }
    }
    else
    {
        uart->regs->CR1 |= UART_CR1_TXEIE_TXFNFIE;
    }
    SR5E1_Barrier();
}

static void StartRx(hal_uart_t *uart)
{
    uart->rx.active = true;
    uart->rx.errors = 0U;
    uart->rx.state = HAL_UART_STATE_BUSY;
    uart->rx.half_sent = false;
    uart->rx.error_pending = false;
    uart->regs->ICR = UART_ICR_PECF | UART_ICR_FECF | UART_ICR_NECF | UART_ICR_ORECF | UART_ICR_IDLECF;
    uart->regs->CR1 |= UART_CR1_RE;
    if (uart->config.rx_transfer == HAL_UART_TRANSFER_DMA)
    {
        uart->regs->CR1 |= UART_CR1_PEIE;
        uart->regs->CR3 |= UART_CR3_EIE;
        if (StartDma(uart, HAL_UART_RX) != HAL_STATUS_OK)
        {
            uart->rx.active = false;
            uart->rx.state = HAL_UART_STATE_ERROR;
            uart->rx.errors = HAL_UART_ERR_TRANSFER;
        }
    }
    else
    {
        uart->regs->CR1 |= UART_CR1_RXNEIE_RXFNEIE | UART_CR1_IDLEIE | UART_CR1_PEIE;
        uart->regs->CR3 |= UART_CR3_EIE;
    }
    SR5E1_Barrier();
}

hal_status_t hal_uart_send_async(hal_uart_t *handle, const void *data, size_t size)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_SUPPORTED;
        if (uart->config.tx_transfer == HAL_UART_TRANSFER_INTERRUPT ||
            uart->config.tx_transfer == HAL_UART_TRANSFER_DMA)
        {
            result = HAL_STATUS_INVALID_PARAM;
            if (ValidTransferBuffer(uart, data, size))
            {
                result = HAL_STATUS_NOT_READY;
                if (uart->callback != NULL)
                {
                    result = HAL_STATUS_BUSY;
                    if (!uart->tx.active && !uart->manual_tx_dma)
                    {
                        uart->tx = (sr5e1_uart_transfer_t){ .active = true, .buffer = (void *)data,
                            .size = size, .state = HAL_UART_STATE_BUSY };
                        result = HAL_STATUS_OK;
                        SR5E1_UartLoadTx(uart);
                        if (!uart->tx.active) result = HAL_STATUS_ERROR;
                    }
                }
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_receive_async(hal_uart_t *handle, void *data, size_t size, hal_uart_rx_mode_t mode)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_SUPPORTED;
        if (uart->config.rx_transfer == HAL_UART_TRANSFER_INTERRUPT ||
            uart->config.rx_transfer == HAL_UART_TRANSFER_DMA)
        {
            result = HAL_STATUS_INVALID_PARAM;
            if (ValidTransferBuffer(uart, data, size) &&
                (mode == HAL_UART_RX_EXACT || mode == HAL_UART_RX_UNTIL_IDLE))
            {
                result = HAL_STATUS_NOT_SUPPORTED;
                if (uart->config.rx_transfer != HAL_UART_TRANSFER_DMA || mode == HAL_UART_RX_EXACT)
                {
                    result = HAL_STATUS_NOT_READY;
                    if (uart->callback != NULL)
                    {
                        result = HAL_STATUS_BUSY;
                        if (!uart->rx.active && !uart->manual_rx_dma)
                        {
                            uart->rx = (sr5e1_uart_transfer_t){ .active = true, .buffer = data, .size = size,
                                .rx_mode = mode, .state = HAL_UART_STATE_BUSY };
                            StartRx(uart);
                            result = uart->rx.active ? HAL_STATUS_OK : HAL_STATUS_ERROR;
                        }
                    }
                }
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

static void FinishTx(hal_uart_t *uart, hal_uart_state_t state, uint32_t errors, bool callback)
{
    uart->regs->CR1 &= ~(UART_CR1_TXEIE_TXFNFIE | UART_CR1_TCIE);
    uart->regs->CR3 &= ~UART_CR3_DMAT;
    uart->tx.active = false;
    uart->tx.wait_tc = false;
    uart->tx.state = state;
    uart->tx.errors = errors;
    size_t count = uart->tx.count;
    uart->tx.buffer = NULL;
    uart->tx.size = 0U;
    (void)callback;
    (void)count;
}

static void FinishRx(hal_uart_t *uart, hal_uart_state_t state, uint32_t errors, bool callback)
{
    uart->regs->CR1 &= ~(UART_CR1_RXNEIE_RXFNEIE | UART_CR1_IDLEIE | UART_CR1_PEIE);
    uart->regs->CR3 &= ~(UART_CR3_EIE | UART_CR3_DMAR);
    uart->rx.active = false;
    uart->rx.error_pending = false;
    uart->rx.state = state;
    uart->rx.errors = errors;
    size_t count = uart->rx.count;
    uart->rx.buffer = NULL;
    uart->rx.size = 0U;
    (void)callback;
    (void)count;
}

static void TxFullWindow(hal_uart_t *uart)
{
    uart->regs->CR1 &= ~UART_CR1_TXEIE_TXFNFIE;
    uart->tx.chain_window = true;
    uart->tx.chained = false;
    SR5E1_UartRaise(uart, HAL_UART_EVENT_TX_EMPTY, uart->tx.count, 0U, 0U);
    uint32_t key = SR5E1_Lock();
    uart->tx.chain_window = false;
    if (uart->tx.active && !uart->tx.chained)
    {
        uart->tx.wait_tc = true;
        uart->regs->CR1 |= UART_CR1_TCIE;
        if ((uart->regs->ISR & UART_ISR_TC) != 0U)
        {
            size_t count = uart->tx.count;
            FinishTx(uart, HAL_UART_STATE_COMPLETE, 0U, false);
            SR5E1_Unlock(key);
            SR5E1_UartRaise(uart, HAL_UART_EVENT_TX_COMPLETE, count, 0U, 0U);
            return;
        }
    }
    SR5E1_Unlock(key);
}

static void RxFullWindow(hal_uart_t *uart)
{
    uart->regs->CR1 &= ~(UART_CR1_RXNEIE_RXFNEIE | UART_CR1_IDLEIE);
    uart->rx.chain_window = true;
    uart->rx.chained = false;
    SR5E1_UartRaise(uart, HAL_UART_EVENT_RX_FULL, uart->rx.count, 0U, 0U);
    uint32_t key = SR5E1_Lock();
    uart->rx.chain_window = false;
    bool complete = uart->rx.active && !uart->rx.chained;
    size_t count = uart->rx.count;
    if (complete) FinishRx(uart, HAL_UART_STATE_COMPLETE, 0U, false);
    SR5E1_Unlock(key);
    if (complete) SR5E1_UartRaise(uart, HAL_UART_EVENT_RX_COMPLETE, count, 0U, 0U);
}

hal_status_t hal_uart_set_tx_buffer(hal_uart_t *handle, const void *data, size_t size)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_READY;
        if (uart->tx.active && uart->tx.chain_window)
        {
            result = uart->tx.chained ? HAL_STATUS_BUSY : HAL_STATUS_INVALID_PARAM;
            if (!uart->tx.chained && ValidTransferBuffer(uart, data, size))
            {
                uart->tx.buffer = (void *)data;
                uart->tx.size = size;
                uart->tx.count = 0U;
                uart->tx.half_sent = false;
                uart->tx.chained = true;
                uart->tx.wait_tc = false;
                if (uart->config.tx_transfer == HAL_UART_TRANSFER_DMA)
                    result = StartDma(uart, HAL_UART_TX);
                else
                { uart->regs->CR1 |= UART_CR1_TXEIE_TXFNFIE; result = HAL_STATUS_OK; }
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_set_rx_buffer(hal_uart_t *handle, void *data, size_t size)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_READY;
        if (uart->rx.active && uart->rx.chain_window)
        {
            result = uart->rx.chained ? HAL_STATUS_BUSY : HAL_STATUS_INVALID_PARAM;
            if (!uart->rx.chained && ValidTransferBuffer(uart, data, size))
            {
                uart->rx.buffer = data;
                uart->rx.size = size;
                uart->rx.count = 0U;
                uart->rx.half_sent = false;
                uart->rx.chained = true;
                if (uart->config.rx_transfer == HAL_UART_TRANSFER_DMA)
                    result = StartDma(uart, HAL_UART_RX);
                else
                { uart->regs->CR1 |= UART_CR1_RXNEIE_RXFNEIE | UART_CR1_IDLEIE; result = HAL_STATUS_OK; }
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_get_tx_status(const hal_uart_t *handle, hal_uart_status_t *status)
{
    if (status == NULL) return HAL_STATUS_INVALID_PARAM;
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL) return HAL_STATUS_INVALID_PARAM;
    if (uart->config.tx_transfer == HAL_UART_TRANSFER_MANUAL) return HAL_STATUS_NOT_SUPPORTED;
    size_t count = uart->tx.count;
    if (uart->tx.active && uart->config.tx_transfer == HAL_UART_TRANSFER_DMA && !uart->tx.wait_tc)
    {
        size_t remaining = 0U;
        if (hal_dma_get_remaining(uart->tx_dma, &remaining) == HAL_STATUS_OK && remaining <= uart->tx.size)
            count = uart->tx.size - remaining;
    }
    *status = (hal_uart_status_t){ .state = uart->tx.state, .count = count, .errors = uart->tx.errors };
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_get_rx_status(const hal_uart_t *handle, hal_uart_status_t *status)
{
    if (status == NULL) return HAL_STATUS_INVALID_PARAM;
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL) return HAL_STATUS_INVALID_PARAM;
    if (uart->config.rx_transfer == HAL_UART_TRANSFER_MANUAL) return HAL_STATUS_NOT_SUPPORTED;
    size_t count = uart->rx.count;
    if (uart->rx.active && uart->config.rx_transfer == HAL_UART_TRANSFER_DMA && !uart->rx.error_pending)
    {
        size_t remaining = 0U;
        if (hal_dma_get_remaining(uart->rx_dma, &remaining) == HAL_STATUS_OK && remaining <= uart->rx.size)
            count = uart->rx.size - remaining;
    }
    *status = (hal_uart_status_t){ .state = uart->rx.state, .count = count, .errors = uart->rx.errors };
    return HAL_STATUS_OK;
}

static hal_status_t Remaining(const hal_uart_t *handle, size_t *remaining, bool tx)
{
    if (remaining == NULL) return HAL_STATUS_INVALID_PARAM;
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL) return HAL_STATUS_INVALID_PARAM;
    sr5e1_uart_transfer_t *transfer = tx ? &uart->tx : &uart->rx;
    hal_uart_transfer_t mode = tx ? uart->config.tx_transfer : uart->config.rx_transfer;
    if (mode == HAL_UART_TRANSFER_MANUAL || mode == HAL_UART_TRANSFER_POLLING) return HAL_STATUS_NOT_SUPPORTED;
    if (!transfer->active) return HAL_STATUS_NOT_READY;
    if (mode == HAL_UART_TRANSFER_DMA)
    {
        if (tx && transfer->wait_tc) { *remaining = 0U; return HAL_STATUS_OK; }
        size_t value = 0U;
        hal_status_t result = hal_dma_get_remaining(tx ? uart->tx_dma : uart->rx_dma, &value);
        if (result == HAL_STATUS_OK) *remaining = value;
        return result;
    }
    *remaining = transfer->size - transfer->count;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_get_tx_remaining(const hal_uart_t *handle, size_t *remaining)
{ return Remaining(handle, remaining, true); }
hal_status_t hal_uart_get_rx_remaining(const hal_uart_t *handle, size_t *remaining)
{ return Remaining(handle, remaining, false); }

hal_status_t hal_uart_finish_tx(hal_uart_t *handle)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_SUPPORTED;
        if (uart->config.tx_transfer == HAL_UART_TRANSFER_INTERRUPT || uart->config.tx_transfer == HAL_UART_TRANSFER_DMA)
        {
            result = HAL_STATUS_NOT_READY;
            if (uart->tx.active)
            {
                result = HAL_STATUS_BUSY;
                if (uart->tx.errors != 0U) result = HAL_STATUS_ERROR;
                else if (uart->config.tx_transfer == HAL_UART_TRANSFER_DMA)
                {
                    hal_dma_status_t ds;
                    if (hal_dma_get_status(uart->tx_dma, &ds) == HAL_STATUS_OK && ds.state == HAL_DMA_STATE_ERROR)
                        result = HAL_STATUS_ERROR;
                    else if (uart->tx.wait_tc && (uart->regs->ISR & UART_ISR_TC) != 0U)
                    { FinishTx(uart, HAL_UART_STATE_COMPLETE, 0U, false); result = HAL_STATUS_OK; }
                }
                else if (uart->tx.wait_tc && (uart->regs->ISR & UART_ISR_TC) != 0U)
                { FinishTx(uart, HAL_UART_STATE_COMPLETE, 0U, false); result = HAL_STATUS_OK; }
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

static hal_status_t Abort(hal_uart_t *uart, bool tx, size_t *count_out)
{
    sr5e1_uart_transfer_t *transfer = tx ? &uart->tx : &uart->rx;
    if (!transfer->active) return HAL_STATUS_NOT_READY;
    size_t count = transfer->count;
    if ((tx ? uart->config.tx_transfer : uart->config.rx_transfer) == HAL_UART_TRANSFER_DMA)
    {
        hal_dma_t *dma = tx ? uart->tx_dma : uart->rx_dma;
        size_t remaining = 0U;
        hal_status_t progress = hal_dma_get_remaining(dma, &remaining);
        if (progress == HAL_STATUS_OK && remaining <= transfer->size)
            count = transfer->size - remaining;
        else
        {
            hal_dma_status_t status;
            if (hal_dma_get_status(dma, &status) == HAL_STATUS_OK && status.state == HAL_DMA_STATE_COMPLETE)
            { remaining = 0U; count = transfer->size; progress = HAL_STATUS_OK; }
            else if (count_out != NULL)
                return HAL_STATUS_NOT_SUPPORTED;
        }
        if (tx) uart->regs->CR3 &= ~UART_CR3_DMAT;
        else uart->regs->CR3 &= ~UART_CR3_DMAR;
        (void)hal_dma_block_requests(dma);
        hal_status_t stop = hal_dma_stop(dma);
        if (stop == HAL_STATUS_BUSY) return HAL_STATUS_BUSY;
        if (stop != HAL_STATUS_OK && stop != HAL_STATUS_NOT_READY)
        {
            hal_dma_status_t status;
            if (hal_dma_get_status(dma, &status) != HAL_STATUS_OK ||
                (status.state != HAL_DMA_STATE_COMPLETE && status.state != HAL_DMA_STATE_ERROR))
                return HAL_STATUS_BUSY;
        }
        (void)progress;
    }
    if (tx)
    {
        uart->regs->CR1 &= ~(UART_CR1_TXEIE_TXFNFIE | UART_CR1_TCIE);
        uart->tx = (sr5e1_uart_transfer_t){ .state = HAL_UART_STATE_ABORTED, .count = count };
    }
    else
    {
        uart->regs->CR1 &= ~(UART_CR1_RXNEIE_RXFNEIE | UART_CR1_IDLEIE | UART_CR1_PEIE);
        uart->regs->CR3 &= ~UART_CR3_EIE;
        uart->rx = (sr5e1_uart_transfer_t){ .state = HAL_UART_STATE_ABORTED, .count = count };
    }
    if (count_out != NULL) *count_out = count;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_abort_tx(hal_uart_t *handle, size_t *sent)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = uart == NULL ? HAL_STATUS_INVALID_PARAM :
        ((uart->config.tx_transfer == HAL_UART_TRANSFER_INTERRUPT || uart->config.tx_transfer == HAL_UART_TRANSFER_DMA)
            ? Abort(uart, true, sent) : HAL_STATUS_NOT_SUPPORTED);
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_abort_rx(hal_uart_t *handle, size_t *received)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = uart == NULL ? HAL_STATUS_INVALID_PARAM :
        ((uart->config.rx_transfer == HAL_UART_TRANSFER_INTERRUPT || uart->config.rx_transfer == HAL_UART_TRANSFER_DMA)
            ? Abort(uart, false, received) : HAL_STATUS_NOT_SUPPORTED);
    SR5E1_Unlock(key);
    return result;
}

void SR5E1_UartDmaCallback(hal_dma_t *dma, hal_dma_event_t event, uint32_t errors, void *user_data)
{
    (void)dma;
    hal_uart_t *uart = SR5E1_UartFind((hal_uart_t *)user_data);
    if (uart == NULL) return;
    uint32_t key = SR5E1_Lock();
    if (event == HAL_DMA_EVENT_HALF && uart->rx.active && uart->rx.size >= 2U && !uart->rx.half_sent)
    {
        uart->rx.half_sent = true;
        uart->rx.count = (uart->rx.size + 1U) / 2U;
        size_t count = uart->rx.count;
        SR5E1_Unlock(key);
        SR5E1_UartRaise(uart, HAL_UART_EVENT_RX_HALF, count, 0U, 0U);
        return;
    }
    if (event == HAL_DMA_EVENT_ERROR_PENDING)
    {
        bool tx = uart->tx.active && dma == uart->tx_dma;
        bool rx = uart->rx.active && dma == uart->rx_dma;
        if (!tx && !rx)
        { SR5E1_Unlock(key); return; }
        if (tx) { uart->tx.error_pending = true; uart->tx.errors |= HAL_UART_ERR_TRANSFER; uart->regs->CR3 &= ~UART_CR3_DMAT; }
        if (rx) { uart->rx.error_pending = true; uart->rx.errors |= HAL_UART_ERR_TRANSFER; uart->regs->CR3 &= ~UART_CR3_DMAR; }
        hal_status_t stop = hal_dma_stop(dma);
        size_t count = DmaProgress(uart, tx);
        hal_dma_status_t dma_status;
        bool safe = stop == HAL_STATUS_OK ||
                    (stop == HAL_STATUS_NOT_READY && hal_dma_get_status(dma, &dma_status) == HAL_STATUS_OK &&
                     dma_status.state != HAL_DMA_STATE_RUNNING);
        if (safe)
        {
            if (tx) FinishTx(uart, HAL_UART_STATE_ERROR, HAL_UART_ERR_TRANSFER, false);
            if (rx) FinishRx(uart, HAL_UART_STATE_ERROR, HAL_UART_ERR_TRANSFER, false);
        }
        SR5E1_Unlock(key);
        if (safe && tx)
            SR5E1_UartRaise(uart, HAL_UART_EVENT_TX_ERROR, count, HAL_UART_ERR_TRANSFER, 0U);
        if (safe && rx)
            SR5E1_UartRaise(uart, HAL_UART_EVENT_RX_ERROR, count, HAL_UART_ERR_TRANSFER, 0U);
        return;
    }
    if ((event == HAL_DMA_EVENT_ERROR) || errors != 0U)
    {
        if (uart->tx.active && dma == uart->tx_dma)
        {
            size_t count = DmaProgress(uart, true);
            uart->tx.count = count;
            FinishTx(uart, HAL_UART_STATE_ERROR, HAL_UART_ERR_TRANSFER, false);
            SR5E1_Unlock(key);
            SR5E1_UartRaise(uart, HAL_UART_EVENT_TX_ERROR, count, HAL_UART_ERR_TRANSFER, 0U);
            return;
        }
        else if (uart->rx.active && dma == uart->rx_dma)
        {
            size_t count = DmaProgress(uart, false);
            uart->rx.count = count;
            uart->rx.errors = HAL_UART_ERR_TRANSFER;
            FinishRx(uart, HAL_UART_STATE_ERROR, HAL_UART_ERR_TRANSFER, false);
            SR5E1_Unlock(key);
            SR5E1_UartRaise(uart, HAL_UART_EVENT_RX_ERROR, count, HAL_UART_ERR_TRANSFER, 0U);
            return;
        }
        SR5E1_Unlock(key);
        return;
    }
    if (event == HAL_DMA_EVENT_COMPLETE)
    {
        if (uart->tx.active && dma == uart->tx_dma)
        {
            uart->tx.count = uart->tx.size;
            uart->regs->CR3 &= ~UART_CR3_DMAT;
            SR5E1_Unlock(key);
            TxFullWindow(uart);
            return;
        }
        if (uart->rx.active && dma == uart->rx_dma)
        {
            uart->rx.count = uart->rx.size;
            if (uart->rx.error_pending)
            {
                size_t count = uart->rx.count;
                uint32_t rx_errors = uart->rx.errors != 0U ? uart->rx.errors : HAL_UART_ERR_TRANSFER;
                FinishRx(uart, HAL_UART_STATE_ERROR, rx_errors, false);
                SR5E1_Unlock(key);
                SR5E1_UartRaise(uart, HAL_UART_EVENT_RX_ERROR, count, rx_errors, 0U);
                return;
            }
            SR5E1_Unlock(key);
            RxFullWindow(uart);
            return;
        }
    }
    SR5E1_Unlock(key);
}

static void ManualIrq(hal_uart_t *uart, uint32_t flags, uint32_t errors)
{
    uint32_t enabled = uart->manual_interrupts & flags;
    if (enabled != 0U) SR5E1_UartRaise(uart, HAL_UART_EVENT_IRQ, 0U, errors, enabled);
}

void SR5E1_UartIrq(void)
{
    hal_uart_t *uart = &SR5E1_UART3;
    if (!uart->initialized) return;
    uint32_t key = SR5E1_Lock();
    uint32_t isr = uart->regs->ISR;
    uint32_t errors = SR5E1_UartDecodeErrors(isr);
    if (errors != 0U)
    {
        if (!uart->rx.active && uart->config.rx_transfer == HAL_UART_TRANSFER_MANUAL &&
            (uart->manual_interrupts & HAL_UART_FLAG_RX_ERROR) != 0U)
        {
            uint32_t flags = SR5E1_UartFlags(uart->regs);
            SR5E1_Unlock(key);
            ManualIrq(uart, flags, errors);
            return;
        }
        if (uart->rx.active && uart->config.rx_transfer != HAL_UART_TRANSFER_DMA)
        {
            size_t count = uart->rx.count;
            FinishRx(uart, HAL_UART_STATE_ERROR, errors, false);
            uart->regs->ICR = UART_ICR_PECF | UART_ICR_FECF | UART_ICR_NECF | UART_ICR_ORECF;
            SR5E1_Unlock(key);
            SR5E1_UartRaise(uart, HAL_UART_EVENT_RX_ERROR, count, errors, 0U);
            return;
        }
        if (uart->rx.active && uart->config.rx_transfer == HAL_UART_TRANSFER_DMA)
        {
            uart->rx.error_pending = true;
            uart->rx.errors = errors;
            uart->regs->CR3 &= ~UART_CR3_DMAR;
            (void)hal_dma_block_requests(uart->rx_dma);
            (void)hal_dma_stop(uart->rx_dma);
            uart->regs->ICR = UART_ICR_PECF | UART_ICR_FECF | UART_ICR_NECF | UART_ICR_ORECF;
            SR5E1_Unlock(key);
            return;
        }
        uart->regs->ICR = UART_ICR_PECF | UART_ICR_FECF | UART_ICR_NECF | UART_ICR_ORECF;
    }

    if (uart->rx.active && uart->config.rx_transfer == HAL_UART_TRANSFER_INTERRUPT)
    {
        if ((isr & UART_ISR_RXNE_RXFNE) != 0U)
        {
            uint16_t value = (uint16_t)(uart->regs->RDR & ((1U << (uint32_t)uart->config.data_bits) - 1U));
            WriteCharacter(uart, uart->rx.buffer, uart->rx.count++, value);
            if (!uart->rx.half_sent && uart->rx.size >= 2U && uart->rx.count >= (uart->rx.size + 1U) / 2U)
            {
                uart->rx.half_sent = true;
                size_t count = uart->rx.count;
                SR5E1_Unlock(key);
                SR5E1_UartRaise(uart, HAL_UART_EVENT_RX_HALF, count, 0U, 0U);
                key = SR5E1_Lock();
            }
            if (uart->rx.count == uart->rx.size)
            {
                SR5E1_Unlock(key);
                RxFullWindow(uart);
                return;
            }
        }
        isr = uart->regs->ISR;
        if ((isr & UART_ISR_IDLE) != 0U)
        {
            uart->regs->ICR = UART_ICR_IDLECF;
            if (uart->rx.rx_mode == HAL_UART_RX_UNTIL_IDLE && uart->rx.count != 0U)
            {
                size_t count = uart->rx.count;
                FinishRx(uart, HAL_UART_STATE_RX_IDLE, 0U, false);
                SR5E1_Unlock(key);
                SR5E1_UartRaise(uart, HAL_UART_EVENT_RX_IDLE, count, 0U, 0U);
                return;
            }
        }
    }

    if (uart->tx.active && uart->config.tx_transfer == HAL_UART_TRANSFER_INTERRUPT &&
        !uart->tx.wait_tc && (isr & UART_ISR_TXE_TXFNF) != 0U)
    {
        if (uart->tx.count < uart->tx.size)
        {
            uart->regs->TDR = ReadCharacter(uart, uart->tx.buffer, uart->tx.count++);
            if (uart->tx.count == uart->tx.size)
            {
                SR5E1_Unlock(key);
                TxFullWindow(uart);
                return;
            }
        }
    }
    if (uart->tx.active && uart->tx.wait_tc && (uart->regs->ISR & UART_ISR_TC) != 0U)
    {
        size_t count = uart->tx.count;
        FinishTx(uart, HAL_UART_STATE_COMPLETE, 0U, false);
        SR5E1_Unlock(key);
        SR5E1_UartRaise(uart, HAL_UART_EVENT_TX_COMPLETE, count, 0U, 0U);
        return;
    }

    uint32_t flags = SR5E1_UartFlags(uart->regs);
    uint32_t pending = uart->manual_interrupts & flags;
    if (pending != 0U)
    {
        SR5E1_Unlock(key);
        ManualIrq(uart, flags, errors);
        return;
    }
    SR5E1_Unlock(key);
}

void VectorDC(void)
{ SR5E1_UartIrq(); }
