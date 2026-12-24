/**
 * @file mock_instance_freertos.h
 * @brief 新 UART RX 模块主机测试使用的二值信号量和临界区模型。
 * @note 不模拟真实任务调度、内存屏障或中断时序。
 */
#ifndef UART_RX_TEST_MOCK_INSTANCE_FREERTOS_H
#define UART_RX_TEST_MOCK_INSTANCE_FREERTOS_H

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef uint32_t TickType_t;
typedef struct MockQueue *QueueHandle_t;
typedef struct MockQueue
{
    uint32_t token;
    uint32_t gives;
    uint32_t takes;
} StaticSemaphore_t;
typedef StaticSemaphore_t *SemaphoreHandle_t;
typedef struct MockQueue StaticQueue_t;
typedef uint32_t StackType_t;
typedef void (*TaskFunction_t)(void *);
typedef struct
{
    TaskFunction_t entry;
    void *argument;
    uint32_t notifications;
} StaticTask_t;
typedef StaticTask_t *TaskHandle_t;

#define configMAX_PRIORITIES 20U

TaskHandle_t xTaskCreateStatic(TaskFunction_t entry, const char *name, uint32_t words,
    void *argument, UBaseType_t priority, StackType_t *stack, StaticTask_t *task);

#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define pdFAIL 0
#define portMAX_DELAY UINT32_MAX
#define configASSERT(value) assert(value)
#define taskENTER_CRITICAL() Mock_EnterCritical()
#define taskEXIT_CRITICAL() Mock_ExitCritical()
#define portYIELD_FROM_ISR(value) ((void)(value))
#define INCLUDE_xTaskGetSchedulerState 1
#define taskSCHEDULER_NOT_STARTED 0
#define taskSCHEDULER_RUNNING 2

void Mock_EnterCritical(void);
void Mock_ExitCritical(void);
void vTaskDelay(TickType_t ticks);
void vTaskSuspendAll(void);
BaseType_t xTaskResumeAll(void);
BaseType_t xTaskGetSchedulerState(void);
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *storage);
BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t ticks);
BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore);
BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t semaphore, BaseType_t *woken);
UBaseType_t uxSemaphoreGetCount(SemaphoreHandle_t semaphore);

#endif /* UART_RX_TEST_MOCK_INSTANCE_FREERTOS_H */
