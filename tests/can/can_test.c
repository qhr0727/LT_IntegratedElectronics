/** @brief Windows fibers 在等待队列时交还执行权，直接运行 BSP 原有的无限循环。 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "can_internal.h"
#include "can_callbacks.h"
#include "can_hw.h"
#include "can_lab.h"
#include "can_monitor.h"
#include "board_can.h"

int critical, scheduler, inIsr;
TaskHandle_t currentTask;
static void *mainFiber;
static bool irq[2], started, failStart, failDeinit, failCreate, failArm;
static unsigned int arms, errorsEnabled, txBusy;
static uint32_t esr, lastId;
static uint8_t lastMb, lastData[8];
static Flexcan_Ip_DataInfoType lastInfo;
static Flexcan_Ip_StatusType sendResult;
static Flexcan_Ip_EnhancedIdTableType filters[2];
static Flexcan_Ip_MsgBuffType *rx;
static void (*waitHook)(void);
static TaskHandle_t tasks[4];
static size_t taskCount;

Flexcan_Ip_StateType FlexCAN_State0;
Flexcan_Ip_ConfigType FlexCAN_Config0 = {
    .max_num_mb = 16U, .num_enhanced_ext_id_filters = 2U, .is_enhanced_rx_fifo_needed = true,
    .ctrlOptions = FLEXCAN_IP_BUSOFF_RECOVERY_U32, .transfer_type = FLEXCAN_RXFIFO_USING_INTERRUPTS,
    .flexcanMode = FLEXCAN_NORMAL_MODE, .Callback = Can_EventCallback, .ErrorCallback = Can_ErrorCallback
};

/**
 * @brief 用 Windows 纤程执行实际的 FreeRTOS 任务入口。
 * @param[in] arg 模拟任务的控制块。任务必须阻塞、挂起或自行退出，禁止直接返回。
 */
static VOID WINAPI TaskEntry(void *arg)
{
    TaskHandle_t t = arg;
    t->entry(t->arg);
    assert(0);
}

/**
 * @brief 让指定任务运行至下一次等待，再把执行权交给测试用例。
 * @param[in] t 保存任务执行位置的控制块。
 */
static void Run(TaskHandle_t t)
{
    assert((NULL == currentTask) && !critical && !inIsr && t->fiber);
    currentTask = t;
    SwitchToFiber(t->fiber);
    currentTask = NULL;
    assert(!critical);
}

TaskHandle_t xTaskCreateStatic(void (*fn)(void *), const char *name, size_t depth,
                              void *arg, UBaseType_t priority, StackType_t *stack, StaticTask_t *task)
{
    assert(!scheduler && name && depth && stack && priority < configMAX_PRIORITIES);
    assert(taskCount < ARRAY_SIZE(tasks));
    task->entry = fn;
    task->arg = arg;
    task->fiber = CreateFiber(0, TaskEntry, task);
    assert(task->fiber);
    tasks[taskCount++] = task;
    return task;
}
void vTaskDelete(TaskHandle_t task)
{
    if (!task)
    {
        assert(currentTask);
        currentTask->entry = NULL;
        SwitchToFiber(mainFiber);
        assert(0);
    }
    assert(task && (task != currentTask) && task->fiber);
    DeleteFiber(task->fiber);
    task->fiber = NULL;
}
void vTaskSuspend(TaskHandle_t task) { assert(!task && currentTask); SwitchToFiber(mainFiber); }
void vTaskDelay(TickType_t ticks) { assert(ticks); SwitchToFiber(mainFiber); }

QueueHandle_t xQueueCreateStatic(size_t count, size_t size, uint8_t *data, StaticQueue_t *q)
{
    assert(!scheduler && data && count && size);
    if (failCreate) { return NULL; }
    *q = (StaticQueue_t){data, count, size, 0U, 0U};
    return q;
}
void vQueueDelete(QueueHandle_t q) { assert(!inIsr && q->data); q->data = NULL; }

SemaphoreHandle_t xSemaphoreCreateCountingStatic(uint32_t max, uint32_t count, StaticSemaphore_t *s)
{
    assert(!scheduler && max && count <= max);
    *s = (StaticSemaphore_t){max, count};
    return s;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t ticks)
{
    assert(s && s->max && !inIsr && !critical);
    if (!s->count && ticks && waitHook)
    {
        void (*hook)(void) = waitHook;
        waitHook = NULL;
        hook();
    }
    if (!s->count) { return pdFAIL; }
    --s->count;
    return pdPASS;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t s)
{
    assert(!inIsr && !critical && s->count < s->max);
    ++s->count;
    return pdPASS;
}

BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t s, BaseType_t *woken)
{
    assert(inIsr && woken && s->count < s->max);
    ++s->count;
    *woken = 1;
    return pdPASS;
}

static BaseType_t Push(QueueHandle_t q, const void *item)
{
    assert(q && q->data && !critical);
    if (q->used == q->capacity) { return pdFAIL; }
    memcpy(q->data + ((q->first + q->used) % q->capacity) * q->size, item, q->size);
    ++q->used;
    return pdPASS;
}
BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t ticks)
{
    assert(!inIsr && (0U == ticks));
    return Push(q, item);
}
BaseType_t xQueueSendFromISR(QueueHandle_t q, const void *item, BaseType_t *woken)
{
    assert(inIsr && woken);
    *woken = 1;
    return Push(q, item);
}
BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t ticks)
{
    assert(q && q->data && !inIsr && !critical);
    /* 只在本次模拟阻塞点执行一次钩子，用于精确复现等待期间发生的状态变化。 */
    if ((0U == q->used) && ticks && waitHook)
    {
        void (*hook)(void) = waitHook;
        waitHook = NULL;
        hook();
    }
    while (!q->used && currentTask && ticks)
    {
        SwitchToFiber(mainFiber);
        if ((portMAX_DELAY != ticks) && !q->used) { break; }
    }
    if (!q->used) { return pdFAIL; }
    memcpy(item, q->data + q->first * q->size, q->size);
    q->first = (q->first + 1U) % q->capacity;
    --q->used;
    return pdPASS;
}

void IntCtrl_Ip_DisableIrq(int n) { irq[n] = false; }
void IntCtrl_Ip_EnableIrq(int n) { assert(started); irq[n] = true; }
void IntCtrl_Ip_ClearPending(int n) { assert(!irq[n]); }
int FlexCAN_Ip_Init(uint8 i, Flexcan_Ip_StateType *s, const Flexcan_Ip_ConfigType *cfg)
{
    assert(!i && (&FlexCAN_State0 == s) && (&FlexCAN_Config0 == cfg) && !started);
    return FLEXCAN_STATUS_SUCCESS;
}
int FlexCAN_Ip_ConfigEnhancedRxFifo(uint8 i, const Flexcan_Ip_EnhancedIdTableType *table)
{
    assert(!i && !started);
    memcpy(filters, table, sizeof(filters));
    return FLEXCAN_STATUS_SUCCESS;
}
int FlexCAN_Ip_SetErrorInt(uint8 i, int type, bool enable)
{
    assert(!i && !started && enable);
    errorsEnabled |= 1U << type;
    return FLEXCAN_STATUS_SUCCESS;
}
int FlexCAN_Ip_RxFifo(uint8 i, Flexcan_Ip_MsgBuffType *buffer)
{
    assert(!i && scheduler);
    ++arms;
    if (rx) { return FLEXCAN_STATUS_BUSY; }
    if (failArm) { return FLEXCAN_STATUS_ERROR; }
    rx = buffer;
    FlexCAN_State0.enhancedFifoOutput.pMBmessage = buffer;
    return FLEXCAN_STATUS_SUCCESS;
}
int FlexCAN_Ip_SetStartMode(uint8 i)
{
    assert(!i && rx && !critical && (15U == errorsEnabled));
    if (failStart) { return FLEXCAN_STATUS_ERROR; }
    started = true;
    return FLEXCAN_STATUS_SUCCESS;
}
int FlexCAN_Ip_DisableInterrupts(uint8 i) { assert(!i && !irq[0] && !irq[1]); return 0; }
int FlexCAN_Ip_Deinit(uint8 i)
{
    assert(!i && !critical && !txBusy);
    if (failDeinit) { return FLEXCAN_STATUS_ERROR; }
    started = false;
    rx = NULL;
    return FLEXCAN_STATUS_SUCCESS;
}
uint32_t FlexCAN_Ip_GetErrorStatus(uint8 i) { assert(!i); return esr; }
Flexcan_Ip_StatusType FlexCAN_Ip_Send(uint8 i, uint8 mb, const Flexcan_Ip_DataInfoType *info,
                                      uint32_t id, const uint8_t *data)
{
    assert(!i && started && (critical || inIsr) && (mb == 0U) && !txBusy);
    assert(!info->is_remote && !info->is_polling && info->data_length <= 8U);
    lastId = id;
    lastInfo = *info;
    lastMb = mb;
    memcpy(lastData, data, info->data_length);
    /* ERROR 模拟硬件未接管，BUSY 模拟邮箱仍被占用，两种失败的归还策略不同。 */
    if (FLEXCAN_STATUS_ERROR != sendResult) { txBusy |= 1U << mb; }
    return sendResult;
}
int FlexCAN_Ip_GetTransferStatus(uint8 i, uint8 mb)
{
    assert(!i);
    return (txBusy & (1U << mb)) ? FLEXCAN_STATUS_BUSY : FLEXCAN_STATUS_SUCCESS;
}

/**
 * @brief 以模拟 ISR 上下文调用 CT 的收发回调，检查驱动是否走 FromISR 路径。
 * @param[in] event 要注入的 RTD 事件。
 * @param[in] index TX 邮箱编号或增强 FIFO 标识。
 */
static void Event(Flexcan_Ip_EventType event, uint32_t index)
{
    assert(irq[1] && !critical);
    inIsr = 1;
    FlexCAN_Config0.Callback(0U, event, index, &FlexCAN_State0);
    inIsr = 0;
}
/**
 * @brief 模拟 RTD 在调用 TX 完成回调之前先释放邮箱的顺序。
 * @param[in] mb 完成本次发送的邮箱编号。
 */
static void Finish(uint8_t mb)
{
    txBusy &= ~(1U << mb);
    Event(FLEXCAN_EVENT_TX_COMPLETE, mb);
}
/**
 * @brief 绕过过滤器直接注入 RTD 解码结果，便于构造非法帧和重挂失败。
 * @param[in] id 不含软件标志的 ID。
 * @param[in] cs 模拟的帧控制位。
 * @param[in] len 注入的 RTD 数据字节数。
 */
static void Inject(uint32_t id, uint32_t cs, uint8_t len)
{
    assert(rx && started);
    rx->cs = cs;
    rx->msgId = id;
    rx->dataLen = len;
    for (uint8_t n = 0U; n < len; ++n) { rx->data[n] = (uint8_t)(0x80U + n); }
    rx = NULL;
    Event(FLEXCAN_EVENT_ENHANCED_RXFIFO_COMPLETE, 255U);
}
/**
 * @brief 对扩展数据帧应用驱动生成的两条 ID 规则，命中后只注入一次。
 * @param[in] id 线上的 29 位扩展 ID。
 * @note 该模型验证掩码和比较值，不模拟实际控制器的寄存器时序。
 */
static void Wire(uint32_t id)
{
    for (size_t i = 0U; i < 2U; ++i)
    {
        if ((id & filters[i].id1) == filters[i].id2)
        {
            Inject(id, FLEXCAN_IP_CS_IDE_MASK, 8U);
            return;
        }
    }
}
/**
 * @brief 在队列等待期间插入停机请求，检查活跃调用阻止拆除队列且未长期关中断。
 */
static void WhileWaiting(void)
{
    assert(CAN_BUSY == Can_Deinit(CAN_INSTANCE_0));
    assert(!critical && g_can0.activeCalls);
}
/**
 * @brief 模拟等待容量时 MB0 刚完成，任务恢复执行前总线已进入 Bus Off。
 */
static void OffDuringWait(void)
{
    WhileWaiting();
    Finish(0U);
    esr = 0x20U;
}

/**
 * @brief 验证六帧分发、软件换表、相交规则、异常重挂以及两级队列满时的丢弃范围。
 */
static void TestRx(void)
{
    const Can_SubResources *motor = g_can0.subscribers[0];
    const Can_SubResources *bms = g_can0.subscribers[1];
    const Can_SubResources *debug = g_can0.subscribers[2];
    const uint32_t ids[] = {0x01021005U, 0x01022005U, 0x01021105U, 0x010211FFU, 0x01023005U, 0x01021006U};
    static const Can_Filter overlap[] = {{0U, 0U}, {CAN_EFF_FLAG, CAN_EFF_FLAG}};
    Can_Frame frame = {0};

    for (size_t i = 0; i < ARRAY_SIZE(ids); ++i) { Wire(ids[i]); }
    Run(g_can0.rxTask);
    assert((3U == motor->object->rxCount) && (3U == bms->object->rxCount) &&
           (5U == debug->object->rxCount) && (5U == g_can0.rxCount));
    printf("six input frames: HW=5 Motor=3 BMS=3 Debug=5\n");
    assert(CAN_OK == Can_SetFilters(debug, NULL, 0U));
    for (size_t i = 0; i < 5U; ++i)
    {
        assert(CAN_OK == Can_Read(debug, &frame, 0U));
        assert(((CAN_EFF_FLAG | ids[i]) == frame.can_id) && (8U == frame.len));
        assert((0x80U == frame.data[0]) && (0x87U == frame.data[7]));
    }
    waitHook = WhileWaiting;
    assert(CAN_TIMEOUT == Can_Read(debug, &frame, 2U));
    assert(!waitHook && !g_can0.activeCalls);
    Wire(ids[0]);
    Run(g_can0.rxTask);
    assert(CAN_TIMEOUT == Can_Read(debug, &frame, 0U));
    assert(CAN_OK == Can_SetFilters(debug, overlap, 2U));
    assert(CAN_INVALID_PARAM == Can_SetFilters(debug, NULL, 1U));
    Inject(0x321U, 0U, 1U);
    Run(g_can0.rxTask);
    assert(CAN_OK == Can_Read(debug, &frame, 0U));
    assert((0x321U == frame.can_id) && (1U == frame.len) && !frame.data[1] && !frame.reserved[0]);
    assert(CAN_TIMEOUT == Can_Read(debug, &frame, 0U));

    failArm = true;
    Inject(0x123U, FLEXCAN_IP_CS_RTR_MASK, 0U);
    Run(g_can0.rxTask);
    assert(g_can0.rearmPending && !rx && (1U == g_can0.rxDropCount));
    failArm = false;
    Run(g_can0.rxTask);
    assert(!g_can0.rearmPending && rx);
    assert(CanHw_ArmRx());
    Inject(0x123U, FLEXCAN_IP_MB_EDL_MASK, 1U);
    Inject(0x123U, 0U, 9U);
    assert(3U == g_can0.rxDropCount);
    for (size_t i = 0; i < 33U; ++i) { Wire(ids[0]); }
    assert((4U == g_can0.rxDropCount) && rx);
    Run(g_can0.rxTask);
    assert(motor->object->dropCount && (0U == debug->object->dropCount));
    Wire(ids[1]);
    Run(g_can0.rxTask);
    assert((1U == debug->object->dropCount) && (4U == bms->object->rxCount));
    Event(FLEXCAN_EVENT_ENHANCED_RXFIFO_WATERMARK, 255U);
    Event(FLEXCAN_EVENT_ENHANCED_RXFIFO_OVERFLOW, 255U);
    Event(FLEXCAN_EVENT_ENHANCED_RXFIFO_UNDERFLOW, 255U);
    assert(g_can0.rxWatermarks && g_can0.rxOverflows && g_can0.rxUnderflows);
    printf("RX fan-out, pause, overlap, queue isolation, rearm and FIFO events passed (%u arms)\n", arms);
}

/**
 * @brief 验证帧边界、单邮箱 FIFO 顺序和回绕、Bus Off 恢复以及重复和迟到的完成事件。
 */
static void TestTx(void)
{
    Can_Frame frame = {.can_id = 0x123U, .len = 9U, .data = {1U,2U,3U,4U,5U,6U,7U,8U}};
    assert(CAN_INVALID_PARAM == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    frame.len = 0U;
    frame.can_id = 0x800U;
    assert(CAN_INVALID_PARAM == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    frame.can_id = CAN_RTR_FLAG;
    assert(CAN_INVALID_PARAM == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    frame.can_id = CAN_ERR_FLAG;
    assert(CAN_INVALID_PARAM == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    frame.can_id = 0x123U;
    assert(CAN_OK == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    assert((0x123U == lastId) && !lastInfo.data_length && (FLEXCAN_MSG_ID_STD == lastInfo.msg_id_type));
    frame.can_id = CAN_EFF_FLAG | 0x01051006U;
    frame.len = 8U;
    /* 保留首帧在硬件上，持续改写调用者的缓冲。队首完成后逐个检查帧副本。 */
    for (uint32_t i = 1U; i < CAN_TX_DEPTH; ++i)
    {
        frame.data[0] = (uint8_t)i;
        assert(CAN_OK == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    }
    assert(lastId == 0x123U && txBusy == 1U && g_can0.txUsed == CAN_TX_DEPTH);
    assert(CAN_BUSY == Can_Deinit(CAN_INSTANCE_0));
    assert(CAN_TIMEOUT == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    waitHook = OffDuringWait;
    assert(CAN_BUS_OFF == Can_Write(CAN_INSTANCE_0, &frame, 7U));
    assert(!waitHook && uxSemaphoreGetCount(g_can0.txSlots) == 1U && g_can0.txCount == 1U);
    assert(lastId == 0x01051006U && lastInfo.msg_id_type == FLEXCAN_MSG_ID_EXT && lastData[7] == 8U);
    inIsr = 1;
    FlexCAN_Config0.ErrorCallback(0U, FLEXCAN_EVENT_BUSOFF, 0x22U, &FlexCAN_State0);
    assert(CAN_NOT_READY == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    inIsr = 0;
    assert(g_can0.busOff && (0x22U == g_can0.lastError));
    assert(CAN_BUS_OFF == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    esr = 0U;
    for (uint32_t i = 1U; i <= 3U * CAN_TX_DEPTH; ++i)
    {
        frame.data[0] = (uint8_t)(i + CAN_TX_DEPTH - 1U);
        assert(CAN_OK == Can_Write(CAN_INSTANCE_0, &frame, 0U));
        assert(!g_can0.busOff && !lastMb && lastData[0] == i);
        Event(FLEXCAN_EVENT_TX_COMPLETE, 0U); /* 硬件仍忙，迟到中断不能释放任何槽位。 */
        assert(g_can0.txUsed == CAN_TX_DEPTH && !uxSemaphoreGetCount(g_can0.txSlots));
        Finish(0U);
    }
    for (uint32_t i = 3U * CAN_TX_DEPTH + 1U; i < 4U * CAN_TX_DEPTH; ++i)
    {
        assert(lastData[0] == i);
        Finish(0U);
    }
    Finish(0U);
    Event(FLEXCAN_EVENT_TX_COMPLETE, 127U);
    assert(!g_can0.txPending && !g_can0.txUsed && g_can0.txCount == 4U * CAN_TX_DEPTH);
    assert(uxSemaphoreGetCount(g_can0.txSlots) == CAN_TX_DEPTH);

    /* 首次提交失败可同步退回容量。意外忙的旧中断不能计作已受理帧的完成。 */
    sendResult = FLEXCAN_STATUS_ERROR;
    assert(CAN_ERROR == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    assert(uxSemaphoreGetCount(g_can0.txSlots) == CAN_TX_DEPTH && !g_can0.txPending);
    sendResult = FLEXCAN_STATUS_BUSY;
    assert(CAN_BUSY == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    assert(g_can0.txPending && g_can0.txForeign && !g_can0.txUsed);
    Finish(0U);
    assert(g_can0.txCount == 4U * CAN_TX_DEPTH && !g_can0.txForeign);

    /* 已经返回 CAN_OK 的后续帧必须保留。空总线也由恢复标记唤醒分发任务。 */
    sendResult = FLEXCAN_STATUS_SUCCESS;
    for (uint8_t i = 0U; i < 3U; ++i)
    {
        frame.data[0] = i;
        assert(CAN_OK == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    }
    sendResult = FLEXCAN_STATUS_ERROR;
    Finish(0U);
    assert(CanTx_NeedsRetry() && g_can0.txUsed == 2U && CAN_BUSY == Can_Deinit(CAN_INSTANCE_0));
    assert(CAN_BUSY == Can_Write(CAN_INSTANCE_0, &frame, 0U));
    sendResult = FLEXCAN_STATUS_SUCCESS;
    Run(g_can0.rxTask);
    assert(lastData[0] == 1U && g_can0.txPending && !CanTx_NeedsRetry());
    sendResult = FLEXCAN_STATUS_BUSY;
    Finish(0U);
    assert(g_can0.txForeign && g_can0.txUsed == 1U);
    sendResult = FLEXCAN_STATUS_SUCCESS;
    Finish(0U);
    assert(lastData[0] == 2U && g_can0.txUsed == 1U && !g_can0.txForeign);
    Finish(0U);
    assert(g_can0.txCount == 4U * CAN_TX_DEPTH + 3U && !g_can0.txUsed && !txBusy);
    assert(uxSemaphoreGetCount(g_can0.txSlots) == CAN_TX_DEPTH);
    puts("TX MB0 FIFO order, wrap, timeout, bus-off, duplicate IRQ and recovery passed");
}

/**
 * @brief 运行三个真实的 APP 消费任务，验证阻塞读保护和停机请求后的正常退出。
 */
static void TestMonitors(void)
{
    for (size_t i = 1U; i < taskCount; ++i)
    {
        const CanMonitor *m = tasks[i]->arg;
        const size_t queued = m->subscription->object->queue->used;
        assert(queued);
        Run(tasks[i]);
        assert((queued == m->count) && (CAN_OK == m->status) && (8U == m->last.len));
    }
    assert((3U == g_can0.activeCalls) && (CAN_BUSY == Can_Deinit(CAN_INSTANCE_0)));
    CanLab_RequestStop();
    for (size_t i = 1U; i < taskCount; ++i)
    {
        Run(tasks[i]);
        assert(!tasks[i]->entry);
        DeleteFiber(tasks[i]->fiber);
    }
    assert(!g_can0.activeCalls);
    puts("three real monitor tasks, blocked-read protection and cooperative stop passed");
}

/**
 * @brief 注入创建失败和重叠资源，随后填满订阅表，验证失败路径不占用额外名额。
 */
static void Capacity(void)
{
    static const Can_Filter all = {0U, 0U};
    const Can_SubscribeConfig cfg = {CAN_INSTANCE_0, &all, 1U};
    Can_SubObject objects[9] = {0};
    StaticQueue_t controls[9] = {0};
    Can_Frame frames[9][2] = {0};
    Can_SubResources resources[9];

    for (size_t i = 0U; i < 9U; ++i)
    {
        resources[i] = (Can_SubResources){&objects[i], &controls[i], frames[i], 2U};
    }
    failCreate = true;
    assert(CAN_NO_RESOURCE == Can_Subscribe(&resources[0], &cfg));
    assert(!g_can0.subscriberCount && !objects[0].registered);
    failCreate = false;
    assert(CAN_OK == Can_Subscribe(&resources[0], &cfg));
    assert(CAN_ALREADY_REGISTERED == Can_Subscribe(&resources[0], &cfg));
    Can_SubResources alias = resources[1];
    alias.queueStorage = &frames[0][1];
    assert(CAN_ALREADY_REGISTERED == Can_Subscribe(&alias, &cfg));
    for (size_t i = 1U; i < 8U; ++i) { assert(CAN_OK == Can_Subscribe(&resources[i], &cfg)); }
    assert(CAN_NO_RESOURCE == Can_Subscribe(&resources[8], &cfg));
    scheduler = taskSCHEDULER_RUNNING;
    assert(CAN_BUSY == Can_Subscribe(&resources[8], &cfg));
    Run(g_can0.rxTask);
    assert(CAN_OK == Can_Deinit(CAN_INSTANCE_0));
    assert(!objects[0].registered && !objects[7].registered);
    puts("registration rollback, alias, capacity and teardown passed");
}

int main(int argc, char **argv)
{
    assert(2 == argc);
    mainFiber = ConvertThreadToFiber(NULL);
    assert(mainFiber);
    assert((16U == sizeof(Can_Frame)) && (8U == offsetof(Can_Frame, data)));
    assert(CAN_INVALID_PARAM == Can_Init(CAN_INSTANCE_1, NULL));
    FlexCAN_Config0.num_enhanced_ext_id_filters = 1U;
    assert(CAN_ERROR == BoardCan_Init());
    FlexCAN_Config0.num_enhanced_ext_id_filters = 2U;
    assert(CAN_OK == BoardCan_Init());
    assert(CAN_BUSY == BoardCan_Init());
    assert(!irq[0] && !irq[1] && !rx);
    assert((5U == filters[0].id2) && (255U == filters[1].id2));
    for (size_t i = 0U; i < 2U; ++i)
    {
        assert((255U == filters[i].id1) && filters[i].isExtendedFrame && filters[i].rtr1 && !filters[i].rtr2);
    }
    if (0 == strcmp(argv[1], "capacity"))
    {
        Capacity();
        return 0;
    }
    assert(pdPASS == MotorCan_Init());
    assert(pdPASS == BmsCan_Init());
    assert(pdPASS == DebugCan_Init());
    assert(pdFAIL == MotorCan_Init());
    assert((4U == taskCount) && (3U == g_can0.subscriberCount));
    scheduler = taskSCHEDULER_RUNNING;
    failStart = (0 == strcmp(argv[1], "start-failure"));
    Run(g_can0.rxTask);
    if (failStart)
    {
        assert((CAN_FAULT == g_can0.state) && !irq[0] && !irq[1]);
        assert(CAN_OK == Can_Deinit(CAN_INSTANCE_0));
        puts("start failure and shutdown passed");
        return 0;
    }
    assert((CAN_RUNNING == g_can0.state) && irq[0] && irq[1] && rx);
    TestRx();
    TestTx();
    TestMonitors();
    failDeinit = true;
    assert(CAN_ERROR == Can_Deinit(CAN_INSTANCE_0));
    assert(!irq[0] && !irq[1] && (CAN_FAULT == g_can0.state));
    failDeinit = false;
    assert(CAN_OK == Can_Deinit(CAN_INSTANCE_0));
    assert(CAN_NOT_INITIALIZED == Can_Deinit(CAN_INSTANCE_0));
    assert(!started && !rx && !critical);
    puts("shutdown retry passed");
    return 0;
}
