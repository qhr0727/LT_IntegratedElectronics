#ifndef TEST_SPI_SEMPHR_H
#define TEST_SPI_SEMPHR_H

#include "FreeRTOS.h"

static inline SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *s)
{
    *s = (StaticSemaphore_t){ .available = true, .mutex = true };
    return s;
}

static inline SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *s)
{
    *s = (StaticSemaphore_t){0};
    return s;
}

static inline BaseType_t xSemaphoreGive(SemaphoreHandle_t s)
{
    assert(s != NULL);
    if (s->available) { return pdFALSE; }
    s->available = true;
    return pdTRUE;
}

static inline BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t s, BaseType_t *woken)
{
    assert(in_isr && !s->mutex);
    *woken = pdTRUE;
    return xSemaphoreGive(s);
}

#define vSemaphoreDelete(s) ((void)(s))
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t timeout);

#endif
