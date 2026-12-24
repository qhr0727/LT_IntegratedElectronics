/**
 * @file queue.h
 * @brief 按元素宽度复制，保留入队、回插到队首和静态存储的真实语义。
 */
#ifndef MOCK_QUEUE_H
#define MOCK_QUEUE_H

#include "FreeRTOS.h"
#include <string.h>

static inline QueueHandle_t xQueueCreateStatic(UBaseType_t length, UBaseType_t item_size,
                                               uint8_t *storage, StaticQueue_t *queue)
{
    if (!length || !item_size || !storage || !queue)
    {
        return NULL;
    }
    queue->reject_next = false;
    queue->storage = storage;
    queue->length = length;
    queue->item_size = item_size;
    queue->head = 0U;
    queue->count = 0U;
    return queue;
}

static inline BaseType_t xQueueReset(QueueHandle_t queue)
{
    queue->head = 0U;
    queue->count = 0U;
    return pdPASS;
}

static inline UBaseType_t uxQueueMessagesWaiting(QueueHandle_t queue)
{
    return queue->count;
}

static inline BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t ticks)
{
    UBaseType_t tail;
    if (queue->reject_next)
    {
        queue->reject_next = false;
        return errQUEUE_FULL;
    }
    if (queue->count == queue->length && ticks != 0U)
    {
        mock_wait(ticks);
    }
    if (queue->count == queue->length)
    {
        return errQUEUE_FULL;
    }
    tail = (queue->head + queue->count) % queue->length;
    memcpy(queue->storage + (size_t)tail * queue->item_size, item, queue->item_size);
    ++queue->count;
    return pdPASS;
}

static inline BaseType_t xQueueSendToFront(QueueHandle_t queue, const void *item, TickType_t ticks)
{
    if (queue->reject_next)
    {
        queue->reject_next = false;
        return errQUEUE_FULL;
    }
    if (queue->count == queue->length && ticks != 0U)
    {
        mock_wait(ticks);
    }
    if (queue->count == queue->length)
    {
        return errQUEUE_FULL;
    }
    queue->head = queue->head == 0U ? queue->length - 1U : queue->head - 1U;
    memcpy(queue->storage + (size_t)queue->head * queue->item_size, item, queue->item_size);
    ++queue->count;
    return pdPASS;
}

static inline BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t ticks)
{
    if (queue->count == 0U && ticks != 0U)
    {
        mock_wait(ticks);
    }
    if (queue->count == 0U)
    {
        return errQUEUE_EMPTY;
    }
    memcpy(item, queue->storage + (size_t)queue->head * queue->item_size, queue->item_size);
    queue->head = (queue->head + 1U) % queue->length;
    --queue->count;
    return pdPASS;
}

#endif
