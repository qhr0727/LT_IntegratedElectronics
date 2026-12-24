/**
 * @file hal_uart_poll.c
 * @brief 轮询收发。整次调用共用一个微秒预算，不依赖 SysTick 和调度器。
 */
#include "s32k396_uart.h"

typedef struct
{
    uint32_t previous, left, stalled;
} PollBudget;

/** @brief 利用无符号差处理 STM0 回绕。计数器被关停时也不允许永久忙等。 */
static hal_status_t Wait(PollBudget *budget)
{
    if (budget->left == 0U)
    {
        return HAL_STATUS_WOULD_BLOCK;
    }
    const uint32_t now = S32_NowUs();
    const uint32_t elapsed = now - budget->previous;
    if (elapsed >= budget->left)
    {
        return HAL_STATUS_TIMEOUT;
    }
    budget->left -= elapsed;
    budget->previous = now;
    budget->stalled = (elapsed == 0U) ? (budget->stalled + 1U) : 0U;
    return (budget->stalled >= 4096U) ? HAL_STATUS_ERROR : HAL_STATUS_OK;
}

static hal_status_t Begin(hal_uart_t *u, bool tx, size_t size, uint32_t us, PollBudget *budget)
{
    if (!Uart_Valid(u) || (size == 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((tx ? u->config.tx_transfer : u->config.rx_transfer) != HAL_UART_TRANSFER_POLLING)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    if ((us != 0U) && !S32_TimeReady())
    {
        return HAL_STATUS_NOT_READY;
    }
    *budget = (PollBudget){ .previous = (us == 0U) ? 0U : S32_NowUs(), .left = us };
    UartTransfer *t = tx ? &u->tx : &u->rx;
    const uint32_t key = S32_Lock();
    if (t->status.state == HAL_UART_STATE_BUSY)
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    *t = (UartTransfer){ .status.state = HAL_UART_STATE_BUSY, .size = size };
    if (!tx)
    {
        Uart_Ack(u, UART_RX_ERRORS | LPUART_STAT_IDLE_MASK);
    }
    u->base->CTRL |= tx ? LPUART_CTRL_TE_MASK : LPUART_CTRL_RE_MASK;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

static void End(UartTransfer *t, hal_status_t result, size_t *count)
{
    const uint32_t key = S32_Lock();
    if (result == HAL_STATUS_ERROR)
    {
        if (t->status.errors == 0U)
        {
            t->status.errors = HAL_UART_ERR_TRANSFER;
        }
        t->status.state = HAL_UART_STATE_ERROR;
    }
    else if (result != HAL_STATUS_OK)
    {
        t->status.state = HAL_UART_STATE_TIMEOUT;
    }
    else if (t->status.state != HAL_UART_STATE_RX_IDLE)
    {
        t->status.state = HAL_UART_STATE_COMPLETE;
    }
    *count = t->status.count;
    S32_Unlock(key);
}

hal_status_t hal_uart_send_sync(hal_uart_t *u, const void *data, size_t size, size_t *sent, uint32_t us)
{
    if ((data == NULL) || (sent == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    PollBudget budget;
    hal_status_t result = Begin(u, true, size, us, &budget);
    if (result != HAL_STATUS_OK)
    {
        return result;
    }
    const uint8_t *bytes = data;
    while (result == HAL_STATUS_OK)
    {
        const uint32_t stat = u->base->STAT;
        if (u->tx.status.count < size)
        {
            if ((stat & LPUART_STAT_TDRE_MASK) != 0U)
            {
                u->base->DATA = bytes[u->tx.status.count++];
            }
        }
        else if ((stat & LPUART_STAT_TC_MASK) != 0U)
        {
            break;
        }
        result = Wait(&budget);
    }
    End(&u->tx, result, sent);
    return result;
}

hal_status_t hal_uart_receive_sync(hal_uart_t *u, void *data, size_t size, hal_uart_rx_mode_t mode,
                                   size_t *received, uint32_t us)
{
    if ((data == NULL) || (received == NULL) ||
        ((mode != HAL_UART_RX_EXACT) && (mode != HAL_UART_RX_UNTIL_IDLE)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    PollBudget budget;
    hal_status_t result = Begin(u, false, size, us, &budget);
    if (result != HAL_STATUS_OK)
    {
        return result;
    }
    uint8_t *bytes = data;
    while (result == HAL_STATUS_OK)
    {
        const uint32_t stat = u->base->STAT;
        if ((stat & UART_RX_ERRORS) != 0U)
        {
            u->rx.status.errors = Uart_Errors(stat);
            Uart_Ack(u, stat & UART_RX_ERRORS);
            u->base->FIFO = LPUART_FIFO_RXFLUSH_MASK;
            result = HAL_STATUS_ERROR;
            break;
        }
        if ((stat & LPUART_STAT_RDRF_MASK) != 0U)
        {
            bytes[u->rx.status.count++] = (uint8_t)(u->base->DATA & ((1U << u->config.data_bits) - 1U));
            if (u->rx.status.count == size)
            {
                break;
            }
        }
        if ((stat & LPUART_STAT_IDLE_MASK) != 0U)
        {
            Uart_Ack(u, LPUART_STAT_IDLE_MASK);
            if ((mode == HAL_UART_RX_UNTIL_IDLE) && (u->rx.status.count != 0U))
            {
                u->rx.status.state = HAL_UART_STATE_RX_IDLE;
                break;
            }
        }
        result = Wait(&budget);
    }
    const uint32_t key = S32_Lock();
    u->base->CTRL &= ~LPUART_CTRL_RE_MASK;
    S32_Unlock(key);
    End(&u->rx, result, received);
    return result;
}
