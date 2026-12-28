#ifndef TEST_SPI_FREERTOS_H
#define TEST_SPI_FREERTOS_H

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

typedef int BaseType_t;
typedef unsigned UBaseType_t;
typedef uint32_t TickType_t;
typedef struct { bool available; bool mutex; } StaticSemaphore_t;
typedef StaticSemaphore_t *SemaphoreHandle_t;

#define configNUMBER_OF_CORES 1
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 4U
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY 15U
#define configASSERT(x) assert(x)
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS pdTRUE
#define portMAX_DELAY UINT32_MAX
#define portYIELD_FROM_ISR(woken) ((void)(woken))

extern bool in_isr;
extern unsigned critical_depth;
#define xPortIsInsideInterrupt() (in_isr)
#define taskENTER_CRITICAL() (++critical_depth)
#define taskEXIT_CRITICAL() do { assert(critical_depth > 0); --critical_depth; } while (0)

#endif
