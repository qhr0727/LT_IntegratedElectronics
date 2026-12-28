/**
 * @file spi.c
 * @brief 任务同步收发。每路互斥量覆盖一个完整片选周期以及必要的超时清理。
 */
#include "spi_internal.h"
#include <string.h>

/** @brief 复位失败时隔离静态收发区。下次调用先重试复位，再决定是否接受新事务。 */
static bool Reset(SpiBinding *binding)
{
    binding->needsReset = hal_spi_reset(binding->hal) != HAL_STATUS_OK;
    return !binding->needsReset;
}

/**
 * @brief 超时边界允许中断先完成。取消等待后再读硬件，迟到中断不再唤醒任务。
 * @note 仅在 HAL 已归还缓冲区时保留有效的接收长度。
 */
static Spi_Status Finish(SpiBinding *binding, size_t length, size_t *received)
{
    taskENTER_CRITICAL();
    const bool pending = binding->waiting;
    binding->waiting = false;
    hal_spi_status_t result = binding->result;
    taskEXIT_CRITICAL();

    if (pending && (hal_spi_get_status(binding->hal, &result) != HAL_STATUS_OK))
    {
        (void)Reset(binding);
        return SPI_ERROR;
    }

    bool timedOut = result.state == HAL_SPI_STATE_BUSY;
    if (timedOut || (result.state == HAL_SPI_STATE_ERROR_PENDING))
    {
        const hal_status_t aborted = hal_spi_abort(binding->hal);
        hal_spi_status_t latest;
        if (hal_spi_get_status(binding->hal, &latest) == HAL_STATUS_OK)
        {
            /* 超时复核与 abort 之间仍可能完成，以最终状态为准。 */
            result = latest;
        }
        if (aborted == HAL_STATUS_OK)
        {
            result.state = HAL_SPI_STATE_ABORTED;
        }
        else if ((result.state != HAL_SPI_STATE_COMPLETE) && (result.state != HAL_SPI_STATE_ERROR))
        {
            if (!Reset(binding)) { return SPI_ERROR; }
            result.state = HAL_SPI_STATE_ABORTED;
        }
    }
    if (result.state == HAL_SPI_STATE_ERROR)
    {
        (void)Reset(binding);
    }
    else if ((result.state != HAL_SPI_STATE_COMPLETE) && (result.state != HAL_SPI_STATE_ABORTED))
    {
        (void)Reset(binding);
        return SPI_ERROR;
    }
    if (result.transferred > length) { return SPI_ERROR; }
    *received = result.transferred;
    if (result.state == HAL_SPI_STATE_COMPLETE)
    {
        return ((result.errors == 0U) && (*received == length)) ? SPI_OK : SPI_ERROR;
    }
    if (result.errors != 0U) { timedOut = (result.errors & HAL_SPI_ERR_TIMEOUT) != 0U; }
    return timedOut ? SPI_TIMEOUT : SPI_ERROR;
}

static Spi_Status TransferLocked(SpiBinding *binding, const uint8_t *tx, uint8_t *rx,
                                 size_t length, TimeOut_t *start, TickType_t wait,
                                 size_t *transferred)
{
    if (binding->needsReset && !Reset(binding)) { return SPI_ERROR; }
    if (tx != NULL) { memcpy(binding->tx, tx, length); }
    (void)xSemaphoreTake(binding->done, 0U);
    if ((wait != 0U) && (xTaskCheckForTimeOut(start, &wait) != pdFALSE)) { return SPI_TIMEOUT; }

    /* 先允许中断通知，再提交事务。即使启动函数尚未返回也不会漏掉完成事件。 */
    binding->waiting = true;
    const hal_status_t status = hal_spi_transfer_async(binding->hal, tx ? binding->tx : NULL,
                                                       rx ? binding->rx : NULL, length);
    if (status != HAL_STATUS_OK)
    {
        binding->waiting = false;
        /* 例如第二路 DMA 启动失败，HAL 可能仍在停止第一路。 */
        hal_spi_status_t current;
        if ((status == HAL_STATUS_ERROR) ||
            ((hal_spi_get_status(binding->hal, &current) == HAL_STATUS_OK) &&
             ((current.state == HAL_SPI_STATE_ERROR_PENDING) || (current.state == HAL_SPI_STATE_ERROR))))
        {
            if (!Reset(binding)) { return SPI_ERROR; }
        }
        return Spi_MapStatus(status);
    }
    if (xTaskCheckForTimeOut(start, &wait) != pdFALSE) { wait = 0U; }
    (void)xSemaphoreTake(binding->done, wait);
    size_t received = 0U;
    const Spi_Status result = Finish(binding, length, &received);
    if ((rx != NULL) && (received != 0U)) { memcpy(rx, binding->rx, received); }
    if (transferred != NULL) { *transferred = received; }
    return result;
}

Spi_Status Spi_Transfer(uint16_t channel, const uint8_t *tx, uint8_t *rx, size_t length,
                        TickType_t timeout, size_t *transferred)
{
    if (transferred != NULL) { *transferred = 0U; }
    SpiBinding *binding = SpiHw_Find(channel);
    if ((binding == NULL) || (length == 0U) || (length > SPI_TRANSFER_CAPACITY) ||
        ((length - 1U) > UINTPTR_MAX - (uintptr_t)tx) ||
        ((length - 1U) > UINTPTR_MAX - (uintptr_t)rx))
    {
        return SPI_INVALID_PARAM;
    }
    if ((xPortIsInsideInterrupt() != pdFALSE) || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
    {
        return SPI_NOT_READY;
    }
    if (binding->mutex == NULL) { return SPI_NOT_INITIALIZED; }
    if (length > binding->maxBytes) { return SPI_NOT_SUPPORTED; }

    TimeOut_t start;
    vTaskSetTimeOutState(&start);
    if (xSemaphoreTake(binding->mutex, timeout) != pdTRUE) { return SPI_TIMEOUT; }
    const Spi_Status status = TransferLocked(binding, tx, rx, length, &start, timeout, transferred);
    (void)xSemaphoreGive(binding->mutex);
    return status;
}
