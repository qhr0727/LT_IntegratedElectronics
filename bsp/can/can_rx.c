/** @file can_rx.c
 *  @brief 调度前注册，调度后由一个任务向各 APP 的独立队列投递完整帧。
 */
#include "can_internal.h"
#include "can_hw.h"

/**
 * @brief 检查待注册资源是否与现有订阅者共用对象、队列控制块或帧数组。
 * @param[in] resources 已检查过指针、深度和地址范围的静态资源描述符。
 * @return 只要任一资源被占用就返回 true。相邻但没有交集的两个数组可以分别注册。
 */
static bool ResourcesInUse(const Can_SubResources *resources)
{
    const uintptr_t start = (uintptr_t)resources->queueStorage;
    const uintptr_t end = start + resources->queueDepth * sizeof(Can_Frame);

    for (size_t i = 0U; i < g_can0.subscriberCount; ++i)
    {
        const Can_SubResources *other = g_can0.subscribers[i];
        const uintptr_t first = (uintptr_t)other->queueStorage;
        const uintptr_t last = first + other->queueDepth * sizeof(Can_Frame);

        /* 用半开区间 [start, end) 与 [first, last) 检查局部重叠，不能只比较首地址。 */
        if ((resources->object == other->object) ||
            (resources->queueControl == other->queueControl) ||
            ((start < last) && (first < end)))
        {
            return true;
        }
    }
    return false;
}

/**
 * @brief 校验初始订阅或运行时换入的非空软件过滤表。
 * @param[in] filters APP 提供的只读规则数组。
 * @param[in] count 规则条数，暂停投递的空表由 Can_SetFilters 单独处理。
 * @return 所有 ID 都表示合法的标准或扩展数据帧时返回 true。
 * @note ID 中不能置 RTR 或 ERR。掩码可以包含这些标志，以明确要求对应位为 0。
 */
static bool ValidFilters(const Can_Filter *filters, size_t count)
{
    if ((NULL == filters) || (0U == count) || (count > SIZE_MAX / sizeof(Can_Filter)))
    {
        return false;
    }
    for (size_t i = 0U; i < count; ++i)
    {
        const uint32_t id = filters[i].can_id;
        if ((0U != (id & (CAN_ERR_FLAG | CAN_RTR_FLAG))) ||
            ((0U == (id & CAN_EFF_FLAG)) && (id > CAN_SFF_MASK)))
        {
            return false;
        }
    }
    return true;
}

/**
 * @brief 为一个 APP 建立独占队列，初始化完成后才把描述符发布到控制器订阅表。
 * @param[in] resources APP 文件作用域的静态资源，整个订阅期间保持有效。
 * @param[in] config 包含控制器实例、软件规则数组及条数。配置结构可以是局部变量。
 * @return CAN_OK 表示已登记。资源冲突返回 CAN_ALREADY_REGISTERED，容量或队列不足返回 CAN_NO_RESOURCE。
 * @pre 在 Can_Init 成功后、调度启动前由各 APP 串行调用。
 */
Can_Status Can_Subscribe(const Can_SubResources *resources, const Can_SubscribeConfig *config)
{
    /* 先保证帧数组的结束地址不会溢出，再交给 ResourcesInUse 做区间比较。 */
    if ((NULL == config) || (CAN_INSTANCE_0 != config->canInstance) ||
        (NULL == resources) || (NULL == resources->object) ||
        (NULL == resources->queueControl) || (NULL == resources->queueStorage) ||
        (0U == resources->queueDepth) ||
        (resources->queueDepth > (UINTPTR_MAX - (uintptr_t)resources->queueStorage) / sizeof(Can_Frame)) ||
        !ValidFilters(config->filters, config->filterCount))
    {
        return CAN_INVALID_PARAM;
    }
    if ((pdFALSE != xPortIsInsideInterrupt()) ||
        (taskSCHEDULER_NOT_STARTED != xTaskGetSchedulerState()))
    {
        return CAN_BUSY;
    }
    if (CAN_PREPARED != g_can0.state)
    {
        return CAN_NOT_INITIALIZED;
    }
    if (ResourcesInUse(resources))
    {
        return CAN_ALREADY_REGISTERED;
    }
    if (CAN_MAX_SUBSCRIBERS == g_can0.subscriberCount)
    {
        return CAN_NO_RESOURCE;
    }

    QueueHandle_t queue = xQueueCreateStatic(resources->queueDepth, sizeof(Can_Frame),
                                            (uint8_t *)resources->queueStorage, resources->queueControl);
    if (NULL == queue)
    {
        return CAN_NO_RESOURCE;
    }

    /* 队列创建已成功。只保存静态表地址和数量，不能保留 APP 栈上 config 的地址。 */
    *resources->object = (Can_SubObject){
        .instance = config->canInstance,
        .queue = queue,
        .filters = config->filters,
        .filterCount = config->filterCount,
        .registered = true
    };
    g_can0.subscribers[g_can0.subscriberCount++] = resources;
    return CAN_OK;
}

/**
 * @brief 以原始描述符的地址查找订阅对象，拒绝拷贝出来的同内容描述符。
 * @param[in] resources 注册时使用的描述符地址。
 * @return 已注册的可变对象，找不到时返回 NULL。
 * @pre 已通过 Can_BeginIo 获得访问权。运行期订阅表固定，查找期间不会被拆除。
 */
static Can_SubObject *FindSubscriber(const Can_SubResources *resources)
{
    for (size_t i = 0U; i < g_can0.subscriberCount; ++i)
    {
        if (resources == g_can0.subscribers[i])
        {
            return resources->object;
        }
    }
    return NULL;
}

/**
 * @brief 只修改指定 APP 的后续匹配规则，已经排入该 APP 队列的帧保持原顺序。
 * @param[in] resources 已注册订阅者的描述符。
 * @param[in] filters 新的静态只读表，暂停时为 NULL。
 * @param[in] filterCount 新规则条数。0 仅能和 NULL 配对，单条 {0, 0} 表示全收。
 * @return CAN_OK 表示新表已发布。参数非法或订阅未建立时保持旧规则。
 */
Can_Status Can_SetFilters(const Can_SubResources *resources, const Can_Filter *filters,
                          size_t filterCount)
{
    if ((NULL == resources) || ((0U == filterCount) ? (NULL != filters) :
                                !ValidFilters(filters, filterCount)))
    {
        return CAN_INVALID_PARAM;
    }
    Can_Status status = Can_BeginIo();
    if (CAN_OK == status)
    {
        Can_SubObject *sub = FindSubscriber(resources);
        if (NULL != sub)
        {
            taskENTER_CRITICAL();
            /* 与 Matches 使用同一临界区，避免读到新表地址和旧表长度的组合。 */
            sub->filters = filters;
            sub->filterCount = filterCount;
            taskEXIT_CRITICAL();
        }
        else
        {
            status = CAN_NOT_INITIALIZED;
        }
        Can_EndIo();
    }
    return status;
}

/**
 * @brief 从调用 APP 的队列取一份帧副本，不影响其他订阅者保留的副本。
 * @param[in] resources 当前 APP 注册时使用的静态描述符。
 * @param[out] frame 仅在成功时写入，调用方可以在返回后独立保存或修改。
 * @param[in] timeout 队列等待时间，单位为 FreeRTOS tick，0 表示立即尝试。
 * @return CAN_OK 表示取到一帧，等待结束仍无数据时返回 CAN_TIMEOUT。
 */
Can_Status Can_Read(const Can_SubResources *resources, Can_Frame *frame, TickType_t timeout)
{
    if ((NULL == resources) || (NULL == frame))
    {
        return CAN_INVALID_PARAM;
    }
    Can_Status status = Can_BeginIo();
    if (CAN_OK == status)
    {
        const Can_SubObject *sub = FindSubscriber(resources);
        if (NULL == sub)
        {
            status = CAN_NOT_INITIALIZED;
        }
        /* 等待时允许中断和其他任务运行。activeCalls 会阻止停机任务提前删除队列。 */
        else if (pdPASS != xQueueReceive(sub->queue, frame, timeout))
        {
            status = CAN_TIMEOUT;
        }
        Can_EndIo();
    }
    return status;
}

/**
 * @brief 判断一帧是否命中指定 APP 的任意一条订阅规则。
 * @param[in] sub 目标订阅者，过滤表及长度可由 Can_SetFilters 一起更新。
 * @param[in] id 带 EFF 等标志的完整 can_id。
 * @return 首条规则命中即返回 true，空表或全不匹配时返回 false。
 */
static bool Matches(const Can_SubObject *sub, uint32_t id)
{
    taskENTER_CRITICAL();
    /* 临界区只复制指针与数量。退出后仍可遍历旧表，因此 APP 不能原地改写或释放它。 */
    const Can_Filter *filters = sub->filters;
    const size_t count = sub->filterCount;
    taskEXIT_CRITICAL();

    for (size_t i = 0U; i < count; ++i)
    {
        /* 异或找出不同位，再用掩码保留需要比较的位。结果为 0 表示所有指定位相同。 */
        if (0U == ((id ^ filters[i].can_id) & filters[i].can_mask))
        {
            return true;
        }
    }
    return false;
}

/**
 * @brief 由 Can0Rx 遍历全部订阅者，给每个匹配的 APP 独立投递一份。
 * @param[in] frame 从公共队列取出的有效帧，xQueueSend 会复制整个 Can_Frame。
 * @note 同一 APP 命中多条规则也只投递一次。不能等待慢消费者，否则会拖住整路 CAN。
 */
static void Dispatch(const Can_Frame *frame)
{
    for (size_t i = 0U; i < g_can0.subscriberCount; ++i)
    {
        Can_SubObject *sub = g_can0.subscribers[i]->object;
        if (Matches(sub, frame->can_id))
        {
            if (pdPASS == xQueueSend(sub->queue, frame, 0U))
            {
                ++sub->rxCount;
            }
            else
            {
                /* 保留该队列内的旧帧，丢弃当前新帧，继续检查下一个 APP。 */
                ++sub->dropCount;
            }
        }
    }
}

/**
 * @brief 启动硬件并消费公共接收队列。该任务是各 APP 接收队列的唯一生产者。
 * @param[in] argument 当前使用 CAN0 静态对象，创建任务时传 NULL。
 * @note 首次启动失败时保留故障状态并挂起，交给系统任务停机。运行中重挂失败则允许重试。
 */
void Can_RxTask(void *argument)
{
    Can_Frame frame;
    (void)argument;

    /* 开放 NVIC 后可能立即进入接收回调，因此先允许 ISR 入队，启动成功后再允许 APP 读写。 */
    g_can0.state = CAN_STARTING;
    if (!CanHw_Start())
    {
        ++g_can0.errorCount;
        g_can0.state = CAN_FAULT;
        for (;;)
        {
            vTaskSuspend(NULL);
        }
    }
    g_can0.state = CAN_RUNNING;
    for (;;)
    {
        if (g_can0.rearmPending || CanTx_NeedsRetry())
        {
            taskENTER_CRITICAL();
            /* IRQ 提示恢复后重新检查归属。发送失败时只重试尚未交给硬件的队首。 */
            if (g_can0.rearmPending) { g_can0.rearmPending = !CanHw_ArmRx(); }
            CanTx_Retry();
            taskEXIT_CRITICAL();
        }
        /* 正常时无轮询。恢复期间队列为空时最多等一个 tick。 */
        const TickType_t wait = (g_can0.rearmPending || CanTx_NeedsRetry()) ? 1U : portMAX_DELAY;
        /* ISR 在无有效帧且重挂失败时会发送 CAN_ERR_FLAG 唤醒任务。该标记不能传给 APP。 */
        if ((pdPASS == xQueueReceive(g_can0.rxQueue, &frame, wait)) &&
            (0U == (frame.can_id & CAN_ERR_FLAG)))
        {
            Dispatch(&frame);
        }
    }
}
