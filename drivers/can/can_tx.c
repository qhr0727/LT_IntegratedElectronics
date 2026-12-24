/**
 * @file can_tx.c
 * @brief 单发送邮箱、静态整帧 FIFO 和完成中断续发。写入者只等待容量。
 */
#include "can_internal.h"
#include <string.h>

/** @brief 检查帧格式和数据长度。短 FD 帧由显式标志区分，不自动补齐数据。 */
static bool ValidFrame(const Can_Device *dev, const Can_Frame *frame)
{
    if (!Can_DataId(frame->can_id)) { return false; }
#if CAN_ENABLE_FD
    const bool fd = (frame->flags & CAN_FRAME_FD) != 0U;
    const bool brs = (frame->flags & CAN_FRAME_BRS) != 0U;
    if (((frame->flags & ~(CAN_FRAME_FD | CAN_FRAME_BRS)) != 0U) ||
        (fd && (dev->protocol == HAL_CAN_CLASSIC)) ||
        (brs && (!fd || (dev->protocol != HAL_CAN_FD_BRS))))
    {
        return false;
    }
    return Can_Length(frame->len, fd);
#else
    (void)dev;
    return Can_Length(frame->len, false);
#endif
}

/** @brief 在临界区检查即时状态。硬件可先于 Bus-Off 回调变化，此时不能提前归还旧请求。 */
static Can_Status Writable(const Can_Device *dev)
{
    if (dev->state != CAN_RUNNING) { return CAN_ERROR; }
    if (dev->stats.busOff) { return CAN_BUS_OFF; }
    hal_can_bus_state_t state;
    if (hal_can_get_bus_state(dev->hal, &state) != HAL_STATUS_OK) { return CAN_ERROR; }
    return ((state == HAL_CAN_BUS_OFF) || (state == HAL_CAN_BUS_RECOVERING)) ? CAN_BUS_OFF : CAN_OK;
}

/** @brief 仅在无在途请求时装载队首，提交前发布请求号，避免抢先到达的完成事件被覆盖。 */
static Can_Status StartHead(Can_Device *dev)
{
    const Can_Frame *head = &dev->txFifo[dev->txHead];
    hal_can_frame_t *out = &dev->txFrame;
    out->id = head->can_id & CAN_EFF_MASK;
    out->id_type = ((head->can_id & CAN_EFF_FLAG) != 0U) ? HAL_CAN_ID_EXTENDED : HAL_CAN_ID_STANDARD;
    out->type = HAL_CAN_FRAME_CLASSIC_DATA;
#if CAN_ENABLE_FD
    if ((head->flags & CAN_FRAME_FD) != 0U)
    {
        out->type = ((head->flags & CAN_FRAME_BRS) != 0U) ? HAL_CAN_FRAME_FD_BRS : HAL_CAN_FRAME_FD;
    }
#endif
    out->len = head->len;
    memcpy(out->data, head->data, out->len);
    dev->txTag = Can_NextTag(dev);
    const hal_status_t result = hal_can_send_buffer(dev->hal, 0U, out, dev->txTag);
    if (result == HAL_STATUS_OK) { return CAN_OK; }

    /* HAL 拒绝时未取得所有权。首帧由写入者退回容量，续发保留原队首。 */
    dev->txTag = 0U;
    ++dev->stats.errorCount;
    if (result == HAL_STATUS_BUSY) { return CAN_BUSY; }
    if ((result == HAL_STATUS_NOT_SUPPORTED) || (result == HAL_STATUS_INVALID_PARAM))
    {
        return CAN_NOT_SUPPORTED;
    }
    if (result == HAL_STATUS_NOT_READY)
    {
        return (Writable(dev) == CAN_BUS_OFF) ? CAN_BUS_OFF : CAN_NOT_READY;
    }
    return CAN_ERROR;
}

/** @brief 移除已终止或已确认不受支持的队首，由相应上下文归还容量。 */
static void Retire(Can_Device *dev, bool success)
{
    dev->txTag = 0U;
    dev->txHead = (dev->txHead + 1U) % CAN_TX_DEPTH;
    --dev->stats.txUsed;
    if (success) { ++dev->stats.txCount; }
    else { ++dev->stats.txFailed; }
}

bool CanTx_Retry(Can_Device *dev)
{
    if ((dev->stats.txUsed != 0U) && (dev->txTag == 0U) && (Writable(dev) == CAN_OK) &&
        (StartHead(dev) == CAN_NOT_SUPPORTED))
    {
        Retire(dev, false);
        return true;
    }
    return false;
}

/** @brief 预留容量后再次检查总线，按进入临界区的实际顺序入队。 */
static Can_Status Enqueue(Can_Device *dev, const Can_Frame *frame)
{
    const Can_Status ready = Writable(dev);
    if (ready != CAN_OK) { return ready; }
    if ((dev->stats.txUsed != 0U) && (dev->txTag == 0U)) { return CAN_BUSY; }
    if (dev->stats.txUsed >= CAN_TX_DEPTH) { return CAN_ERROR; }
    const uint32_t tail = (dev->txHead + dev->stats.txUsed) % CAN_TX_DEPTH;
    dev->txFifo[tail] = *frame;
    ++dev->stats.txUsed;
    if (dev->stats.txUsed > 1U) { return CAN_OK; }
    const Can_Status status = StartHead(dev);
    if (status != CAN_OK) { --dev->stats.txUsed; }
    return status;
}

Can_Status Can_Write(Can_Instance instance, const Can_Frame *frame, TickType_t timeout)
{
    Can_Device *dev = CanHw_Find(instance);
    if ((dev == NULL) || (frame == NULL) || !ValidFrame(dev, frame)) { return CAN_INVALID_PARAM; }
    Can_Status status = Can_BeginIo(dev);
    if (status != CAN_OK) { return status; }

    taskENTER_CRITICAL();
    status = Writable(dev);
    taskEXIT_CRITICAL();
    if (status == CAN_OK)
    {
        if (xSemaphoreTake(dev->txSlots, timeout) == pdPASS)
        {
            taskENTER_CRITICAL();
            status = Enqueue(dev, frame);
            taskEXIT_CRITICAL();
            if ((status != CAN_OK) && (xSemaphoreGive(dev->txSlots) != pdPASS))
            {
                taskENTER_CRITICAL();
                ++dev->stats.errorCount;
                taskEXIT_CRITICAL();
                status = CAN_ERROR;
            }
        }
        else
        {
            taskENTER_CRITICAL();
            status = Writable(dev);
            taskEXIT_CRITICAL();
            if (status == CAN_OK) { status = CAN_TIMEOUT; }
        }
    }
    Can_EndIo(dev);
    return status;
}

void CanTx_FinishFromISR(Can_Device *dev, bool success, BaseType_t *woken)
{
    Retire(dev, success);
    if (xSemaphoreGiveFromISR(dev->txSlots, woken) != pdPASS) { ++dev->stats.errorCount; }
    /* 一次中断最多装载一次。永久拒绝的帧不能阻塞后续队列，后续工作由任务接手。 */
    if (!dev->stats.busOff && (dev->stats.txUsed != 0U) && (StartHead(dev) == CAN_NOT_SUPPORTED))
    {
        Retire(dev, false);
        if (xSemaphoreGiveFromISR(dev->txSlots, woken) != pdPASS) { ++dev->stats.errorCount; }
    }
}
