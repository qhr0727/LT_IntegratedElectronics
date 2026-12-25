/**
 * @file sr5e1_can_events.c
 * @brief FDCAN1 callback registration, interrupt notifications and status latches.
 */
#include "sr5e1_can_internal.h"

void SR5E1_CanEmit(hal_can_t *handle, hal_can_event_t event,
                   hal_can_endpoint_t source, uint32_t tag, uint32_t errors)
{
    if (!SR5E1_CanValid(handle)) { return; }
    const uint32_t key = SR5E1_Lock();
    hal_can_callback_t callback = handle->callback;
    void *context = handle->context;
    if (callback != NULL) { ++handle->callback_depth; }
    SR5E1_Unlock(key);
    if (callback == NULL) { return; }
    const hal_can_event_info_t info = {
        .event = event, .source = source, .tag = tag, .errors = errors
    };
    callback(handle, &info, context);
    const uint32_t exit_key = SR5E1_Lock();
    --handle->callback_depth;
    SR5E1_Unlock(exit_key);
}

hal_status_t hal_can_enable_interrupt(hal_can_t *handle, hal_can_endpoint_t source,
                                      uint32_t events)
{
    const uint32_t valid = HAL_CAN_EVENT_BUS_ERROR | HAL_CAN_EVENT_RECOVERED |
                           HAL_CAN_EVENT_RX_AVAILABLE | HAL_CAN_EVENT_FIFO_WATERMARK |
                           HAL_CAN_EVENT_RX_OVERRUN;
    if (!SR5E1_CanValid(handle) || (events == 0U) || ((events & ~valid) != 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (handle->callback == NULL) { return HAL_STATUS_NOT_READY; }
    if ((source.type == HAL_CAN_CONTROLLER) && (source.index == 0U))
    {
        if ((events & (HAL_CAN_EVENT_RX_AVAILABLE | HAL_CAN_EVENT_FIFO_WATERMARK |
                       HAL_CAN_EVENT_RX_OVERRUN)) != 0U)
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        handle->controller_enabled |= events;
        if ((handle->phase == SR5E1_CAN_RUNNING) && ((events & HAL_CAN_EVENT_BUS_ERROR) != 0U))
        {
            handle->base->IE |= FDCAN_IE_BECE | FDCAN_IE_BEUE | FDCAN_IE_ELOE |
                                FDCAN_IE_EPE | FDCAN_IE_EWE;
        }
        return HAL_STATUS_OK;
    }
    if ((source.type == HAL_CAN_RX_FIFO) && (source.index == 0U))
    {
        if (!handle->rx_configured) { return HAL_STATUS_NOT_READY; }
        if ((events & ~(HAL_CAN_EVENT_RX_AVAILABLE | HAL_CAN_EVENT_FIFO_WATERMARK |
                        HAL_CAN_EVENT_RX_OVERRUN)) != 0U)
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        if (((events & HAL_CAN_EVENT_FIFO_WATERMARK) != 0U) && (handle->watermark == 0U))
        {
            return HAL_STATUS_NOT_SUPPORTED;
        }
        handle->rx_enabled |= events;
        if ((handle->phase == SR5E1_CAN_RUNNING) && ((events & HAL_CAN_EVENT_RX_AVAILABLE) != 0U))
        {
            handle->base->IE |= FDCAN_IE_RF0NE;
        }
        if ((handle->phase == SR5E1_CAN_RUNNING) && ((events & HAL_CAN_EVENT_FIFO_WATERMARK) != 0U))
        {
            handle->base->IE |= FDCAN_IE_RF0WE;
        }
        if ((events & HAL_CAN_EVENT_RX_OVERRUN) != 0U) { handle->base->IE |= FDCAN_IE_RF0LE; }
        return HAL_STATUS_OK;
    }
    if ((source.type == HAL_CAN_TX_BUFFER) && (source.index == 0U))
    {
        /* TX termination is mandatory and cannot be configured as an optional notification. */
        return HAL_STATUS_INVALID_PARAM;
    }
    if (source.type == HAL_CAN_RX_BUFFER)
    {
        return (source.index < 32U) ? HAL_STATUS_NOT_SUPPORTED : HAL_STATUS_INVALID_PARAM;
    }
    return HAL_STATUS_INVALID_PARAM;
}

hal_status_t hal_can_disable_interrupt(hal_can_t *handle, hal_can_endpoint_t source,
                                       uint32_t events)
{
    const uint32_t valid = HAL_CAN_EVENT_BUS_ERROR | HAL_CAN_EVENT_RECOVERED |
                           HAL_CAN_EVENT_RX_AVAILABLE | HAL_CAN_EVENT_FIFO_WATERMARK |
                           HAL_CAN_EVENT_RX_OVERRUN;
    if (!SR5E1_CanValid(handle) || (events == 0U) || ((events & ~valid) != 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((source.type == HAL_CAN_CONTROLLER) && (source.index == 0U))
    {
        if ((events & (HAL_CAN_EVENT_RX_AVAILABLE | HAL_CAN_EVENT_FIFO_WATERMARK |
                       HAL_CAN_EVENT_RX_OVERRUN)) != 0U)
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        handle->controller_enabled &= ~events;
        if ((handle->phase == SR5E1_CAN_RUNNING) &&
            ((handle->controller_enabled & HAL_CAN_EVENT_BUS_ERROR) == 0U))
        {
            handle->base->IE &= ~(FDCAN_IE_BECE | FDCAN_IE_BEUE | FDCAN_IE_ELOE |
                                  FDCAN_IE_EPE | FDCAN_IE_EWE);
        }
        return HAL_STATUS_OK;
    }
    if ((source.type == HAL_CAN_RX_FIFO) && (source.index == 0U))
    {
        if ((events & ~(HAL_CAN_EVENT_RX_AVAILABLE | HAL_CAN_EVENT_FIFO_WATERMARK |
                        HAL_CAN_EVENT_RX_OVERRUN)) != 0U)
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        handle->rx_enabled &= ~events;
        if (handle->phase == SR5E1_CAN_RUNNING)
        {
            if ((handle->rx_enabled & HAL_CAN_EVENT_RX_AVAILABLE) == 0U)
            {
                handle->base->IE &= ~FDCAN_IE_RF0NE;
            }
            if ((handle->rx_enabled & HAL_CAN_EVENT_FIFO_WATERMARK) == 0U)
            {
                handle->base->IE &= ~FDCAN_IE_RF0WE;
            }
            if ((handle->rx_enabled & HAL_CAN_EVENT_RX_OVERRUN) == 0U)
            {
                handle->base->IE &= ~FDCAN_IE_RF0LE;
            }
        }
        return HAL_STATUS_OK;
    }
    if ((source.type == HAL_CAN_TX_BUFFER) && (source.index == 0U)) { return HAL_STATUS_INVALID_PARAM; }
    if (source.type == HAL_CAN_RX_BUFFER) { return HAL_STATUS_NOT_SUPPORTED; }
    return HAL_STATUS_INVALID_PARAM;
}

hal_status_t hal_can_get_status_flags(const hal_can_t *handle, hal_can_endpoint_t source,
                                      uint32_t *flags)
{
    if (!SR5E1_CanValid(handle) || (flags == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if ((source.type == HAL_CAN_CONTROLLER) && (source.index == 0U))
    {
        uint32_t local = handle->controller_event_latched;
        if (((handle->base->PSR & FDCAN_PSR_BO) != 0U) || handle->bus_off_seen)
        {
            local |= HAL_CAN_EVENT_BUS_OFF;
        }
        *flags = local;
        return HAL_STATUS_OK;
    }
    if ((source.type == HAL_CAN_RX_FIFO) && (source.index == 0U))
    {
        if (!handle->rx_configured) { return HAL_STATUS_NOT_READY; }
        uint32_t local = handle->rx_latched;
        const uint32_t fill = handle->base->RXF0S & FDCAN_RXF0S_F0FL_Msk;
        if (fill != 0U) { local |= HAL_CAN_EVENT_RX_AVAILABLE; }
        if ((handle->watermark != 0U) && (fill >= handle->watermark))
        {
            local |= HAL_CAN_EVENT_FIFO_WATERMARK;
        }
        *flags = local;
        return HAL_STATUS_OK;
    }
    if ((source.type == HAL_CAN_TX_BUFFER) && (source.index == 0U))
    {
        *flags = handle->tx_latched;
        return handle->tx_configured ? HAL_STATUS_OK : HAL_STATUS_NOT_READY;
    }
    if ((source.type == HAL_CAN_RX_BUFFER) && (source.index < 32U)) { return HAL_STATUS_NOT_SUPPORTED; }
    return HAL_STATUS_INVALID_PARAM;
}

hal_status_t hal_can_clear_status_flags(hal_can_t *handle, hal_can_endpoint_t source,
                                        uint32_t events)
{
    if (!SR5E1_CanValid(handle) || (events == 0U)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t readonly = HAL_CAN_EVENT_RX_AVAILABLE | HAL_CAN_EVENT_FIFO_WATERMARK |
                              HAL_CAN_EVENT_BUS_OFF | HAL_CAN_EVENT_TX_FIFO_SPACE;
    if ((events & readonly) != 0U) { return HAL_STATUS_INVALID_PARAM; }
    if ((source.type == HAL_CAN_CONTROLLER) && (source.index == 0U))
    {
        const uint32_t allowed = HAL_CAN_EVENT_BUS_ERROR | HAL_CAN_EVENT_RECOVERED;
        if ((events & ~allowed) != 0U) { return HAL_STATUS_INVALID_PARAM; }
        handle->controller_event_latched &= ~events;
        return HAL_STATUS_OK;
    }
    if ((source.type == HAL_CAN_RX_FIFO) && (source.index == 0U))
    {
        if ((events & ~HAL_CAN_EVENT_RX_OVERRUN) != 0U) { return HAL_STATUS_INVALID_PARAM; }
        handle->rx_latched &= ~events;
        if ((events & HAL_CAN_EVENT_RX_OVERRUN) != 0U) { handle->overrun_latched = false; }
        return HAL_STATUS_OK;
    }
    if ((source.type == HAL_CAN_TX_BUFFER) && (source.index == 0U))
    {
        if ((events & ~(HAL_CAN_EVENT_TX_COMPLETE | HAL_CAN_EVENT_TX_ERROR)) != 0U)
        {
            return HAL_STATUS_INVALID_PARAM;
        }
        handle->tx_latched &= ~events;
        return HAL_STATUS_OK;
    }
    if (source.type == HAL_CAN_RX_BUFFER) { return HAL_STATUS_NOT_SUPPORTED; }
    return HAL_STATUS_INVALID_PARAM;
}

hal_status_t hal_can_register_callback(hal_can_t *handle, hal_can_callback_t callback,
                                       void *user_data)
{
    if (!SR5E1_CanValid(handle) || (callback == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (handle->phase != SR5E1_CAN_STOPPED) { return HAL_STATUS_BUSY; }
    if (handle->callback != NULL) { return HAL_STATUS_BUSY; }
    const uint32_t key = SR5E1_Lock();
    handle->callback = callback;
    handle->context = user_data;
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_unregister_callback(hal_can_t *handle)
{
    if (!SR5E1_CanValid(handle)) { return HAL_STATUS_INVALID_PARAM; }
    if ((handle->phase != SR5E1_CAN_STOPPED) || (handle->callback_depth != 0U))
    {
        return HAL_STATUS_BUSY;
    }
    const uint32_t key = SR5E1_Lock();
    handle->callback = NULL;
    handle->context = NULL;
    handle->controller_enabled = 0U;
    handle->rx_enabled = 0U;
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_timestamp(const hal_can_t *handle, hal_can_timestamp_t *timestamp)
{
    if (!SR5E1_CanValid(handle) || (timestamp == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    return HAL_STATUS_NOT_READY;
}
