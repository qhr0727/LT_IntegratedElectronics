/**
 * @file hal_uart_manual.c
 * @brief 直接控制 LPUART 收发器、中断和 DMA 请求，仅允许访问手动方向。
 */
#include "s32k396_uart.h"

uint32_t Uart_Errors(uint32_t stat)
{
    uint32_t errors = 0U;
    if ((stat & LPUART_STAT_PF_MASK) != 0U) { errors |= HAL_UART_ERR_PARITY; }
    if ((stat & LPUART_STAT_FE_MASK) != 0U) { errors |= HAL_UART_ERR_FRAMING; }
    if ((stat & LPUART_STAT_NF_MASK) != 0U) { errors |= HAL_UART_ERR_NOISE; }
    if ((stat & LPUART_STAT_OR_MASK) != 0U) { errors |= HAL_UART_ERR_OVERRUN; }
    return errors;
}

uint32_t Uart_Flags(uint32_t stat)
{
    uint32_t flags = 0U;
    if ((stat & LPUART_STAT_TDRE_MASK) != 0U) { flags |= HAL_UART_FLAG_TX_READY; }
    if ((stat & LPUART_STAT_TC_MASK) != 0U)   { flags |= HAL_UART_FLAG_TX_COMPLETE; }
    if ((stat & LPUART_STAT_RDRF_MASK) != 0U) { flags |= HAL_UART_FLAG_RX_READY; }
    if ((stat & LPUART_STAT_IDLE_MASK) != 0U) { flags |= HAL_UART_FLAG_RX_IDLE; }
    if ((stat & UART_RX_ERRORS) != 0U)        { flags |= HAL_UART_FLAG_RX_ERROR; }
    return flags;
}

/** @brief STAT 包含写 1 清零的状态位。只回写控制位和明确要求清除的标志，保留 RXINV。 */
void Uart_Ack(hal_uart_t *u, uint32_t flags)
{
    const uint32_t control = LPUART_STAT_LBKFE_MASK | LPUART_STAT_AME_MASK |
        LPUART_STAT_LBKDE_MASK | LPUART_STAT_BRK13_MASK | LPUART_STAT_RWUID_MASK |
        LPUART_STAT_RXINV_MASK | LPUART_STAT_MSBF_MASK;
    u->base->STAT = (u->base->STAT & control) | (flags & (UART_RX_ERRORS | LPUART_STAT_IDLE_MASK));
    S32_Barrier();
}

static hal_status_t Manual(const hal_uart_t *u, hal_uart_direction_t dir)
{
    if (!Uart_Valid(u) || ((dir != HAL_UART_TX) && (dir != HAL_UART_RX)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const hal_uart_transfer_t mode = (dir == HAL_UART_TX) ? u->config.tx_transfer : u->config.rx_transfer;
    return (mode == HAL_UART_TRANSFER_MANUAL) ? HAL_STATUS_OK : HAL_STATUS_NOT_SUPPORTED;
}

static uint32_t Allowed(const hal_uart_t *u)
{
    return ((u->config.tx_transfer == HAL_UART_TRANSFER_MANUAL) ? TX_FLAGS : 0U) |
           ((u->config.rx_transfer == HAL_UART_TRANSFER_MANUAL) ? RX_FLAGS : 0U);
}

static hal_status_t SetDirection(hal_uart_t *u, hal_uart_direction_t dir, bool enable)
{
    hal_status_t result = Manual(u, dir);
    if (result != HAL_STATUS_OK)
    {
        return result;
    }
    const bool tx = dir == HAL_UART_TX;
    const uint32_t mask = tx ? LPUART_CTRL_TE_MASK : LPUART_CTRL_RE_MASK;
    const uint32_t request = tx ? LPUART_BAUD_TDMAE_MASK : LPUART_BAUD_RDMAE_MASK;
    const uint32_t key = S32_Lock();
    if (enable)
    {
        u->base->CTRL |= mask;
    }
    else if (((u->manualMask & (tx ? TX_FLAGS : RX_FLAGS)) != 0U) ||
             ((u->base->BAUD & request) != 0U) ||
             (tx && ((u->base->CTRL & mask) != 0U) && ((u->base->STAT & LPUART_STAT_TC_MASK) == 0U)))
    {
        result = HAL_STATUS_BUSY;
    }
    else
    {
        u->base->CTRL &= ~mask;
        S32_Barrier();
        if ((u->base->CTRL & mask) != 0U)
        {
            /* 最后一字符尚未收完时 RE 仍读作 1。由任务稍后重试，不能在关中断时等待。 */
            result = HAL_STATUS_BUSY;
        }
        else if (!tx)
        {
            /* 禁止接收后刷新，避免上一轮的残留字节进入新会话。 */
            u->base->FIFO = LPUART_FIFO_RXFLUSH_MASK;
            Uart_Ack(u, UART_RX_ERRORS | LPUART_STAT_IDLE_MASK);
        }
    }
    S32_Barrier();
    S32_Unlock(key);
    return result;
}

hal_status_t hal_uart_enable_tx(hal_uart_t *u)  { return SetDirection(u, HAL_UART_TX, true); }
hal_status_t hal_uart_disable_tx(hal_uart_t *u) { return SetDirection(u, HAL_UART_TX, false); }
hal_status_t hal_uart_enable_rx(hal_uart_t *u)  { return SetDirection(u, HAL_UART_RX, true); }
hal_status_t hal_uart_disable_rx(hal_uart_t *u) { return SetDirection(u, HAL_UART_RX, false); }

hal_status_t hal_uart_write_data(hal_uart_t *u, uint16_t data)
{
    hal_status_t result = Manual(u, HAL_UART_TX);
    if (result != HAL_STATUS_OK)
    {
        return result;
    }
    const uint32_t key = S32_Lock();
    if (data >= (1U << u->config.data_bits))
    {
        result = HAL_STATUS_INVALID_PARAM;
    }
    else if ((u->base->CTRL & LPUART_CTRL_TE_MASK) == 0U)
    {
        result = HAL_STATUS_NOT_READY;
    }
    else if ((u->base->BAUD & LPUART_BAUD_TDMAE_MASK) != 0U)
    {
        result = HAL_STATUS_BUSY;
    }
    else if ((u->base->STAT & LPUART_STAT_TDRE_MASK) == 0U)
    {
        result = HAL_STATUS_WOULD_BLOCK;
    }
    else
    {
        u->base->DATA = data;
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_uart_read_data(hal_uart_t *u, uint16_t *data)
{
    hal_status_t result = Manual(u, HAL_UART_RX);
    if (data == NULL)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (result != HAL_STATUS_OK)
    {
        return result;
    }
    const uint32_t key = S32_Lock();
    if ((u->base->CTRL & LPUART_CTRL_RE_MASK) == 0U)
    {
        result = HAL_STATUS_NOT_READY;
    }
    else if ((u->base->BAUD & LPUART_BAUD_RDMAE_MASK) != 0U)
    {
        result = HAL_STATUS_BUSY;
    }
    else if ((u->base->STAT & LPUART_STAT_RDRF_MASK) == 0U)
    {
        result = HAL_STATUS_WOULD_BLOCK;
    }
    else
    {
        *data = (uint16_t)(u->base->DATA & ((1U << u->config.data_bits) - 1U));
    }
    S32_Unlock(key);
    return result;
}

/** @brief 只改指定中断，保持同一实例另一方向的托管收发状态。 */
static hal_status_t Interrupts(hal_uart_t *u, uint32_t mask, bool enable)
{
    if (!Uart_Valid(u) || (mask == 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((mask & ~Allowed(u)) != 0U)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    uint32_t bits = 0U;
    if ((mask & HAL_UART_FLAG_RX_ERROR) != 0U)    { bits |= UART_ERROR_IRQ; }
    if ((mask & HAL_UART_FLAG_RX_IDLE) != 0U)     { bits |= LPUART_CTRL_ILIE_MASK; }
    if ((mask & HAL_UART_FLAG_RX_READY) != 0U)    { bits |= LPUART_CTRL_RIE_MASK; }
    if ((mask & HAL_UART_FLAG_TX_READY) != 0U)    { bits |= LPUART_CTRL_TIE_MASK; }
    if ((mask & HAL_UART_FLAG_TX_COMPLETE) != 0U) { bits |= LPUART_CTRL_TCIE_MASK; }
    const uint32_t key = S32_Lock();
    const uint32_t baud = u->base->BAUD;
    hal_status_t result = HAL_STATUS_OK;
    if (!enable)
    {
        u->base->CTRL &= ~bits;
        u->manualMask &= ~mask;
    }
    else if (u->callback == NULL)
    {
        result = HAL_STATUS_NOT_READY;
    }
    else if ((((mask & HAL_UART_FLAG_RX_READY) != 0U) && ((baud & LPUART_BAUD_RDMAE_MASK) != 0U)) ||
             (((mask & HAL_UART_FLAG_TX_READY) != 0U) && ((baud & LPUART_BAUD_TDMAE_MASK) != 0U)))
    {
        result = HAL_STATUS_BUSY;
    }
    else
    {
        u->manualMask |= mask;
        u->base->CTRL |= bits;
    }
    S32_Barrier();
    S32_Unlock(key);
    return result;
}

hal_status_t hal_uart_enable_interrupt(hal_uart_t *u, uint32_t mask)
{
    return Interrupts(u, mask, true);
}

hal_status_t hal_uart_disable_interrupt(hal_uart_t *u, uint32_t mask)
{
    return Interrupts(u, mask, false);
}

hal_status_t hal_uart_get_status_flags(const hal_uart_t *u, uint32_t *flags)
{
    if (!Uart_Valid(u) || (flags == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (Allowed(u) == 0U)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    *flags = Uart_Flags(u->base->STAT) & Allowed(u);
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_clear_status_flags(hal_uart_t *u, uint32_t mask)
{
    if (!Uart_Valid(u) || (mask == 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t allowed = Allowed(u) & (HAL_UART_FLAG_RX_ERROR | HAL_UART_FLAG_RX_IDLE);
    if ((mask & ~allowed) != 0U)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    const uint32_t flags = ((mask & HAL_UART_FLAG_RX_ERROR) ? UART_RX_ERRORS : 0U) |
                           ((mask & HAL_UART_FLAG_RX_IDLE) ? LPUART_STAT_IDLE_MASK : 0U);
    Uart_Ack(u, flags);
    return HAL_STATUS_OK;
}

static hal_status_t DmaRequest(hal_uart_t *u, hal_uart_direction_t dir, bool enable)
{
    hal_status_t result = Manual(u, dir);
    if (result != HAL_STATUS_OK)
    {
        return result;
    }
    const bool tx = dir == HAL_UART_TX;
    const uint32_t bit = tx ? LPUART_BAUD_TDMAE_MASK : LPUART_BAUD_RDMAE_MASK;
    const uint32_t key = S32_Lock();
    if (!enable)
    {
        u->base->BAUD &= ~bit;
    }
    else if ((u->base->CTRL & (tx ? LPUART_CTRL_TE_MASK : LPUART_CTRL_RE_MASK)) == 0U)
    {
        result = HAL_STATUS_NOT_READY;
    }
    else if ((u->manualMask & (tx ? HAL_UART_FLAG_TX_READY : HAL_UART_FLAG_RX_READY)) != 0U)
    {
        result = HAL_STATUS_BUSY;
    }
    else
    {
        u->base->BAUD |= bit;
    }
    S32_Barrier();
    S32_Unlock(key);
    return result;
}

hal_status_t hal_uart_enable_dma_request(hal_uart_t *u, hal_uart_direction_t dir)
{
    return DmaRequest(u, dir, true);
}

hal_status_t hal_uart_disable_dma_request(hal_uart_t *u, hal_uart_direction_t dir)
{
    return DmaRequest(u, dir, false);
}
