/**
 * @file sr5e1_can_irq.c
 * @brief FDCAN1 Line0 interrupt demultiplexing and deferred user callback calls.
 *
 * The legacy SDK uses the same Vector190 slot for its CAN state machine. This
 * PORT owns that vector exclusively when initialized.
 */
#include "sr5e1_can_internal.h"

typedef struct
{
    hal_can_event_t event;
    hal_can_endpoint_t source;
    uint32_t tag;
    uint32_t errors;
} Sr5e1CanPendingEvent;

static uint32_t DecodeError(uint32_t snapshot, uint32_t psr)
{
    uint32_t errors = 0U;
    if ((snapshot & FDCAN_IR_BEC) != 0U)
    {
        switch ((psr & FDCAN_PSR_LEC_Msk) >> FDCAN_PSR_LEC_Pos)
        {
            case 1U: errors |= HAL_CAN_ERR_BIT; break;
            case 2U: errors |= HAL_CAN_ERR_STUFF; break;
            case 3U: errors |= HAL_CAN_ERR_FORM; break;
            case 4U: errors |= HAL_CAN_ERR_ACK; break;
            case 5U: errors |= HAL_CAN_ERR_CRC; break;
            default: errors |= HAL_CAN_ERR_CONTROLLER; break;
        }
    }
    if ((snapshot & (FDCAN_IR_ELO | FDCAN_IR_BEU | FDCAN_IR_ARA |
                     FDCAN_IR_EP | FDCAN_IR_EW)) != 0U)
    {
        errors |= HAL_CAN_ERR_CONTROLLER;
    }
    return errors;
}

static void AddEvent(Sr5e1CanPendingEvent *events, uint32_t *count,
                     hal_can_event_t event, hal_can_endpoint_type_t type,
                     uint16_t index, uint32_t tag, uint32_t errors)
{
    if (*count >= 6U) { return; }
    events[*count] = (Sr5e1CanPendingEvent){
        .event = event,
        .source = { .type = type, .index = index },
        .tag = tag,
        .errors = errors
    };
    ++*count;
}

void SR5E1_CanService(void)
{
    Sr5e1CanPendingEvent events[6];
    uint32_t event_count = 0U;
    const uint32_t key = SR5E1_Lock();
    hal_can_t *can = &g_sr5e1_can1;
    if ((can->phase == SR5E1_CAN_FREE) || (can->base == NULL))
    {
        SR5E1_Unlock(key);
        return;
    }
    const uint32_t snapshot = can->base->IR;
    const bool queued_rx = can->rx_active &&
                           ((can->base->RXF0S & FDCAN_RXF0S_F0FL_Msk) != 0U);
    if ((snapshot == 0U) && !queued_rx)
    {
        SR5E1_Unlock(key);
        return;
    }
    const uint32_t psr = can->base->PSR;
    if (((snapshot & FDCAN_IR_BO) != 0U) || ((psr & FDCAN_PSR_BO) != 0U))
    {
        if (!can->bus_off_seen)
        {
            can->bus_off_seen = true;
            can->controller_event_latched |= HAL_CAN_EVENT_BUS_OFF;
            can->controller_latched |= HAL_CAN_ERR_CONTROLLER;
            can->phase = SR5E1_CAN_RUNNING;
            can->base->TXBCR = 1U;
            can->tx_active = false;
            can->tx_aborting = false;
            can->tx_tag = 0U;
            can->tx_latched |= HAL_CAN_EVENT_TX_ERROR;
            can->rx_active = false;
            can->rx_tag = 0U;
            can->rx_target = NULL;
            AddEvent(events, &event_count, HAL_CAN_EVENT_BUS_OFF,
                     HAL_CAN_CONTROLLER, 0U, 0U, HAL_CAN_ERR_CONTROLLER);
        }
        can->base->IR = snapshot;
        SR5E1_Barrier();
        SR5E1_Unlock(key);
        for (uint32_t i = 0U; i < event_count; ++i)
        {
            SR5E1_CanEmit(can, events[i].event, events[i].source,
                          events[i].tag, events[i].errors);
        }
        return;
    }

    const uint32_t errors = DecodeError(snapshot, psr);
    if (errors != 0U)
    {
        can->controller_latched |= errors;
        can->controller_event_latched |= HAL_CAN_EVENT_BUS_ERROR;
        if ((can->controller_enabled & HAL_CAN_EVENT_BUS_ERROR) != 0U)
        {
            AddEvent(events, &event_count, HAL_CAN_EVENT_BUS_ERROR,
                     HAL_CAN_CONTROLLER, 0U, 0U, errors);
        }
    }
    if ((snapshot & FDCAN_IR_RF0L) != 0U)
    {
        can->overrun_latched = true;
        can->rx_latched |= HAL_CAN_EVENT_RX_OVERRUN;
        if ((can->rx_enabled & HAL_CAN_EVENT_RX_OVERRUN) != 0U)
        {
            AddEvent(events, &event_count, HAL_CAN_EVENT_RX_OVERRUN,
                     HAL_CAN_RX_FIFO, 0U, 0U, HAL_CAN_ERR_RX_OVERRUN);
        }
    }
    if (((snapshot & FDCAN_IR_RF0W) != 0U) &&
        ((can->rx_enabled & HAL_CAN_EVENT_FIFO_WATERMARK) != 0U))
    {
        AddEvent(events, &event_count, HAL_CAN_EVENT_FIFO_WATERMARK,
                 HAL_CAN_RX_FIFO, 0U, 0U, 0U);
    }

    if (((snapshot & FDCAN_IR_TC) != 0U) && can->tx_active && !can->tx_aborting &&
        ((can->base->TXBTO & 1U) != 0U))
    {
        const uint32_t tag = can->tx_tag;
        can->tx_active = false;
        can->tx_tag = 0U;
        can->tx_latched |= HAL_CAN_EVENT_TX_COMPLETE;
        AddEvent(events, &event_count, HAL_CAN_EVENT_TX_COMPLETE,
                 HAL_CAN_TX_BUFFER, 0U, tag, 0U);
    }

    if ((((snapshot & FDCAN_IR_RF0N) != 0U) || queued_rx) && can->rx_active)
    {
        const uint32_t tag = can->rx_tag;
        hal_can_frame_t *target = can->rx_target;
        can->rx_active = false;
        can->rx_tag = 0U;
        can->rx_target = NULL;
        const hal_status_t read_status = SR5E1_CanReadFrame(can, target);
        if ((can->rx_enabled & HAL_CAN_EVENT_RX_AVAILABLE) == 0U)
        {
            can->base->IE &= ~FDCAN_IE_RF0NE;
        }
        AddEvent(events, &event_count,
                 (read_status == HAL_STATUS_OK) ? HAL_CAN_EVENT_RX_COMPLETE : HAL_CAN_EVENT_RX_ERROR,
                 HAL_CAN_RX_FIFO, 0U, tag,
                 (read_status == HAL_STATUS_OK) ? 0U : HAL_CAN_ERR_FORM);
    }
    if (((snapshot & FDCAN_IR_RF0N) != 0U) &&
        ((can->rx_enabled & HAL_CAN_EVENT_RX_AVAILABLE) != 0U))
    {
        AddEvent(events, &event_count, HAL_CAN_EVENT_RX_AVAILABLE,
                 HAL_CAN_RX_FIFO, 0U, 0U, 0U);
    }
    can->base->IR = snapshot;
    SR5E1_Barrier();
    SR5E1_Unlock(key);
    for (uint32_t i = 0U; i < event_count; ++i)
    {
        SR5E1_CanEmit(can, events[i].event, events[i].source,
                      events[i].tag, events[i].errors);
    }
}

/* This is the actual SR5E1 vector table symbol used by startup vectors.S. */
void Vector190(void)
{
    SR5E1_CanService();
}
