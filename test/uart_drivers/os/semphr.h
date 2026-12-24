/**
 * @file semphr.h
 * @brief 二值信号量最多记录一次唤醒，互斥量初始可用。
 */
#ifndef MOCK_SEMPHR_H
#define MOCK_SEMPHR_H

#include "FreeRTOS.h"

static inline SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *sem)
{
    if (sem)
    {
        sem->available = pdFALSE;
    }
    return sem;
}

static inline SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *sem)
{
    if (sem)
    {
        sem->available = pdTRUE;
    }
    return sem;
}

static inline BaseType_t xSemaphoreGive(SemaphoreHandle_t sem)
{
    if (sem->available)
    {
        return pdFAIL;
    }
    sem->available = pdTRUE;
    return pdPASS;
}

static inline BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t sem, BaseType_t *woken)
{
    (void)woken;
    return xSemaphoreGive(sem);
}

static inline BaseType_t xSemaphoreTake(SemaphoreHandle_t sem, TickType_t ticks)
{
    if (!sem->available && ticks != 0U)
    {
        mock_wait(ticks);
    }
    if (!sem->available)
    {
        return pdFAIL;
    }
    sem->available = pdFALSE;
    return pdPASS;
}

#endif
