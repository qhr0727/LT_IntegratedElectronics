/** @file can.c
 *  @brief CAN0 的静态资源、生命周期和任务访问保护。
 */
#include "can_internal.h"
#include "can_hw.h"

Can_Device g_can0;

/* RX 使用静态队列。TX 帧存放在实例内，计数信号量只控制尚可受理的帧数。 */
static StaticQueue_t s_rxControl;
static Can_Frame s_rxStorage[CAN_RX_QUEUE_DEPTH];
static StaticSemaphore_t s_txControl;
static StaticTask_t s_rxTask;
static StackType_t s_rxStack[CAN_RX_STACK_WORDS];

/**
 * @brief 撤销所有已发布的订阅并释放公共队列，最后将控制器恢复到 CAN_OFF。
 * @pre 初始化失败且尚未启动收发，或分发任务、回调和全部队列使用者均已停止。
 * @note 静态存储仍由各模块持有。清零订阅对象可避免保留失效的队列句柄。
 */
static void DeleteQueues(void)
{
    for (size_t i = 0U; i < g_can0.subscriberCount; ++i)
    {
        Can_SubObject *sub = g_can0.subscribers[i]->object;
        vQueueDelete(sub->queue);
        *sub = (Can_SubObject){0};
    }
    if (NULL != g_can0.rxQueue)
    {
        vQueueDelete(g_can0.rxQueue);
    }
    if (NULL != g_can0.txSlots)
    {
        vSemaphoreDelete(g_can0.txSlots);
    }
    g_can0 = (Can_Device){0};
}

/**
 * @brief 创建公共接收队列和发送容量信号量。初始 FIFO 为空。
 * @return 两个静态对象均已创建时返回 true。
 * @note 失败时可能只创建了部分对象，由 Can_Init 统一调用 DeleteQueues 回滚。
 */
static bool CreateQueues(void)
{
    g_can0.rxQueue = xQueueCreateStatic(CAN_RX_QUEUE_DEPTH, sizeof(Can_Frame),
                                       (uint8_t *)s_rxStorage, &s_rxControl);
    g_can0.txSlots = xSemaphoreCreateCountingStatic(CAN_TX_DEPTH, CAN_TX_DEPTH, &s_txControl);
    return (NULL != g_can0.rxQueue) && (NULL != g_can0.txSlots);
}

/**
 * @brief 按队列、硬件、分发任务的顺序准备 CAN0，最后开放订阅注册。
 * @param[in] instance 仅接受 CAN_INSTANCE_0。
 * @param[in] config 总线硬件过滤表及 Can0Rx 任务优先级。
 * @return CAN_OK 表示已进入 CAN_PREPARED。失败时撤销本次创建的队列。
 * @note 调度前没有运行中的分发任务，先完成全部 APP 注册再由任务开放硬件接收。
 */
Can_Status Can_Init(Can_Instance instance, const Can_Config *config)
{
    if ((CAN_INSTANCE_0 != instance) || (NULL == config) ||
        (config->rxTaskPriority >= configMAX_PRIORITIES))
    {
        return CAN_INVALID_PARAM;
    }
    if ((pdFALSE != xPortIsInsideInterrupt()) ||
        (taskSCHEDULER_NOT_STARTED != xTaskGetSchedulerState()) || (CAN_OFF != g_can0.state))
    {
        return CAN_BUSY;
    }
    if (!CreateQueues())
    {
        DeleteQueues();
        return CAN_NO_RESOURCE;
    }

    Can_Status status = CanHw_Init(config);
    if (CAN_OK != status)
    {
        DeleteQueues();
        return status;
    }

    /* 此时控制器在 Freeze，IRQ 仍被屏蔽。若任务创建失败，可以直接关闭硬件。 */
    g_can0.rxTask = xTaskCreateStatic(Can_RxTask, "Can0Rx", CAN_RX_STACK_WORDS, NULL,
                                    config->rxTaskPriority, s_rxStack, &s_rxTask);
    if (NULL == g_can0.rxTask)
    {
        status = CanHw_Deinit() ? CAN_NO_RESOURCE : CAN_ERROR;
        DeleteQueues();
        return status;
    }
    g_can0.state = CAN_PREPARED;
    return CAN_OK;
}

/**
 * @brief 在同一临界区内确认正在运行并增加活跃计数，防止停机穿过检查窗口。
 * @retval CAN_OK 获得本次访问权，即使队列等待超时也要调用 Can_EndIo。
 * @retval CAN_NOT_INITIALIZED 控制器已关闭。
 * @retval CAN_NOT_READY 当前不是可运行的任务上下文，或处于准备、启停阶段。
 * @retval CAN_ERROR 控制器已进入故障状态。
 */
Can_Status Can_BeginIo(void)
{
    Can_Status status = CAN_NOT_READY;

    if ((pdFALSE != xPortIsInsideInterrupt()) ||
        (taskSCHEDULER_RUNNING != xTaskGetSchedulerState()))
    {
        return CAN_NOT_READY;
    }
    taskENTER_CRITICAL();
    if (CAN_RUNNING == g_can0.state)
    {
        ++g_can0.activeCalls;
        status = CAN_OK;
    }
    else if (CAN_OFF == g_can0.state)
    {
        status = CAN_NOT_INITIALIZED;
    }
    else if (CAN_FAULT == g_can0.state)
    {
        status = CAN_ERROR;
    }
    taskEXIT_CRITICAL();
    return status;
}

/**
 * @brief 归还访问权。释放最后一个引用后，系统任务可能立即拆除队列。
 * @pre 本次 Can_BeginIo 返回 CAN_OK，且调用方已完成对象访问。
 */
void Can_EndIo(void)
{
    taskENTER_CRITICAL();
    --g_can0.activeCalls;
    taskEXIT_CRITICAL();
}

/**
 * @brief 在非分发任务中停止接纳新操作，关闭硬件并撤销所有订阅。
 * @param[in] instance 要关闭的 CAN 控制器。
 * @return 正常关闭返回 CAN_OK。仍有调用或在途帧时返回 CAN_BUSY，硬件关闭失败返回 CAN_ERROR。
 * @note 首次关闭失败时分发任务已经删除，队列仍保留。重试只清理剩余资源。
 */
Can_Status Can_Deinit(Can_Instance instance)
{
    if (CAN_INSTANCE_0 != instance)
    {
        return CAN_INVALID_PARAM;
    }
    if ((pdFALSE != xPortIsInsideInterrupt()) ||
        (taskSCHEDULER_RUNNING != xTaskGetSchedulerState()))
    {
        return CAN_BUSY;
    }

    taskENTER_CRITICAL();
    if (CAN_OFF == g_can0.state)
    {
        taskEXIT_CRITICAL();
        return CAN_NOT_INITIALIZED;
    }
    /* 等待容量、已排队和正在发送的帧都必须先结束，不能在恢复期间清空 FIFO。 */
    if (((CAN_RUNNING != g_can0.state) && (CAN_FAULT != g_can0.state)) ||
        (0U != g_can0.activeCalls) || (0U != g_can0.txPending) || (0U != g_can0.txUsed) ||
        ((NULL != g_can0.rxTask) && (g_can0.rxTask == xTaskGetCurrentTaskHandle())))
    {
        taskEXIT_CRITICAL();
        return CAN_BUSY;
    }
    /* 检查和禁止新调用必须原子完成。此后即便有迟到的 RTD 回调，也不能再访问队列。 */
    g_can0.state = CAN_STOPPING;
    taskEXIT_CRITICAL();

    /* 先删除可能阻塞在公共队列上的唯一消费者，随后才能销毁该队列。 */
    if (NULL != g_can0.rxTask)
    {
        vTaskDelete(g_can0.rxTask);
        g_can0.rxTask = NULL;
    }
    /* RTD 在进入 Freeze 时可能等待硬件，不能在 FreeRTOS 临界区内等待。 */
    if (!CanHw_Deinit())
    {
        g_can0.state = CAN_FAULT;
        return CAN_ERROR;
    }
    DeleteQueues();
    return CAN_OK;
}
