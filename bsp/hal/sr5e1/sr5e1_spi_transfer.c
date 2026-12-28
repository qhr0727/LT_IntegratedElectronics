/** @file sr5e1_spi_transfer.c  Full-duplex SPI4 transaction lifetime and DMA buffers. */
#include "sr5e1_spi_internal.h"
#include <string.h>

/* The board places .bss in DMA-accessible SRAM. Keep each cache line private,
 * including the tail of an odd-sized transfer. Never invalidate caller data. */
_Static_assert((SR5E1_SPI_CAPACITY % 32U) == 0U, "SPI DMA buffers must occupy whole lines");
static _Alignas(32) uint8_t s_tx_buffer[SR5E1_SPI_CAPACITY];
static _Alignas(32) uint8_t s_rx_buffer[SR5E1_SPI_CAPACITY];

static bool ValidBuffers(const void *tx, void *rx, size_t length)
{
    const uintptr_t src = (uintptr_t)tx;
    const uintptr_t dst = (uintptr_t)rx;
    if ((length == 0U) || (length > SR5E1_SPI_CAPACITY) ||
        ((length - 1U) > UINTPTR_MAX - src) || ((length - 1U) > UINTPTR_MAX - dst))
    {
        return false;
    }
    return (tx == NULL) || (rx == NULL) || (((src > dst) ? src - dst : dst - src) >= length);
}

static void PrepareBuffers(const hal_spi_t *spi, const void *tx, size_t length)
{
    if (spi->tx_dma != NULL)
    {
        if (tx != NULL) { memcpy(s_tx_buffer, tx, length); }
        else { memset(s_tx_buffer, (uint8_t)spi->config.dummy_data, length); }
#if defined(__DCACHE_PRESENT) && (__DCACHE_PRESENT == 1U)
        SCB_CleanDCache_by_Addr(s_tx_buffer, (int32_t)length);
#endif
    }
#if defined(__DCACHE_PRESENT) && (__DCACHE_PRESENT == 1U)
    if (spi->rx_dma != NULL)
    {
        SCB_CleanInvalidateDCache_by_Addr(s_rx_buffer, (int32_t)length);
    }
#endif
}

void SR5E1_SpiCompleteRx(hal_spi_t *spi)
{
    if ((spi->rx_dma != NULL) && (spi->rx != NULL))
    {
#if defined(__DCACHE_PRESENT) && (__DCACHE_PRESENT == 1U)
        SCB_InvalidateDCache_by_Addr(s_rx_buffer, (int32_t)spi->length);
#endif
        memcpy(spi->rx, s_rx_buffer, spi->length);
    }
    spi->status.transferred = spi->length;
}

/* Gate requests before stopping SCK. If hardware still has frames in flight,
 * reset the peripheral rather than waiting for a stalled bus in an IRQ.
 * A failed reset keeps CS asserted until a task can retry the stop. */
bool SR5E1_SpiStop(hal_spi_t *spi)
{
    SPI4->CR2 &= ~SR5E1_SPI_IRQ_DMA_MASK;
    SR5E1_Barrier();
    if (spi->tx_dma != NULL) { (void)hal_dma_block_requests(spi->tx_dma); }
    if (spi->rx_dma != NULL) { (void)hal_dma_block_requests(spi->rx_dma); }
    SPI4->CR1 &= ~SPI_CR1_SPE;
    SR5E1_Barrier();
    if ((SPI4->SR & (SPI_SR_BSY | SPI_SR_FTLVL | SPI_SR_FRLVL | SPI_SR_RXNE)) != 0U)
    {
        if (!SR5E1_SpiReset(SR5E1_SPI_INSTANCE) ||
            ((SPI4->SR & (SPI_SR_BSY | SPI_SR_FTLVL)) != 0U))
        {
            spi->status.errors |= HAL_SPI_ERR_TRANSFER;
            return false;
        }
    }
    if (SR5E1_SpiDriveCs(spi, false)) { return true; }
    spi->status.errors |= HAL_SPI_ERR_TRANSFER;
    return false;
}

static hal_status_t StopDma(hal_dma_t *dma)
{
    if (dma == NULL) { return HAL_STATUS_OK; }
    const hal_status_t result = hal_dma_stop(dma);
    /* A completed stream or one which was never started has no active transfer. */
    return result == HAL_STATUS_NOT_READY ? HAL_STATUS_OK : result;
}

/* With interrupt RX, the next burst waits for all previous replies to be
 * drained. The whole TX buffer was cleaned once before asserting CS. */
hal_status_t SR5E1_SpiArmTxDma(hal_spi_t *spi, size_t offset, size_t length)
{
    const size_t remaining = length - offset;
    const size_t count = ((spi->rx_dma == NULL) && (remaining > SR5E1_SPI_RX_WINDOW))
                             ? SR5E1_SPI_RX_WINDOW : remaining;
    const hal_dma_transfer_t tx = { .src = &s_tx_buffer[offset], .count = count };
    const hal_status_t result = hal_dma_start(spi->tx_dma, &tx);
    if (result == HAL_STATUS_OK) { spi->tx_dma_end = offset + count; }
    return result;
}

/* Both streams are armed with requests gated. A rejected start cannot clock
 * a partial command or expose a caller buffer to a DMA stream during rollback. */
static hal_status_t ArmDma(hal_spi_t *spi, size_t length)
{
    if (spi->rx_dma != NULL)
    {
        const hal_dma_transfer_t rx = { .dst = s_rx_buffer, .count = length };
        const hal_status_t result = hal_dma_start(spi->rx_dma, &rx);
        if (result != HAL_STATUS_OK) { return result; }
    }
    if (spi->tx_dma != NULL)
    {
        const hal_status_t result = SR5E1_SpiArmTxDma(spi, 0U, length);
        if (result != HAL_STATUS_OK)
        {
            if (StopDma(spi->rx_dma) != HAL_STATUS_OK)
            {
                spi->status = (hal_spi_status_t){
                    .state = HAL_SPI_STATE_ERROR_PENDING, .errors = HAL_SPI_ERR_RX_DMA
                };
            }
            return result;
        }
    }
    return HAL_STATUS_OK;
}

hal_status_t hal_spi_transfer_async(hal_spi_t *spi, const void *tx, void *rx, size_t length)
{
    if (!SR5E1_SpiValid(spi) || !ValidBuffers(tx, rx, length)) { return HAL_STATUS_INVALID_PARAM; }
    if (SR5E1_SpiBusy(spi)) { return HAL_STATUS_BUSY; }
    if ((spi->callback == NULL) || (spi->status.state == HAL_SPI_STATE_ERROR) ||
        ((SPI4->CR1 & SPI_CR1_SPE) == 0U))
    {
        return HAL_STATUS_NOT_READY;
    }
    if ((SPI4->SR & SR5E1_SPI_ERRORS) != 0U) { return HAL_STATUS_ERROR; }

    /* Task-side calls are serialized by the caller. Do cache work with IRQs enabled. */
    PrepareBuffers(spi, tx, length);
    const uint32_t key = SR5E1_Lock();
    const hal_status_t result = ArmDma(spi, length);
    if (result == HAL_STATUS_OK)
    {
        /* Keep SCK and DMA requests gated until the selected line is driven. */
        if (!SR5E1_SpiDriveCs(spi, true))
        {
            spi->status = (hal_spi_status_t){
                .state = HAL_SPI_STATE_ERROR_PENDING, .errors = HAL_SPI_ERR_TRANSFER
            };
            (void)StopDma(spi->tx_dma);
            (void)StopDma(spi->rx_dma);
            SR5E1_Unlock(key);
            return HAL_STATUS_ERROR;
        }
        spi->tx = tx;
        spi->rx = rx;
        spi->length = length;
        spi->sent = 0U;
        spi->rx_done = false;
        spi->drain_attempts = 0U;
        spi->status = (hal_spi_status_t){ .state = HAL_SPI_STATE_BUSY };
        SPI4->CR2 |= SPI_CR2_ERRIE | (spi->rx_dma != NULL ? SPI_CR2_RXDMAEN : SPI_CR2_RXNEIE);
        SPI4->CR2 |= spi->tx_dma != NULL ? SPI_CR2_TXDMAEN : SPI_CR2_TXEIE;
        SR5E1_Barrier();
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_spi_get_status(const hal_spi_t *spi, hal_spi_status_t *status)
{
    if (!SR5E1_SpiValid(spi) || (status == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = SR5E1_Lock();
    *status = spi->status;
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

static hal_status_t Cancel(hal_spi_t *spi, bool reset)
{
    if (!SR5E1_SpiValid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = SR5E1_Lock();
    if (spi->in_callback)
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    if (spi->releasing)
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_NOT_READY;
    }
    if (!reset && (spi->status.state != HAL_SPI_STATE_BUSY) &&
        (spi->status.state != HAL_SPI_STATE_ERROR_PENDING))
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_NOT_READY;
    }
    /* Invalidate the request before disabling DMA. A late event must never
     * finish this request or release buffers during a retry of abort/reset. */
    spi->status.state = HAL_SPI_STATE_ERROR_PENDING;
    const bool stopped = SR5E1_SpiStop(spi);
    const hal_status_t tx = StopDma(spi->tx_dma);
    const hal_status_t rx = StopDma(spi->rx_dma);
    hal_status_t result = tx != HAL_STATUS_OK ? tx : rx;
    if (!stopped) { result = HAL_STATUS_ERROR; }
    if (result == HAL_STATUS_OK)
    {
        result = SR5E1_SpiRestore(spi);
        if (result == HAL_STATUS_OK)
        {
            spi->tx = NULL;
            spi->rx = NULL;
            if (reset) { spi->status = (hal_spi_status_t){ .state = HAL_SPI_STATE_IDLE }; }
            else { spi->status.state = HAL_SPI_STATE_ABORTED; }
        }
    }
    SR5E1_Unlock(key);
    return result;
}

hal_status_t hal_spi_abort(hal_spi_t *spi)
{
    return Cancel(spi, false);
}

hal_status_t hal_spi_reset(hal_spi_t *spi)
{
    return Cancel(spi, true);
}
