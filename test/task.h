#ifndef TEST_TASK_H
#define TEST_TASK_H

#include "FreeRTOS.h"

typedef void *TaskHandle_t;

#define taskSCHEDULER_NOT_STARTED 0
#define taskSCHEDULER_RUNNING     1
#define taskSCHEDULER_SUSPENDED   2
#define taskENTER_CRITICAL()      ((void)0)
#define taskEXIT_CRITICAL()       ((void)0)

BaseType_t xTaskGetSchedulerState(void);
TaskHandle_t xTaskGetCurrentTaskHandle(void);

#endif
