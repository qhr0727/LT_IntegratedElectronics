/**
 * @file sr5e1_can_config.c
 * @brief FDCAN1 classic frame timing, message RAM layout, FIFO and filters.
 */
#include "sr5e1_can_internal.h"

static bool PayloadEnumValid(hal_can_payload_size_t payload)
{
    switch (payload)
    {
        case HAL_CAN_PAYLOAD_8: case HAL_CAN_PAYLOAD_12:
        case HAL_CAN_PAYLOAD_16: case HAL_CAN_PAYLOAD_20:
        case HAL_CAN_PAYLOAD_24: case HAL_CAN_PAYLOAD_32:
        case HAL_CAN_PAYLOAD_48: case HAL_CAN_PAYLOAD_64:
            return true;
        default:
            return false;
    }
}

hal_status_t SR5E1_CanCalculateTiming(uint32_t clock_hz, uint32_t bitrate,
                                      uint32_t *reg, uint32_t *actual)
{
    if ((clock_hz == 0U) || (bitrate == 0U) || (reg == NULL) || (actual == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    /* Pick an exact prescaler and time-quanta count, aiming for an 80% sample point. */
    for (uint32_t prescaler = 1U; prescaler <= 512U; ++prescaler)
    {
        const uint64_t divisor = (uint64_t)prescaler * bitrate;
        if ((divisor == 0U) || (((uint64_t)clock_hz % divisor) != 0U)) { continue; }
        const uint32_t quanta = (uint32_t)((uint64_t)clock_hz / divisor);
        if ((quanta < 8U) || (quanta > 385U)) { continue; }
        uint32_t seg2 = (quanta + 4U) / 5U;
        if (seg2 < 2U) { seg2 = 2U; }
        if (seg2 > 128U) { seg2 = 128U; }
        const uint32_t seg1 = quanta - 1U - seg2;
        if ((seg1 == 0U) || (seg1 > 256U)) { continue; }
        const uint32_t sjw = (seg2 < 4U) ? seg2 : 4U;
        /* All NBTP timing fields encode the requested value minus one. */
        *reg = ((prescaler - 1U) << FDCAN_NBTP_NBRP_Pos) |
               ((seg1 - 1U) << FDCAN_NBTP_NTSEG1_Pos) |
               ((seg2 - 1U) << FDCAN_NBTP_NTSEG2_Pos) |
               ((sjw - 1U) << FDCAN_NBTP_NSJW_Pos);
        *actual = (uint32_t)((uint64_t)clock_hz / ((uint64_t)prescaler * quanta));
        return (*actual == bitrate) ? HAL_STATUS_OK : HAL_STATUS_NOT_SUPPORTED;
    }
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t SR5E1_CanProgramLayout(hal_can_t *can)
{
    if (!SR5E1_CanValid(can)) { return HAL_STATUS_INVALID_PARAM; }
    if ((can->phase != SR5E1_CAN_STOPPED) || !can->rx_configured || !can->tx_configured)
    {
        return HAL_STATUS_NOT_READY;
    }
    const uint32_t depth = can->rx_fifo.depth;
    const uint32_t tx_offset = SR5E1_CAN_FIFO_OFFSET + depth * SR5E1_CAN_RX_STRIDE;
    if ((depth == 0U) || (depth > SR5E1_CAN_FIFO_MAX) ||
        (tx_offset + SR5E1_CAN_TX_STRIDE > SR5E1_CAN_RAM_BYTES))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    const uint32_t key = SR5E1_Lock();
    can->base->CCCR |= FDCAN_CCCR_INIT | FDCAN_CCCR_CCE;
    uint32_t *ram = (uint32_t *)(uintptr_t)SRAMCAN_BASE;
    /* Only the CAN1-owned 4 KiB partition is touched. */
    for (uint32_t i = 0U; i < (SR5E1_CAN_RAM_BYTES / sizeof(uint32_t)); ++i) { ram[i] = 0U; }

    uint32_t std_count = 0U;
    uint32_t ext_count = 0U;
    for (uint32_t i = 0U; i < SR5E1_CAN_FILTERS; ++i)
    {
        if (!can->filters[i].valid) { continue; }
        const hal_can_filter_t *filter = &can->filters[i].value;
        if (filter->id_type == HAL_CAN_ID_STANDARD)
        {
            uint32_t *element = &ram[(SR5E1_CAN_STD_OFFSET / 4U) + i];
            /* SFEC=FIFO0, SFT=classic mask, SFID1=id&mask, SFID2=mask. */
            element[0] = (1UL << 27U) | (2UL << 30U) |
                         ((filter->id & filter->mask) << 16U) | filter->mask;
            std_count = i + 1U;
        }
        else
        {
            uint32_t *element = &ram[(SR5E1_CAN_EXT_OFFSET / 4U) + i * 2U];
            /* EFEC=FIFO0; EFT=classic mask. */
            element[0] = (1UL << 29U) | (filter->id & filter->mask);
            element[1] = (2UL << 30U) | filter->mask;
            ext_count = i + 1U;
        }
    }
    const uint32_t rxesc = 0U; /* Classic elements carry 8 payload bytes. */
    const uint32_t fifo = ((SR5E1_CAN_FIFO_OFFSET >> 2U) << 2U) |
                          (depth << FDCAN_RXF0C_F0S_Pos) |
                          ((uint32_t)can->watermark << FDCAN_RXF0C_F0WM_Pos);
    const uint32_t txbc = ((tx_offset >> 2U) << FDCAN_TXBC_TBSA_Pos) |
                         (1UL << FDCAN_TXBC_NDTB_Pos);
    can->base->SIDFC = ((SR5E1_CAN_STD_OFFSET >> 2U) << FDCAN_SIDFC_FLSSA_Pos) |
                       (std_count << FDCAN_SIDFC_LSS_Pos);
    can->base->XIDFC = ((SR5E1_CAN_EXT_OFFSET >> 2U) << FDCAN_XIDFC_FLESA_Pos) |
                       (ext_count << FDCAN_XIDFC_LSE_Pos);
    can->base->RXESC = rxesc;
    can->base->RXF0C = fifo;
    can->base->TXESC = 0U;
    can->base->TXBC = txbc;
    can->base->TXBTIE = 1U;

    uint32_t gfc = (1UL << FDCAN_GFC_RRFE_Pos) | (1UL << FDCAN_GFC_RRFS_Pos);
    /* ANFS/ANFE 0 routes unmatched frames to FIFO0, 2 rejects them. */
    gfc |= can->global_to_fifo[HAL_CAN_ID_STANDARD] ? (0UL << FDCAN_GFC_ANFS_Pos) :
                                                     (2UL << FDCAN_GFC_ANFS_Pos);
    gfc |= can->global_to_fifo[HAL_CAN_ID_EXTENDED] ? (0UL << FDCAN_GFC_ANFE_Pos) :
                                                     (2UL << FDCAN_GFC_ANFE_Pos);
    can->base->GFC = gfc;
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_config_filter(hal_can_t *handle, uint16_t index,
                                   const hal_can_filter_t *filter)
{
    if (!SR5E1_CanValid(handle) || (index >= SR5E1_CAN_FILTERS) || (filter == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (handle->phase != SR5E1_CAN_STOPPED) { return HAL_STATUS_BUSY; }
    if (((filter->id_type != HAL_CAN_ID_STANDARD) && (filter->id_type != HAL_CAN_ID_EXTENDED)) ||
        ((filter->filter_type != HAL_CAN_FILTER_MASK) &&
         (filter->filter_type != HAL_CAN_FILTER_EXACT)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if ((filter->destination.type != HAL_CAN_RX_FIFO) || (filter->destination.index != 0U))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    if (!handle->rx_configured) { return HAL_STATUS_NOT_READY; }
    const uint32_t id_max = (filter->id_type == HAL_CAN_ID_STANDARD) ?
                            HAL_CAN_STD_ID_MAX : HAL_CAN_EXT_ID_MAX;
    const uint32_t mask = (filter->filter_type == HAL_CAN_FILTER_EXACT) ? id_max : filter->mask;
    if ((filter->id > id_max) || (filter->mask > id_max)) { return HAL_STATUS_INVALID_PARAM; }
    for (uint32_t i = 0U; i < SR5E1_CAN_FILTERS; ++i)
    {
        if ((i == index) || !handle->filters[i].valid) { continue; }
        const hal_can_filter_t *other = &handle->filters[i].value;
        if ((other->id_type == filter->id_type) &&
            (((other->id ^ filter->id) & other->mask & mask) == 0U) &&
            ((other->destination.type != filter->destination.type) ||
             (other->destination.index != filter->destination.index)))
        {
            return HAL_STATUS_NOT_SUPPORTED;
        }
    }
    hal_can_filter_t stored = *filter;
    stored.filter_type = HAL_CAN_FILTER_MASK;
    stored.id &= mask;
    stored.mask = mask;
    handle->filters[index] = (sr5e1_can_filter_slot_t){ .valid = true, .value = stored };
    return HAL_STATUS_OK;
}

hal_status_t hal_can_config_global_filter(hal_can_t *handle, hal_can_id_type_t id_type,
                                          const hal_can_endpoint_t *destination)
{
    if (!SR5E1_CanValid(handle) ||
        ((id_type != HAL_CAN_ID_STANDARD) && (id_type != HAL_CAN_ID_EXTENDED)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (handle->phase != SR5E1_CAN_STOPPED) { return HAL_STATUS_BUSY; }
    if (destination == NULL)
    {
        handle->global_to_fifo[id_type] = false;
        return HAL_STATUS_OK;
    }
    if ((destination->type != HAL_CAN_RX_FIFO) || (destination->index != 0U))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    if (!handle->rx_configured) { return HAL_STATUS_NOT_READY; }
    handle->global_to_fifo[id_type] = true;
    return HAL_STATUS_OK;
}

hal_status_t hal_can_disable_filter(hal_can_t *handle, uint16_t index)
{
    if (!SR5E1_CanValid(handle) || (index >= SR5E1_CAN_FILTERS)) { return HAL_STATUS_INVALID_PARAM; }
    if (handle->phase != SR5E1_CAN_STOPPED) { return HAL_STATUS_BUSY; }
    handle->filters[index] = (sr5e1_can_filter_slot_t){0};
    return HAL_STATUS_OK;
}

hal_status_t hal_can_config_rx_buffer(hal_can_t *handle, uint16_t index,
                                      hal_can_payload_size_t payload_size)
{
    if (!SR5E1_CanValid(handle) || (index >= 32U) || !PayloadEnumValid(payload_size))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (payload_size != HAL_CAN_PAYLOAD_8) { return HAL_STATUS_NOT_SUPPORTED; }
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_can_config_tx_buffer(hal_can_t *handle, uint16_t index,
                                      hal_can_payload_size_t payload_size)
{
    if (!SR5E1_CanValid(handle) || (index != 0U)) { return HAL_STATUS_INVALID_PARAM; }
    if (!PayloadEnumValid(payload_size)) { return HAL_STATUS_INVALID_PARAM; }
    if (payload_size != HAL_CAN_PAYLOAD_8) { return HAL_STATUS_NOT_SUPPORTED; }
    if (handle->phase != SR5E1_CAN_STOPPED) { return HAL_STATUS_BUSY; }
    handle->tx_configured = true;
    return HAL_STATUS_OK;
}

hal_status_t hal_can_config_rx_fifo(hal_can_t *handle, uint16_t index,
                                    const hal_can_fifo_config_t *config)
{
    if (!SR5E1_CanValid(handle) || (index != 0U) || (config == NULL))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (handle->phase != SR5E1_CAN_STOPPED) { return HAL_STATUS_BUSY; }
    if ((config->depth == 0U) || (config->depth > SR5E1_CAN_FIFO_MAX))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    if (!PayloadEnumValid(config->payload_size)) { return HAL_STATUS_INVALID_PARAM; }
    if ((config->payload_size != HAL_CAN_PAYLOAD_8) ||
        (config->dma_channel != HAL_CAN_DMA_NONE))
    {
        return HAL_STATUS_NOT_SUPPORTED;
    }
    const uint32_t tx_offset = SR5E1_CAN_FIFO_OFFSET + (uint32_t)config->depth * SR5E1_CAN_RX_STRIDE;
    if (tx_offset + SR5E1_CAN_TX_STRIDE > SR5E1_CAN_RAM_BYTES) { return HAL_STATUS_NOT_SUPPORTED; }
    handle->rx_fifo = *config;
    handle->rx_configured = true;
    handle->watermark = 0U;
    handle->rx_enabled &= ~(uint32_t)HAL_CAN_EVENT_FIFO_WATERMARK;
    return HAL_STATUS_OK;
}

hal_status_t hal_can_config_tx_fifo(hal_can_t *handle, uint16_t index,
                                    const hal_can_fifo_config_t *config)
{
    if (!SR5E1_CanValid(handle) || (index != 0U) || (config == NULL) ||
        (config->depth == 0U) || !PayloadEnumValid(config->payload_size) ||
        (config->dma_channel != HAL_CAN_DMA_NONE))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_can_set_fifo_watermark(hal_can_t *handle, uint16_t index, uint16_t frames)
{
    if (!SR5E1_CanValid(handle) || (index != 0U)) { return HAL_STATUS_INVALID_PARAM; }
    if (!handle->rx_configured) { return HAL_STATUS_NOT_READY; }
    if (frames > handle->rx_fifo.depth) { return HAL_STATUS_INVALID_PARAM; }
    if (handle->phase != SR5E1_CAN_STOPPED) { return HAL_STATUS_BUSY; }
    handle->watermark = frames;
    if (frames == 0U) { handle->rx_enabled &= ~(uint32_t)HAL_CAN_EVENT_FIFO_WATERMARK; }
    return HAL_STATUS_OK;
}
