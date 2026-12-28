#ifndef TEST_SPI_TASK_H
#define TEST_SPI_TASK_H

#include "FreeRTOS.h"

#define taskSCHEDULER_SUSPENDED 0
#define taskSCHEDULER_NOT_STARTED 1
#define taskSCHEDULER_RUNNING 2

extern BaseType_t scheduler;
extern TickType_t ticks;
typedef TickType_t TimeOut_t;
typedef void *TaskHandle_t;
extern TaskHandle_t current_task;

static inline BaseType_t xTaskGetSchedulerState(void) { return scheduler; }
static inline TaskHandle_t xTaskGetCurrentTaskHandle(void) { return current_task; }
static inline void vTaskSetTimeOutState(TimeOut_t *start) { *start = ticks; }
static inline BaseType_t xTaskCheckForTimeOut(TimeOut_t *start, TickType_t *remaining)
{
    if (*remaining == portMAX_DELAY) { return pdFALSE; }
    TickType_t elapsed = ticks - *start;
    *start = ticks;
    *remaining = (elapsed < *remaining) ? (*remaining - elapsed) : 0U;
    return *remaining == 0U;
}

#endif
