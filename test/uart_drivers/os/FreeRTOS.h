/**
 * @file FreeRTOS.h
 * @brief UART 主机测试使用的单线程内核替身。任务由测试调用，等待时注入外设事件。
 * @note 不模拟中断优先级、实际时间或任务抢占。Release 构建保留驱动断言。
 */
#ifndef MOCK_FREERTOS_H
#define MOCK_FREERTOS_H

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <stdint.h>

typedef int32_t BaseType_t;
typedef uint32_t UBaseType_t;
typedef uint32_t TickType_t;
typedef uint32_t StackType_t;
typedef void (*TaskFunction_t)(void *);

typedef struct
{
    TaskFunction_t entry;
    void *arg;
} StaticTask_t;
typedef StaticTask_t *TaskHandle_t;

typedef struct
{
    uint8_t *storage;
    UBaseType_t length;
    UBaseType_t item_size;
    UBaseType_t head;
    UBaseType_t count;
    bool reject_next; /**< 模拟一次归还失败，随后恢复正常。 */
} StaticQueue_t;
typedef StaticQueue_t *QueueHandle_t;

typedef struct
{
    BaseType_t available;
} StaticSemaphore_t;
typedef StaticSemaphore_t *SemaphoreHandle_t;

#define pdFALSE                           ((BaseType_t)0)
#define pdTRUE                            ((BaseType_t)1)
#define pdFAIL                            pdFALSE
#define pdPASS                            pdTRUE
#define errQUEUE_FULL                     pdFAIL
#define errQUEUE_EMPTY                    pdFAIL
#define configNUMBER_OF_CORES             1
#define configSUPPORT_STATIC_ALLOCATION    1
#define configUSE_MUTEXES                 1
#define configSTACK_DEPTH_TYPE            uint32_t
#define configMAX_PRIORITIES              32U
#define configMINIMAL_STACK_SIZE          128U
#define configTICK_RATE_HZ                1000U
#define configMAX_TASK_NAME_LEN           16U
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5U
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY      15U
#define configASSERT(test)                                                   \
    do                                                                       \
    {                                                                        \
        if (!(test))                                                         \
        {                                                                    \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #test);      \
            exit(EXIT_FAILURE);                                              \
        }                                                                    \
    } while (0)
#define INCLUDE_xTaskGetSchedulerState    1
#define INCLUDE_xTaskGetCurrentTaskHandle 1
#define INCLUDE_vTaskDelay                1
#define INCLUDE_vTaskSuspend              1
#define portMAX_DELAY                     UINT32_MAX
#define portTICK_PERIOD_MS                1U
#define pdMS_TO_TICKS(ms)                 ((TickType_t)(ms))
#define portYIELD_FROM_ISR(woken)         ((void)(woken))
#define taskENTER_CRITICAL()              ((void)0)
#define taskEXIT_CRITICAL()               ((void)0)
#define taskENTER_CRITICAL_FROM_ISR()     ((UBaseType_t)0)
#define taskEXIT_CRITICAL_FROM_ISR(mask)  ((void)(mask))

extern BaseType_t mock_scheduler;
extern TaskHandle_t mock_current;
extern void mock_wait(TickType_t ticks);
extern void mock_delay(TickType_t ticks);

#endif
