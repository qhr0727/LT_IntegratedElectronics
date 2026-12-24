/** @file can_tx.c
 *  @brief 多任务按入队顺序提交帧，MB0 完成中断驱动静态 FIFO 续发。
 */
#include "can_internal.h"
#include "can_hw.h"

/**
 * @brief 在申请发送容量前检查帧类型、ID 位宽和载荷长度。
 * @param[in] frame 待发送的经典 CAN 数据帧，允许零字节载荷。
 * @return 标准 ID 不超过 0x7FF，或使用 EFF 标志表示扩展 ID，且其他字段合法时返回 true。
 */
static bool ValidFrame(const Can_Frame *frame)
{
    return ((NULL != frame) && (frame->len <= CAN_MAX_DLEN) &&
            (0U == (frame->can_id & (CAN_RTR_FLAG | CAN_ERR_FLAG))) &&
            ((0U != (frame->can_id & CAN_EFF_FLAG)) || (frame->can_id <= CAN_SFF_MASK)));
}

/**
 * @brief 读取 FLTCONF 并更新最近一次总线状态，识别硬件自动恢复。
 * @pre 任务已进入临界区，避免与 CAN 错误回调同时修改 busOff。
 * @return true 表示当前不可提交新帧。恢复时仍保留已有 MB 的归属。
 */
static bool BusOff(void)
{
    g_can0.busOff = CanHw_IsBusOff();
    return g_can0.busOff;
}

/**
 * @brief 将唯一队首交给 MB0。仅在任务临界区或同优先级 CAN ISR 中调用。
 * @param[in] first true 表示刚从空队列启动，失败时调用者还可以撤销本次入队。
 * @return 本次 RTD 提交结果。续发失败时保留之前已经向 APP 确认受理的队首。
 */
static Can_Status StartHead(bool first)
{
    bool owned = false;
    const Can_Frame *head = &g_can0.txFifo[g_can0.txHead];
    const Can_Status status = CanHw_Send(0U, head, &owned);
    g_can0.txPending = owned ? 1U : 0U;
    if (status == CAN_OK)
    {
        if (g_can0.trace != NULL) { g_can0.trace(CAN_TRACE_STARTED, head); }
    }
    else
    {
        ++g_can0.errorCount;
        /* BUSY 表示之前的硬件占用。其他错误若发生在 RTD 已装载后，不重复发送已受理帧。 */
        g_can0.txForeign = owned && (first || (status == CAN_BUSY));
    }
    return status;
}

void CanTx_Retry(void)
{
    if (CanTx_NeedsRetry() && !BusOff())
    {
        (void)StartHead(false);
    }
}

/**
 * @brief 在容量已预留的前提下复制整帧，原子完成入队和空队列的首次启动。
 * @param[in] frame 调用任务提供的帧。
 * @return 首帧提交失败时撤销本次入队。后续帧由发送完成中断按顺序启动。
 * @pre 已进入任务临界区。等待许可后必须重新检查总线状态。
 */
static Can_Status Enqueue(const Can_Frame *frame)
{
    if (BusOff()) { return CAN_BUS_OFF; }
    if (g_can0.txForeign || CanTx_NeedsRetry()) { return CAN_BUSY; }
    if (g_can0.txUsed >= CAN_TX_DEPTH)
    {
        ++g_can0.errorCount;
        return CAN_ERROR;
    }

    const uint32_t tail = (g_can0.txHead + g_can0.txUsed) % CAN_TX_DEPTH;
    g_can0.txFifo[tail] = *frame;
    ++g_can0.txUsed;
    if (g_can0.trace != NULL) { g_can0.trace(CAN_TRACE_QUEUED, &g_can0.txFifo[tail]); }
    if (g_can0.txUsed > 1U) { return CAN_OK; }

    const Can_Status status = StartHead(true);
    if (status != CAN_OK) { --g_can0.txUsed; }
    return status;
}

/**
 * @brief 等待一个 FIFO 槽位，在短临界区内按实际入队顺序受理发送。
 * @param[in] instance 仅支持 CAN_INSTANCE_0。
 * @param[in] frame 有效经典 CAN 数据帧，返回时调用者可重用原缓冲。
 * @param[in] timeout 等待容量的最长 tick 数，零表示立即尝试。
 * @return CAN_OK 表示驱动接管了副本。队满超时返回 CAN_TIMEOUT，检测到脱离返回 CAN_BUS_OFF。
 * @note 等待容量时不关中断。activeCalls 防止等待期间停机，入队成功后由 txUsed 保护。
 */
Can_Status Can_Write(Can_Instance instance, const Can_Frame *frame, TickType_t timeout)
{
    if ((CAN_INSTANCE_0 != instance) || !ValidFrame(frame)) { return CAN_INVALID_PARAM; }
    Can_Status status = Can_BeginIo();
    if (status != CAN_OK) { return status; }

    taskENTER_CRITICAL();
    const bool off = BusOff();
    taskEXIT_CRITICAL();
    if (off)
    {
        status = CAN_BUS_OFF;
    }
    else if (xSemaphoreTake(g_can0.txSlots, timeout) != pdPASS)
    {
        taskENTER_CRITICAL();
        status = BusOff() ? CAN_BUS_OFF : CAN_TIMEOUT;
        taskEXIT_CRITICAL();
    }
    else
    {
        taskENTER_CRITICAL();
        status = Enqueue(frame);
        taskEXIT_CRITICAL();
        /* 成功的许可由完成中断释放，失败的许可由当前任务原路归还。 */
        if ((status != CAN_OK) && (xSemaphoreGive(g_can0.txSlots) != pdPASS))
        {
            taskENTER_CRITICAL();
            ++g_can0.errorCount;
            taskEXIT_CRITICAL();
            status = CAN_ERROR;
        }
    }
    Can_EndIo();
    return status;
}

/**
 * @brief 完成一次 MB0 发送，释放一个槽位，并在退出中断前装载下一帧。
 * @param[in] mb RTD 完成事件中的物理邮箱编号。
 * @param[in,out] woken 累积容量释放及恢复通知唤醒的任务，外层统一请求调度。
 * @note 重复、越界或 RTD 仍忙的事件不能移动队首。一次中断最多续发一帧。
 */
void CanTx_CompleteFromISR(uint32_t mb, BaseType_t *woken)
{
    if ((mb != 0U) || (g_can0.txPending == 0U) || !CanHw_TxIdle(0U))
    {
        ++g_can0.errorCount;
        return;
    }
    g_can0.txPending = 0U;
    if (g_can0.txForeign)
    {
        /* 旧占用的完成事件只解除隔离，不消耗当前 FIFO 的容量和完成计数。 */
        g_can0.txForeign = false;
    }
    else
    {
        if (g_can0.txUsed == 0U) { ++g_can0.errorCount; return; }
        if (g_can0.trace != NULL) { g_can0.trace(CAN_TRACE_DONE, &g_can0.txFifo[g_can0.txHead]); }
        g_can0.txHead = (g_can0.txHead + 1U) % CAN_TX_DEPTH;
        --g_can0.txUsed;
        ++g_can0.txCount;
        if (xSemaphoreGiveFromISR(g_can0.txSlots, woken) != pdPASS) { ++g_can0.errorCount; }
    }
    if (g_can0.txUsed == 0U) { return; }
    if (!g_can0.busOff) { (void)StartHead(false); }
    if (CanTx_NeedsRetry())
    {
        /* 无后续完成中断可驱动恢复时唤醒 Can0Rx。公共队列已满则任务本就有数据可读。 */
        const Can_Frame wake = {.can_id = CAN_ERR_FLAG};
        (void)xQueueSendFromISR(g_can0.rxQueue, &wake, woken);
    }
}
