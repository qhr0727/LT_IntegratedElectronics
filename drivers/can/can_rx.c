/**
 * @file can_rx.c
 * @brief 订阅资源注册、按帧读取和接收任务的软件过滤分发。
 */
#include "can_internal.h"

typedef struct
{
    const void *ptr;
    size_t bytes;
} Can_Region;

enum { SUB_REGIONS = 4 };

/** @brief 描述符、运行对象、内核控制块和实际帧存储在注册后均须独占。 */
static void Regions(const Can_SubResources *r, Can_Region *out)
{
    out[0] = (Can_Region){r, sizeof(*r)};
    out[1] = (Can_Region){r->object, sizeof(*r->object)};
    out[2] = (Can_Region){r->queueControl, sizeof(*r->queueControl)};
    out[3] = (Can_Region){r->queueStorage, r->queueDepth * sizeof(Can_Frame)};
}

/** @brief 只比较起点之差，允许两个存储区首尾相邻。 */
static bool Overlap(Can_Region a, Can_Region b)
{
    const uintptr_t x = (uintptr_t)a.ptr;
    const uintptr_t y = (uintptr_t)b.ptr;
    return (x <= y) ? ((y - x) < a.bytes) : ((x - y) < b.bytes);
}

/** @brief 校验资源范围及同一描述符内部的冲突，再跨全部逻辑总线检查已占用的存储。 */
static Can_Status CheckResources(const Can_SubResources *r)
{
    if ((r == NULL) || (r->object == NULL) || (r->queueControl == NULL) ||
        (r->queueStorage == NULL) || (r->queueDepth == 0U) ||
        (r->queueDepth > (UINTPTR_MAX - (uintptr_t)r->queueStorage) / sizeof(Can_Frame)))
    {
        return CAN_INVALID_PARAM;
    }
    Can_Region ours[SUB_REGIONS];
    Regions(r, ours);
    for (size_t i = 0U; i < SUB_REGIONS; ++i)
    {
        if ((ours[i].bytes - 1U) > UINTPTR_MAX - (uintptr_t)ours[i].ptr) { return CAN_INVALID_PARAM; }
        for (size_t j = 0U; j < i; ++j)
        {
            if (Overlap(ours[i], ours[j])) { return CAN_INVALID_PARAM; }
        }
    }
    for (size_t n = 0U; n < CanHw_Count(); ++n)
    {
        const Can_Device *dev = CanHw_Find((Can_Instance)n);
        for (size_t s = 0U; s < dev->subscriberCount; ++s)
        {
            Can_Region other[SUB_REGIONS];
            Regions(dev->subscribers[s], other);
            for (size_t i = 0U; i < SUB_REGIONS; ++i)
            {
                for (size_t j = 0U; j < SUB_REGIONS; ++j)
                {
                    if (Overlap(ours[i], other[j])) { return CAN_ALREADY_REGISTERED; }
                }
            }
        }
    }
    return CAN_OK;
}

/** @brief 检查非空软件过滤表。暂停分发使用的空表由换表接口单独处理。 */
static bool ValidFilters(const Can_Filter *filters, size_t count)
{
    if ((filters == NULL) || (count == 0U) ||
        (count > (UINTPTR_MAX - (uintptr_t)filters) / sizeof(*filters)))
    {
        return false;
    }
    for (size_t i = 0U; i < count; ++i)
    {
        if (!Can_DataId(filters[i].can_id)) { return false; }
    }
    return true;
}

Can_Status Can_Subscribe(const Can_SubResources *resources, const Can_SubscribeConfig *config)
{
    if ((config == NULL) || (resources == NULL)) { return CAN_INVALID_PARAM; }
    Can_Device *dev = CanHw_Find(config->canInstance);
    if (dev == NULL) { return CAN_INVALID_PARAM; }
    if ((xPortIsInsideInterrupt() != pdFALSE) || (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED))
    {
        return CAN_BUSY;
    }
    if (!ValidFilters(config->filters, config->filterCount)) { return CAN_INVALID_PARAM; }
    if (dev->state != CAN_PREPARED) { return CAN_NOT_INITIALIZED; }
    const Can_Status status = CheckResources(resources);
    if (status != CAN_OK) { return status; }
    if (dev->subscriberCount == CAN_MAX_SUBSCRIBERS) { return CAN_NO_RESOURCE; }

    QueueHandle_t queue = xQueueCreateStatic(resources->queueDepth, sizeof(Can_Frame),
                                             (uint8_t *)resources->queueStorage, resources->queueControl);
    if (queue == NULL) { return CAN_NO_RESOURCE; }
    *resources->object = (Can_SubObject){
        .instance = config->canInstance, .queue = queue, .filters = config->filters,
        .filterCount = config->filterCount, .registered = true
    };
    dev->subscribers[dev->subscriberCount++] = resources;
    return CAN_OK;
}

/** @brief 按原描述符地址查找。先锁定所属总线，再使用其队列，拒绝同内容的副本。 */
static Can_Status Acquire(const Can_SubResources *resources, Can_Device **owner)
{
    if ((xPortIsInsideInterrupt() != pdFALSE) || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
    {
        return CAN_NOT_READY;
    }
    taskENTER_CRITICAL();
    Can_Device *found = NULL;
    for (size_t n = 0U; (n < CanHw_Count()) && (found == NULL); ++n)
    {
        Can_Device *dev = CanHw_Find((Can_Instance)n);
        if ((dev->state == CAN_STOPPING) || (dev->state == CAN_OFF)) { continue; }
        for (size_t i = 0U; i < dev->subscriberCount; ++i)
        {
            if (resources == dev->subscribers[i])
            {
                found = dev;
                break;
            }
        }
    }
    taskEXIT_CRITICAL();
    /* 总线对象静态常驻。若在此处被抢占并完成了停机，BeginIo 会拒绝访问。 */
    if (found == NULL) { return CAN_NOT_INITIALIZED; }
    *owner = found;
    return Can_BeginIo(found);
}

Can_Status Can_Read(const Can_SubResources *resources, Can_Frame *frame, TickType_t timeout)
{
    if ((resources == NULL) || (frame == NULL)) { return CAN_INVALID_PARAM; }
    Can_Device *dev;
    const Can_Status status = Acquire(resources, &dev);
    if (status != CAN_OK) { return status; }
    Can_Frame item;
    Can_Status result = CAN_TIMEOUT;
    if (xQueueReceive(resources->object->queue, &item, timeout) == pdPASS)
    {
        if ((item.can_id & CAN_ERR_FLAG) != 0U) { result = CAN_ERROR; }
        else
        {
            *frame = item;
            result = CAN_OK;
        }
    }
    Can_EndIo(dev);
    return result;
}

Can_Status Can_SetFilters(const Can_SubResources *resources, const Can_Filter *filters,
                          size_t filterCount)
{
    if ((resources == NULL) || ((filterCount == 0U) ? (filters != NULL) :
                                !ValidFilters(filters, filterCount)))
    {
        return CAN_INVALID_PARAM;
    }
    Can_Device *dev;
    const Can_Status status = Acquire(resources, &dev);
    if (status != CAN_OK) { return status; }
    taskENTER_CRITICAL();
    resources->object->filters = filters;
    resources->object->filterCount = filterCount;
    taskEXIT_CRITICAL();
    Can_EndIo(dev);
    return CAN_OK;
}

/** @brief 只在临界区内取得一致的表地址和长度，允许当前一帧按旧表完成匹配。 */
static bool Matches(const Can_SubObject *sub, uint32_t id)
{
    taskENTER_CRITICAL();
    const Can_Filter *filters = sub->filters;
    const size_t count = sub->filterCount;
    taskEXIT_CRITICAL();
    for (size_t i = 0U; i < count; ++i)
    {
        if (((id ^ filters[i].can_id) & filters[i].can_mask) == 0U) { return true; }
    }
    return false;
}

/** @brief 每个匹配队列最多写入一次。慢消费者只丢弃自己的新帧。 */
static void Dispatch(const Can_Device *dev, const Can_Frame *frame)
{
    for (size_t i = 0U; i < dev->subscriberCount; ++i)
    {
        Can_SubObject *sub = dev->subscribers[i]->object;
        if (!Matches(sub, frame->can_id)) { continue; }
        if (xQueueSend(sub->queue, frame, 0U) == pdPASS) { ++sub->rxCount; }
        else { ++sub->dropCount; }
    }
}

/**
 * @brief 确认硬件是否已恢复。无法撤销旧邮箱时，先复位清空消息 RAM，再按原配置启动。
 * @note 只有收到 BUS_OFF 终止通知后才允许进入，调用期间不持有 FreeRTOS 临界区。
 */
static hal_status_t Recover(Can_Device *dev)
{
    hal_can_bus_state_t state;
    hal_status_t status = hal_can_get_bus_state(dev->hal, &state);
    if (status == HAL_STATUS_OK)
    {
        if ((state == HAL_CAN_BUS_ERROR_ACTIVE) || (state == HAL_CAN_BUS_ERROR_PASSIVE))
        {
            return HAL_STATUS_OK;
        }
        if (state == HAL_CAN_BUS_RECOVERING) { return HAL_STATUS_WOULD_BLOCK; }
        status = hal_can_busoff_recovery(dev->hal, 0U);
        if ((status == HAL_STATUS_OK) || (status == HAL_STATUS_WOULD_BLOCK) ||
            (status == HAL_STATUS_TIMEOUT) || (status == HAL_STATUS_NOT_READY) ||
            (status == HAL_STATUS_BUSY))
        {
            /* 状态可能在查询后被恢复中断更新，下轮复查，禁止在这里重发。 */
            return (status == HAL_STATUS_OK) ? HAL_STATUS_OK : HAL_STATUS_WOULD_BLOCK;
        }
    }
    if (hal_can_reset(dev->hal, CAN_HW_TIMEOUT_US) != HAL_STATUS_OK) { return HAL_STATUS_ERROR; }
    return hal_can_start(dev->hal, CAN_HW_TIMEOUT_US) == HAL_STATUS_OK ? HAL_STATUS_OK : HAL_STATUS_ERROR;
}

/**
 * @brief 硬件无法重启时唤醒阻塞的读写者，允许它们归还访问权。
 * @note 每个订阅队列只有一个消费者。若队列已满，已有数据可使读取返回。
 */
static void FailPending(Can_Device *dev, uint32_t pending)
{
    const Can_Frame marker = { .can_id = CAN_ERR_FLAG };
    for (size_t i = 0U; i < dev->subscriberCount; ++i)
    {
        (void)xQueueSend(dev->subscribers[i]->object->queue, &marker, 0U);
    }
    while (pending != 0U)
    {
        if (xSemaphoreGive(dev->txSlots) != pdPASS)
        {
            taskENTER_CRITICAL();
            ++dev->stats.errorCount;
            taskEXIT_CRITICAL();
            break;
        }
        --pending;
    }
}

/** @brief 任务上下文处理 Bus-Off，防止旧一轮的恢复结果覆盖新故障。 */
static void RecoverBus(Can_Device *dev)
{
    taskENTER_CRITICAL();
    if (!dev->stats.busOff || (dev->state != CAN_RUNNING))
    {
        taskEXIT_CRITICAL();
        return;
    }
    dev->servicing = true;
    const uint32_t generation = dev->stats.busOffCount;
    taskEXIT_CRITICAL();

    const hal_status_t result = Recover(dev);
    uint32_t pending = 0U;
    taskENTER_CRITICAL();
    if (result == HAL_STATUS_ERROR)
    {
        dev->state = CAN_FAULT;
        ++dev->stats.errorCount;
        pending = dev->stats.txUsed;
        dev->stats.txFailed += pending;
        dev->stats.txUsed = 0U;
    }
    else if ((result == HAL_STATUS_OK) && (generation == dev->stats.busOffCount))
    {
        dev->stats.busOff = false;
    }
    taskEXIT_CRITICAL();

    if (result == HAL_STATUS_ERROR) { FailPending(dev, pending); }
    taskENTER_CRITICAL();
    dev->servicing = false;
    taskEXIT_CRITICAL();
}

/** @brief 各端点仅在请求号为空时补挂，续发失败时保留原队首并在一个节拍后重试。 */
static bool Service(Can_Device *dev)
{
    RecoverBus(dev);
    taskENTER_CRITICAL();
    bool release = false;
    bool retry = dev->stats.busOff;
    if ((dev->state == CAN_RUNNING) && !dev->stats.busOff)
    {
        for (uint16_t i = 0U; i < dev->rxEndpointCount; ++i)
        {
            if ((dev->rx[i].tag == 0U) && !CanRx_Arm(dev, i)) { retry = true; }
        }
        release = CanTx_Retry(dev);
        if ((dev->stats.txUsed != 0U) && (dev->txTag == 0U)) { retry = true; }
    }
    taskEXIT_CRITICAL();
    if (release && (xSemaphoreGive(dev->txSlots) != pdPASS))
    {
        taskENTER_CRITICAL();
        ++dev->stats.errorCount;
        taskEXIT_CRITICAL();
    }
    return retry;
}

void Can_RxTask(void *argument)
{
    Can_Device *dev = argument;
    dev->state = CAN_STARTING;
    /* HAL 要求先启动控制器。分发任务完成首次挂接前，其他任务不能提交发送。 */
    const hal_status_t started = hal_can_start(dev->hal, CAN_HW_TIMEOUT_US);
    taskENTER_CRITICAL();
    if (started == HAL_STATUS_OK)
    {
        if (!dev->stats.busOff)
        {
            for (uint16_t i = 0U; i < dev->rxEndpointCount; ++i) { (void)CanRx_Arm(dev, i); }
        }
        dev->state = CAN_RUNNING;
    }
    else
    {
        ++dev->stats.errorCount;
        dev->state = CAN_FAULT;
    }
    taskEXIT_CRITICAL();

    while (dev->state == CAN_RUNNING)
    {
        const TickType_t wait = Service(dev) ? 1U : portMAX_DELAY;
        if (dev->state != CAN_RUNNING) { break; }
        Can_Frame frame;
        if ((xQueueReceive(dev->rxQueue, &frame, wait) == pdPASS) &&
            ((frame.can_id & CAN_ERR_FLAG) == 0U))
        {
            Dispatch(dev, &frame);
        }
    }
    /* 启动或恢复失败时保留对象，等待系统任务调用 Can_Deinit。 */
    for (;;) { vTaskSuspend(NULL); }
}
