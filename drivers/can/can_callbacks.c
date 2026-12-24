/**
 * @file can_callbacks.c
 * @brief 处理 HAL 的单帧完成、硬件积压及总线事件。订阅匹配只在分发任务中执行。
 */
#include "can_internal.h"
#include <string.h>

bool CanRx_Arm(Can_Device *dev, uint16_t index)
{
    Can_RxSlot *slot = &dev->rx[index];
    slot->tag = Can_NextTag(dev);
    const hal_status_t result = (dev->rxType == HAL_CAN_RX_FIFO) ?
        hal_can_receive_fifo(dev->hal, index, &slot->frame, slot->tag) :
        hal_can_receive_buffer(dev->hal, index, &slot->frame, slot->tag);
    if (result == HAL_STATUS_OK) { return true; }
    slot->tag = 0U;
    ++dev->stats.errorCount;
    return false;
}

/** @brief 从已归还的 HAL 缓冲中复制有效载荷。即使 ID 命中，也不接收远程帧。 */
static bool Decode(const Can_Device *dev, const hal_can_frame_t *in, Can_Frame *out)
{
    if (in->id_type == HAL_CAN_ID_STANDARD)
    {
        if (in->id > CAN_SFF_MASK) { return false; }
        out->can_id = in->id;
    }
    else if (in->id_type == HAL_CAN_ID_EXTENDED)
    {
        if (in->id > CAN_EFF_MASK) { return false; }
        out->can_id = in->id | CAN_EFF_FLAG;
    }
    else { return false; }

    const bool fd = in->type != HAL_CAN_FRAME_CLASSIC_DATA;
    if (fd)
    {
#if CAN_ENABLE_FD
        if ((dev->protocol == HAL_CAN_CLASSIC) ||
            ((in->type != HAL_CAN_FRAME_FD) && (in->type != HAL_CAN_FRAME_FD_BRS)) ||
            ((in->type == HAL_CAN_FRAME_FD_BRS) && (dev->protocol != HAL_CAN_FD_BRS)))
        {
            return false;
        }
        out->flags = CAN_FRAME_FD;
        if (in->type == HAL_CAN_FRAME_FD_BRS) { out->flags |= CAN_FRAME_BRS; }
        if (in->esi) { out->flags |= CAN_FRAME_ESI; }
#else
        (void)dev;
        return false;
#endif
    }
    if (!Can_Length(in->len, fd)) { return false; }
    out->len = in->len;
    memcpy(out->data, in->data, in->len);
    return true;
}

/** @brief 无有效帧可投递时也能唤醒任务。若公共队列已满，任务已有待处理数据。 */
static void Wake(Can_Device *dev, BaseType_t *woken)
{
    const Can_Frame marker = { .can_id = CAN_ERR_FLAG };
    (void)xQueueSendFromISR(dev->rxQueue, &marker, woken);
}

/** @brief 独立接收邮箱仅在读取时锁存覆盖事件，记录后清除该位，不影响新帧交付。 */
static void CheckOverrun(Can_Device *dev, hal_can_endpoint_t source)
{
    uint32_t flags;
    if (hal_can_get_status_flags(dev->hal, source, &flags) != HAL_STATUS_OK)
    {
        ++dev->stats.errorCount;
        return;
    }
    if ((flags & HAL_CAN_EVENT_RX_OVERRUN) == 0U) { return; }
    ++dev->stats.errorCount;
    dev->stats.lastError = HAL_CAN_ERR_RX_OVERRUN;
    if (hal_can_clear_status_flags(dev->hal, source, HAL_CAN_EVENT_RX_OVERRUN) == HAL_STATUS_OK)
    {
        ++dev->stats.rxOverflows;
    }
}

/** @brief 先复制、再重挂，最后投递。无效帧、接收错误和队满都不能终止后续接收。 */
static void Receive(Can_Device *dev, const hal_can_event_info_t *info, BaseType_t *woken)
{
    const uint16_t index = info->source.index;
    if ((info->source.type != dev->rxType) || (index >= dev->rxEndpointCount) ||
        (info->tag == 0U) || (info->tag != dev->rx[index].tag))
    {
        ++dev->stats.errorCount;
        return;
    }
    Can_Frame frame = {0};
    dev->rx[index].tag = 0U;
    bool valid = false;
    if (info->event == HAL_CAN_EVENT_RX_COMPLETE)
    {
        ++dev->stats.rxCount;
        valid = Decode(dev, &dev->rx[index].frame, &frame);
    }
    else
    {
        dev->stats.lastError = info->errors;
        ++dev->stats.errorCount;
    }
    if (dev->rxType == HAL_CAN_RX_BUFFER) { CheckOverrun(dev, info->source); }
    const bool armed = CanRx_Arm(dev, index);
    if (valid)
    {
        if (xQueueSendFromISR(dev->rxQueue, &frame, woken) != pdPASS) { ++dev->stats.rxDropCount; }
    }
    else
    {
        ++dev->stats.rxDropCount;
        if (!armed) { Wake(dev, woken); }
    }
}

/** @brief Bus-Off 一次终止全部在途请求。未得到成功确认的队首不能自动重发。 */
static void BusOff(Can_Device *dev, uint32_t errors, BaseType_t *woken)
{
    dev->stats.busOff = true;
    dev->stats.lastError = errors;
    ++dev->stats.busOffCount;
    ++dev->stats.errorCount;
    for (uint16_t i = 0U; i < dev->rxEndpointCount; ++i) { dev->rx[i].tag = 0U; }
    if (dev->txTag != 0U) { CanTx_FinishFromISR(dev, false, woken); }
    Wake(dev, woken);
}

void Can_Callback(hal_can_t *handle, const hal_can_event_info_t *info, void *context)
{
    Can_Device *dev = context;
    if ((dev == NULL) || (info == NULL) || (handle != dev->hal) ||
        ((dev->state != CAN_RUNNING) && (dev->state != CAN_STARTING)) ||
        (xPortIsInsideInterrupt() == pdFALSE))
    {
        return;
    }

    BaseType_t woken = pdFALSE;
    const bool controller = (info->source.type == HAL_CAN_CONTROLLER) && (info->source.index == 0U);
    const bool fifo = (dev->rxType == HAL_CAN_RX_FIFO) &&
                      (info->source.type == HAL_CAN_RX_FIFO) && (info->source.index == 0U);
    switch (info->event)
    {
        case HAL_CAN_EVENT_RX_COMPLETE:
        case HAL_CAN_EVENT_RX_ERROR:
            Receive(dev, info, &woken);
            break;
        case HAL_CAN_EVENT_TX_COMPLETE:
        case HAL_CAN_EVENT_TX_ERROR:
            if ((info->source.type != HAL_CAN_TX_BUFFER) || (info->source.index != 0U) ||
                (info->tag == 0U) || (info->tag != dev->txTag))
            {
                ++dev->stats.errorCount;
                break;
            }
            if (info->event == HAL_CAN_EVENT_TX_ERROR)
            {
                ++dev->stats.errorCount;
                dev->stats.lastError = info->errors;
            }
            CanTx_FinishFromISR(dev, info->event == HAL_CAN_EVENT_TX_COMPLETE, &woken);
            if ((dev->stats.txUsed != 0U) && (dev->txTag == 0U)) { Wake(dev, &woken); }
            break;
        case HAL_CAN_EVENT_BUS_OFF:
            if (controller) { BusOff(dev, info->errors, &woken); }
            break;
        case HAL_CAN_EVENT_RECOVERED:
            if (controller && dev->stats.busOff) { Wake(dev, &woken); }
            break;
        case HAL_CAN_EVENT_FIFO_WATERMARK:
            if (fifo) { ++dev->stats.rxWatermarks; }
            break;
        case HAL_CAN_EVENT_RX_OVERRUN:
            if (!fifo) { break; }
            ++dev->stats.rxOverflows;
            ++dev->stats.errorCount;
            dev->stats.lastError = info->errors;
            break;
        case HAL_CAN_EVENT_BUS_ERROR:
            if (controller)
            {
                ++dev->stats.errorCount;
                dev->stats.lastError = info->errors;
            }
            break;
        default:
            ++dev->stats.errorCount;
            break;
    }
    portYIELD_FROM_ISR(woken);
}
