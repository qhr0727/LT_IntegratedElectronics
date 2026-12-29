/**
 * @file hal_spi_transfer.c
 * @brief LPSPI0/1 全双工中断收发。仅在持有片选期间向 TDR 送数据，不在 ISR 等待线路。
 */
#include "s32k396_spi.h"

#define SPI_ERROR_IRQS (LPSPI_IER_REIE_MASK | LPSPI_IER_TEIE_MASK)
#define SPI_END_FLAGS (LPSPI_SR_WCF_MASK | LPSPI_SR_FCF_MASK | LPSPI_SR_TCF_MASK)

static bool DriveCs(const hal_spi_t *spi, bool asserted)
{
    const SpiSelect *cs = spi->selected;
    const hal_gpio_level_t level = (asserted == cs->activeHigh) ? HAL_GPIO_HIGH : HAL_GPIO_LOW;
    const hal_status_t result = hal_gpio_write(cs->gpio, level);
    S32_Barrier();
    return result == HAL_STATUS_OK;
}

/* GPIO 片选独立于硬件 PCS。仅在首字节入 FIFO 前等待，ISR 续传不等待。
 * STM0 每微秒计数一次，多跨一个刻度覆盖起始相位。计数停滞时释放片选并报错。 */
static bool AssertCs(const hal_spi_t *spi)
{
    if (!DriveCs(spi, true)) { return false; }
    const uint32_t setup = spi->route->csSetupUs;
    if (setup == 0U) { return true; }

    const uint32_t start = S32_NowUs();
    for (uint32_t polls = 0U; polls < 128U; ++polls)
    {
        if ((S32_NowUs() - start) > setup) { return true; }
    }
    (void)DriveCs(spi, false);
    return false;
}

static uint32_t Errors(uint32_t sr)
{
    uint32_t errors = 0U;
    if ((sr & LPSPI_SR_REF_MASK) != 0U) { errors |= HAL_SPI_ERR_OVERRUN; }
    if ((sr & LPSPI_SR_TEF_MASK) != 0U) { errors |= HAL_SPI_ERR_TRANSFER; }
    return errors;
}

/* 四项 FIFO 为首个 TCR 命令预留一项。未读回的数据至多三字节，即使抢占也不会溢出 RX。
 * 主机不需要 TX 空中断，每次读回一项就可以再写一项。 */
static void Fill(hal_spi_t *spi)
{
    while ((spi->queued < spi->length) && ((spi->queued - spi->status.transferred) < 3U))
    {
        spi->route->base->TDR = (spi->tx == NULL) ? spi->config.dummy_data : spi->tx[spi->queued];
        ++spi->queued;
    }
}

static bool ValidBuffers(const void *tx, const void *rx, size_t length)
{
    if ((length == 0U) || (length > SPI_MAX_BYTES)) { return false; }
    const uintptr_t a = (uintptr_t)tx;
    const uintptr_t b = (uintptr_t)rx;
    if (((UINTPTR_MAX - a) < length - 1U) || ((UINTPTR_MAX - b) < length - 1U)) { return false; }
    return (tx == NULL) || (rx == NULL) || (((a > b) ? a - b : b - a) >= length);
}

hal_status_t hal_spi_transfer_async(hal_spi_t *spi, const void *tx, void *rx, size_t length)
{
    if (!Spi_Valid(spi) || !ValidBuffers(tx, rx, length)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    hal_status_t result = HAL_STATUS_OK;
    if (Spi_Busy(spi)) { result = HAL_STATUS_BUSY; }
    else if ((spi->callback == NULL) || spi->releasing || (spi->status.state == HAL_SPI_STATE_ERROR) ||
             !S32_SpiClockReady(spi->route) || ((spi->route->csSetupUs != 0U) && !S32_TimeReady()))
    {
        result = HAL_STATUS_NOT_READY;
    }
    else if ((Errors(spi->route->base->SR) != 0U) || ((spi->route->base->CR & LPSPI_CR_MEN_MASK) == 0U) ||
             ((spi->route->base->FSR & LPSPI_FSR_RXCOUNT_MASK) != 0U) || !AssertCs(spi))
    {
        spi->status = (hal_spi_status_t){ .state = HAL_SPI_STATE_ERROR,
            .errors = Errors(spi->route->base->SR) | HAL_SPI_ERR_TRANSFER };
        result = HAL_STATUS_ERROR;
    }
    else
    {
        spi->status = (hal_spi_status_t){ .state = HAL_SPI_STATE_BUSY };
        spi->tx = tx;
        spi->rx = rx;
        spi->length = length;
        spi->queued = 0U;
        spi->route->base->SR = SPI_END_FLAGS;
        Fill(spi);
        spi->route->base->IER = SPI_ERROR_IRQS | LPSPI_IER_RDIE_MASK;
        S32_Barrier();
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_spi_get_status(const hal_spi_t *spi, hal_spi_status_t *status)
{
    if (!Spi_Valid(spi) || (status == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    *status = spi->status;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

static void Stop(const hal_spi_t *spi)
{
    spi->route->base->IER = 0U;
    spi->route->base->CR = LPSPI_CR_RST_MASK;
    spi->route->base->CR = 0U;
    S32_Barrier();
}

static void Finish(hal_spi_t *spi, uint32_t errors)
{
    spi->route->base->IER = 0U;
    if (errors != 0U) { Stop(spi); }
    if (!DriveCs(spi, false)) { errors |= HAL_SPI_ERR_TRANSFER; }
    spi->tx = NULL;
    spi->rx = NULL;
    spi->status.errors = errors;
    spi->status.state = (errors == 0U) ? HAL_SPI_STATE_COMPLETE : HAL_SPI_STATE_ERROR;
    const hal_spi_event_info_t event = {
        .event = (errors == 0U) ? HAL_SPI_EVENT_COMPLETE : HAL_SPI_EVENT_ERROR,
        .transferred = spi->status.transferred, .errors = errors
    };
    spi->notifying = true;
    spi->callback(spi, &event, spi->context);
    spi->notifying = false;
}

void S32_SpiInterrupt(hal_spi_t *spi)
{
    if (spi->status.state != HAL_SPI_STATE_BUSY) { return; }
    const uint32_t sr = spi->route->base->SR;
    if (Errors(sr) != 0U)
    {
        Finish(spi, Errors(sr));
        return;
    }
    const size_t count = (spi->route->base->FSR & LPSPI_FSR_RXCOUNT_MASK) >> LPSPI_FSR_RXCOUNT_SHIFT;
    if (count > (spi->queued - spi->status.transferred))
    {
        Finish(spi, HAL_SPI_ERR_OVERRUN);
        return;
    }
    for (size_t i = 0U; i < count; ++i)
    {
        const uint8_t value = (uint8_t)spi->route->base->RDR;
        if (spi->rx != NULL) { spi->rx[spi->status.transferred] = value; }
        ++spi->status.transferred;
    }
    if (spi->status.transferred < spi->length)
    {
        Fill(spi);
        return;
    }

    /* 最后一个 RDR 可早于最后的 SCK 边沿。清掉前一帧的 TCF 后再检查 MBF，
     * 让检查与开中断之间到达的新 TCF 保持待决。 */
    spi->route->base->SR = SPI_END_FLAGS;
    const uint32_t last = spi->route->base->SR;
    if ((Errors(last) == 0U) && ((last & LPSPI_SR_MBF_MASK) != 0U))
    {
        spi->route->base->IER = SPI_ERROR_IRQS | LPSPI_IER_TCIE_MASK;
        S32_Barrier();
        return;
    }
    Finish(spi, Errors(last));
}

static hal_status_t Cancel(hal_spi_t *spi, bool reset)
{
    if (!Spi_Valid(spi)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    hal_status_t result = HAL_STATUS_OK;
    if (spi->notifying) { result = HAL_STATUS_BUSY; }
    else if (spi->releasing || (!reset && !Spi_Busy(spi))) { result = HAL_STATUS_NOT_READY; }
    else if (!S32_SpiClockReady(spi->route)) { result = HAL_STATUS_ERROR; }
    else
    {
        spi->status.errors |= Errors(spi->route->base->SR);
        Stop(spi);
        if (!DriveCs(spi, false) || !S32_SpiProgram(spi->route, &spi->timing))
        {
            spi->status.errors |= HAL_SPI_ERR_TRANSFER;
            spi->status.state = HAL_SPI_STATE_ERROR_PENDING;
            result = HAL_STATUS_ERROR;
        }
        else
        {
            spi->tx = NULL;
            spi->rx = NULL;
            if (reset) { spi->status = (hal_spi_status_t){ .state = HAL_SPI_STATE_IDLE }; }
            else { spi->status.state = HAL_SPI_STATE_ABORTED; }
        }
    }
    S32_Unlock(key);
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
