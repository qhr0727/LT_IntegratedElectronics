/**
 * @file spi_callbacks.c
 * @brief 同一事务只通知一次。DMA 停止和复位留给等待任务处理。
 */
#include "spi_internal.h"

void Spi_OnEvent(hal_spi_t *handle, const hal_spi_event_info_t *info, void *userData)
{
    SpiBinding *binding = userData;
    if ((binding == NULL) || (handle == NULL) || (binding->hal != handle) ||
        (info == NULL) || !binding->waiting)
    {
        return;
    }
    hal_spi_state_t state;
    switch (info->event)
    {
        case HAL_SPI_EVENT_COMPLETE:      state = HAL_SPI_STATE_COMPLETE; break;
        case HAL_SPI_EVENT_ERROR:         state = HAL_SPI_STATE_ERROR; break;
        case HAL_SPI_EVENT_ERROR_PENDING: state = HAL_SPI_STATE_ERROR_PENDING; break;
        default: return;
    }
    binding->result = (hal_spi_status_t){
        .state = state, .transferred = info->transferred, .errors = info->errors
    };
    binding->waiting = false;
    BaseType_t woken = pdFALSE;
    (void)xSemaphoreGiveFromISR(binding->done, &woken);
    portYIELD_FROM_ISR(woken);
}
