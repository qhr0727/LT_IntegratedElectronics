/** @file can_callbacks.c
 *  @brief CT 回调入口。只搬运当前帧、重挂接收、归还 MB 和记录异常。
 */
#include "can_callbacks.h"
#include "can_hw.h"
#include "can_internal.h"
#include "FlexCAN_Ip_Sa_PBcfg.h"

/**
 * @brief 确认事件来自本实例的 RTD 状态对象，且允许使用 FreeRTOS 的 ISR 接口。
 * @param[in] instance RTD 回调报告的硬件通道号。
 * @param[in] state RTD 初始化时绑定的状态对象。
 * @return 仅在启动或运行阶段、实例和状态匹配且处于中断上下文时返回 true。
 * @note 开启 NVIC 到 CanHw_Start 返回之间就可能收到第一帧。停机后的迟到事件必须忽略。
 */
static bool ActiveCallback(uint8 instance, const Flexcan_Ip_StateType *state)
{
    return ((0U == instance) && (&FlexCAN_State0 == state) &&
            ((CAN_RUNNING == g_can0.state) || (CAN_STARTING == g_can0.state)) &&
            (pdFALSE != xPortIsInsideInterrupt()));
}

/**
 * @brief 将本次 FIFO 接收结果复制到公共队列，并为下一帧重新挂接静态缓冲。
 * @param[in,out] woken 公共队列唤醒更高优先级任务时由 FreeRTOS 置位。
 * @note RTD 在进入完成回调前已把 FIFO 接收状态设为 IDLE。这里每次处理一帧，APP 匹配由任务完成。
 */
static void ReceiveFromISR(BaseType_t *woken)
{
    Can_Frame frame;
    /* s_rxBuffer 会被下一次接收覆盖。先转换为局部副本，再把缓冲交还给 RTD。 */
    const bool valid = CanHw_Decode(&frame);
    ++g_can0.rxCount;
    if (valid && (g_can0.trace != NULL)) { g_can0.trace(CAN_TRACE_RX, &frame); }

    /* 先复制 RTD 的单帧缓冲再重挂。即便公共队列已满也必须继续接收。 */
    g_can0.rearmPending = !CanHw_ArmRx();
    if (g_can0.rearmPending)
    {
        ++g_can0.errorCount;
    }
    if (!valid)
    {
        ++g_can0.rxDropCount;
        if (!g_can0.rearmPending)
        {
            return;
        }
        /* 无有效帧唤醒分发任务时，放入仅供内部恢复使用的标记。 */
        frame = (Can_Frame){.can_id = CAN_ERR_FLAG};
    }
    /* 公共队列已满时已有数据可唤醒任务。恢复标记若未入队，不再把同一无效帧重复计丢。 */
    if ((pdPASS != xQueueSendFromISR(g_can0.rxQueue, &frame, woken)) && valid)
    {
        ++g_can0.rxDropCount;
    }
}

/**
 * @brief 由 CAN0_ORED_0_31_MB_IRQHandler 经 RTD 调用，处理 FIFO 和发送 MB 事件。
 * @param[in] instance 触发事件的 FlexCAN 实例号。
 * @param[in] eventType 由 RTD 解码的收发或 FIFO 状态事件。
 * @param[in] buffIdx 发送完成时为 MB 编号，增强 FIFO 事件使用专用标识，不能当成帧数。
 * @param[in] state 触发回调的 RTD 状态对象，借用期间只读。
 */
void Can_EventCallback(uint8 instance, Flexcan_Ip_EventType eventType,
                       uint32 buffIdx, const Flexcan_Ip_StateType *state)
{
    BaseType_t woken = pdFALSE;
    if (!ActiveCallback(instance, state))
    {
        return;
    }
    /* 有新的收发完成事件时核实硬件是否已经恢复，避免仅凭历史 Bus Off 标志阻止发送。 */
    if (g_can0.busOff && ((FLEXCAN_EVENT_ENHANCED_RXFIFO_COMPLETE == eventType) ||
                          (FLEXCAN_EVENT_TX_COMPLETE == eventType)))
    {
        g_can0.busOff = CanHw_IsBusOff();
    }
    switch (eventType)
    {
        case FLEXCAN_EVENT_ENHANCED_RXFIFO_COMPLETE:
            ReceiveFromISR(&woken);
            break;
        case FLEXCAN_EVENT_TX_COMPLETE:
            CanTx_CompleteFromISR(buffIdx, &woken);
            break;
        /* 水位表示 FIFO 有积压。正常取帧由 COMPLETE 处理，在此再次读取会重复消费。 */
        case FLEXCAN_EVENT_ENHANCED_RXFIFO_WATERMARK:
            ++g_can0.rxWatermarks;
            break;
        case FLEXCAN_EVENT_ENHANCED_RXFIFO_OVERFLOW:
            ++g_can0.rxOverflows;
            ++g_can0.errorCount;
            break;
        case FLEXCAN_EVENT_ENHANCED_RXFIFO_UNDERFLOW:
            ++g_can0.rxUnderflows;
            ++g_can0.errorCount;
            break;
        default:
            ++g_can0.errorCount;
            break;
    }
    /* 收帧可能唤醒分发任务，归还 MB 可能唤醒发送任务。统一在回调末尾请求调度。 */
    portYIELD_FROM_ISR(woken);
}

/**
 * @brief 由 CAN0_ORED_IRQHandler 经 RTD 上报错误，记录原始状态并标记 Bus Off。
 * @param[in] instance 出错的硬件通道号。
 * @param[in] eventType 总线错误、收发警告、Bus Off 或存储器错误等事件。
 * @param[in] errorStatus 当前事件对应的 RTD 状态值，具体含义取决于事件类型。
 * @param[in] state 触发事件的 RTD 状态对象。
 * @note 已提交帧可能在自动恢复后继续发送。错误回调不能把所有在途邮箱直接放回空闲队列。
 */
void Can_ErrorCallback(uint8 instance, Flexcan_Ip_EventType eventType,
                       uint32 errorStatus, const Flexcan_Ip_StateType *state)
{
    if (ActiveCallback(instance, state))
    {
        g_can0.lastError = errorStatus;
        ++g_can0.errorCount;
        if (FLEXCAN_EVENT_BUSOFF == eventType)
        {
            g_can0.busOff = true;
        }
    }
}
