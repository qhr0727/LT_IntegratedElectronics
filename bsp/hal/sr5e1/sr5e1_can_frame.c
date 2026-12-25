/**
 * @file sr5e1_can_frame.c
 * @brief FDCAN1 classic frame encoder and FIFO0 reader.
 */
#include "sr5e1_can_internal.h"

static void AcknowledgeRxFifo0(hal_can_t *can, uint32_t get)
{
    can->base->RXF0A = get;
#if defined(SR5E1_CAN_REGISTER_MODEL)
    /* Give the register model the FDCAN side effect of an RX FIFO acknowledge. */
    uint32_t status = can->base->RXF0S;
    uint32_t fill = status & FDCAN_RXF0S_F0FL_Msk;
    uint32_t next = (status & FDCAN_RXF0S_F0GI_Msk) >> FDCAN_RXF0S_F0GI_Pos;
    if (fill != 0U)
    {
        --fill;
        next = (next + 1U) % can->rx_fifo.depth;
        status &= ~(FDCAN_RXF0S_F0FL_Msk | FDCAN_RXF0S_F0GI_Msk);
        status |= fill | (next << FDCAN_RXF0S_F0GI_Pos);
        can->base->RXF0S = status;
    }
#endif
    SR5E1_Barrier();
}

static bool FrameValid(const hal_can_frame_t *frame)
{
    if (frame == NULL) { return false; }
    if (((frame->id_type != HAL_CAN_ID_STANDARD) && (frame->id_type != HAL_CAN_ID_EXTENDED)) ||
        (frame->type > HAL_CAN_FRAME_CLASSIC_REMOTE) || (frame->len > 8U))
    {
        return false;
    }
    return frame->id <= ((frame->id_type == HAL_CAN_ID_STANDARD) ?
                         HAL_CAN_STD_ID_MAX : HAL_CAN_EXT_ID_MAX);
}

static uint32_t HeaderId(const hal_can_frame_t *frame)
{
    const uint32_t id = (frame->id_type == HAL_CAN_ID_STANDARD) ?
                        (frame->id << 18U) : frame->id;
    return id | ((frame->id_type == HAL_CAN_ID_EXTENDED) ? (1UL << 30U) : 0U) |
           ((frame->type == HAL_CAN_FRAME_CLASSIC_REMOTE) ? (1UL << 29U) : 0U);
}

hal_status_t SR5E1_CanWriteFrame(hal_can_t *can, const hal_can_frame_t *frame)
{
    if (!SR5E1_CanValid(can) || !FrameValid(frame)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t tx_offset = SR5E1_CAN_FIFO_OFFSET +
                               (uint32_t)can->rx_fifo.depth * SR5E1_CAN_RX_STRIDE;
    volatile uint32_t *element = (volatile uint32_t *)(uintptr_t)(SRAMCAN_BASE + tx_offset);
    element[0] = HeaderId(frame);
    element[1] = (uint32_t)frame->len << 16U;
    for (uint32_t i = 0U; i < 2U; ++i)
    {
        uint32_t word = 0U;
        if (frame->type != HAL_CAN_FRAME_CLASSIC_REMOTE)
        {
            const uint32_t base = i * 4U;
            for (uint32_t byte = 0U; byte < 4U; ++byte)
            {
                if ((base + byte) < frame->len)
                {
                    word |= (uint32_t)frame->data[base + byte] << (byte * 8U);
                }
            }
        }
        element[2U + i] = word;
    }
    SR5E1_Barrier();
    return HAL_STATUS_OK;
}

hal_status_t SR5E1_CanReadFrame(hal_can_t *can, hal_can_frame_t *frame)
{
    if (!SR5E1_CanValid(can) || (frame == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (!can->rx_configured || (can->rx_fifo.depth == 0U)) { return HAL_STATUS_NOT_READY; }
    const uint32_t status = can->base->RXF0S;
    const uint32_t fill = status & FDCAN_RXF0S_F0FL_Msk;
    if (fill == 0U) { return HAL_STATUS_WOULD_BLOCK; }
    const uint32_t get = (status & FDCAN_RXF0S_F0GI_Msk) >> FDCAN_RXF0S_F0GI_Pos;
    if (get >= can->rx_fifo.depth) { return HAL_STATUS_ERROR; }
    const uint32_t offset = SR5E1_CAN_FIFO_OFFSET + get * SR5E1_CAN_RX_STRIDE;
    volatile const uint32_t *element = (volatile const uint32_t *)(uintptr_t)(SRAMCAN_BASE + offset);
    SR5E1_Barrier();
    const uint32_t id_word = element[0];
    const uint32_t control = element[1];
    const uint32_t dlc = (control >> 16U) & 0x0FU;
    const bool remote = (id_word & (1UL << 29U)) != 0U;
    const bool extended = (id_word & (1UL << 30U)) != 0U;
    const uint8_t length = (dlc <= 8U) ? (uint8_t)dlc : UINT8_MAX;
    hal_can_frame_t local = {
        .id = extended ? (id_word & HAL_CAN_EXT_ID_MAX) : ((id_word >> 18U) & HAL_CAN_STD_ID_MAX),
        .id_type = extended ? HAL_CAN_ID_EXTENDED : HAL_CAN_ID_STANDARD,
        .type = remote ? HAL_CAN_FRAME_CLASSIC_REMOTE : HAL_CAN_FRAME_CLASSIC_DATA,
        .len = length,
        .esi = false,
        .timestamp_valid = false,
        .timestamp = 0U
    };
    if (!remote && (length <= 8U))
    {
        for (uint32_t i = 0U; i < length; ++i)
        {
            local.data[i] = (uint8_t)(element[2U + (i / 4U)] >> ((i % 4U) * 8U));
        }
    }
    /* FIFO acknowledge is a write-to-advance command, so capture the element first. */
    AcknowledgeRxFifo0(can, get);
    if (length > 8U) { return HAL_STATUS_ERROR; }
    *frame = local;
    return HAL_STATUS_OK;
}

hal_status_t SR5E1_CanDiscardRxFifo(hal_can_t *can)
{
    if (!SR5E1_CanValid(can)) { return HAL_STATUS_INVALID_PARAM; }
    for (uint32_t discarded = 0U; discarded < can->rx_fifo.depth; ++discarded)
    {
        const uint32_t status = can->base->RXF0S;
        const uint32_t fill = status & FDCAN_RXF0S_F0FL_Msk;
        if (fill == 0U) { return HAL_STATUS_OK; }
        const uint32_t get = (status & FDCAN_RXF0S_F0GI_Msk) >> FDCAN_RXF0S_F0GI_Pos;
        if ((get >= can->rx_fifo.depth) || (can->rx_fifo.depth == 0U))
        {
            return HAL_STATUS_ERROR;
        }
        AcknowledgeRxFifo0(can, get);
    }
    return ((can->base->RXF0S & FDCAN_RXF0S_F0FL_Msk) == 0U) ?
           HAL_STATUS_OK : HAL_STATUS_ERROR;
}
