/** @file sr5e1_spi_irq.c  SPI4 data IRQ, DMA events and common wire completion. */
#include "sr5e1_spi_internal.h"

/* RX complete normally coincides with the last clock. Bound the residual
 * BSY wait even if the platform timer has stopped. */
#define SPI_DRAIN_US 100U
#define SPI_DRAIN_RETRIES 256U

static uint8_t ReadByte(void)
{
#if defined(SR5E1_SPI_HOST_MODEL)
    return SR5E1_SpiModelRead();
#else
    return *(volatile uint8_t *)&SPI4->DR;
#endif
}

static void WriteByte(uint8_t data)
{
#if defined(SR5E1_SPI_HOST_MODEL)
    SR5E1_SpiModelWrite(data);
#else
    *(volatile uint8_t *)&SPI4->DR = data;
#endif
}

/* SPI4 and its DMA streams share a preemption priority. Task-side transitions
 * mask interrupts. Notify outside a global critical section. */
static void Notify(hal_spi_t *spi, hal_spi_event_t event)
{
    const hal_spi_event_info_t info = {
        .event = event, .errors = spi->status.errors, .transferred = spi->status.transferred
    };
    spi->tx = NULL;
    spi->rx = NULL;
    spi->in_callback = true;
    spi->callback(spi, &info, spi->context);
    spi->in_callback = false;
}

static uint32_t DecodeErrors(uint32_t sr)
{
    uint32_t errors = 0U;
    if ((sr & SPI_SR_OVR) != 0U) { errors |= HAL_SPI_ERR_OVERRUN; }
    if ((sr & SPI_SR_MODF) != 0U) { errors |= HAL_SPI_ERR_MODE_FAULT; }
    if ((sr & SPI_SR_FRE) != 0U) { errors |= HAL_SPI_ERR_FRAME; }
    return errors;
}

static void Fail(hal_spi_t *spi, uint32_t errors)
{
    spi->status.state = HAL_SPI_STATE_ERROR_PENDING;
    spi->status.errors = errors;
    const bool stopped = SR5E1_SpiStop(spi);
    const bool pending = !stopped || (spi->tx_dma != NULL) || (spi->rx_dma != NULL);
    if (!pending) { spi->status.state = HAL_SPI_STATE_ERROR; }
    Notify(spi, pending ? HAL_SPI_EVENT_ERROR_PENDING : HAL_SPI_EVENT_ERROR);
}

static void TryFinish(hal_spi_t *spi)
{
    const uint32_t sr = SPI4->SR;
    if ((sr & SR5E1_SPI_ERRORS) != 0U)
    {
        Fail(spi, DecodeErrors(sr));
        return;
    }
    /* DMA completion and the last RX IRQ can arrive in either order. Start
     * each subsequent burst exactly once, keeping CS asserted between bursts. */
    if ((spi->tx_dma != NULL) && (spi->rx_dma == NULL) &&
        (spi->sent < spi->length) && (spi->sent == spi->tx_dma_end) &&
        (spi->status.transferred == spi->sent))
    {
        if (SR5E1_SpiArmTxDma(spi, spi->sent, spi->length) != HAL_STATUS_OK)
        {
            Fail(spi, HAL_SPI_ERR_TX_DMA);
            return;
        }
        SPI4->CR2 |= SPI_CR2_TXDMAEN;
        SR5E1_Barrier();
        return;
    }
    if (!spi->rx_done || (spi->sent != spi->length)) { return; }
    if ((sr & (SPI_SR_RXNE | SPI_SR_FRLVL)) != 0U)
    {
        Fail(spi, HAL_SPI_ERR_OVERRUN);
        return;
    }
    if ((sr & (SPI_SR_BSY | SPI_SR_FTLVL)) != 0U)
    {
        const uint32_t now = SR5E1_NowUs();
        if (spi->drain_attempts == 0U) { spi->drain_start = now; }
        if (((now - spi->drain_start) >= SPI_DRAIN_US) ||
            (++spi->drain_attempts >= SPI_DRAIN_RETRIES))
        {
            Fail(spi, HAL_SPI_ERR_TIMEOUT);
            return;
        }
        /* TXE is level-triggered. Recheck without writing another frame. */
        SPI4->CR2 |= SPI_CR2_TXEIE;
        return;
    }

    SPI4->CR2 &= ~SR5E1_SPI_IRQ_DMA_MASK;
    if (!SR5E1_SpiDriveCs(spi, false))
    {
        Fail(spi, HAL_SPI_ERR_TRANSFER);
        return;
    }
    SR5E1_SpiCompleteRx(spi);
    spi->status.state = HAL_SPI_STATE_COMPLETE;
    Notify(spi, HAL_SPI_EVENT_COMPLETE);
}

void Vector110(void)
{
    hal_spi_t *spi = &SR5E1_SPI4;
    if (spi->status.state != HAL_SPI_STATE_BUSY) { return; }
    const uint32_t sr = SPI4->SR;
    if ((sr & SR5E1_SPI_ERRORS) != 0U)
    {
        Fail(spi, DecodeErrors(sr));
        return;
    }
    /* Drain at most one burst per IRQ, including any queued replies. */
    for (unsigned i = 0U; (spi->rx_dma == NULL) && (i < SR5E1_SPI_RX_WINDOW) &&
                          ((SPI4->SR & SPI_SR_RXNE) != 0U); ++i)
    {
        const size_t issued = spi->tx_dma != NULL ? spi->tx_dma_end : spi->sent;
        if (spi->status.transferred >= issued)
        {
            Fail(spi, HAL_SPI_ERR_OVERRUN);
            return;
        }
        const uint8_t data = ReadByte();
        if (spi->rx != NULL) { spi->rx[spi->status.transferred] = data; }
        ++spi->status.transferred;
        if (spi->status.transferred == spi->length)
        {
            spi->rx_done = true;
            SPI4->CR2 &= ~SPI_CR2_RXNEIE;
        }
        else if ((spi->tx_dma == NULL) && (spi->sent < spi->length))
        {
            SPI4->CR2 |= SPI_CR2_TXEIE;
        }
    }
    if ((spi->tx_dma == NULL) && (spi->sent < spi->length) &&
        ((SPI4->CR2 & SPI_CR2_TXEIE) != 0U) && ((SPI4->SR & SPI_SR_TXE) != 0U))
    {
        const uint8_t data = spi->tx != NULL ? spi->tx[spi->sent] : (uint8_t)spi->config.dummy_data;
        WriteByte(data);
        ++spi->sent;
        /* With two IRQ directions limit outstanding frames to one. */
        if ((spi->sent == spi->length) || (spi->rx_dma == NULL))
        {
            SPI4->CR2 &= ~SPI_CR2_TXEIE;
        }
    }
    TryFinish(spi);
}

void SR5E1_SpiDmaCallback(hal_dma_t *dma, hal_dma_event_t event,
                          uint32_t errors, void *context)
{
    hal_spi_t *spi = context;
    if (!SR5E1_SpiValid(spi) || (spi->status.state != HAL_SPI_STATE_BUSY) ||
        (dma == NULL) || ((dma != spi->tx_dma) && (dma != spi->rx_dma)))
    {
        return;
    }
    const bool tx = dma == spi->tx_dma;
    if ((errors != 0U) || (event == HAL_DMA_EVENT_ERROR) || (event == HAL_DMA_EVENT_ERROR_PENDING))
    {
        Fail(spi, (tx ? HAL_SPI_ERR_TX_DMA : HAL_SPI_ERR_RX_DMA) | DecodeErrors(SPI4->SR));
        return;
    }
    if (event != HAL_DMA_EVENT_COMPLETE) { return; }
    if (tx)
    {
        SPI4->CR2 &= ~SPI_CR2_TXDMAEN;
        spi->sent = spi->tx_dma_end;
    }
    else
    {
        SPI4->CR2 &= ~SPI_CR2_RXDMAEN;
        spi->rx_done = true;
    }
    TryFinish(spi);
}
