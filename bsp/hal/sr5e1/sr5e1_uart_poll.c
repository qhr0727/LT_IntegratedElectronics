#include "sr5e1_uart.h"
#include "sr5e1_internal.h"

static bool Expired(uint32_t start, uint32_t timeout)
{ return (uint32_t)(SR5E1_NowUs() - start) >= timeout; }

static hal_status_t WaitFlag(hal_uart_t *uart, uint32_t flag, bool set,
                             uint32_t start, uint32_t timeout)
{
    do
    {
        bool current = (uart->regs->ISR & flag) != 0U;
        if (current == set) return HAL_STATUS_OK;
        if (timeout == 0U) return HAL_STATUS_WOULD_BLOCK;
        if (Expired(start, timeout)) return HAL_STATUS_TIMEOUT;
    } while (true);
}

hal_status_t hal_uart_send_sync(hal_uart_t *handle, const void *data, size_t size,
                                size_t *sent, uint32_t timeout_us)
{
    if (data == NULL || sent == NULL || size == 0U) return HAL_STATUS_INVALID_PARAM;
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL) return HAL_STATUS_INVALID_PARAM;
    if (uart->config.tx_transfer != HAL_UART_TRANSFER_POLLING) return HAL_STATUS_NOT_SUPPORTED;
    if (uart->tx.active || uart->manual_tx_dma ||
        (uart->manual_interrupts & (HAL_UART_FLAG_TX_READY | HAL_UART_FLAG_TX_COMPLETE)) != 0U)
        return HAL_STATUS_BUSY;
    if (timeout_us != 0U && !SR5E1_TimeReady()) return HAL_STATUS_NOT_READY;
    uint32_t start = timeout_us == 0U ? 0U : SR5E1_NowUs();
    *sent = 0U;
    uart->regs->CR1 |= UART_CR1_TE;
    size_t count = 0U;
    hal_status_t result = HAL_STATUS_OK;
    const uint8_t *bytes = (const uint8_t *)data;
    const uint16_t *words = (const uint16_t *)data;
    uint16_t mask = (uint16_t)((1U << (uint32_t)uart->config.data_bits) - 1U);
    while (count < size)
    {
        result = WaitFlag(uart, UART_ISR_TXE_TXFNF, true, start, timeout_us);
        if (result != HAL_STATUS_OK) break;
        uint16_t value = uart->config.data_bits == HAL_UART_DATA_BITS_9 ? words[count] : bytes[count];
        if ((value & (uint16_t)~mask) != 0U) { result = HAL_STATUS_INVALID_PARAM; break; }
        uart->regs->TDR = value;
        ++count;
        *sent = count;
    }
    if (result == HAL_STATUS_OK) result = WaitFlag(uart, UART_ISR_TC, true, start, timeout_us);
    *sent = count;
    return result;
}

hal_status_t hal_uart_receive_sync(hal_uart_t *handle, void *data, size_t size,
                                   hal_uart_rx_mode_t mode, size_t *received, uint32_t timeout_us)
{
    if (data == NULL || received == NULL || size == 0U ||
        (mode != HAL_UART_RX_EXACT && mode != HAL_UART_RX_UNTIL_IDLE)) return HAL_STATUS_INVALID_PARAM;
    hal_uart_t *uart = SR5E1_UartFind(handle);
    if (uart == NULL) return HAL_STATUS_INVALID_PARAM;
    if (uart->config.rx_transfer != HAL_UART_TRANSFER_POLLING) return HAL_STATUS_NOT_SUPPORTED;
    if (uart->rx.active || uart->manual_rx_dma ||
        (uart->manual_interrupts & (HAL_UART_FLAG_RX_READY | HAL_UART_FLAG_RX_IDLE | HAL_UART_FLAG_RX_ERROR)) != 0U)
        return HAL_STATUS_BUSY;
    if (timeout_us != 0U && !SR5E1_TimeReady()) return HAL_STATUS_NOT_READY;
    uint32_t start = timeout_us == 0U ? 0U : SR5E1_NowUs();
    *received = 0U;
    uart->regs->CR1 |= UART_CR1_RE;
    size_t count = 0U;
    uint8_t *bytes = (uint8_t *)data;
    uint16_t *words = (uint16_t *)data;
    uint16_t mask = (uint16_t)((1U << (uint32_t)uart->config.data_bits) - 1U);
    hal_status_t result = HAL_STATUS_OK;
    for (;;)
    {
        uint32_t isr = uart->regs->ISR;
        if (SR5E1_UartDecodeErrors(isr) != 0U)
        {
            uart->regs->ICR = UART_ICR_PECF | UART_ICR_FECF | UART_ICR_NECF | UART_ICR_ORECF;
            result = HAL_STATUS_ERROR;
            break;
        }
        if ((isr & UART_ISR_RXNE_RXFNE) != 0U)
        {
            uint16_t value = (uint16_t)(uart->regs->RDR & mask);
            if (uart->config.data_bits == HAL_UART_DATA_BITS_9) words[count] = value;
            else bytes[count] = (uint8_t)value;
            ++count;
            *received = count;
            if (count == size) break;
            continue;
        }
        if (mode == HAL_UART_RX_UNTIL_IDLE && count != 0U && (isr & UART_ISR_IDLE) != 0U)
        { uart->regs->ICR = UART_ICR_IDLECF; break; }
        if (timeout_us == 0U) { result = HAL_STATUS_WOULD_BLOCK; break; }
        if (Expired(start, timeout_us)) { result = HAL_STATUS_TIMEOUT; break; }
    }
    uart->regs->CR1 &= ~UART_CR1_RE;
    *received = count;
    return result;
}
