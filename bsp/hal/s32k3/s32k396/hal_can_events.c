/**
 * @file hal_can_events.c
 * @brief CAN 中断使能、状态快照、总线诊断与手动恢复。
 * @note ESR1 含读清位。所有运行期读取均经过 S32_CanSample，一次采样同时保存错误详情。
 */
#include "s32k396_can_internal.h"

uint32_t S32_CanSample(hal_can_t *can)
{
    const uint32_t esr = can->base->ESR1;
    if ((esr & (FLEXCAN_ESR1_ERRINT_MASK | FLEXCAN_ESR1_ERRINT_FAST_MASK)) != 0U)
    {
        uint32_t errors = 0U;
        if ((esr & (FLEXCAN_ESR1_BIT0ERR_MASK | FLEXCAN_ESR1_BIT1ERR_MASK |
                    FLEXCAN_ESR1_BIT0ERR_FAST_MASK | FLEXCAN_ESR1_BIT1ERR_FAST_MASK)) != 0U)
        {
            errors |= HAL_CAN_ERR_BIT;
        }
        if ((esr & (FLEXCAN_ESR1_STFERR_MASK | FLEXCAN_ESR1_STFERR_FAST_MASK)) != 0U)
        {
            errors |= HAL_CAN_ERR_STUFF;
        }
        if ((esr & (FLEXCAN_ESR1_FRMERR_MASK | FLEXCAN_ESR1_FRMERR_FAST_MASK)) != 0U)
        {
            errors |= HAL_CAN_ERR_FORM;
        }
        if ((esr & (FLEXCAN_ESR1_CRCERR_MASK | FLEXCAN_ESR1_CRCERR_FAST_MASK)) != 0U)
        {
            errors |= HAL_CAN_ERR_CRC;
        }
        if ((esr & FLEXCAN_ESR1_ACKERR_MASK) != 0U) { errors |= HAL_CAN_ERR_ACK; }
        /* 详情是读清位，ERRINT 是 W1C。已采样的同一请求不可重复锁存。 */
        CanSlot *bus = &can->slots[CAN_BUS_SLOT];
        if ((can->diagnostic == 0U) || (errors != 0U))
        {
            if (errors == 0U) { errors = HAL_CAN_ERR_CONTROLLER; }
            can->errors |= errors;
            can->diagnostic |= errors;
            bus->latched |= HAL_CAN_EVENT_BUS_ERROR;
        }
        if ((bus->enabled & HAL_CAN_EVENT_BUS_ERROR) == 0U)
        {
            can->base->ESR1 = esr & (FLEXCAN_ESR1_ERRINT_MASK | FLEXCAN_ESR1_ERRINT_FAST_MASK);
            can->diagnostic = 0U;
        }
    }
    return esr;
}

void S32_CanCaptureOverflow(hal_can_t *can)
{
    if (!CanHasFifo(can) || ((can->base->ERFSR & FLEXCAN_ERFSR_ERFOVF_MASK) == 0U)) { return; }
    CanSlot *slot = &can->slots[CAN_FIFO_SLOT];
    if (!can->overflow_sampled)
    {
        can->overflow_sampled = true;
        can->errors |= HAL_CAN_ERR_RX_OVERRUN;
        slot->latched |= HAL_CAN_EVENT_RX_OVERRUN;
    }
    if ((slot->enabled & HAL_CAN_EVENT_RX_OVERRUN) == 0U)
    {
        S32_CanFifoAck(can->base, HAL_CAN_EVENT_RX_OVERRUN);
        can->overflow_sampled = false;
    }
}

/** @brief 异步读优先于可读提示。上次提示尚未取帧时关闭电平通知，避免空转。 */
static bool NeedReadIrq(const CanSlot *slot)
{
    return (slot->tag != 0U) ||
           (!slot->notified && ((slot->enabled & HAL_CAN_EVENT_RX_AVAILABLE) != 0U));
}

void S32_CanMasks(hal_can_t *can)
{
    FLEXCAN_Type *base = can->base;
    const bool active = can->phase == CAN_RUNNING;
    const bool online = active && !can->bus_off && !can->recovering;
    const uint32_t enabled = can->slots[CAN_BUS_SLOT].enabled;
    const bool errors = online && ((enabled & HAL_CAN_EVENT_BUS_ERROR) != 0U);
    base->CTRL1 = (base->CTRL1 & ~(FLEXCAN_CTRL1_ERRMSK_MASK | FLEXCAN_CTRL1_BOFFMSK_MASK)) |
                  (online ? FLEXCAN_CTRL1_BOFFMSK_MASK : 0U) |
                  (errors ? FLEXCAN_CTRL1_ERRMSK_MASK : 0U);
    base->CTRL2 = (base->CTRL2 & ~(FLEXCAN_CTRL2_BOFFDONEMSK_MASK | FLEXCAN_CTRL2_ERRMSK_FAST_MASK)) |
                  ((active && can->recovering) ? FLEXCAN_CTRL2_BOFFDONEMSK_MASK : 0U) |
                  ((errors && (can->config.protocol != HAL_CAN_CLASSIC)) ? FLEXCAN_CTRL2_ERRMSK_FAST_MASK : 0U);
    uint32_t mask = 0U;
    if (online)
    {
        for (uint32_t i = 0U; i < CAN_MB_COUNT; ++i)
        {
            const CanSlot *slot = &can->slots[i];
            if (!slot->aborting && NeedReadIrq(slot)) { mask |= 1UL << i; }
        }
    }
    base->IMASK1 = mask;
    if (CanHasFifo(can))
    {
        const CanSlot *fifo = &can->slots[CAN_FIFO_SLOT];
        uint32_t events = fifo->enabled & ~(uint32_t)HAL_CAN_EVENT_RX_AVAILABLE;
        if (NeedReadIrq(fifo)) { events |= HAL_CAN_EVENT_RX_AVAILABLE; }
        if (can->watermark == 0U) { events &= ~(uint32_t)HAL_CAN_EVENT_FIFO_WATERMARK; }
        S32_CanFifoIrq(base, online ? events : 0U);
    }
}

static hal_status_t Notify(hal_can_t *can, hal_can_endpoint_t source, uint32_t events, bool enable)
{
    uint32_t slot;
    const hal_status_t status = S32_CanSlot(can, source, &slot);
    if (status != HAL_STATUS_OK) { return status; }
    uint32_t allowed = 0U;
    switch (source.type)
    {
        case HAL_CAN_CONTROLLER: allowed = HAL_CAN_EVENT_BUS_ERROR | HAL_CAN_EVENT_RECOVERED; break;
        case HAL_CAN_RX_FIFO:
            allowed = HAL_CAN_EVENT_RX_AVAILABLE | HAL_CAN_EVENT_RX_OVERRUN | HAL_CAN_EVENT_FIFO_WATERMARK;
            break;
        case HAL_CAN_RX_BUFFER:
            /* MB 溢出只能在读 CS 时观察，不能单独请求硬件中断。 */
            if ((events & HAL_CAN_EVENT_RX_OVERRUN) != 0U) { return HAL_STATUS_NOT_SUPPORTED; }
            allowed = HAL_CAN_EVENT_RX_AVAILABLE;
            break;
        default:
            return HAL_STATUS_INVALID_PARAM;
    }
    if ((events == 0U) || ((events & ~allowed) != 0U)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    hal_status_t result = HAL_STATUS_OK;
    if ((can->phase != CAN_STOPPED) && (can->phase != CAN_RUNNING)) { result = HAL_STATUS_BUSY; }
    else if (enable && (can->callback == NULL)) { result = HAL_STATUS_NOT_READY; }
    else
    {
        CanSlot *s = &can->slots[slot];
        s->enabled = enable ? (s->enabled | events) : (s->enabled & ~events);
        if ((events & HAL_CAN_EVENT_RX_AVAILABLE) != 0U) { s->notified = false; }
        if (can->phase == CAN_RUNNING) { S32_CanMasks(can); }
    }
    S32_Unlock(key);
    return result;
}

hal_status_t hal_can_enable_interrupt(hal_can_t *can, hal_can_endpoint_t source, uint32_t events)
{
    return Notify(can, source, events, true);
}

hal_status_t hal_can_disable_interrupt(hal_can_t *can, hal_can_endpoint_t source, uint32_t events)
{
    return Notify(can, source, events, false);
}

hal_status_t hal_can_get_status_flags(const hal_can_t *handle, hal_can_endpoint_t source, uint32_t *flags)
{
    if (flags == NULL) { return HAL_STATUS_INVALID_PARAM; }
    uint32_t slot;
    const hal_status_t status = S32_CanSlot(handle, source, &slot);
    if (status != HAL_STATUS_OK) { return status; }
    /* 逻辑只读：读取硬件时将读清诊断位保存到私有快照。 */
    hal_can_t *can = (hal_can_t *)handle;
    const uint32_t key = S32_Lock();
    uint32_t current = 0U;
    if (can->phase == CAN_RUNNING)
    {
        if (slot == CAN_BUS_SLOT)
        {
            if (((S32_CanSample(can) & CAN_ESR_OFF) != 0U) || can->bus_off)
            {
                current |= HAL_CAN_EVENT_BUS_OFF;
            }
        }
        else if (slot == CAN_FIFO_SLOT)
        {
            S32_CanCaptureOverflow(can);
            current = S32_CanFifoFlags(can->base, &can->fifo) & HAL_CAN_EVENT_RX_AVAILABLE;
            if ((can->watermark != 0U) && (S32_CanFifoLevel(can->base) >= can->watermark))
            {
                current |= HAL_CAN_EVENT_FIFO_WATERMARK;
            }
        }
        else if ((slot >= CAN_TX_COUNT) && ((can->base->IFLAG1 & (1UL << slot)) != 0U))
        {
            current |= HAL_CAN_EVENT_RX_AVAILABLE;
        }
    }
    *flags = can->slots[slot].latched | current;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_clear_status_flags(hal_can_t *can, hal_can_endpoint_t source, uint32_t events)
{
    uint32_t slot;
    const hal_status_t status = S32_CanSlot(can, source, &slot);
    if (status != HAL_STATUS_OK) { return status; }
    const uint32_t valid = (slot == CAN_BUS_SLOT) ? (HAL_CAN_EVENT_BUS_ERROR | HAL_CAN_EVENT_RECOVERED) :
                           (slot < CAN_TX_COUNT) ? (HAL_CAN_EVENT_TX_COMPLETE | HAL_CAN_EVENT_TX_ERROR) :
                           (HAL_CAN_EVENT_RX_COMPLETE | HAL_CAN_EVENT_RX_ERROR | HAL_CAN_EVENT_RX_OVERRUN);
    if ((events == 0U) || ((events & ~valid) != 0U)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    if ((slot == CAN_BUS_SLOT) && ((events & HAL_CAN_EVENT_BUS_ERROR) != 0U))
    {
        (void)S32_CanSample(can);
    }
    if ((slot == CAN_FIFO_SLOT) && ((events & HAL_CAN_EVENT_RX_OVERRUN) != 0U))
    {
        S32_CanCaptureOverflow(can);
    }
    can->slots[slot].latched &= ~events;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_timestamp(const hal_can_t *can, hal_can_timestamp_t *timestamp)
{
    if (!S32_CanValid(can) || (timestamp == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if ((can->phase != CAN_RUNNING) || !can->config.enable_rx_timestamp) { return HAL_STATUS_NOT_READY; }
    *timestamp = (hal_can_timestamp_t){ .ticks = can->base->TIMER & 0xFFFFU,
                                       .frequency_hz = can->config.nominal_bitrate, .counter_bits = 16U };
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_bus_state(const hal_can_t *handle, hal_can_bus_state_t *state)
{
    if (!S32_CanValid(handle) || (state == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    if (handle->phase != CAN_RUNNING) { return HAL_STATUS_NOT_READY; }
    const uint32_t key = S32_Lock();
    const uint32_t esr = S32_CanSample((hal_can_t *)handle);
    if (handle->recovering) { *state = HAL_CAN_BUS_RECOVERING; }
    else if (handle->bus_off || ((esr & CAN_ESR_OFF) != 0U)) { *state = HAL_CAN_BUS_OFF; }
    else if ((esr & FLEXCAN_ESR1_FLTCONF_MASK) != 0U) { *state = HAL_CAN_BUS_ERROR_PASSIVE; }
    else { *state = HAL_CAN_BUS_ERROR_ACTIVE; }
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_error_status(const hal_can_t *handle, uint32_t *errors)
{
    if (!S32_CanValid(handle) || (errors == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    hal_can_t *can = (hal_can_t *)handle;
    const uint32_t key = S32_Lock();
    (void)S32_CanSample(can);
    S32_CanCaptureOverflow(can);
    *errors = can->errors;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_clear_error_status(hal_can_t *can, uint32_t errors)
{
    if (!S32_CanValid(can) || ((errors & ~CAN_ERROR_BITS) != 0U)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t key = S32_Lock();
    (void)S32_CanSample(can);
    S32_CanCaptureOverflow(can);
    can->errors &= ~errors;
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_error_counters(const hal_can_t *can, uint16_t *tx_errors, uint16_t *rx_errors)
{
    if (!S32_CanValid(can) || (tx_errors == NULL) || (rx_errors == NULL)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t counters = can->base->ECR;
    *tx_errors = (uint16_t)((counters & FLEXCAN_ECR_TXERRCNT_MASK) >> FLEXCAN_ECR_TXERRCNT_SHIFT);
    *rx_errors = (uint16_t)((counters & FLEXCAN_ECR_RXERRCNT_MASK) >> FLEXCAN_ECR_RXERRCNT_SHIFT);
    return HAL_STATUS_OK;
}

/** @brief 仅第一次请求触发 BOFFREC。等待超时不撤回请求，BOFFDONE 中断负责收尾。 */
hal_status_t hal_can_busoff_recovery(hal_can_t *can, uint32_t timeout_us)
{
    if (!S32_CanValid(can)) { return HAL_STATUS_INVALID_PARAM; }
    const uint32_t start = S32_NowUs();
    const uint32_t key = S32_Lock();
    if ((can->phase != CAN_RUNNING) || (!can->bus_off && !can->recovering))
    {
        S32_Unlock(key);
        return HAL_STATUS_NOT_READY;
    }
    if (!can->recovering)
    {
        /* 硬件没有确实解除旧的发送请求时保持 Bus-Off。调用方可执行控制器复位。 */
        for (uint32_t i = 0U; i < CAN_TX_COUNT; ++i)
        {
            if ((CanMb(can, i)[0] & S32_CAN_CODE_MASK) != S32_CAN_TX_IDLE)
            {
                (void)can->base->TIMER;
                can->errors |= HAL_CAN_ERR_CONTROLLER;
                S32_Unlock(key);
                return HAL_STATUS_ERROR;
            }
        }
        can->recovering = true;
        S32_CanMasks(can);
        can->base->CTRL1 &= ~FLEXCAN_CTRL1_BOFFREC_MASK;
        can->base->CTRL1 |= FLEXCAN_CTRL1_BOFFREC_MASK;
    }
    S32_Unlock(key);
    do
    {
        const uint32_t check = S32_Lock();
        const bool finished = !can->recovering && !can->bus_off;
        S32_Unlock(check);
        if (finished) { return HAL_STATUS_OK; }
    } while (!CanExpired(start, timeout_us));
    return CanTimeout(timeout_us);
}
