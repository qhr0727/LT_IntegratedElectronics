/**
 * @file hal_can_transfer.c
 * @brief 独立 MB 和增强 FIFO 的轮询、异步收发及中止。
 * @note 硬件使用消息 RAM，不保存调用方的发送指针。接收仅在确认到帧时写入目标。
 */
#include "s32k396_can_internal.h"

/** @brief 同一控制器的 MB 和 FIFO 共用请求编号空间。 */
static hal_status_t CheckSubmit(hal_can_t *can, uint32_t slot, uint32_t tag)
{
    if (tag == 0U) { return HAL_STATUS_INVALID_PARAM; }
    if ((can->callback == NULL) || !CanOnline(can)) { return HAL_STATUS_NOT_READY; }
    if (can->slots[slot].tag != 0U) { return HAL_STATUS_BUSY; }
    for (uint32_t i = 0U; i <= CAN_FIFO_SLOT; ++i)
    {
        if (can->slots[i].tag == tag) { return HAL_STATUS_BUSY; }
    }
    return HAL_STATUS_OK;
}

hal_status_t hal_can_send_buffer(hal_can_t *can, uint16_t index, const hal_can_frame_t *frame, uint32_t tag)
{
    uint32_t slot;
    hal_status_t status = S32_CanSlot(can, (hal_can_endpoint_t){HAL_CAN_TX_BUFFER, index}, &slot);
    if (status != HAL_STATUS_OK) { return status; }
    uint32_t cs;
    status = S32_CanEncode(frame, can->config.protocol, can->slots[slot].capacity, &cs);
    if (status != HAL_STATUS_OK) { return status; }
    if (can->config.mode == HAL_CAN_MODE_LISTEN_ONLY) { return HAL_STATUS_NOT_READY; }

    const uint32_t key = S32_Lock();
    status = CheckSubmit(can, slot, tag);
    if (status == HAL_STATUS_OK)
    {
        volatile uint32_t *mb = CanMb(can, slot);
        if ((mb[0] & S32_CAN_CODE_MASK) != S32_CAN_TX_IDLE)
        {
            status = HAL_STATUS_BUSY;
        }
        else
        {
            can->base->IFLAG1 = 1UL << slot;
            can->slots[slot].tag = tag;
            S32_CanLoadTx(mb, frame, cs);
            S32_CanMasks(can);
        }
    }
    S32_Unlock(key);
    return status;
}

/** @brief 使用硬件锁定协议。读 CS 锁定帧，确认本邮箱中断后读取 TIMER 解锁。 */
static hal_status_t ReadMb(hal_can_t *can, uint32_t slot, hal_can_frame_t *frame)
{
    FLEXCAN_Type *base = can->base;
    const uint32_t bit = 1UL << slot;
    if ((base->IFLAG1 & bit) == 0U) { return HAL_STATUS_WOULD_BLOCK; }
    volatile uint32_t *mb = CanMb(can, slot);
    const uint32_t cs = mb[0];
    const uint32_t code = cs & S32_CAN_CODE_MASK;
    hal_status_t status = HAL_STATUS_WOULD_BLOCK;
    if ((code == S32_CAN_RX_FULL) || (code == S32_CAN_RX_LOST))
    {
        if (code == S32_CAN_RX_LOST)
        {
            can->slots[slot].latched |= HAL_CAN_EVENT_RX_OVERRUN;
            can->errors |= HAL_CAN_ERR_RX_OVERRUN;
        }
        status = S32_CanDecode(cs, mb[1], &mb[2], can->slots[slot].capacity,
                               can->config.enable_rx_timestamp, frame);
        base->IFLAG1 = bit;
    }
    (void)base->TIMER;
    return status;
}

/** @brief 调用方已经取得本端点的独占读权限；读取失败也不能将非法帧留在队首。 */
hal_status_t S32_CanTake(hal_can_t *can, uint32_t slot, hal_can_frame_t *frame)
{
    hal_can_frame_t value;
    hal_status_t status = (slot == CAN_FIFO_SLOT)
        ? S32_CanFifoRead(can->base, &can->fifo, &value, can->config.enable_rx_timestamp)
        : ReadMb(can, slot, &value);
    if (status == HAL_STATUS_OK)
    {
        if (((value.type == HAL_CAN_FRAME_FD_BRS) && (can->config.protocol != HAL_CAN_FD_BRS)) ||
            ((value.type == HAL_CAN_FRAME_FD) && (can->config.protocol == HAL_CAN_CLASSIC)))
        {
            status = HAL_STATUS_ERROR;
        }
        else
        {
            *frame = value;
        }
    }
    if (status == HAL_STATUS_ERROR)
    {
        can->slots[slot].latched |= HAL_CAN_EVENT_RX_ERROR;
        can->errors |= HAL_CAN_ERR_CONTROLLER;
    }
    can->slots[slot].notified = false;
    return status;
}

static hal_status_t ReadNow(hal_can_t *can, hal_can_endpoint_t ep, hal_can_frame_t *frame)
{
    if (frame == NULL) { return HAL_STATUS_INVALID_PARAM; }
    uint32_t slot;
    hal_status_t status = S32_CanSlot(can, ep, &slot);
    if (status != HAL_STATUS_OK) { return status; }
    const uint32_t key = S32_Lock();
    if (!CanOnline(can)) { status = HAL_STATUS_NOT_READY; }
    else if (can->slots[slot].tag != 0U) { status = HAL_STATUS_BUSY; }
    else
    {
        status = S32_CanTake(can, slot, frame);
        S32_CanMasks(can);
    }
    S32_Unlock(key);
    return status;
}

static hal_status_t Receive(hal_can_t *can, hal_can_endpoint_t ep, hal_can_frame_t *frame, uint32_t tag)
{
    if (frame == NULL) { return HAL_STATUS_INVALID_PARAM; }
    uint32_t slot;
    hal_status_t status = S32_CanSlot(can, ep, &slot);
    if (status != HAL_STATUS_OK) { return status; }
    const uint32_t key = S32_Lock();
    status = CheckSubmit(can, slot, tag);
    if (status == HAL_STATUS_OK)
    {
        /* 不清掉已经锁存的可读位。即使帧先到，也由中断完成这笔请求。 */
        can->slots[slot].output = frame;
        can->slots[slot].tag = tag;
        can->slots[slot].notified = false;
        S32_CanMasks(can);
    }
    S32_Unlock(key);
    return status;
}

hal_status_t hal_can_read_rx_buffer(hal_can_t *can, uint16_t index, hal_can_frame_t *frame)
{
    return ReadNow(can, (hal_can_endpoint_t){HAL_CAN_RX_BUFFER, index}, frame);
}

hal_status_t hal_can_receive_buffer(hal_can_t *can, uint16_t index, hal_can_frame_t *frame, uint32_t tag)
{
    return Receive(can, (hal_can_endpoint_t){HAL_CAN_RX_BUFFER, index}, frame, tag);
}

hal_status_t hal_can_read_rx_fifo(hal_can_t *can, uint16_t index, hal_can_frame_t *frame)
{
    return ReadNow(can, (hal_can_endpoint_t){HAL_CAN_RX_FIFO, index}, frame);
}

hal_status_t hal_can_receive_fifo(hal_can_t *can, uint16_t index, hal_can_frame_t *frame, uint32_t tag)
{
    return Receive(can, (hal_can_endpoint_t){HAL_CAN_RX_FIFO, index}, frame, tag);
}

hal_status_t hal_can_get_rx_fifo_level(const hal_can_t *can, uint16_t index, uint16_t *level)
{
    if (level == NULL) { return HAL_STATUS_INVALID_PARAM; }
    uint32_t slot;
    const hal_status_t status = S32_CanSlot(can, (hal_can_endpoint_t){HAL_CAN_RX_FIFO, index}, &slot);
    if (status != HAL_STATUS_OK) { return status; }
    *level = S32_CanFifoLevel(can->base);
    return HAL_STATUS_OK;
}

hal_status_t hal_can_get_buffer_status(const hal_can_t *can, hal_can_endpoint_t ep,
                                       hal_can_buffer_status_t *result)
{
    if (!S32_CanValid(can) || (result == NULL) ||
        ((ep.type != HAL_CAN_RX_BUFFER) && (ep.type != HAL_CAN_TX_BUFFER)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    uint32_t slot;
    const hal_status_t status = S32_CanSlot(can, ep, &slot);
    if (status == HAL_STATUS_NOT_READY)
    {
        *result = HAL_CAN_BUFFER_DISABLED;
        return HAL_STATUS_OK;
    }
    if (status != HAL_STATUS_OK) { return status; }
    const uint32_t key = S32_Lock();
    if (can->slots[slot].tag != 0U) { *result = HAL_CAN_BUFFER_BUSY; }
    else if ((ep.type == HAL_CAN_RX_BUFFER) && ((can->base->IFLAG1 & (1UL << slot)) != 0U))
    {
        *result = HAL_CAN_BUFFER_RX_READY;
    }
    else { *result = HAL_CAN_BUFFER_IDLE; }
    S32_Unlock(key);
    return HAL_STATUS_OK;
}

/** @brief TX 中止期间屏蔽该邮箱的完成派发。若正常完成抢先到达，仍由原中断上报。 */
static hal_status_t AbortTx(hal_can_t *can, uint32_t slot, uint32_t tag, uint32_t start, uint32_t timeout)
{
    CanSlot *request = &can->slots[slot];
    volatile uint32_t *mb = CanMb(can, slot);
    const uint32_t bit = 1UL << slot;
    for (;;)
    {
        const uint32_t key = S32_Lock();
        if ((request->tag != tag) || !CanOnline(can))
        {
            S32_Unlock(key);
            return HAL_STATUS_NOT_READY;
        }
        if (!request->aborting && ((can->base->IFLAG1 & bit) == 0U))
        {
            request->aborting = true;
            S32_CanMasks(can);
            mb[0] = (mb[0] & ~S32_CAN_CODE_MASK) | S32_CAN_TX_ABORT;
        }
        /* 零预算也要在写入中止命令之后确认一次结果。 */
        if ((can->base->IFLAG1 & bit) != 0U)
        {
            const bool aborted = (mb[0] & S32_CAN_CODE_MASK) == S32_CAN_TX_ABORT;
            if (aborted)
            {
                can->base->IFLAG1 = bit;
                mb[0] = S32_CAN_TX_IDLE;
                request->tag = 0U;
            }
            request->aborting = false;
            S32_CanMasks(can);
            S32_Unlock(key);
            return aborted ? HAL_STATUS_OK : HAL_STATUS_NOT_READY;
        }
        if (CanExpired(start, timeout))
        {
            /* 端点继续持有原 tag。之后的确认由重试中止或中断路径负责。 */
            request->aborting = false;
            S32_CanMasks(can);
            S32_Unlock(key);
            return CanTimeout(timeout);
        }
        S32_Unlock(key);
    }
}

hal_status_t hal_can_abort_transfer(hal_can_t *can, hal_can_endpoint_t ep, uint32_t tag, uint32_t timeout_us)
{
    if ((ep.type == HAL_CAN_CONTROLLER) || (tag == 0U)) { return HAL_STATUS_INVALID_PARAM; }
    uint32_t slot;
    const hal_status_t status = S32_CanSlot(can, ep, &slot);
    if (status != HAL_STATUS_OK) { return status; }
    if (slot < CAN_TX_COUNT) { return AbortTx(can, slot, tag, S32_NowUs(), timeout_us); }

    const uint32_t key = S32_Lock();
    CanSlot *request = &can->slots[slot];
    if ((request->tag != tag) || !CanOnline(can))
    {
        S32_Unlock(key);
        return HAL_STATUS_NOT_READY;
    }
    /* 非 DMA 接收只需撤销接收目标，尚未读取的硬件帧仍允许立即读出。 */
    request->output = NULL;
    request->tag = 0U;
    S32_CanMasks(can);
    S32_Unlock(key);
    return HAL_STATUS_OK;
}
