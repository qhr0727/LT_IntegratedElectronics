/**
 * @file can.c
 * @brief 每条逻辑总线的生命周期、静态内核对象和任务访问保护。
 */
#include "can_internal.h"
#include <string.h>

/** @brief 只在所有生产者和消费者都已退出后释放队列。静态存储仍由原模块持有。 */
static void DeleteQueues(Can_Device *dev)
{
    for (size_t i = 0U; i < dev->subscriberCount; ++i)
    {
        Can_SubObject *sub = dev->subscribers[i]->object;
        vQueueDelete(sub->queue);
        *sub = (Can_SubObject){0};
    }
    if (dev->rxQueue != NULL) { vQueueDelete(dev->rxQueue); }
    if (dev->txSlots != NULL) { vSemaphoreDelete(dev->txSlots); }
    dev->subscriberCount = 0U;
    dev->state = CAN_OFF;
}

/** @brief 调度前回滚。硬件释放失败时保留句柄和资源，允许稍后重试关闭。 */
static Can_Status Rollback(Can_Device *dev, Can_Status status)
{
    if ((dev->hal != NULL) && (hal_can_deinit(dev->hal) != HAL_STATUS_OK))
    {
        dev->state = CAN_FAULT;
        return CAN_ERROR;
    }
    DeleteQueues(dev);
    return status;
}

Can_Status Can_Init(Can_Instance instance, const Can_Config *config)
{
    Can_Device *dev = CanHw_Find(instance);
    if ((dev == NULL) || (config == NULL) || (config->rxTaskPriority >= configMAX_PRIORITIES))
    {
        return CAN_INVALID_PARAM;
    }
    if ((xPortIsInsideInterrupt() != pdFALSE) ||
        (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) || (dev->state != CAN_OFF))
    {
        return CAN_BUSY;
    }

    memset(dev, 0, sizeof(*dev));
    dev->rxQueue = xQueueCreateStatic(CAN_RX_QUEUE_DEPTH, sizeof(Can_Frame),
                                       (uint8_t *)dev->rxStorage, &dev->queueControl);
    dev->txSlots = xSemaphoreCreateCountingStatic(CAN_TX_DEPTH, CAN_TX_DEPTH, &dev->slotControl);
    if ((dev->rxQueue == NULL) || (dev->txSlots == NULL))
    {
        return Rollback(dev, CAN_NO_RESOURCE);
    }
    const Can_Status status = CanHw_Init(dev, instance, config);
    if (status != CAN_OK) { return Rollback(dev, status); }

    char name[] = "Can0Rx";
    name[3] = (char)('0' + (int)instance);
    dev->rxTask = xTaskCreateStatic(Can_RxTask, name, CAN_RX_STACK_WORDS, dev,
                                     config->rxTaskPriority, dev->stack, &dev->taskControl);
    if (dev->rxTask == NULL) { return Rollback(dev, CAN_NO_RESOURCE); }
    dev->state = CAN_PREPARED;
    return CAN_OK;
}

Can_Status Can_BeginIo(Can_Device *dev)
{
    if ((xPortIsInsideInterrupt() != pdFALSE) || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
    {
        return CAN_NOT_READY;
    }
    taskENTER_CRITICAL();
    Can_Status result = CAN_NOT_READY;
    if (dev->state == CAN_RUNNING)
    {
        ++dev->activeCalls;
        result = CAN_OK;
    }
    else if (dev->state == CAN_OFF) { result = CAN_NOT_INITIALIZED; }
    else if (dev->state == CAN_FAULT) { result = CAN_ERROR; }
    taskEXIT_CRITICAL();
    return result;
}

void Can_EndIo(Can_Device *dev)
{
    taskENTER_CRITICAL();
    --dev->activeCalls;
    taskEXIT_CRITICAL();
}

uint32_t Can_NextTag(Can_Device *dev)
{
    /* 同一控制器所有端点共享编号。在 32 位回绕后仍可能有很久未收到帧的邮箱。 */
    for (;;)
    {
        const uint32_t tag = ++dev->nextTag;
        if ((tag == 0U) || (tag == dev->txTag)) { continue; }
        uint16_t i = 0U;
        while ((i < dev->rxEndpointCount) && (tag != dev->rx[i].tag)) { ++i; }
        if (i == dev->rxEndpointCount) { return tag; }
    }
}

Can_Status Can_GetStats(Can_Instance instance, Can_Stats *stats)
{
    Can_Device *dev = CanHw_Find(instance);
    if ((dev == NULL) || (stats == NULL)) { return CAN_INVALID_PARAM; }
    if ((xPortIsInsideInterrupt() != pdFALSE) || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
    {
        return CAN_NOT_READY;
    }
    taskENTER_CRITICAL();
    Can_Status result = CAN_OK;
    if (dev->state == CAN_OFF) { result = CAN_NOT_INITIALIZED; }
    else if (dev->state == CAN_STOPPING) { result = CAN_NOT_READY; }
    else { *stats = dev->stats; }
    taskEXIT_CRITICAL();
    return result;
}

Can_Status Can_Deinit(Can_Instance instance)
{
    Can_Device *dev = CanHw_Find(instance);
    if (dev == NULL) { return CAN_INVALID_PARAM; }
    if ((xPortIsInsideInterrupt() != pdFALSE) || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
    {
        return CAN_BUSY;
    }

    taskENTER_CRITICAL();
    if (dev->state == CAN_OFF)
    {
        taskEXIT_CRITICAL();
        return CAN_NOT_INITIALIZED;
    }
    if (((dev->state != CAN_RUNNING) && (dev->state != CAN_FAULT)) || dev->servicing ||
        (dev->activeCalls != 0U) || (dev->txTag != 0U) || (dev->stats.txUsed != 0U) ||
        ((dev->rxTask != NULL) && (dev->rxTask == xTaskGetCurrentTaskHandle())))
    {
        taskEXIT_CRITICAL();
        return CAN_BUSY;
    }
    dev->state = CAN_STOPPING;
    taskEXIT_CRITICAL();

    if (dev->rxTask != NULL)
    {
        vTaskDelete(dev->rxTask);
        dev->rxTask = NULL;
    }
    /* 正常运行时每个 RX 端点都挂着请求，直接 stop 会返回 BUSY。
     * 复位成功才确认全部接收缓冲已归还。失败时保留硬件句柄和队列供重试。 */
    if ((hal_can_reset(dev->hal, CAN_HW_TIMEOUT_US) != HAL_STATUS_OK) ||
        (hal_can_deinit(dev->hal) != HAL_STATUS_OK))
    {
        dev->state = CAN_FAULT;
        return CAN_ERROR;
    }
    DeleteQueues(dev);
    return CAN_OK;
}
