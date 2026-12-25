#include "sr5e1_uart.h"
#include "sr5e1_internal.h"

static bool TxManual(const hal_uart_t *uart)
{ return uart->config.tx_transfer == HAL_UART_TRANSFER_MANUAL; }
static bool RxManual(const hal_uart_t *uart)
{ return uart->config.rx_transfer == HAL_UART_TRANSFER_MANUAL; }

uint32_t SR5E1_UartDecodeErrors(uint32_t isr)
{
    uint32_t errors = 0U;
    if ((isr & UART_ISR_PE) != 0U) errors |= HAL_UART_ERR_PARITY;
    if ((isr & UART_ISR_FE) != 0U) errors |= HAL_UART_ERR_FRAMING;
    if ((isr & UART_ISR_NE) != 0U) errors |= HAL_UART_ERR_NOISE;
    if ((isr & UART_ISR_ORE) != 0U) errors |= HAL_UART_ERR_OVERRUN;
    return errors;
}

uint32_t SR5E1_UartFlags(volatile UART_TypeDef *regs)
{
    uint32_t flags = 0U;
    const uint32_t isr = regs->ISR;
    if ((isr & UART_ISR_TXE_TXFNF) != 0U) flags |= HAL_UART_FLAG_TX_READY;
    if ((isr & UART_ISR_TC) != 0U) flags |= HAL_UART_FLAG_TX_COMPLETE;
    if ((isr & UART_ISR_RXNE_RXFNE) != 0U) flags |= HAL_UART_FLAG_RX_READY;
    if ((isr & UART_ISR_IDLE) != 0U) flags |= HAL_UART_FLAG_RX_IDLE;
    if (SR5E1_UartDecodeErrors(isr) != 0U) flags |= HAL_UART_FLAG_RX_ERROR;
    return flags;
}

void SR5E1_UartApplyInterrupts(hal_uart_t *uart)
{
    uint32_t cr1 = uart->regs->CR1;
    cr1 &= ~(UART_CR1_TXEIE_TXFNFIE | UART_CR1_TCIE | UART_CR1_RXNEIE_RXFNEIE |
             UART_CR1_IDLEIE | UART_CR1_PEIE);
    uint32_t cr3 = uart->regs->CR3 & ~UART_CR3_EIE;
    bool rx_errors = false;
    if (uart->config.tx_transfer == HAL_UART_TRANSFER_INTERRUPT && uart->tx.active)
        cr1 |= uart->tx.wait_tc ? UART_CR1_TCIE : UART_CR1_TXEIE_TXFNFIE;
    if (uart->rx.active && uart->config.rx_transfer == HAL_UART_TRANSFER_INTERRUPT)
    { cr1 |= UART_CR1_RXNEIE_RXFNEIE | UART_CR1_IDLEIE | UART_CR1_PEIE; rx_errors = true; }
    else if (uart->rx.active && uart->config.rx_transfer == HAL_UART_TRANSFER_DMA)
    { cr1 |= UART_CR1_PEIE; rx_errors = true; }
    if ((uart->manual_interrupts & HAL_UART_FLAG_TX_READY) != 0U) cr1 |= UART_CR1_TXEIE_TXFNFIE;
    if ((uart->manual_interrupts & HAL_UART_FLAG_TX_COMPLETE) != 0U) cr1 |= UART_CR1_TCIE;
    if ((uart->manual_interrupts & HAL_UART_FLAG_RX_READY) != 0U) cr1 |= UART_CR1_RXNEIE_RXFNEIE;
    if ((uart->manual_interrupts & HAL_UART_FLAG_RX_IDLE) != 0U) cr1 |= UART_CR1_IDLEIE;
    if ((uart->manual_interrupts & HAL_UART_FLAG_RX_ERROR) != 0U)
    { cr1 |= UART_CR1_PEIE; cr3 |= UART_CR3_EIE; }
    if (rx_errors) cr3 |= UART_CR3_EIE;
    uart->regs->CR1 = cr1;
    uart->regs->CR3 = cr3;
    SR5E1_Barrier();
}

hal_status_t hal_uart_enable_tx(hal_uart_t *handle)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_SUPPORTED;
        if (TxManual(uart))
        { uart->manual_tx_enabled = true; uart->regs->CR1 |= UART_CR1_TE; result = HAL_STATUS_OK; }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_disable_tx(hal_uart_t *handle)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_SUPPORTED;
        if (TxManual(uart))
        {
            result = HAL_STATUS_BUSY;
            if (!uart->manual_tx_dma && (uart->manual_interrupts & (HAL_UART_FLAG_TX_READY | HAL_UART_FLAG_TX_COMPLETE)) == 0U &&
                (uart->regs->ISR & UART_ISR_TC) != 0U)
            { uart->regs->CR1 &= ~UART_CR1_TE; uart->manual_tx_enabled = false; result = HAL_STATUS_OK; }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_enable_rx(hal_uart_t *handle)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_SUPPORTED;
        if (RxManual(uart))
        { uart->manual_rx_enabled = true; uart->regs->CR1 |= UART_CR1_RE; result = HAL_STATUS_OK; }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_disable_rx(hal_uart_t *handle)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_SUPPORTED;
        if (RxManual(uart))
        {
            result = HAL_STATUS_BUSY;
            if (!uart->manual_rx_dma && (uart->manual_interrupts & (HAL_UART_FLAG_RX_READY | HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR)) == 0U &&
                !uart->rx.active && (uart->regs->ISR & UART_ISR_BUSY) == 0U)
            { uart->regs->CR1 &= ~UART_CR1_RE; uart->manual_rx_enabled = false; result = HAL_STATUS_OK; }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

static uint16_t DataMask(const hal_uart_t *uart)
{ return (uint16_t)((1U << (uint32_t)uart->config.data_bits) - 1U); }

hal_status_t hal_uart_write_data(hal_uart_t *handle, uint16_t data)
{
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_SUPPORTED;
        if (TxManual(uart))
        {
            result = HAL_STATUS_NOT_READY;
            if (uart->manual_tx_enabled)
            {
                result = HAL_STATUS_INVALID_PARAM;
                if ((data & (uint16_t)~DataMask(uart)) == 0U)
                {
                    result = HAL_STATUS_WOULD_BLOCK;
                    if ((uart->regs->ISR & UART_ISR_TXE_TXFNF) != 0U && !uart->manual_tx_dma)
                    { uart->regs->TDR = data; result = HAL_STATUS_OK; }
                }
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_read_data(hal_uart_t *handle, uint16_t *data)
{
    if (data == NULL) return HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        result = HAL_STATUS_NOT_SUPPORTED;
        if (RxManual(uart))
        {
            result = HAL_STATUS_NOT_READY;
            if (uart->manual_rx_enabled)
            {
                result = HAL_STATUS_WOULD_BLOCK;
                if ((uart->regs->ISR & UART_ISR_RXNE_RXFNE) != 0U && !uart->manual_rx_dma)
                { *data = (uint16_t)(uart->regs->RDR & DataMask(uart)); result = HAL_STATUS_OK; }
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_enable_interrupt(hal_uart_t *handle, uint32_t mask)
{
    const uint32_t allowed = HAL_UART_FLAG_TX_READY | HAL_UART_FLAG_TX_COMPLETE |
                             HAL_UART_FLAG_RX_READY | HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR;
    if (mask == 0U || (mask & ~allowed) != 0U) return HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        const uint32_t txmask = HAL_UART_FLAG_TX_READY | HAL_UART_FLAG_TX_COMPLETE;
        const uint32_t rxmask = HAL_UART_FLAG_RX_READY | HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR;
        result = HAL_STATUS_NOT_SUPPORTED;
        if (((mask & txmask) == 0U || TxManual(uart)) && ((mask & rxmask) == 0U || RxManual(uart)))
        {
            result = HAL_STATUS_NOT_READY;
            if (uart->callback != NULL)
            {
                result = HAL_STATUS_BUSY;
                if (((mask & txmask) == 0U || uart->manual_tx_enabled) &&
                    ((mask & rxmask) == 0U || uart->manual_rx_enabled) &&
                    ((mask & HAL_UART_FLAG_TX_READY) == 0U || !uart->manual_tx_dma) &&
                    ((mask & HAL_UART_FLAG_RX_READY) == 0U || !uart->manual_rx_dma))
                { uart->manual_interrupts |= mask; SR5E1_UartApplyInterrupts(uart); result = HAL_STATUS_OK; }
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_disable_interrupt(hal_uart_t *handle, uint32_t mask)
{
    const uint32_t allowed = HAL_UART_FLAG_TX_READY | HAL_UART_FLAG_TX_COMPLETE |
                             HAL_UART_FLAG_RX_READY | HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR;
    if (mask == 0U || (mask & ~allowed) != 0U) return HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        const uint32_t txmask = HAL_UART_FLAG_TX_READY | HAL_UART_FLAG_TX_COMPLETE;
        const uint32_t rxmask = HAL_UART_FLAG_RX_READY | HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR;
        result = HAL_STATUS_NOT_SUPPORTED;
        if (((mask & txmask) == 0U || TxManual(uart)) && ((mask & rxmask) == 0U || RxManual(uart)))
        { uart->manual_interrupts &= ~mask; SR5E1_UartApplyInterrupts(uart); result = HAL_STATUS_OK; }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_get_status_flags(const hal_uart_t *handle, uint32_t *flags)
{
    if (flags == NULL) return HAL_STATUS_INVALID_PARAM;
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL) return HAL_STATUS_INVALID_PARAM;
    if (!TxManual(uart) && !RxManual(uart)) return HAL_STATUS_NOT_SUPPORTED;
    *flags = SR5E1_UartFlags(uart->regs);
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_clear_status_flags(hal_uart_t *handle, uint32_t mask)
{
    if (mask == 0U || (mask & ~(HAL_UART_FLAG_TX_COMPLETE | HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR)) != 0U)
        return HAL_STATUS_NOT_SUPPORTED;
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        if (((mask & HAL_UART_FLAG_TX_COMPLETE) != 0U && !TxManual(uart)) ||
            ((mask & (HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR)) != 0U && !RxManual(uart)))
        { SR5E1_Unlock(key); return HAL_STATUS_NOT_SUPPORTED; }
        uint32_t icr = 0U;
        if ((mask & HAL_UART_FLAG_TX_COMPLETE) != 0U) icr |= UART_ICR_TCCF;
        if ((mask & HAL_UART_FLAG_RX_IDLE) != 0U) icr |= UART_ICR_IDLECF;
        if ((mask & HAL_UART_FLAG_RX_ERROR) != 0U)
            icr |= UART_ICR_PECF | UART_ICR_FECF | UART_ICR_NECF | UART_ICR_ORECF;
        uart->regs->ICR = icr;
        result = HAL_STATUS_OK;
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_get_dma_endpoint(const hal_uart_t *handle, hal_uart_direction_t direction,
                                       hal_dma_endpoint_t *endpoint)
{
    if (endpoint == NULL || (direction != HAL_UART_TX && direction != HAL_UART_RX))
        return HAL_STATUS_INVALID_PARAM;
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL) return HAL_STATUS_INVALID_PARAM;
    if ((direction == HAL_UART_TX && !TxManual(uart)) || (direction == HAL_UART_RX && !RxManual(uart)))
        return HAL_STATUS_NOT_SUPPORTED;
    *endpoint = (hal_dma_endpoint_t){
        .address = (uintptr_t)((direction == HAL_UART_TX) ? &uart->regs->TDR : &uart->regs->RDR),
        .request = (direction == HAL_UART_TX) ? 29U : 28U
    };
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_enable_dma_request(hal_uart_t *handle, hal_uart_direction_t direction)
{
    if (direction != HAL_UART_TX && direction != HAL_UART_RX) return HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        bool manual = direction == HAL_UART_TX ? TxManual(uart) : RxManual(uart);
        bool enabled = direction == HAL_UART_TX ? uart->manual_tx_enabled : uart->manual_rx_enabled;
        bool conflict = (uart->manual_interrupts & (direction == HAL_UART_TX ? HAL_UART_FLAG_TX_READY : HAL_UART_FLAG_RX_READY)) != 0U;
        result = HAL_STATUS_NOT_SUPPORTED;
        if (manual)
        {
            result = HAL_STATUS_NOT_READY;
            if (enabled)
            {
                result = HAL_STATUS_BUSY;
                if (!conflict)
                {
                    if (direction == HAL_UART_TX) { uart->manual_tx_dma = true; uart->regs->CR3 |= UART_CR3_DMAT; }
                    else { uart->manual_rx_dma = true; uart->regs->CR3 |= UART_CR3_DMAR; }
                    result = HAL_STATUS_OK;
                }
            }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_uart_disable_dma_request(hal_uart_t *handle, hal_uart_direction_t direction)
{
    if (direction != HAL_UART_TX && direction != HAL_UART_RX) return HAL_STATUS_INVALID_PARAM;
    uint32_t key = SR5E1_Lock();
    hal_uart_t *uart = SR5E1_UartFind(handle);
    hal_status_t result = HAL_STATUS_INVALID_PARAM;
    if (uart != NULL)
    {
        bool manual = direction == HAL_UART_TX ? TxManual(uart) : RxManual(uart);
        result = HAL_STATUS_NOT_SUPPORTED;
        if (manual)
        {
            if (direction == HAL_UART_TX) { uart->regs->CR3 &= ~UART_CR3_DMAT; uart->manual_tx_dma = false; }
            else { uart->regs->CR3 &= ~UART_CR3_DMAR; uart->manual_rx_dma = false; }
            SR5E1_Barrier();
            result = HAL_STATUS_OK;
        }
    }
    SR5E1_Unlock(key);
    return result;
}
