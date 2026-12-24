/**
 * @file hal_uart_transfer.c
 * @brief LPUART 托管收发、进度查询及中断派发。只有终止事件或成功中止才归还活动缓冲区。
 * @note 循环 DMA 接收由手动 RX 和独立 DMA 完成。托管接收支持轮询和中断。
 */
#include "s32k396_uart.h"
#include "S32K39_NVIC.h"

static bool Active(const UartTransfer *t)
{
    return t->status.state == HAL_UART_STATE_BUSY;
}

static bool RxMode(hal_uart_rx_mode_t mode)
{
    return (mode == HAL_UART_RX_EXACT) || (mode == HAL_UART_RX_UNTIL_IDLE);
}

/** @brief 终止回调可以立即重新提交，返回后不得再覆盖新请求的状态。 */
static void Notify(hal_uart_t *u, hal_uart_event_t event, size_t count, uint32_t errors, uint32_t flags)
{
    const hal_uart_event_info_t info = { .event = event, .count = count, .errors = errors, .flags = flags };
    u->inCallback = true;
    u->callback(u, &info, u->context);
    u->inCallback = false;
}

/** @brief 只在 DMA 运行时读取硬件剩余量。完成搬运后仍需等待 TC 才能报告线路完成。 */
static hal_uart_status_t Snapshot(const hal_uart_t *u, bool tx)
{
    hal_uart_status_t status = tx ? u->tx.status : u->rx.status;
    if (tx && u->dmaOwnsTx)
    {
        size_t remaining;
        if ((hal_dma_get_remaining(u->dmaTx, &remaining) == HAL_STATUS_OK) && (remaining <= u->tx.size))
        {
            status.count = u->tx.size - remaining;
        }
    }
    return status;
}

static hal_status_t Progress(const hal_uart_t *u, bool tx, hal_uart_status_t *out, size_t *remaining)
{
    if (!Uart_Valid(u) || ((out == NULL) && (remaining == NULL)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((tx ? u->config.tx_transfer : u->config.rx_transfer) == HAL_UART_TRANSFER_MANUAL)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    const uint32_t key = S32_Lock();
    const hal_uart_status_t status = Snapshot(u, tx);
    hal_status_t result = HAL_STATUS_OK;
    if (out != NULL)
    {
        *out = status;
    }
    else if (status.state == HAL_UART_STATE_BUSY)
    {
        *remaining = (tx ? u->tx.size : u->rx.size) - status.count;
    }
    else
    {
        result = HAL_STATUS_NOT_READY;
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_uart_get_tx_status(const hal_uart_t *u, hal_uart_status_t *out)
{
    return Progress(u, true, out, NULL);
}

hal_status_t hal_uart_get_rx_status(const hal_uart_t *u, hal_uart_status_t *out)
{
    return Progress(u, false, out, NULL);
}

hal_status_t hal_uart_get_tx_remaining(const hal_uart_t *u, size_t *remaining)
{
    return Progress(u, true, NULL, remaining);
}

hal_status_t hal_uart_get_rx_remaining(const hal_uart_t *u, size_t *remaining)
{
    return Progress(u, false, NULL, remaining);
}

static hal_status_t StartDma(hal_uart_t *u, const void *data, size_t size)
{
    const hal_dma_transfer_t transfer = { .src = data, .dst = NULL, .count = size };
    hal_dma_status_t status;
    hal_status_t result = hal_dma_get_status(u->dmaTx, &status);
    if ((result == HAL_STATUS_OK) && (status.state == HAL_DMA_STATE_ERROR))
    {
        result = hal_dma_config_channel(u->dmaTx, &u->dmaConfig);
    }
    if (result == HAL_STATUS_OK)
    {
        result = hal_dma_start(u->dmaTx, &transfer);
    }
    return result;
}

hal_status_t hal_uart_send_async(hal_uart_t *u, const void *data, size_t size)
{
    if (!Uart_Valid(u) || (data == NULL) || (size == 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((u->config.tx_transfer != HAL_UART_TRANSFER_INTERRUPT) && (u->dmaTx == NULL))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    const uint32_t key = S32_Lock();
    hal_status_t result = HAL_STATUS_OK;
    if (u->callback == NULL)
    {
        result = HAL_STATUS_NOT_READY;
    }
    else if (Active(&u->tx))
    {
        result = HAL_STATUS_BUSY;
    }
    else
    {
        if (u->dmaTx != NULL)
        {
            result = StartDma(u, data, size);
        }
        if (result == HAL_STATUS_OK)
        {
            u->tx = (UartTransfer){ .status.state = HAL_UART_STATE_BUSY, .src = data, .size = size };
            u->dmaOwnsTx = u->dmaTx != NULL;
            u->dmaFault = false;
            u->base->CTRL |= LPUART_CTRL_TE_MASK;
            if (u->dmaTx != NULL)
            {
                u->base->BAUD |= LPUART_BAUD_TDMAE_MASK;
            }
            else
            {
                u->base->CTRL |= LPUART_CTRL_TIE_MASK;
            }
            S32_Barrier();
        }
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_uart_receive_async(hal_uart_t *u, void *data, size_t size, hal_uart_rx_mode_t mode)
{
    if (!Uart_Valid(u) || (data == NULL) || (size == 0U) || !RxMode(mode))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (u->config.rx_transfer != HAL_UART_TRANSFER_INTERRUPT)
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    const uint32_t key = S32_Lock();
    hal_status_t result = HAL_STATUS_OK;
    if (u->callback == NULL)
    {
        result = HAL_STATUS_NOT_READY;
    }
    else if (Active(&u->rx))
    {
        result = HAL_STATUS_BUSY;
    }
    else
    {
        u->rx = (UartTransfer){ .status.state = HAL_UART_STATE_BUSY, .dst = data, .size = size, .mode = mode };
        Uart_Ack(u, LPUART_STAT_IDLE_MASK | UART_RX_ERRORS);
        u->base->CTRL |= LPUART_CTRL_RE_MASK | LPUART_CTRL_RIE_MASK | UART_ERROR_IRQ |
                         ((mode == HAL_UART_RX_UNTIL_IDLE) ? LPUART_CTRL_ILIE_MASK : 0U);
    }
    S32_Unlock(key);
    return result;
}

/** @brief 请求 UART 中断派发错误，避免在 DMA 回调或任务中调用外部终止回调。 */
static void PendTxError(hal_uart_t *u)
{
    const uint32_t irq = (uint32_t)LPUART0_IRQn + u->index;
    u->base->BAUD &= ~LPUART_BAUD_TDMAE_MASK;
    u->dmaFault = true;
    u->tx.status.errors = HAL_UART_ERR_TRANSFER;
    S32_NVIC->ISPR[irq / 32U] = 1UL << (irq % 32U);
    S32_Barrier();
}

/** @brief 消费一次 DMA 硬件终态。调用方持锁，只有停稳才能解除 DMA 对源地址的占用。 */
static void CheckTxDma(hal_uart_t *u)
{
    size_t remaining = u->tx.size;
    const hal_dma_status_t status = S32_DmaTxResult(u->dmaTx, &remaining);
    if (status.state == HAL_DMA_STATE_COMPLETE)
    {
        u->dmaOwnsTx = false;
        u->base->BAUD &= ~LPUART_BAUD_TDMAE_MASK;
        u->tx.status.count = u->tx.size;
        u->base->CTRL |= LPUART_CTRL_TCIE_MASK;
    }
    else if (status.errors != 0U)
    {
        if (status.state == HAL_DMA_STATE_ERROR)
        {
            u->dmaOwnsTx = false;
            if (remaining <= u->tx.size)
            {
                u->tx.status.count = u->tx.size - remaining;
            }
        }
        if (!u->dmaFault)
        {
            PendTxError(u);
        }
    }
    S32_Barrier();
}

/** @brief 异步发送已由 TC 确认结束，只关闭本方向中断。 */
static void CompleteTx(hal_uart_t *u)
{
    u->base->CTRL &= ~UART_TX_IRQ;
    u->tx.src = NULL;
    u->tx.status.state = HAL_UART_STATE_COMPLETE;
    S32_Barrier();
}

hal_status_t hal_uart_finish_tx(hal_uart_t *u)
{
    if (!Uart_Valid(u))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t key = S32_Lock();
    hal_status_t result = HAL_STATUS_NOT_READY;
    if (Active(&u->tx) && (u->config.tx_transfer != HAL_UART_TRANSFER_POLLING))
    {
        if (u->dmaOwnsTx)
        {
            CheckTxDma(u);
        }
        if (u->dmaFault)
        {
            result = HAL_STATUS_ERROR;
        }
        else if (u->dmaOwnsTx || (u->tx.status.count != u->tx.size) ||
                 ((u->base->STAT & LPUART_STAT_TC_MASK) == 0U))
        {
            /* 空闲线路也可能置 TC。必须先确认本段最后一个字符已经交给硬件。 */
            result = HAL_STATUS_BUSY;
        }
        else
        {
            CompleteTx(u);
            result = HAL_STATUS_OK;
        }
    }
    S32_Unlock(key);
    return result;
}

/** @brief 停止 DMA 前先关闭 UART 请求。通道仍可能写入时保留活动状态，禁止复用。 */
hal_status_t hal_uart_abort_tx(hal_uart_t *u, size_t *sent)
{
    if (!Uart_Valid(u))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t key = S32_Lock();
    if (!Active(&u->tx) || (u->config.tx_transfer == HAL_UART_TRANSFER_POLLING))
    {
        S32_Unlock(key);
        return HAL_STATUS_NOT_READY;
    }
    if (u->dmaOwnsTx)
    {
        /* eDMA 停止与最后一次写入有竞争，停机接口不承诺精确的最终计数。 */
        if (sent != NULL)
        {
            S32_Unlock(key);
            return HAL_STATUS_NOT_SUPPORTED;
        }
        u->base->BAUD &= ~LPUART_BAUD_TDMAE_MASK;
        S32_Barrier();
        size_t left;
        if ((hal_dma_get_remaining(u->dmaTx, &left) == HAL_STATUS_OK) && (left <= u->tx.size))
        {
            u->tx.status.count = u->tx.size - left;
        }
        if (hal_dma_stop(u->dmaTx) != HAL_STATUS_OK)
        {
            /* 外设请求保持关闭。DMA 停稳前不允许释放发送块，下次中止继续检查。 */
            S32_Unlock(key);
            return HAL_STATUS_BUSY;
        }
        u->dmaOwnsTx = false;
    }
    if ((sent != NULL) && u->dmaFault)
    {
        S32_Unlock(key);
        return HAL_STATUS_NOT_SUPPORTED;
    }
    u->base->CTRL &= ~UART_TX_IRQ;
    u->tx.status.state = HAL_UART_STATE_ABORTED;
    u->tx.src = NULL;
    u->dmaFault = false;
    if (sent != NULL)
    {
        *sent = u->tx.status.count;
    }
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_abort_rx(hal_uart_t *u, size_t *received)
{
    if (!Uart_Valid(u))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t key = S32_Lock();
    if (!Active(&u->rx) || (u->config.rx_transfer != HAL_UART_TRANSFER_INTERRUPT))
    {
        S32_Unlock(key);
        return HAL_STATUS_NOT_READY;
    }
    u->base->CTRL &= ~(UART_RX_IRQ | LPUART_CTRL_RE_MASK);
    S32_Barrier();
    if ((u->base->CTRL & LPUART_CTRL_RE_MASK) != 0U)
    {
        S32_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    u->base->FIFO = LPUART_FIFO_RXFLUSH_MASK;
    u->rx.status.state = HAL_UART_STATE_ABORTED;
    u->rx.dst = NULL;
    if (received != NULL)
    {
        *received = u->rx.status.count;
    }
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

static hal_status_t Extend(UartTransfer *t, const void *src, void *dst, size_t size)
{
    if ((size == 0U) || ((src == NULL) && (dst == NULL)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (!t->chaining)
    {
        return HAL_STATUS_NOT_READY;
    }
    if (t->extended)
    {
        return HAL_STATUS_BUSY;
    }
    t->src = src;
    t->dst = dst;
    t->size = size;
    t->status.count = 0U;
    t->extended = true;
    return HAL_STATUS_OK;
}

hal_status_t hal_uart_set_tx_buffer(hal_uart_t *u, const void *data, size_t size)
{
    return Uart_Valid(u) ? Extend(&u->tx, data, NULL, size) : HAL_STATUS_INVALID_PARAM;
}

hal_status_t hal_uart_set_rx_buffer(hal_uart_t *u, void *data, size_t size)
{
    return Uart_Valid(u) ? Extend(&u->rx, NULL, data, size) : HAL_STATUS_INVALID_PARAM;
}

/** @brief DMA ISR 不直接调用上层，确保 UART 终止回调重新提交时 DMA 已退出回调。 */
void Uart_TxDma(hal_dma_t *dma, hal_dma_event_t event, uint32_t errors, void *context)
{
    hal_uart_t *u = context;
    const uint32_t key = S32_Lock();
    if ((u->dmaTx == dma) && Active(&u->tx) && u->dmaOwnsTx && (event != HAL_DMA_EVENT_HALF))
    {
        if (event == HAL_DMA_EVENT_ERROR_PENDING)
        {
            /* 当前搬运仍在访问源地址，保留 dmaOwnsTx，不能触发释放报文块的终止事件。 */
            PendTxError(u);
        }
        else
        {
            /* 普通完成和错误回调进入前 DMA 已经停稳，直接读取保存的终态。 */
            CheckTxDma(u);
        }
    }
    S32_Unlock(key);
    (void)errors;
}

static bool Chain(hal_uart_t *u, UartTransfer *t, hal_uart_event_t event)
{
    t->extended = false;
    t->chaining = true;
    Notify(u, event, t->status.count, 0U, 0U);
    t->chaining = false;
    return t->extended;
}

static void TxIrq(hal_uart_t *u)
{
    UartTransfer *t = &u->tx;
    const uint32_t ctrl = u->base->CTRL;
    const uint32_t stat = u->base->STAT;
    if (u->dmaFault)
    {
        if (u->dmaOwnsTx)
        {
            const uint32_t key = S32_Lock();
            CheckTxDma(u);
            S32_Unlock(key);
            if (u->dmaOwnsTx)
            {
                /* 在途访问尚未结束，不反复触发中断。等待任务超时复核或重试中止。 */
                return;
            }
        }
        u->dmaFault = false;
        t->src = NULL;
        t->status.state = HAL_UART_STATE_ERROR;
        t->status.errors = HAL_UART_ERR_TRANSFER;
        Notify(u, HAL_UART_EVENT_TX_ERROR, t->status.count, t->status.errors, 0U);
    }
    else if (((ctrl & LPUART_CTRL_TIE_MASK) != 0U) && ((stat & LPUART_STAT_TDRE_MASK) != 0U))
    {
        u->base->DATA = t->src[t->status.count++];
        if ((t->status.count == t->size) && !Chain(u, t, HAL_UART_EVENT_TX_EMPTY))
        {
            /* 不复用写 DATA 之前采样的 TC。最后一位发完后由下一次中断通知。 */
            u->base->CTRL = (u->base->CTRL & ~LPUART_CTRL_TIE_MASK) | LPUART_CTRL_TCIE_MASK;
        }
    }
    else if (((ctrl & LPUART_CTRL_TCIE_MASK) != 0U) && ((stat & LPUART_STAT_TC_MASK) != 0U))
    {
        CompleteTx(u);
        Notify(u, HAL_UART_EVENT_TX_COMPLETE, t->status.count, 0U, 0U);
    }
}

static void EndRx(hal_uart_t *u, hal_uart_state_t state, hal_uart_event_t event, uint32_t errors)
{
    u->base->CTRL &= ~(UART_RX_IRQ | LPUART_CTRL_RE_MASK);
    u->rx.dst = NULL;
    u->rx.status.state = state;
    u->rx.status.errors = errors;
    Notify(u, event, u->rx.status.count, errors, 0U);
}

static void RxIrq(hal_uart_t *u)
{
    UartTransfer *t = &u->rx;
    const uint32_t stat = u->base->STAT;
    const bool idle = (stat & LPUART_STAT_IDLE_MASK) != 0U;
    if ((stat & UART_RX_ERRORS) != 0U)
    {
        Uart_Ack(u, stat & UART_RX_ERRORS);
        u->base->FIFO = LPUART_FIFO_RXFLUSH_MASK;
        EndRx(u, HAL_UART_STATE_ERROR, HAL_UART_EVENT_RX_ERROR, Uart_Errors(stat));
        return;
    }
    if (idle)
    {
        Uart_Ack(u, LPUART_STAT_IDLE_MASK);
    }
    if ((stat & LPUART_STAT_RDRF_MASK) != 0U)
    {
        t->dst[t->status.count++] = (uint8_t)(u->base->DATA & ((1U << u->config.data_bits) - 1U));
        if ((t->size >= 2U) && (t->status.count == (t->size / 2U + t->size % 2U)))
        {
            Notify(u, HAL_UART_EVENT_RX_HALF, t->status.count, 0U, 0U);
        }
        if (t->status.count == t->size)
        {
            if (!Chain(u, t, HAL_UART_EVENT_RX_FULL))
            {
                EndRx(u, HAL_UART_STATE_COMPLETE, HAL_UART_EVENT_RX_COMPLETE, 0U);
            }
            return;
        }
    }
    if (idle && (t->mode == HAL_UART_RX_UNTIL_IDLE) && (t->status.count != 0U))
    {
        EndRx(u, HAL_UART_STATE_RX_IDLE, HAL_UART_EVENT_RX_IDLE, 0U);
    }
}

void Uart_Irq(hal_uart_t *u)
{
    if ((u->base == NULL) || (u->callback == NULL))
    {
        return;
    }
    const uint32_t stat = u->base->STAT;
    const uint32_t flags = Uart_Flags(stat) & u->manualMask;
    if (flags != 0U)
    {
        Notify(u, HAL_UART_EVENT_IRQ, 0U, (flags & HAL_UART_FLAG_RX_ERROR) ? Uart_Errors(stat) : 0U, flags);
    }
    if (Active(&u->rx) && (u->config.rx_transfer == HAL_UART_TRANSFER_INTERRUPT) &&
        ((u->base->CTRL & LPUART_CTRL_RIE_MASK) != 0U))
    {
        RxIrq(u);
    }
    if (Active(&u->tx) && (u->config.tx_transfer != HAL_UART_TRANSFER_POLLING))
    {
        TxIrq(u);
    }
    S32_Barrier();
}
