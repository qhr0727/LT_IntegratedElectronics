/**
 * @file hal_can_irq.c
 * @brief FlexCAN 控制器和消息端点中断分发。
 * @note 同一实例的两条中断线优先级相同。每次进入最多服务每个端点一次，
 *       回调在释放 PRIMASK 后执行，允许直接提交下一笔请求。
 */
#include "s32k396_can_internal.h"

static hal_can_endpoint_t Source(uint32_t slot)
{
    if (slot == CAN_BUS_SLOT) { return (hal_can_endpoint_t){HAL_CAN_CONTROLLER, 0U}; }
    if (slot == CAN_FIFO_SLOT) { return (hal_can_endpoint_t){HAL_CAN_RX_FIFO, 0U}; }
    if (slot < CAN_TX_COUNT) { return (hal_can_endpoint_t){HAL_CAN_TX_BUFFER, (uint16_t)slot}; }
    return (hal_can_endpoint_t){HAL_CAN_RX_BUFFER, (uint16_t)(slot - CAN_TX_COUNT)};
}

/** @brief 所有终止回调都在清除旧 tag 和目标地址之后发生。 */
static void Deliver(hal_can_t *can, uint32_t slot, hal_can_event_t event, uint32_t tag, uint32_t errors)
{
    if (can->callback != NULL)
    {
        const hal_can_event_info_t info = {.event = event, .source = Source(slot), .tag = tag, .errors = errors};
        can->callback(can, &info, can->context);
    }
}

/** @brief 先屏蔽端点通知，一次归还所有请求。BOFFREC 在恢复请求前保持禁止自动恢复。 */
static void DropRequests(hal_can_t *can)
{
    can->bus_off = true;
    can->recovering = false;
    S32_CanMasks(can);
    /* AEN 开启时，旧 IFLAG 可能阻止写入 CS。先应答，恢复前再逐个检查 CODE。 */
    can->base->IFLAG1 = (1UL << CAN_TX_COUNT) - 1U;
    for (uint32_t i = 0U; i <= CAN_FIFO_SLOT; ++i)
    {
        CanSlot *slot = &can->slots[i];
        slot->tag = 0U;
        slot->output = NULL;
        slot->aborting = false;
        slot->notified = false;
        if (i < CAN_TX_COUNT) { CanMb(can, i)[0] = S32_CAN_TX_IDLE; }
    }
    can->base->IFLAG1 = (1UL << CAN_TX_COUNT) - 1U;
}

/** @brief 总线关闭优先于单笔终止。普通协议错误只是诊断，硬件仍可能自动重发。 */
static void Controller(hal_can_t *can)
{
    const uint32_t key = S32_Lock();
    const uint32_t esr = S32_CanSample(can);
    const uint32_t errors = can->diagnostic;
    const uint32_t flags = esr & CAN_ESR_IRQS;
    CanSlot *bus = &can->slots[CAN_BUS_SLOT];
    const bool off = ((flags & FLEXCAN_ESR1_BOFFINT_MASK) != 0U) ||
                     (((esr & CAN_ESR_OFF) != 0U) && !can->bus_off);
    const bool recovered = can->recovering && ((esr & CAN_ESR_OFF) == 0U) &&
                           ((flags & FLEXCAN_ESR1_BOFFDONEINT_MASK) != 0U);
    const bool report = ((flags & (FLEXCAN_ESR1_ERRINT_MASK | FLEXCAN_ESR1_ERRINT_FAST_MASK)) != 0U) &&
                        ((bus->enabled & HAL_CAN_EVENT_BUS_ERROR) != 0U);
    if (flags != 0U) { can->base->ESR1 = flags; }
    can->diagnostic = 0U;
    if (off)
    {
        DropRequests(can);
    }
    else if (recovered)
    {
        can->recovering = false;
        can->bus_off = false;
        bus->latched |= HAL_CAN_EVENT_RECOVERED;
        S32_CanMasks(can);
    }
    const bool notify_recovered = (bus->enabled & HAL_CAN_EVENT_RECOVERED) != 0U;
    S32_Unlock(key);

    if (off) { Deliver(can, CAN_BUS_SLOT, HAL_CAN_EVENT_BUS_OFF, 0U, errors); }
    else
    {
        if (recovered && notify_recovered) { Deliver(can, CAN_BUS_SLOT, HAL_CAN_EVENT_RECOVERED, 0U, 0U); }
        if (report) { Deliver(can, CAN_BUS_SLOT, HAL_CAN_EVENT_BUS_ERROR, 0U, errors); }
    }
}

/** @brief 中止与发送完成共用 IFLAG，必须结合 CODE 和当前请求判断终态。 */
static void Transmit(hal_can_t *can, uint32_t index)
{
    const uint32_t key = S32_Lock();
    CanSlot *slot = &can->slots[index];
    const uint32_t bit = 1UL << index;
    if (slot->aborting || (slot->tag == 0U) || ((can->base->IFLAG1 & bit) == 0U) || !CanOnline(can))
    {
        S32_Unlock(key);
        return;
    }
    volatile uint32_t *mb = CanMb(can, index);
    const uint32_t code = mb[0] & S32_CAN_CODE_MASK;
    can->base->IFLAG1 = bit;
    /* 邮箱仍为发送态表示此标志不能证明当前请求完成。 */
    if (code == S32_CAN_CODE(12U))
    {
        S32_Unlock(key);
        return;
    }
    const uint32_t tag = slot->tag;
    const bool sent = (code == S32_CAN_TX_IDLE);
    const hal_can_event_t event = sent ? HAL_CAN_EVENT_TX_COMPLETE : HAL_CAN_EVENT_TX_ERROR;
    mb[0] = S32_CAN_TX_IDLE;
    slot->tag = 0U;
    slot->latched |= (uint32_t)event;
    if (!sent) { can->errors |= HAL_CAN_ERR_CONTROLLER; }
    S32_CanMasks(can);
    S32_Unlock(key);
    Deliver(can, index, event, tag, sent ? 0U : HAL_CAN_ERR_CONTROLLER);
}

/** @brief 水位与溢出独立应答，禁止把任一种事件当成取帧完成。 */
static void FifoEvents(hal_can_t *can)
{
    const uint32_t key = S32_Lock();
    CanSlot *slot = &can->slots[CAN_FIFO_SLOT];
    const uint32_t flags = S32_CanFifoFlags(can->base, &can->fifo);
    const uint32_t report = flags & slot->enabled;
    if ((flags & HAL_CAN_EVENT_RX_OVERRUN) != 0U)
    {
        S32_CanCaptureOverflow(can);
        can->overflow_sampled = false;
    }
    /* 轮询溢出在采样时已应答，不能再写一次以免误清新事件。 */
    S32_CanFifoAck(can->base, flags & (slot->enabled | HAL_CAN_EVENT_FIFO_WATERMARK));
    S32_Unlock(key);
    if ((report & HAL_CAN_EVENT_RX_OVERRUN) != 0U)
    {
        Deliver(can, CAN_FIFO_SLOT, HAL_CAN_EVENT_RX_OVERRUN, 0U, HAL_CAN_ERR_RX_OVERRUN);
    }
    if ((report & HAL_CAN_EVENT_FIFO_WATERMARK) != 0U)
    {
        Deliver(can, CAN_FIFO_SLOT, HAL_CAN_EVENT_FIFO_WATERMARK, 0U, 0U);
    }
}

static void Receive(hal_can_t *can, uint32_t index)
{
    const uint32_t key = S32_Lock();
    CanSlot *slot = &can->slots[index];
    const bool ready = (index == CAN_FIFO_SLOT)
        ? ((can->base->ERFSR & FLEXCAN_ERFSR_ERFDA_MASK) != 0U)
        : ((can->base->IFLAG1 & (1UL << index)) != 0U);
    if (!ready || !CanOnline(can))
    {
        S32_Unlock(key);
        return;
    }
    const uint32_t tag = slot->tag;
    hal_can_event_t event;
    if (tag != 0U)
    {
        const hal_status_t status = S32_CanTake(can, index, slot->output);
        if (status == HAL_STATUS_WOULD_BLOCK)
        {
            S32_Unlock(key);
            return;
        }
        event = (status == HAL_STATUS_OK) ? HAL_CAN_EVENT_RX_COMPLETE : HAL_CAN_EVENT_RX_ERROR;
        slot->latched |= (uint32_t)event;
        slot->output = NULL;
        slot->tag = 0U;
    }
    else if (!slot->notified && ((slot->enabled & HAL_CAN_EVENT_RX_AVAILABLE) != 0U))
    {
        slot->notified = true;
        event = HAL_CAN_EVENT_RX_AVAILABLE;
    }
    else
    {
        S32_Unlock(key);
        return;
    }
    S32_CanMasks(can);
    S32_Unlock(key);
    Deliver(can, index, event, tag, (event == HAL_CAN_EVENT_RX_ERROR) ? HAL_CAN_ERR_CONTROLLER : 0U);
}

void S32_CanInterrupt(hal_can_t *can)
{
    const uint32_t key = S32_Lock();
    if ((can->phase != CAN_RUNNING) || can->dispatching)
    {
        S32_Unlock(key);
        return;
    }
    can->dispatching = true;
    S32_Unlock(key);

    Controller(can);
    if (!can->bus_off && !can->recovering)
    {
        const uint32_t pending = can->base->IFLAG1 & can->base->IMASK1;
        for (uint32_t i = 0U; i < CAN_MB_COUNT; ++i)
        {
            if ((pending & (1UL << i)) == 0U) { continue; }
            if (i < CAN_TX_COUNT) { Transmit(can, i); }
            else { Receive(can, i); }
        }
        if (CanHasFifo(can) && (can->slots[CAN_FIFO_SLOT].capacity != 0U))
        {
            FifoEvents(can);
            Receive(can, CAN_FIFO_SLOT);
        }
    }
    const uint32_t end = S32_Lock();
    can->dispatching = false;
    S32_Barrier();
    S32_Unlock(end);
}
