/**
 * @file sr5e1_can_transfer.c
 * @brief FDCAN1 single TX buffer and FIFO0 asynchronous transfer APIs.
 */
#include "sr5e1_can_internal.h"

static bool TagInUse(const hal_can_t *can, uint32_t tag)
{
    return ((can->tx_active && (can->tx_tag == tag)) ||
            (can->rx_active && (can->rx_tag == tag)));
}

static hal_status_t ValidateFrame(const hal_can_frame_t *frame)
{
    if (frame == NULL) { return HAL_STATUS_INVALID_PARAM; }
    if (((frame->id_type != HAL_CAN_ID_STANDARD) && (frame->id_type != HAL_CAN_ID_EXTENDED)) ||
        ((frame->type != HAL_CAN_FRAME_CLASSIC_DATA) &&
         (frame->type != HAL_CAN_FRAME_CLASSIC_REMOTE)) || (frame->len > 8U) ||
        (frame->id > ((frame->id_type == HAL_CAN_ID_STANDARD) ? HAL_CAN_STD_ID_MAX : HAL_CAN_EXT_ID_MAX)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    return HAL_STATUS_OK;
}

hal_status_t hal_can_send_buffer(hal_can_t *handle, uint16_t index,
                                const hal_can_frame_t *frame, uint32_t tag)
{
    if (!SR5E1_CanValid(handle) || (index != 0U) || (tag == 0U)) { return HAL_STATUS_INVALID_PARAM; }
    const hal_status_t frame_status = ValidateFrame(frame);
    if (frame_status != HAL_STATUS_OK) { return frame_status; }
    if (!handle->tx_configured) { return HAL_STATUS_NOT_READY; }
    if (handle->callback == NULL) { return HAL_STATUS_NOT_READY; }
    if (handle->phase != SR5E1_CAN_RUNNING) { return HAL_STATUS_NOT_READY; }
    if ((handle->config.mode == HAL_CAN_MODE_LISTEN_ONLY) || handle->bus_off_seen ||
        ((handle->base->PSR & FDCAN_PSR_BO) != 0U))
    {
        return HAL_STATUS_NOT_READY;
    }
    const uint32_t key = SR5E1_Lock();
    if (handle->tx_active || TagInUse(handle, tag))
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    const hal_status_t written = SR5E1_CanWriteFrame(handle, frame);
    if (written != HAL_STATUS_OK)
    {
        SR5E1_Unlock(key);
        return written;
    }
    handle->tx_tag = tag;
    handle->tx_aborting = false;
    handle->tx_active = true;
    handle->tx_latched = 0U;
    handle->base->TXBAR = 1U;
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_read_rx_buffer(hal_can_t *handle, uint16_t index, hal_can_frame_t *frame)
{
    if (!SR5E1_CanValid(handle) || (frame == NULL) || (index >= 32U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_can_receive_buffer(hal_can_t *handle, uint16_t index,
                                    hal_can_frame_t *frame, uint32_t tag)
{
    if (!SR5E1_CanValid(handle) || (frame == NULL) || (tag == 0U) || (index >= 32U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_can_read_rx_fifo(hal_can_t *handle, uint16_t index, hal_can_frame_t *frame)
{
    if (!SR5E1_CanValid(handle) || (index != 0U) || (frame == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (!handle->rx_configured) { return HAL_STATUS_NOT_READY; }
    const uint32_t key = SR5E1_Lock();
    if (handle->rx_active)
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    const hal_status_t status = SR5E1_CanReadFrame(handle, frame);
    SR5E1_Unlock(key);
    return status;
}

hal_status_t hal_can_receive_fifo(hal_can_t *handle, uint16_t index,
                                  hal_can_frame_t *frame, uint32_t tag)
{
    if (!SR5E1_CanValid(handle) || (index != 0U) || (frame == NULL) || (tag == 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (!handle->rx_configured) { return HAL_STATUS_NOT_READY; }
    if (handle->callback == NULL) { return HAL_STATUS_NOT_READY; }
    if (handle->phase != SR5E1_CAN_RUNNING) { return HAL_STATUS_NOT_READY; }
    const uint32_t key = SR5E1_Lock();
    if (handle->rx_active || TagInUse(handle, tag))
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_BUSY;
    }
    const uint32_t fill = handle->base->RXF0S & FDCAN_RXF0S_F0FL_Msk;
    if (fill != 0U)
    {
        handle->rx_tag = tag;
        handle->rx_target = frame;
        handle->rx_active = true;
        handle->base->IE |= FDCAN_IE_RF0NE;
        SR5E1_Barrier();
        NVIC_SetPendingIRQ(SR5E1_CAN_IRQ);
        SR5E1_Unlock(key);
        return HAL_STATUS_OK;
    }
    handle->rx_tag = tag;
    handle->rx_target = frame;
    handle->rx_active = true;
    handle->base->IE |= FDCAN_IE_RF0NE;
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_buffer_status(const hal_can_t *handle, hal_can_endpoint_t buffer,
                                       hal_can_buffer_status_t *status)
{
    if (!SR5E1_CanValid(handle) || (status == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (buffer.type == HAL_CAN_TX_BUFFER)
    {
        if (buffer.index != 0U) { return HAL_STATUS_INVALID_PARAM; }
        if (!handle->tx_configured) { return HAL_STATUS_NOT_READY; }
        *status = handle->tx_active ? HAL_CAN_BUFFER_BUSY : HAL_CAN_BUFFER_IDLE;
        return HAL_STATUS_OK;
    }
    if (buffer.type == HAL_CAN_RX_BUFFER)
    {
        if (buffer.index >= 32U) { return HAL_STATUS_INVALID_PARAM; }
        return HAL_STATUS_NOT_SUPPORTED;
    }
    return HAL_STATUS_INVALID_PARAM;
}

hal_status_t hal_can_abort_transfer(hal_can_t *handle, hal_can_endpoint_t endpoint,
                                    uint32_t tag, uint32_t timeout_us)
{
    if (!SR5E1_CanValid(handle) || (tag == 0U)) { return HAL_STATUS_INVALID_PARAM; }
    if ((endpoint.type == HAL_CAN_RX_FIFO) && (endpoint.index == 0U))
    {
        const uint32_t key = SR5E1_Lock();
        if (!handle->rx_active || (handle->rx_tag != tag))
        {
            SR5E1_Unlock(key);
            return HAL_STATUS_NOT_READY;
        }
        handle->rx_active = false;
        handle->rx_tag = 0U;
        handle->rx_target = NULL;
        if ((handle->phase == SR5E1_CAN_RUNNING) &&
            ((handle->rx_enabled & HAL_CAN_EVENT_RX_AVAILABLE) == 0U))
        {
            handle->base->IE &= ~FDCAN_IE_RF0NE;
        }
        SR5E1_Unlock(key);
        return HAL_STATUS_OK;
    }
    if ((endpoint.type != HAL_CAN_TX_BUFFER) || (endpoint.index != 0U))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t key = SR5E1_Lock();
    if (!handle->tx_active || (handle->tx_tag != tag))
    {
        SR5E1_Unlock(key);
        return HAL_STATUS_NOT_READY;
    }
    if ((handle->base->TXBTO & 1U) != 0U)
    {
        SR5E1_Unlock(key);
        SR5E1_CanService();
        return HAL_STATUS_NOT_SUPPORTED;
    }
    handle->tx_aborting = true;
    handle->base->TXBCR = 1U;
    SR5E1_Barrier();
    SR5E1_Unlock(key);

    if ((timeout_us != 0U) && !SR5E1_TimeReady())
    {
        const uint32_t fail_key = SR5E1_Lock();
        handle->tx_aborting = false;
        SR5E1_Unlock(fail_key);
        return HAL_STATUS_NOT_READY;
    }
    const uint32_t start = SR5E1_CanNow();
    for (;;)
    {
        const uint32_t txbrp = handle->base->TXBRP & 1U;
        const uint32_t txbto = handle->base->TXBTO & 1U;
        const uint32_t txbcf = handle->base->TXBCF & 1U;
        if (txbto != 0U)
        {
            const uint32_t done_key = SR5E1_Lock();
            handle->tx_aborting = false;
            SR5E1_Unlock(done_key);
            SR5E1_CanService();
            return HAL_STATUS_NOT_SUPPORTED;
        }
        if ((txbrp == 0U) && (txbcf != 0U))
        {
            const uint32_t done_key = SR5E1_Lock();
            handle->tx_active = false;
            handle->tx_aborting = false;
            handle->tx_tag = 0U;
            SR5E1_Unlock(done_key);
            return HAL_STATUS_OK;
        }
        if (SR5E1_CanElapsed(start, timeout_us))
        {
            const uint32_t fail_key = SR5E1_Lock();
            handle->tx_aborting = false;
            SR5E1_Unlock(fail_key);
            return SR5E1_CanWaitResult(timeout_us);
        }
    }
}

hal_status_t hal_can_get_rx_fifo_level(const hal_can_t *handle, uint16_t index, uint16_t *level)
{
    if (!SR5E1_CanValid(handle) || (index != 0U) || (level == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (!handle->rx_configured) { return HAL_STATUS_NOT_READY; }
    *level = (uint16_t)(handle->base->RXF0S & FDCAN_RXF0S_F0FL_Msk);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_write_tx_fifo(hal_can_t *handle, uint16_t index,
                                   const hal_can_frame_t *frame, uint32_t tag)
{
    if (!SR5E1_CanValid(handle) || (index != 0U) || (tag == 0U)) { return HAL_STATUS_INVALID_PARAM; }
    const hal_status_t status = ValidateFrame(frame);
    return (status == HAL_STATUS_OK) ? HAL_STATUS_NOT_SUPPORTED : status;
}

hal_status_t hal_can_get_tx_fifo_free(const hal_can_t *handle, uint16_t index,
                                      uint16_t *free_slots)
{
    if (!SR5E1_CanValid(handle) || (index != 0U) || (free_slots == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    return HAL_STATUS_NOT_SUPPORTED;
}
