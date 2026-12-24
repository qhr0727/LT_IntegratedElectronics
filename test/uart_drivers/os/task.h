/**
 * @file task.h
 * @brief 记录注册的任务入口及参数，允许测试切换当前任务身份。
 */
#ifndef MOCK_TASK_H
#define MOCK_TASK_H

#include "FreeRTOS.h"

#define tskIDLE_PRIORITY           ((UBaseType_t)0U)
#define taskSCHEDULER_SUSPENDED    ((BaseType_t)0)
#define taskSCHEDULER_NOT_STARTED  ((BaseType_t)1)
#define taskSCHEDULER_RUNNING      ((BaseType_t)2)

static inline TaskHandle_t xTaskCreateStatic(TaskFunction_t entry, const char *name,
                                             configSTACK_DEPTH_TYPE depth, void *arg,
                                             UBaseType_t priority, StackType_t *stack,
                                             StaticTask_t *task)
{
    if (!entry || !name || !depth || priority >= configMAX_PRIORITIES || !stack || !task)
    {
        return NULL;
    }
    task->entry = entry;
    task->arg = arg;
    return task;
}

static inline TaskHandle_t xTaskGetCurrentTaskHandle(void)
{
    return mock_current;
}

static inline BaseType_t xTaskGetSchedulerState(void)
{
    return mock_scheduler;
}

static inline void vTaskDelay(TickType_t ticks)
{
    mock_delay(ticks);
}

#endif
